#pragma once

#include "FilePickList.h"
#include "RenderOverview.h"
#include "SourcePositionPad.h"

#include "experiment/slot.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <vector>

/// Per-slot properties editor, bound to a single
/// `iceberg::experiment::Slot*` rather than driving free callbacks. It
/// holds what belongs to one stimulus: its files, position, level, path
/// and render options.
///
/// Four cards, top to bottom: the stimulus's own signal and impulse
/// response; the source (pad, angle, level, movement, advanced options);
/// the experiment's files, from which the stimulus takes its two; and the
/// last render (its channels drawn, and what the render reported). The room (loudspeakers, calibration, angle
/// convention) is `RoomPanel`'s; this panel only reads it, for the pad and
/// the level's unit.
/// Setting `nullptr` disables the UI (no slot selected). `onSlotEdited`
/// fires after each user edit so `MainComponent` can mark the slot stale
/// and refresh the list.
class SlotPropertiesPanel : public juce::Component {
public:
    SlotPropertiesPanel();
    ~SlotPropertiesPanel() override = default;

    /// Bind a slot to edit. `nullptr` disables all child controls.
    /// Called by MainComponent on selection change.
    void setSlot(iceberg::experiment::Slot* slot);

    /// Refresh per-slot status (render/clear/play enabled state and the
    /// last render's error or notices). Cheap; safe to call after every
    /// state change.
    void refreshFromSlot();

    /// Fires after any user edit (slider, toggle, preset, browse).
    std::function<void()> onSlotEdited;

    /// Browse field IDs. Surfaced via callback so MainComponent can
    /// run the dialog + cross-slot fs validation centrally.
    enum class BrowseField { IR, Layout, Calibration, Signal };

    /// The two pick lists: the session's signals and room impulse
    /// responses. A pick changes nothing by itself; `onAssign` gives the
    /// picks to the bound slot and `onNewStimulus` makes a stimulus from
    /// them, with the angle, level and IR format shown.
    void setFiles(std::vector<FilePickList::Item> signals, std::vector<FilePickList::Item> irs);
    void setPicks(const juce::String& signal_path, const juce::String& ir_path);
    juce::String pickedSignal() const { return signal_list_.getPick(); }
    juce::String pickedIr() const { return ir_list_.getPick(); }
    std::function<void(BrowseField)> onAddFiles;   // IR or Signal: "+ Add" of that list
    /// Files dropped on one of the two lists, by full path.
    std::function<void(BrowseField, const juce::StringArray& /*paths*/)> onDropFiles;
    std::function<void(BrowseField, const juce::String& /*path*/)> onRemoveFile;
    std::function<void()> onAssign;
    std::function<void()> onNewStimulus;

    /// Render-only buttons. MainComponent owns the orchestrator and
    /// dispatches the actual render/clear via these callbacks.
    std::function<void()> onRenderThisSlot;
    std::function<void()> onClearBuffer;
    std::function<void()> onPlayThisSlot;
    // The slot rendered along its path, and playing that.
    std::function<void()> onRenderTrajectory;
    std::function<void()> onPlayTrajectory;

    /// While the slot's movement plays, the pad's source follows it:
    /// the angle now, in degrees (any turn count). `stopFollowing` puts the
    /// source back on the slot's fixed angle. Neither changes the slot.
    void followAngle(double angle_deg);
    void stopFollowing();

    /// In live mode "Listen" needs only the slot's files
    /// (the live engine prepares the slot itself), not a rendered buffer.
    void setLiveMode(bool on);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void syncFromSlot();
    void syncLayout();
    void syncOptions();
    void writeAngle();
    void writeLevel();
    void writeOptions();
    void showAdvanced(bool on);
    void takeTrajectory(std::vector<iceberg::rendering::TrajectoryPoint> points);
    void openMovementEditor();
    void syncMovement();   // the line that says whether, and how, the source moves
    void applyColours();
    void markEdited();
    void setControlsEnabled(bool on);

    iceberg::experiment::Slot* current_slot_ = nullptr;
    bool live_mode_ = false;
    bool following_ = false;

    juce::Label name_label_ {"name", ""};

    SourcePositionPad pad_;

    juce::Label  angle_caption_  {"angle_caption", "Source angle"};
    juce::Slider angle_slider_;
    juce::Label  level_caption_  {"level_caption", "Level"};
    juce::Slider level_slider_;

    // Each file row is [caption] [filename label, read-only] [Browse];
    // the filename label is the canonical "what file is loaded"
    // indicator.
    FilePickList     signal_list_ {"Signals"};
    FilePickList     ir_list_     {"Room impulse responses (B-format .wav)"};
    juce::TextButton assign_btn_  {"Assign to this stimulus"};
    juce::TextButton new_btn_     {"New stimulus"};
    void updateAssign();
    // What the bound stimulus has: its signal and its impulse response, by
    // file name and details (looked up in the lists' items).
    juce::Label signal_caption_ {"signal_cap", "Signal"};
    juce::Label signal_value_   {"signal_val", ""};
    juce::Label ir_caption_     {"ir_cap", "Room IR"};
    juce::Label ir_value_       {"ir_val", ""};
    std::vector<FilePickList::Item> signal_items_;
    std::vector<FilePickList::Item> ir_items_;
    void syncOwnFiles();
    juce::Label files_title_ {"files_title", "Experiment files"};
    juce::Label files_hint_  {"files_hint", "Pick a signal and a room impulse response, then:"};
    // The format of the stimulus's IR file. It always holds a value, so
    // the library's "assumed" notice never fires.
    juce::Label      format_caption_ {"format_cap", "IR format"};
    juce::ComboBox   format_menu_;

    // Iceberg v1.0.0's two render options, behind "Advanced": shown when
    // the button is on, and always when the slot holds a value other than
    // the default, so a changed option is never hidden.
    juce::TextButton advanced_btn_     {"Advanced"};
    juce::Label    dser_caption_       {"dser_cap", "Direct scale (dserFactor)"};
    juce::ComboBox dser_menu_;
    juce::Slider   dser_value_;
    juce::ToggleButton anechoic_toggle_ {"Anechoic case (10 ms split)"};

    // The programmed path: one line that says what it is, and the button
    // that opens its editor (`MovementEditor`, in a call-out box). It is
    // rendered by its own action; the slot's render stays static.
    juce::Label      movement_label_ {"movement", ""};
    juce::TextButton movement_btn_   {"Edit movement..."};
    // Labels by style, filled in the constructor, coloured by applyColours().
    std::vector<juce::Label*> captions_;
    std::vector<juce::Label*> sub_captions_;
    // The pad's loudspeakers, kept for the movement editor's pad.
    std::vector<double> ring_;
    std::vector<int>    active_;
    bool clockwise_ = false;

    // Render and Listen act on the slot at its fixed angle. The movement
    // pair shows only while the slot has a path.
    juce::TextButton render_btn_ {"Render"};
    juce::TextButton clear_btn_  {"Clear buffer"};
    juce::TextButton play_btn_   {"Listen"};
    juce::TextButton render_traj_btn_ {"Render movement"};
    juce::TextButton play_traj_btn_   {"Listen movement"};

    // The last render: its channels drawn, and beside them its error or
    // the notices iceberg() returned.
    juce::Label      last_render_caption_ {"last_cap", "Last render"};
    RenderOverview   overview_;
    juce::TextEditor last_render_box_;

    // The cards' rectangles, set by resized() and drawn by paint().
    juce::Rectangle<int> card_own_, card_source_, card_files_, card_render_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SlotPropertiesPanel)
};
