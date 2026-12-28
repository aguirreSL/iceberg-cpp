#pragma once

#include "iceberg_signal.h"

#include <Eigen/Dense>

#include <vector>

namespace iceberg::juce_app::audio {

/// The binaural preview: a loudspeaker render heard on headphones as from
/// a head in the middle of the loudspeakers. Each active loudspeaker's
/// channel goes through the pair of head-related impulse responses
/// (`HatsHrir.h`) nearest its azimuth and the results add up in two
/// channels, left and right.
///
/// A preview, not a measurement: the head does not turn with the
/// listener's, the ears are the simulator's, the headphones are not
/// equalised and the level is not calibrated. The table has a direction
/// every 15 degrees, so a loudspeaker is at most 7.5 degrees off.
///
/// `render`: (frames x n_master). `ls_dir`: the active loudspeakers,
/// azimuth in column 0, in the slot's angle convention (`clockwise`: +90
/// is on the right). `active_ls_numbers`: their 1-based output channels.
/// The table is at 48 kHz; at another `render.sample_rate` it is
/// resampled. Returns (frames + taps - 1, rounded up to even) x 2.
/// The same filters for a block-by-block path (live playback): per output
/// channel (`n_master` of them), the left and the right ear's impulse
/// response at `sample_rate`, `taps` long; empty for a channel with no
/// active loudspeaker.
struct BinauralFilters {
    int taps = 0;
    std::vector<std::vector<float>> left, right;
};
BinauralFilters binaural_filters(const Eigen::MatrixXd& ls_dir,
                                 const Eigen::VectorXi& active_ls_numbers, Eigen::Index n_master,
                                 bool clockwise, double sample_rate);

iceberg::Signal render_binaural(const iceberg::Signal& render, const Eigen::MatrixXd& ls_dir,
                                const Eigen::VectorXi& active_ls_numbers, bool clockwise);

}  // namespace iceberg::juce_app::audio
