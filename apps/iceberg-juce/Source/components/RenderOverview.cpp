#include "RenderOverview.h"

#include "Theme.h"

#include <algorithm>
#include <cmath>

void RenderOverview::setSignal(std::shared_ptr<const iceberg::Signal> signal,
                               const juce::String& empty_text) {
    if (signal == signal_ && empty_text == empty_text_) return;
    signal_ = std::move(signal);
    empty_text_ = empty_text;
    peaks_.clear();
    if (signal_ != nullptr && signal_->samples.rows() > 0 && signal_->samples.cols() > 0) {
        const Eigen::Index rows = signal_->samples.rows();
        const Eigen::Index cols = signal_->samples.cols();
        peaks_.assign(static_cast<size_t>(cols), std::vector<float>(kColumns, 0.0f));
        for (Eigen::Index c = 0; c < cols; ++c) {
            auto& lane = peaks_[static_cast<size_t>(c)];
            for (int k = 0; k < kColumns; ++k) {
                const Eigen::Index from = rows * k / kColumns;
                const Eigen::Index to = std::max(from + 1, rows * (k + 1) / kColumns);
                lane[static_cast<size_t>(k)] =
                    signal_->samples.col(c).segment(from, std::min(to, rows) - from)
                        .cwiseAbs().maxCoeff();
            }
        }
    }
    repaint();
}

// The peak of the buffer shown, in dBFS, as text; empty with no buffer.
juce::String RenderOverview::peakText() const {
    if (peaks_.empty()) return {};
    float top = 1.0e-9f;
    for (const auto& lane : peaks_) {
        top = std::max(top, *std::max_element(lane.begin(), lane.end()));
    }
    return "peak " + juce::String(20.0f * std::log10(top), 1) + " dBFS";
}

void RenderOverview::paint(juce::Graphics& g) {
    const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
    const auto bounds = getLocalBounds();
    g.setColour(p.field);
    g.fillRoundedRectangle(bounds.toFloat(), 4.0f);
    g.setColour(p.outline);
    g.drawRoundedRectangle(bounds.toFloat().reduced(0.5f), 4.0f, 1.0f);

    if (peaks_.empty()) {
        g.setColour(p.text_dim);
        g.setFont(juce::FontOptions{13.0f});
        g.drawFittedText(empty_text_, bounds.reduced(8), juce::Justification::centred, 2);
        return;
    }

    // The lanes share one scale, the render's own peak, so a quiet render
    // still shows its shape (peakText() gives the peak itself).
    float top = 1.0e-9f;
    for (const auto& lane : peaks_) {
        top = std::max(top, *std::max_element(lane.begin(), lane.end()));
    }

    constexpr int kNumberWidth = 22;
    auto area = bounds.reduced(4, 3);
    const float lane_h = static_cast<float>(area.getHeight()) / static_cast<float>(peaks_.size());
    const float x0 = static_cast<float>(area.getX() + kNumberWidth);
    const float width = static_cast<float>(area.getWidth() - kNumberWidth);
    const float column_w = width / static_cast<float>(kColumns);
    const bool numbered = lane_h >= 11.0f;
    g.setFont(juce::FontOptions{std::min(11.0f, lane_h)});

    for (size_t c = 0; c < peaks_.size(); ++c) {
        const float y = static_cast<float>(area.getY()) + lane_h * static_cast<float>(c);
        const float mid = y + lane_h * 0.5f;
        const float half = std::max(1.0f, lane_h * 0.5f - 1.0f);
        if (numbered) {
            g.setColour(p.text_faint);
            g.drawText(juce::String(static_cast<int>(c) + 1),
                       juce::Rectangle<float>(static_cast<float>(area.getX()), y,
                                              static_cast<float>(kNumberWidth - 6), lane_h),
                       juce::Justification::centredRight, false);
        }
        g.setColour(p.pad_cross);
        g.fillRect(x0, mid - 0.5f, width, 1.0f);
        const auto& lane = peaks_[c];
        for (int k = 0; k < kColumns; ++k) {
            const float peak = lane[static_cast<size_t>(k)];
            if (peak <= 0.0f) continue;
            const float h = std::max(0.5f, half * peak / top);
            g.setColour(peak >= 1.0f ? p.error : p.ls_lit);
            g.fillRect(x0 + column_w * static_cast<float>(k), mid - h, column_w + 0.5f, 2.0f * h);
        }
    }
}
