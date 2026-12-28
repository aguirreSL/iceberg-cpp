#pragma once

#include "SourcePositionPad.h"

#include "rendering/trajectory.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <vector>

/// The editor of a stimulus's movement, shown in a call-out box from the
/// Stimuli page: the path as a list of points (a time and an angle each,
/// both editable, each removable), a pad to place the next point, and the
/// same path as text for what the list cannot say in one step.
///
/// It works on its own copy of the path and reports every valid change
/// through `onChanged`; a change that is not a valid path (times that do
/// not increase) is not taken and a line says why.
class MovementEditor : public juce::Component, private juce::ListBoxModel {
public:
    using Points = std::vector<iceberg::rendering::TrajectoryPoint>;

    /// `angle_deg`: where the pad's source starts (the stimulus's fixed
    /// angle). `ring`, `active`, `clockwise`: the loudspeakers, as
    /// `SourcePositionPad::setLayout` / `setClockwise` take them.
    MovementEditor(Points points, double angle_deg, std::vector<double> ring,
                   std::vector<int> active, bool clockwise);
    ~MovementEditor() override = default;

    std::function<void(const Points&)> onChanged;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class Row;

    int getNumRows() override;
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow(int row, bool selected,
                                            juce::Component* existing) override;

    /// `candidate` becomes the path if it is one; else the message says why.
    void take(const Points& candidate);
    void show();   // the list, the pad and the text from `points_`
    void fail(const juce::String& why);

    Points points_;
    double angle_deg_ = 0.0;

    SourcePositionPad pad_;
    juce::Label pad_hint_ {"hint", "Drag the source to where the next point goes."};

    juce::Label   points_caption_ {"pts", "Points: at a time (s), the source is at an angle (deg)"};
    juce::ListBox list_ {"points", this};

    juce::Label      move_caption_ {"move_cap", "Move for (s)"};
    juce::Slider     move_;
    juce::Label      hold_caption_ {"hold_cap", "then hold (s)"};
    juce::Slider     hold_;
    juce::TextButton add_btn_   {"Add point"};
    juce::TextButton clear_btn_ {"Clear"};

    juce::Label      text_caption_ {"txt", "As text (time:angle)"};
    juce::TextEditor text_;
    juce::Label      message_;
    juce::TextButton done_btn_ {"Done"};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MovementEditor)
};
