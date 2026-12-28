#include "Binaural.h"

#include "HatsHrir.h"

#include "native/convolve.h"
#include "native/resample.h"

#include <cmath>

namespace iceberg::juce_app::audio {

namespace {

// The table's direction nearest `azimuth_deg` (counter-clockwise).
int nearest_direction(double azimuth_deg) {
    const double turns = azimuth_deg / (kHatsHrirStepDeg * kHatsHrirDirections);
    const double steps = (turns - std::floor(turns)) * kHatsHrirDirections;
    return static_cast<int>(std::lround(steps)) % kHatsHrirDirections;
}

// Direction `d` as a (taps x 2) impulse response at `sample_rate`.
iceberg::Signal hrir_at(int d, double sample_rate) {
    Eigen::MatrixXd h(kHatsHrirTaps, 2);
    for (int ear = 0; ear < 2; ++ear) {
        for (int t = 0; t < kHatsHrirTaps; ++t) h(t, ear) = kHatsHrir[d][ear][t];
    }
    if (std::abs(sample_rate - kHatsHrirRate) > 0.5) {
        const auto [p, q] = iceberg::native::rat(sample_rate / kHatsHrirRate, 1e-12);
        // resample() keeps the waveform's amplitude; a filter's taps scale
        // with the sample period, so its gain stays what it was.
        h = iceberg::native::resample(h, p, q) * (static_cast<double>(q) / static_cast<double>(p));
    }
    iceberg::Signal out;
    out.sample_rate = sample_rate;
    out.samples = h.cast<float>();
    return out;
}

}  // namespace

BinauralFilters binaural_filters(const Eigen::MatrixXd& ls_dir,
                                 const Eigen::VectorXi& active_ls_numbers, Eigen::Index n_master,
                                 bool clockwise, double sample_rate) {
    BinauralFilters f;
    f.left.assign(static_cast<size_t>(n_master), {});
    f.right.assign(static_cast<size_t>(n_master), {});
    for (Eigen::Index k = 0; k < ls_dir.rows(); ++k) {
        // matlab: activeLSNumbers(k) (1-based)  ->  c++: active_ls_numbers(k) - 1
        const Eigen::Index ch = active_ls_numbers(k) - 1;
        if (ch < 0 || ch >= n_master) continue;
        const double azimuth = clockwise ? -ls_dir(k, 0) : ls_dir(k, 0);
        const iceberg::Signal h = hrir_at(nearest_direction(azimuth), sample_rate);
        f.taps = static_cast<int>(h.samples.rows());
        const auto c = static_cast<size_t>(ch);
        f.left[c].assign(h.samples.col(0).data(), h.samples.col(0).data() + h.samples.rows());
        f.right[c].assign(h.samples.col(1).data(), h.samples.col(1).data() + h.samples.rows());
    }
    return f;
}

iceberg::Signal render_binaural(const iceberg::Signal& render, const Eigen::MatrixXd& ls_dir,
                                const Eigen::VectorXi& active_ls_numbers, bool clockwise) {
    iceberg::Signal out;
    out.sample_rate = render.sample_rate;
    for (Eigen::Index k = 0; k < ls_dir.rows(); ++k) {
        // matlab: activeLSNumbers(k) (1-based)  ->  c++: active_ls_numbers(k) - 1
        const Eigen::Index ch = active_ls_numbers(k) - 1;
        if (ch < 0 || ch >= render.samples.cols()) continue;
        iceberg::Signal one;
        one.sample_rate = render.sample_rate;
        one.samples = render.samples.col(ch);
        const double azimuth = clockwise ? -ls_dir(k, 0) : ls_dir(k, 0);
        const iceberg::Signal ears = iceberg::native::convolve(
            one, hrir_at(nearest_direction(azimuth), render.sample_rate));
        if (out.samples.size() == 0) out.samples = ears.samples;
        else                         out.samples += ears.samples;
    }
    if (out.samples.size() == 0) out.samples = Eigen::MatrixXf::Zero(render.samples.rows(), 2);
    return out;
}

}  // namespace iceberg::juce_app::audio
