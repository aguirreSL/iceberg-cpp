#include "LiveAudioSource.h"

#include <Eigen/Dense>

#include <algorithm>

namespace iceberg::juce_app::audio {

LiveAudioSource::LiveAudioSource(std::shared_ptr<const iceberg::rendering::LiveRender> render,
                                 double initial_angle_deg, Output output, bool clockwise)
    : engine_(render, initial_angle_deg),
      output_(output),
      sample_rate_(render->sample_rate),
      length_(static_cast<juce::int64>(render->length)),
      fold_(stereo_fold(render->ls_dir, render->active_ls_numbers, render->n_master, clockwise)) {
    const auto n = static_cast<size_t>(render->n_master);
    scratch_.assign(n, {});
    scratch_ptrs_.assign(n, nullptr);
    if (output_ == Output::Binaural) {
        filters_ = binaural_filters(render->ls_dir, render->active_ls_numbers, render->n_master,
                                    clockwise, render->sample_rate);
        for (auto* side : {&filters_.left, &filters_.right}) {
            for (auto& h : *side) std::reverse(h.begin(), h.end());
        }
        history_.assign(n, {});
    }
}

void LiveAudioSource::prepareToPlay(int samples_per_block, double /*sample_rate*/) {
    const auto frames = static_cast<size_t>(std::max(samples_per_block, 64));
    for (size_t c = 0; c < scratch_.size(); ++c) {
        scratch_[c].assign(frames, 0.0f);
        scratch_ptrs_[c] = scratch_[c].data();
    }
    const auto keep = static_cast<size_t>(std::max(filters_.taps - 1, 0));
    for (size_t c = 0; c < history_.size(); ++c) {
        if (!filters_.left[c].empty()) history_[c].assign(keep + frames, 0.0f);
    }
}

void LiveAudioSource::getNextAudioBlock(const juce::AudioSourceChannelInfo& info) {
    auto* dest = info.buffer;
    const int n_dest = dest->getNumChannels();
    const int frames = info.numSamples;
    if (output_ == Output::Loudspeakers) {
        // Engine channel c to device channel c; the engine zeroes channels
        // past its own.
        float* ptrs[64];
        const int n = std::min(n_dest, 64);
        for (int c = 0; c < n; ++c) ptrs[c] = dest->getWritePointer(c, info.startSample);
        engine_.render(ptrs, n, frames);
        for (int c = n; c < n_dest; ++c) dest->clear(c, info.startSample, frames);
    } else {
        info.clearActiveBufferRegion();
        const int chunk_max = scratch_.empty() ? 0 : static_cast<int>(scratch_[0].size());
        const int n_engine = static_cast<int>(scratch_.size());
        for (int done = 0; done < frames && chunk_max > 0;) {
            const int chunk = std::min(chunk_max, frames - done);
            engine_.render(scratch_ptrs_.data(), n_engine, chunk);
            if (output_ == Output::Binaural) {
                // y[i] = sum_k h[k] x[i - k]: with the history in front of
                // the block and h reversed, a dot product per sample.
                const int taps = filters_.taps;
                const int keep = taps - 1;
                for (int c = 0; c < n_engine; ++c) {
                    auto& hist = history_[static_cast<size_t>(c)];
                    if (hist.empty()) continue;
                    std::copy_n(scratch_ptrs_[static_cast<size_t>(c)], chunk, hist.data() + keep);
                    for (int out = 0; out < std::min(n_dest, 2); ++out) {
                        const auto& h = out == 0 ? filters_.left[static_cast<size_t>(c)]
                                                 : filters_.right[static_cast<size_t>(c)];
                        const Eigen::Map<const Eigen::VectorXf> taps_rev(h.data(), taps);
                        float* d = dest->getWritePointer(out, info.startSample + done);
                        for (int i = 0; i < chunk; ++i) {
                            d[i] += taps_rev.dot(
                                Eigen::Map<const Eigen::VectorXf>(hist.data() + i, taps));
                        }
                    }
                    std::copy_n(hist.data() + chunk, keep, hist.data());
                }
                done += chunk;
                continue;
            }
            for (int out = 0; out < std::min(n_dest, 2); ++out) {
                float* d = dest->getWritePointer(out, info.startSample + done);
                const std::vector<float>& gain = out == 0 ? fold_.left : fold_.right;
                for (int c = 0; c < n_engine; ++c) {
                    const float g = gain[static_cast<size_t>(c)];
                    if (g == 0.0f) continue;
                    const float* s = scratch_ptrs_[static_cast<size_t>(c)];
                    for (int i = 0; i < chunk; ++i) d[i] += g * s[i];
                }
            }
            done += chunk;
        }
    }
    const juce::int64 served = served_.load() + frames;
    served_.store(std::min(served, length_));
    if (served >= length_) finished_.store(true);
}

}  // namespace iceberg::juce_app::audio
