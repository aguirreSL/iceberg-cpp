#pragma once

#include "iceberg_signal.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <memory>
#include <vector>

/// A stimulus's render at a glance: one lane per output channel with the
/// peak envelope of its samples, so a silent channel, a clipped one or a
/// render much shorter than expected shows without listening. The lanes
/// share one scale, the render's own peak (`peakText()` gives it in dBFS); a
/// sample at or above full scale draws its column in the error colour.
///
/// The envelope is worked out once per buffer, at a fixed number of
/// columns, and stretched to the width when painting.
class RenderOverview : public juce::Component {
public:
    RenderOverview() = default;
    ~RenderOverview() override = default;

    /// The buffer to draw; null draws `empty_text`. Holds the buffer for as
    /// long as it shows it.
    void setSignal(std::shared_ptr<const iceberg::Signal> signal, const juce::String& empty_text);

    /// "peak -10.6 dBFS" for the buffer shown; empty with none.
    juce::String peakText() const;

    void paint(juce::Graphics& g) override;

private:
    static constexpr int kColumns = 512;

    std::shared_ptr<const iceberg::Signal> signal_;
    juce::String empty_text_;
    // One row of kColumns peaks (absolute value, 0 and up) per channel.
    std::vector<std::vector<float>> peaks_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RenderOverview)
};
