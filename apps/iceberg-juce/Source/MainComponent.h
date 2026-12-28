#pragma once

#include "audio/AudioPlayer.h"
#include "components/RoomPanel.h"
#include "components/SessionPanel.h"
#include "components/SlotListPanel.h"
#include "components/SlotPropertiesPanel.h"
#include "components/StatusBar.h"
#include "render/RenderOrchestrator.h"
#include "room_calibration/CalibrationComponent.h"
#include "Theme.h"

#include "experiment/experiment.h"

#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

/// The window's three steps, picked in the bar at its top: Room (what the
/// whole experiment plays in), Stimuli (the list and the selected one's
/// panel) and Session (playing the sequence).
///
/// Drag-drop `.iceberg-exp` and macOS native menu bar are
/// hosted by `MainComponent`. The menu bar model is a private inner
/// class; ApplicationProperties + RecentlyOpenedFilesList live as
/// members so save/restore is straightforward.
class MainComponent : public juce::Component,
                      public juce::FileDragAndDropTarget,
                      private juce::DarkModeSettingListener,
                      private juce::Timer {
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    // On the session page: Space plays the sequence or stops, the right
    // arrow is Next. On the stimuli page: Cmd/Ctrl+R renders the selected
    // stimulus, Cmd/Ctrl+D duplicates it.
    bool keyPressed(const juce::KeyPress& key) override;
    void parentHierarchyChanged() override;
    void lookAndFeelChanged() override;

    // FileDragAndDropTarget - accept a single .iceberg-exp file.
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files,
                      int x, int y) override;

    /// Called by `IcebergApplication::systemRequestedQuit` and
    /// `MainWindow::closeButtonPressed`. If unsaved changes,
    /// presents Save / Discard / Cancel async; otherwise invokes
    /// `continuation(true)` immediately. Always invokes on the
    /// message thread.
    void canQuit(std::function<void(bool /*proceed*/)> continuation);

