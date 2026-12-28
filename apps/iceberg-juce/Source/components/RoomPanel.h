#pragma once

#include "SourcePositionPad.h"

#include "experiment/experiment.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <array>
#include <functional>
#include <vector>

/// The room of the experiment: the audio device, the loudspeakers, the
/// calibration and the angle convention. The experiment file keeps the last
/// three per slot; this panel shows the first slot's and writes every edit
/// to all slots, so the whole experiment plays in one room. A file whose
/// slots differ loads as it is and the panel says so; the first edit here
/// (or "Apply to all stimuli") makes them the same.
class RoomPanel : public juce::Component {
public:
    RoomPanel();
    ~RoomPanel() override = default;

    void setExperiment(iceberg::experiment::Experiment* exp);

    /// Re-reads the first slot: after a load, or when slots were added,
    /// removed or reordered.
    void refresh();

    /// The first slot's room copied to every other slot; a slot it changes
    /// goes stale. Fires `onRoomEdited`.
    void applyToAll();

    /// The room of `from` copied to `to`: loudspeaker order, layout file,
    /// calibration, full scale and angle convention. A change of full scale
    /// resets the level of `to` to the new unit's default. True if `to`
    /// changed.
    static bool copyRoom(const iceberg::experiment::Slot& from, iceberg::experiment::Slot& to);

    /// The audio device's name, outputs and rate.
    void setDeviceText(const juce::String& text);

    /// A line under the device, in the error colour, for a device that
    /// cannot play this room (fewer outputs than loudspeakers); empty for
    /// none.
    void setDeviceNote(const juce::String& text);

    /// The loudspeaker test: the ring index of the loudspeaker playing now
    /// (lit on the pad), or -1 when no test runs.
    void setTesting(int ring_index);

    /// Fires after an edit reached the slots.
    std::function<void()> onRoomEdited;
    /// The owner runs the file dialog, writes the path to the first slot
    /// and calls `applyToAll()`.
    std::function<void()> onBrowseLayout;
    std::function<void()> onBrowseCalibration;
    std::function<void()> onAudioSettings;
    std::function<void()> onCalibrateRoom;
    /// Starts the loudspeaker test, or stops the one running.
    std::function<void()> onTestLoudspeakers;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    iceberg::experiment::Slot* first();
    void edited();   // the first slot goes stale, then applyToAll()
    void writeChannelAngle(int channel);
    void clearLayoutFile();
    void writeConvention();
    void writeFullScale();
    void applyColours();

    iceberg::experiment::Experiment* experiment_ = nullptr;

    juce::Label title_ {"room_title", "The room"};
    juce::Label intro_ {"room_intro",
                        "Set once per experiment: every stimulus plays in this room."};
    juce::Label      mixed_note_;
    juce::TextButton apply_all_btn_ {"Apply to all stimuli"};

    juce::Label      device_caption_ {"dev_cap", "Audio device"};
    juce::Label      device_label_   {"dev", "(no audio device)"};
    juce::TextButton device_btn_     {"Change..."};
    juce::Label      device_note_    {"dev_note", ""};

    // With no layout file the room has 4 loudspeakers, one menu per output
    // channel holding its azimuth (a permutation of 0/90/180/270). Another
    // grid comes from a layout file, which disables the menus; Clear goes
    // back.
    juce::Label      layout_caption_ {"layout_cap",
                                      "Loudspeakers (output channel: azimuth)"};
    std::array<juce::Label, 4>    channel_labels_;
    std::array<juce::ComboBox, 4> channel_menus_;
    juce::Label      layout_file_caption_ {"layout_file_cap", "or layout file (.json)"};
    juce::Label      layout_path_label_ {"layout_path", "(none)"};
    juce::TextButton layout_browse_  {"Browse"};
    juce::TextButton layout_clear_   {"Clear"};

    juce::Label        cal_caption_    {"cal_cap", "Calibration (.json)"};
    juce::ToggleButton full_scale_toggle_ {"Use full scale (no calibration, levels in dBFS)"};
    juce::Label        cal_path_label_ {"cal_path", "(full scale)"};
    juce::TextButton   cal_browse_     {"Browse"};
    juce::TextButton   measure_btn_    {"Measure this room (experimental)..."};

    juce::Label    convention_caption_ {"conv_cap", "Angles"};
    juce::ComboBox convention_menu_;

    // The loudspeakers as the render uses them; no source here.
    SourcePositionPad pad_;
    juce::TextButton test_btn_ {"Test the loudspeakers"};
    bool testing_ = false;

    // The cards' rectangles, set by resized() and drawn by paint(): four
    // on the left, and the drawing of the loudspeakers on the right.
    juce::Rectangle<int> card_device_, card_layout_, card_cal_, card_angles_, card_pad_;

    // Labels by style, coloured by applyColours().
    std::vector<juce::Label*> captions_;
    std::vector<juce::Label*> sub_captions_;
    std::vector<juce::Label*> path_labels_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RoomPanel)
};