private:
    void timerCallback() override;

    // View > Appearance: the theme follows the OS (System) or is fixed;
    // saved in the preferences.
    using Appearance = iceberg::juce_app::Appearance;
    Appearance appearance_ = Appearance::System;
    void darkModeSettingChanged() override;
    void setAppearance(Appearance a);
    void applyAppearance();
    void applyColours();
    iceberg::experiment::Experiment experiment_;
    int  current_slot_index_ = -1;

    iceberg::juce_app::RenderOrchestrator orchestrator_;
    iceberg::juce_app::audio::AudioPlayer player_;

    enum class Page { Room, Stimuli, Session };
    Page page_ = Page::Stimuli;
    void showPage(Page page);
    juce::TextButton    step_room_btn_    {"1  Room"};
    juce::TextButton    step_stimuli_btn_ {"2  Stimuli"};
    juce::TextButton    step_session_btn_ {"3  Session"};

    RoomPanel           room_panel_;
    SessionPanel        session_panel_;
    SlotListPanel       list_panel_;
    SlotPropertiesPanel props_panel_;
    StatusBar           status_bar_;
    // Shows the setTooltip() texts of this window's controls; JUCE shows
    // none without one (the calibration window has its own).
    juce::TooltipWindow tooltip_window_ {this, 400};

    juce::TextButton    render_all_btn_ {"Render all (0)"};
    juce::Label         memory_label_   {"mem", "Memory 0.00 / 3.0 GB"};

    // Stop and Next (while the sequence waits) are in the top bar on every
    // page; the session page has its own larger ones.
    juce::TextButton    stop_btn_       {"Stop"};
    juce::TextButton    next_btn_       {"Next"};
    // Live mode: "Listen" goes through the live engine and the pad moves
    // the source while it plays. A session mode, not saved.
    juce::TextButton    live_btn_       {"Live"};

    // Where playback goes, one of three: the room's loudspeakers; a stereo
    // fold-down (the experiment's preparation mode, saved with it); or the
    // binaural preview, on headphones through a head's impulse responses (a
    // session mode, not saved). The player gives binaural precedence over
    // the preparation mode, so the three are exclusive.
    enum class Output { Loudspeakers, Stereo, Binaural };
    Output output_ = Output::Loudspeakers;
    void setOutput(Output output, bool from_user);
    juce::Label         output_caption_     {"out_cap", "Output"};
    juce::TextButton    out_speakers_btn_   {"Loudspeakers"};
    juce::TextButton    out_stereo_btn_     {"Stereo"};
    juce::TextButton    out_binaural_btn_   {"Binaural"};

    std::unique_ptr<juce::FileChooser> active_chooser_;

    // ---- Files and menu bar ----
    juce::ApplicationProperties  props_;
    juce::RecentlyOpenedFilesList recent_files_;
    juce::String                  experiment_path_;   // empty = unsaved
    bool                          is_dirty_ = false;

    class MainMenu : public juce::MenuBarModel {
    public:
        explicit MainMenu(MainComponent& owner) : owner_(owner) {}
        juce::StringArray getMenuBarNames() override;
        juce::PopupMenu getMenuForIndex(int idx,
                                        const juce::String&) override;
        void menuItemSelected(int item_id, int top_idx) override;
    private:
        MainComponent& owner_;
    };
    std::unique_ptr<MainMenu> menu_model_;
    // Windows and Linux: the menus in the window (declared after the model,
    // so it goes first).
    std::unique_ptr<juce::MenuBarComponent> menu_bar_;
    // Enabled states the menu bar was last built with (refreshMenuIfChanged).
    int menu_state_ = -1;
    void refreshMenuIfChanged();

    // The selected slot's IR header, read once per path (updateSlotFields).
    juce::String ir_info_path_;
    int          ir_info_channels_ = 0;
    double       ir_info_seconds_ = -1.0;
    void updateSlotFields();

    // Action handlers wired into list_panel_ / props_panel_.
    void onSlotSelected(int idx);
    void onAddSlot();
    void onRemoveSlot(int idx);
    void onDuplicateSlot(int idx);
    void onReorder(int from, int to);
    void onRenameSlot(int idx);
    void onSlotEdited();
    void onRoomEdited();
    void onBrowseField(SlotPropertiesPanel::BrowseField field);

    // The experiment's signals and room impulse responses, in the Stimuli
    // page's two pick lists: `experiment_.signal_files` / `ir_files`, to
    // which the files the slots use are added when missing. These two
    // vectors hold what the lists show about each path (read once).
    struct ListedFile {
        juce::String path;
        juce::String detail;        // channels, length, rate
        double sample_rate = 0.0;   // 0: the file could not be read
        int channels = 0;
    };
    std::vector<ListedFile> signal_files_;
    std::vector<ListedFile> ir_files_;
    static ListedFile readListedFile(const juce::String& path);
    void syncFileLists();   // adds the slots' files that are missing, fills the panel
    void onAddFiles(SlotPropertiesPanel::BrowseField field);
    // Files from "+ Add" or dropped on a list, by full path.
    void addListedFiles(bool is_ir, const juce::StringArray& paths);
    void onRemoveFile(SlotPropertiesPanel::BrowseField field, const juce::String& path);
    void onAssignFiles();
    void onRenderThisSlot();
    void onClearBuffer();
    void onRenderAllStaleToggle();
    void onRenderStateChanged(int slot_index,
                              iceberg::juce_app::SlotRenderState new_state);
    void onPlayThisSlot();
    void onPlaySequence();
    void onStop();
    void onNext();
    void onWaitChanged(bool wait_between, double seconds);
    void onTestLoudspeakers();
    // While the selected stimulus's movement plays, its pad's source
    // follows the path, once per screen frame.
    void followMovement();
    juce::VBlankAttachment follow_ {this, [this] { followMovement(); }};
    void updateSession();          // what plays now, on the session page
    void updateSessionChecks();    // its "Ready to run" list
    // The loudspeaker test: the ring index each burst plays on, in order,
    // and how long one burst and its gap last.
    std::vector<int> test_ring_;
    double test_step_seconds_ = 0.0;
    int session_device_outputs_ = -1;
    // The room page's line under the audio device, when the device has
    // fewer outputs than the room has loudspeakers.
    int room_device_outputs_ = -1;
    void updateRoomDeviceNote(int outputs);
    void onLiveToggleChanged();
    void playLive(int slot_index);
    void onRenderTrajectory();
    void onPlayTrajectory();
    // Writes the selected slot's render (or its trajectory render) as a
    // float32 WAV, one channel per output.
    void onExportWav(bool trajectory);
    bool canExportWav(bool trajectory) const;

    // Menu handlers.
    void onNewExperiment();
    void onOpenExperiment();
    // File > Open Example: the audio built into the app, written to the
    // settings folder, and four stimuli that use it.
    void onOpenExample();
    void onSaveExperiment();
    void onSaveExperimentAs();
    void onRecentClicked(int recent_index);
    void onClearRecent();
    void onClearAllBuffers();
    void onAudioSettings();
    void onMemoryBudget();
    void onCalibrateRoom();

    // File / persistence helpers.
    void loadExperimentFromPath(const juce::String& path);
    void saveExperimentToPath(const juce::String& path);
    void rebuildAfterExperimentLoad();
    void markDirty();
    void clearDirty();
    void updateWindowTitle();
    void persistRecentFiles();
    void persistDeviceState();
    void persistMemoryBudget(double gb);
    void promptIfDirty(std::function<void(bool /*proceed*/)> on_decide);

    void selectSlot(int idx);
    void updateStatusCounts();
    void updateMemoryLabel();
    void updateRenderAllButton();
    void updatePlaybackButtons();
    void updatePlaybackStatus();
    bool anyRenderedSlot() const;
    static iceberg::experiment::Slot makeDefaultSlot(int slot_number);

    // The room calibration window, open or null. Last
    // member, so it goes before the player it may be measuring beside.
    std::unique_ptr<iceberg::juce_app::room_calibration::CalibrationWindow> calibration_window_;

    // Prepares a slot for live playback off the message thread.
    std::thread live_worker_;
    std::atomic<bool> live_preparing_ {false};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
