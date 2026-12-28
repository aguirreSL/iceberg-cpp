#include "MainComponent.h"

#include "Theme.h"
#include "audio/SignalFile.h"

#include "ExampleAudio.h"

#include "experiment/experiment_loader.h"
#include "experiment/slot_config.h"
#include "io/wav_loader.h"
#include "rendering/trajectory.h"
#include "io/wav_writer.h"

namespace {
constexpr double kBytesPerGB = 1024.0 * 1024.0 * 1024.0;

constexpr const char* kPropRecentFiles  = "recent_files";
constexpr const char* kPropDeviceState  = "audio_device_state";
constexpr const char* kPropMemBudgetGB  = "memory_budget_gb";
constexpr const char* kPropAppearance  = "appearance";   // system, light or dark
}  // namespace

MainComponent::MainComponent() {
    setSize(1100, 800);

    // ApplicationProperties: ~/Library/Application Support/Iceberg/
    // Iceberg.settings on macOS, equivalent on other platforms.
    juce::PropertiesFile::Options opts;
    opts.applicationName     = "Iceberg";
    opts.filenameSuffix      = "settings";
    opts.folderName          = "Iceberg";
    opts.osxLibrarySubFolder = "Application Support";
    opts.commonToAllUsers    = false;
    props_.setStorageParameters(opts);

    auto* user = props_.getUserSettings();
    recent_files_.setMaxNumberOfItems(5);
    recent_files_.restoreFromString(user->getValue(kPropRecentFiles));

    // Restore audio device state BEFORE AudioPlayer's default
    // initialise has a chance to run -- but member init order is
    // fixed (player_ ctor runs before this body). Patch up here:
    // re-initialise from saved XML if available. JUCE handles a
    // re-init cleanly.
    if (const auto xml_str = user->getValue(kPropDeviceState);
        xml_str.isNotEmpty()) {
        if (auto xml = juce::XmlDocument::parse(xml_str)) {
            player_.getDeviceManager().initialise(0, 32, xml.get(), true);
        }
    }

    // Restore memory budget.
    const double budget =
        user->getDoubleValue(kPropMemBudgetGB, 3.0);
    orchestrator_.setMemoryBudgetGB(budget);

    // The theme: the operating system's unless one was chosen in View.
    const juce::String appearance = user->getValue(kPropAppearance, "system");
    appearance_ = appearance == "light" ? Appearance::Light
                : appearance == "dark"  ? Appearance::Dark
                                        : Appearance::System;
    juce::Desktop::getInstance().addDarkModeSettingListener(this);

    // The menus: in the macOS menu bar, and on Windows and Linux in a bar at
    // the top of the window (setMacMainMenu exists only on macOS).
    menu_model_ = std::make_unique<MainMenu>(*this);
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu(menu_model_.get());
   #else
    menu_bar_ = std::make_unique<juce::MenuBarComponent>(menu_model_.get());
    addAndMakeVisible(*menu_bar_);
   #endif

    for (juce::TextButton* b : {&step_room_btn_, &step_stimuli_btn_, &step_session_btn_}) {
        b->setClickingTogglesState(true);
        b->setRadioGroupId(1);
        addAndMakeVisible(*b);
    }
    step_room_btn_.setConnectedEdges(juce::Button::ConnectedOnRight);
    step_stimuli_btn_.setConnectedEdges(juce::Button::ConnectedOnLeft |
                                        juce::Button::ConnectedOnRight);
    step_session_btn_.setConnectedEdges(juce::Button::ConnectedOnLeft);
    step_room_btn_.setTooltip("The room: audio device, loudspeakers, calibration and the "
                              "angle convention. Set once, for every stimulus.");
    step_stimuli_btn_.setTooltip("The stimuli: each one's signal, impulse response, "
                                 "position, level and movement.");
    step_session_btn_.setTooltip("The session: play the stimuli in order.");
    step_room_btn_.onClick    = [this] { showPage(Page::Room); };
    step_stimuli_btn_.onClick = [this] { showPage(Page::Stimuli); };
    step_session_btn_.onClick = [this] { showPage(Page::Session); };

    addAndMakeVisible(room_panel_);
    addAndMakeVisible(session_panel_);
    addAndMakeVisible(list_panel_);
    addAndMakeVisible(props_panel_);
    addAndMakeVisible(status_bar_);
    addAndMakeVisible(render_all_btn_);
    addAndMakeVisible(memory_label_);
    addAndMakeVisible(stop_btn_);
    addAndMakeVisible(next_btn_);
    setWantsKeyboardFocus(true);
    addAndMakeVisible(live_btn_);
    live_btn_.setClickingTogglesState(true);
    live_btn_.setTooltip(
        "Live mode: Listen live prepares the stimulus and plays it through the live engine; "
        "dragging the source on the pad (or the angle slider) moves it while it plays. "
        "Held still, it sounds as the rendered stimulus; a moving source has no MATLAB "
        "reference. Needs one output per loudspeaker, or the Stereo or Binaural output.");

    // The output: three joined buttons, one on. The two previews light in
    // another colour than the loudspeakers, so a session about to run on a
    // preview shows at a glance.
    output_caption_.setFont(juce::FontOptions{13.0f});
    output_caption_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(output_caption_);
    for (juce::TextButton* b : {&out_speakers_btn_, &out_stereo_btn_, &out_binaural_btn_}) {
        b->setClickingTogglesState(true);
        b->setRadioGroupId(3);
        addAndMakeVisible(*b);
    }
    out_speakers_btn_.setConnectedEdges(juce::Button::ConnectedOnRight);
    out_stereo_btn_.setConnectedEdges(juce::Button::ConnectedOnLeft |
                                      juce::Button::ConnectedOnRight);
    out_binaural_btn_.setConnectedEdges(juce::Button::ConnectedOnLeft);
    out_speakers_btn_.setTooltip("Plays on the room's loudspeakers, one output per "
                                 "loudspeaker: what a session runs on.");
    out_stereo_btn_.setTooltip("Preparation mode: a stereo fold-down of the loudspeakers, for "
                               "working without the room. Saved with the experiment.");
    out_binaural_btn_.setTooltip(
        "Binaural preview, for headphones: each loudspeaker of the render is heard from "
        "its direction around a head (a head and torso simulator, one direction every 15 "
        "degrees). The head does not follow yours and the level is not calibrated: it is "
        "for checking a stimulus, not for measuring. Not saved with the experiment.");
    out_speakers_btn_.onClick = [this] { setOutput(Output::Loudspeakers, true); };
    out_stereo_btn_.onClick   = [this] { setOutput(Output::Stereo, true); };
    out_binaural_btn_.onClick = [this] { setOutput(Output::Binaural, true); };

    render_all_btn_.setTooltip("Renders every stimulus that changed since its last render "
                               "(or was never rendered). While it runs, cancels it.");
    memory_label_.setFont(juce::FontOptions{12.0f});
    memory_label_.setJustificationType(juce::Justification::centredRight);
    memory_label_.setTooltip("The memory the renders hold, of the budget set in "
                             "Experiment > Memory Budget.");

    applyColours();

    // Default startup: 1 empty slot so the user sees the editor wired up.
    experiment_.name = "Untitled Experiment";
    experiment_.slots.push_back(makeDefaultSlot(1));
    current_slot_index_ = 0;

    orchestrator_.setExperiment(&experiment_);
    player_.setExperiment(&experiment_);

    list_panel_.setExperiment(&experiment_);
    list_panel_.setOrchestrator(&orchestrator_);
    list_panel_.onSelectionChanged = [this](int idx) { onSlotSelected(idx); };
    list_panel_.onAddSlot          = [this]         { onAddSlot(); };
    list_panel_.onRemoveSlot       = [this](int i)  { onRemoveSlot(i); };
    list_panel_.onDuplicateSlot    = [this](int i)  { onDuplicateSlot(i); };
    list_panel_.onReorder          = [this](int f, int t) { onReorder(f, t); };
    list_panel_.onRenameSlot       = [this](int i)  { onRenameSlot(i); };

    room_panel_.setExperiment(&experiment_);
    room_panel_.onRoomEdited = [this] { onRoomEdited(); };
    room_panel_.onBrowseLayout = [this] {
        onBrowseField(SlotPropertiesPanel::BrowseField::Layout);
    };
    room_panel_.onBrowseCalibration = [this] {
        onBrowseField(SlotPropertiesPanel::BrowseField::Calibration);
    };
    room_panel_.onAudioSettings = [this] { onAudioSettings(); };
    room_panel_.onCalibrateRoom = [this] { onCalibrateRoom(); };
    room_panel_.onTestLoudspeakers = [this] { onTestLoudspeakers(); };

    session_panel_.onPlay = [this] { onPlaySequence(); };
    session_panel_.onStop = [this] { onStop(); };
    session_panel_.onNext = [this] { onNext(); };
    session_panel_.onWaitChanged = [this](bool wait, double s) { onWaitChanged(wait, s); };
    session_panel_.onFix = [this](SessionPanel::Fix fix) {
        showPage(fix == SessionPanel::Fix::Room ? Page::Room : Page::Stimuli);
    };
    session_panel_.setWait(experiment_.play_options.wait_between_slots,
                           experiment_.play_options.wait_seconds);

    props_panel_.onSlotEdited      = [this] { onSlotEdited(); };
    props_panel_.onAddFiles    = [this](auto field) { onAddFiles(field); };
    props_panel_.onDropFiles   = [this](auto field, const juce::StringArray& paths) {
        addListedFiles(field == SlotPropertiesPanel::BrowseField::IR, paths);
    };
    props_panel_.onRemoveFile  = [this](auto field, const juce::String& p) { onRemoveFile(field, p); };
    props_panel_.onAssign      = [this] { onAssignFiles(); };
    props_panel_.onNewStimulus = [this] { onAddSlot(); };
    props_panel_.onRenderThisSlot  = [this] { onRenderThisSlot(); };
    props_panel_.onClearBuffer     = [this] { onClearBuffer(); };
    props_panel_.onPlayThisSlot    = [this] { onPlayThisSlot(); };
    props_panel_.onRenderTrajectory = [this] { onRenderTrajectory(); };
    props_panel_.onPlayTrajectory   = [this] { onPlayTrajectory(); };

    orchestrator_.onSlotStateChanged =
        [this](int idx, iceberg::juce_app::SlotRenderState st) {
            onRenderStateChanged(idx, st);
        };
    orchestrator_.onError = [this](const std::string& msg) {
        status_bar_.setError(juce::String(msg));
    };

    player_.onSlotStarted = [this](int idx) {
        list_panel_.setCurrentlyPlayingIndex(idx);
        updatePlaybackButtons();
        updatePlaybackStatus();
    };
    player_.onSlotFinished = [this](int /*idx*/) {
        list_panel_.setCurrentlyPlayingIndex(-1);
        updatePlaybackButtons();
        updatePlaybackStatus();
    };
    player_.onSequenceFinished = [this] {
        list_panel_.setCurrentlyPlayingIndex(-1);
        status_bar_.setPlaybackStatus("Sequence finished.");
        updatePlaybackButtons();
    };
    player_.onWaitingForNext = [this] {
        status_bar_.setPlaybackStatus("Press Next to continue.");
        updatePlaybackButtons();
    };
    player_.onTestFinished = [this] {
        room_panel_.setTesting(-1);
        updatePlaybackButtons();
    };
    player_.onError = [this](const std::string& msg) {
        status_bar_.setError(juce::String(msg));
        list_panel_.setCurrentlyPlayingIndex(-1);
        updatePlaybackButtons();
    };

    render_all_btn_.onClick = [this] { onRenderAllStaleToggle(); };
    stop_btn_      .onClick = [this] { onStop(); };
    next_btn_      .onClick = [this] { onNext(); };
    live_btn_.onClick         = [this] { onLiveToggleChanged(); };

    setOutput(experiment_.play_options.preparation_mode ? Output::Stereo : Output::Loudspeakers,
              false);

    list_panel_.setSelectedIndex(0);
    selectSlot(0);
    updateStatusCounts();
    updateMemoryLabel();
    updateRenderAllButton();
    showPage(Page::Stimuli);
    updatePlaybackStatus();

    // Polls AudioPlayer position for "Playing Slot N (M:SS / M:SS)".
    startTimer(200);

    // Window title reflects "Untitled" + clean.
    updateWindowTitle();
    applyAppearance();
}

MainComponent::~MainComponent() {
    juce::Desktop::getInstance().removeDarkModeSettingListener(this);
    calibration_window_.reset();
    if (live_worker_.joinable()) live_worker_.join();
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu(nullptr);
   #endif
}

// ============ Appearance ===============================================

// The theme of the saved appearance (System follows the OS), applied to the
// default look and feel and sent to every window: this one, the room
// calibration window and any dialog open.
void MainComponent::applyAppearance() {
    const bool dark = appearance_ == Appearance::System
                          ? juce::Desktop::getInstance().isDarkModeActive()
                          : appearance_ == Appearance::Dark;
    if (auto* lnf = dynamic_cast<juce::LookAndFeel_V4*>(
            &juce::LookAndFeel::getDefaultLookAndFeel())) {
        iceberg::juce_app::apply_theme(dark, *lnf);
    }
    sendLookAndFeelChange();
    juce::Desktop& desktop = juce::Desktop::getInstance();
    for (int i = 0; i < desktop.getNumComponents(); ++i) {
        juce::Component* window = desktop.getComponent(i);
        if (window == nullptr) continue;
        if (auto* resizable = dynamic_cast<juce::ResizableWindow*>(window)) {
            resizable->setBackgroundColour(iceberg::juce_app::theme().window);
        }
        window->sendLookAndFeelChange();
    }
}

void MainComponent::setAppearance(Appearance a) {
    appearance_ = a;
    props_.getUserSettings()->setValue(
        kPropAppearance, a == Appearance::Light ? "light"
                         : a == Appearance::Dark ? "dark"
                                                 : "system");
    props_.saveIfNeeded();
    if (menu_model_) menu_model_->menuItemsChanged();
    applyAppearance();
}

void MainComponent::darkModeSettingChanged() {
    if (appearance_ == Appearance::System) applyAppearance();
}

void MainComponent::lookAndFeelChanged() {
    applyColours();
}

// The colours this component sets on its own widgets; the rest come from
// the look and feel's scheme.
void MainComponent::applyColours() {
    const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
    for (juce::TextButton* b : {&live_btn_, &out_stereo_btn_, &out_binaural_btn_}) {
        b->setColour(juce::TextButton::buttonColourId, p.button_off);
        b->setColour(juce::TextButton::textColourOnId, p.on_text);
    }
    out_speakers_btn_.setColour(juce::TextButton::buttonColourId, p.button_off);
    out_speakers_btn_.setColour(juce::TextButton::buttonOnColourId, p.segment_on);
    out_speakers_btn_.setColour(juce::TextButton::textColourOnId, p.segment_on_text);
    for (juce::TextButton* b : {&out_speakers_btn_, &out_stereo_btn_, &out_binaural_btn_}) {
        b->setColour(juce::TextButton::textColourOffId, p.text_dim);
    }
    output_caption_.setColour(juce::Label::textColourId, p.text_dim);
    for (juce::TextButton* b : {&step_room_btn_, &step_stimuli_btn_, &step_session_btn_}) {
        b->setColour(juce::TextButton::buttonColourId, p.button_off);
        b->setColour(juce::TextButton::buttonOnColourId, p.segment_on);
        b->setColour(juce::TextButton::textColourOffId, p.text_dim);
        b->setColour(juce::TextButton::textColourOnId, p.segment_on_text);
    }
    live_btn_.setColour(juce::TextButton::buttonOnColourId, p.live_on);
    out_stereo_btn_.setColour(juce::TextButton::buttonOnColourId, p.prep_on);
    out_binaural_btn_.setColour(juce::TextButton::buttonOnColourId, p.prep_on);
    memory_label_.setColour(juce::Label::textColourId, p.text_dim);
    repaint();
}

void MainComponent::timerCallback() {
    updatePlaybackStatus();
    updateSession();
    // The loudspeaker test: light the one whose burst plays now.
    if (player_.isTest() && test_step_seconds_ > 0.0 && !test_ring_.empty()) {
        const auto step = static_cast<size_t>(player_.currentSlotPositionSec() / test_step_seconds_);
        room_panel_.setTesting(test_ring_[std::min(step, test_ring_.size() - 1)]);
    }
    refreshMenuIfChanged();
    updateSlotFields();
}

// The status bar's fields for the selected slot (and the room page's
// device line), refreshed by the timer like the menu: the IR file (its header, read once per path), the render
// (output and the split time it used) and the device's output latency.
void MainComponent::updateSlotFields() {
    StatusBar::SlotFields f;
    juce::String device_text = "(no audio device)";
    if (juce::AudioIODevice* device = player_.getDeviceManager().getCurrentAudioDevice()) {
        const double fs = device->getCurrentSampleRate();
        device_text = device->getName() + "  (" +
                      juce::String(device->getActiveOutputChannels().countNumberOfSetBits()) +
                      " outputs, " + juce::String(fs / 1000.0, 1) + " kHz)";
        // What the device reports plus one buffer, the delay a sample
        // written by the player waits before it leaves the interface.
        if (fs > 0.0) {
            f.latency_ms = 1000.0 *
                (device->getOutputLatencyInSamples() + device->getCurrentBufferSizeSamples()) /
                fs;
        }
    }
    if (current_slot_index_ >= 0 &&
        current_slot_index_ < static_cast<int>(experiment_.slots.size())) {
        const auto& s = experiment_.slots[static_cast<size_t>(current_slot_index_)];
        const juce::String ir_path = juce::String::fromUTF8(s.ir_path.c_str());
        if (ir_path != ir_info_path_) {
            ir_info_path_ = ir_path;
            ir_info_channels_ = 0;
            ir_info_seconds_ = -1.0;
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            if (ir_path.isNotEmpty()) {
                if (std::unique_ptr<juce::AudioFormatReader> reader{
                        formats.createReaderFor(juce::File(ir_path))}) {
                    ir_info_channels_ = static_cast<int>(reader->numChannels);
                    ir_info_seconds_ =
                        static_cast<double>(reader->lengthInSamples) / reader->sampleRate;
                }
            }
        }
        f.ir_channels = ir_info_channels_;
        f.ir_seconds = ir_info_seconds_;
        if (s.output_buffer && s.cached_metrics) {
            f.out_channels = static_cast<int>(s.output_buffer->samples.cols());
            f.out_seconds = static_cast<double>(s.output_buffer->samples.rows()) /
                            s.output_buffer->sample_rate;
            f.out_peak = s.cached_metrics->peak_abs;
            f.ctime_s = s.cached_metrics->c_time;
        }
    }
    status_bar_.setSlotFields(f);
    room_panel_.setDeviceText(device_text);
    if (page_ == Page::Room) {
        juce::AudioIODevice* device = player_.getDeviceManager().getCurrentAudioDevice();
        const int outputs =
            device ? device->getActiveOutputChannels().countNumberOfSetBits() : 0;
        if (outputs != room_device_outputs_) updateRoomDeviceNote(outputs);
    }
}

// The room page says so, beside the device, when the device cannot play the
// room: where it is put right (the session page's checks say it too).
void MainComponent::updateRoomDeviceNote(int outputs) {
    room_device_outputs_ = outputs;
    juce::String note;
    if (!experiment_.slots.empty()) {
        try {
            const int needed = static_cast<int>(
                iceberg::experiment::slot_layout(experiment_.slots.front()).ls_array.size());
            if (outputs < needed) {
                note = "This device has " + juce::String(outputs) + " output" +
                       (outputs == 1 ? "" : "s") + "; the room needs " + juce::String(needed) +
                       ". Change the device, or use the Stereo or Binaural output to prepare.";
            }
        } catch (...) {
            // An unreadable layout: the drawing says so.
        }
    }
    room_panel_.setDeviceNote(note);
}

// The macOS menu bar keeps the enabled states of its last getMenuForIndex()
// until menuItemsChanged(). Renders finish on worker threads and edits come
// from many places, so the timer watches the states instead of every call
// site remembering to rebuild. Mirrors the conditions in getMenuForIndex().
void MainComponent::refreshMenuIfChanged() {
    const int state = (experiment_.slots.empty() ? 0 : 1) |
                      (canExportWav(false) ? 2 : 0) |
                      (canExportWav(true) ? 4 : 0) |
                      (orchestrator_.getStaleCount() > 0 ? 8 : 0) |
                      (orchestrator_.getCurrentBufferRamBytes() > 0 ? 16 : 0);
    if (state == menu_state_) return;
    menu_state_ = state;
    if (menu_model_) menu_model_->menuItemsChanged();
}

void MainComponent::paint(juce::Graphics& g) {
    g.fillAll(iceberg::juce_app::theme().window);
}

void MainComponent::resized() {
    auto area = getLocalBounds();
    if (menu_bar_) {
        menu_bar_->setBounds(area.removeFromTop(getLookAndFeel().getDefaultMenuBarHeight()));
    }

    constexpr int kStatusHeight = 28;
    status_bar_.setBounds(area.removeFromBottom(kStatusHeight));

    // The bar at the top: the three steps on the left; on the right what
    // holds on every page (Stop, Next while the sequence waits, the modes,
    // Render all), the renders' memory in between.
    constexpr int kTopBar = 44;
    auto top = area.removeFromTop(kTopBar).reduced(8, 7);
    for (juce::TextButton* b : {&step_room_btn_, &step_stimuli_btn_, &step_session_btn_}) {
        b->setBounds(top.removeFromLeft(100));
    }
    top.removeFromLeft(12);
    render_all_btn_.setBounds(top.removeFromRight(124));
    top.removeFromRight(12);
    if (out_speakers_btn_.isVisible()) {
        out_binaural_btn_.setBounds(top.removeFromRight(76));
        out_stereo_btn_.setBounds(top.removeFromRight(66));
        out_speakers_btn_.setBounds(top.removeFromRight(104));
        output_caption_.setBounds(top.removeFromRight(54));
        top.removeFromRight(6);
    }
    if (live_btn_.isVisible()) {
        live_btn_.setBounds(top.removeFromRight(56));
        top.removeFromRight(8);
    }
    stop_btn_.setBounds(top.removeFromRight(60));
    top.removeFromRight(8);
    if (next_btn_.isVisible()) {
        next_btn_.setBounds(top.removeFromRight(64));
        top.removeFromRight(8);
    }
    // The memory line shows where it fits whole.
    memory_label_.setVisible(top.getWidth() >= 140);
    memory_label_.setBounds(top);

    if (page_ == Page::Room) {
        room_panel_.setBounds(area);
        return;
    }
    constexpr int kListWidth = 320;
    list_panel_.setBounds(area.removeFromLeft(kListWidth));
    if (page_ == Page::Stimuli) {
        props_panel_.setBounds(area);
        return;
    }

    session_panel_.setBounds(area);
}

// One page at a time. The list is on Stimuli and Session; Live belongs to
// Listen, so it shows on Stimuli; the output on both pages that play.
void MainComponent::showPage(Page page) {
    page_ = page;
    step_room_btn_   .setToggleState(page == Page::Room,    juce::dontSendNotification);
    step_stimuli_btn_.setToggleState(page == Page::Stimuli, juce::dontSendNotification);
    step_session_btn_.setToggleState(page == Page::Session, juce::dontSendNotification);
    room_panel_ .setVisible(page == Page::Room);
    list_panel_ .setVisible(page != Page::Room);
    props_panel_.setVisible(page == Page::Stimuli);
    live_btn_   .setVisible(page == Page::Stimuli);
    for (juce::Component* comp : std::initializer_list<juce::Component*>{
             &output_caption_, &out_speakers_btn_, &out_stereo_btn_, &out_binaural_btn_}) {
        comp->setVisible(page != Page::Room);
    }
    list_panel_.setEditable(page == Page::Stimuli);
    session_panel_.setVisible(page == Page::Session);
    updatePlaybackButtons();
    resized();
    if (page == Page::Session) {
        session_device_outputs_ = -1;   // the checks are made again
        updateSession();
        if (isShowing()) grabKeyboardFocus();
    }
    if (page == Page::Room) room_device_outputs_ = -1;   // and the room's note
}

// One of the three outputs. The preparation mode is the experiment's (and
// saved with it); binaural is the session's.
void MainComponent::setOutput(Output output, bool from_user) {
    output_ = output;
    out_speakers_btn_.setToggleState(output == Output::Loudspeakers, juce::dontSendNotification);
    out_stereo_btn_  .setToggleState(output == Output::Stereo,       juce::dontSendNotification);
    out_binaural_btn_.setToggleState(output == Output::Binaural,     juce::dontSendNotification);
    player_.setBinaural(output == Output::Binaural);
    const bool prep = output == Output::Stereo;
    if (from_user && experiment_.play_options.preparation_mode != prep) {
        experiment_.play_options.preparation_mode = prep;
        markDirty();
    }
    updateSessionChecks();
}

void MainComponent::followMovement() {
    const int idx = player_.currentSlotIndex();
    if (player_.isMovement() && player_.isPlaying() && idx == current_slot_index_ && idx >= 0 &&
        idx < static_cast<int>(experiment_.slots.size())) {
        const auto& path = experiment_.slots[static_cast<size_t>(idx)].trajectory;
        if (!path.empty()) {
            props_panel_.followAngle(
                iceberg::rendering::trajectory_angle(path, player_.currentSlotPositionSec()));
            return;
        }
    }
    props_panel_.stopFollowing();
}

bool MainComponent::keyPressed(const juce::KeyPress& key) {
    if (page_ == Page::Stimuli && current_slot_index_ >= 0) {
        if (key == juce::KeyPress('r', juce::ModifierKeys::commandModifier, 0)) {
            const auto& s = experiment_.slots[static_cast<size_t>(current_slot_index_)];
            if (!s.signal_path.empty() && !s.ir_path.empty()) onRenderThisSlot();
            return true;
        }
        if (key == juce::KeyPress('d', juce::ModifierKeys::commandModifier, 0)) {
            onDuplicateSlot(current_slot_index_);
            return true;
        }
    }
    if (page_ != Page::Session) return false;
    if (key == juce::KeyPress::spaceKey) {
        if (player_.isPlaying() || player_.isWaitingForNext()) onStop();
        else if (anyRenderedSlot())                            onPlaySequence();
        return true;
    }
    if (key == juce::KeyPress::rightKey && player_.isWaitingForNext()) {
        onNext();
        return true;
    }
    return false;
}

// The room page's test: a burst of noise on each loudspeaker in turn, in
// the order of the output channels, at the device's rate. Pressed while a
// test plays, it stops it.
void MainComponent::onTestLoudspeakers() {
    if (player_.isTest()) {
        onStop();
        return;
    }
    if (experiment_.slots.empty()) return;
    juce::AudioIODevice* device = player_.getDeviceManager().getCurrentAudioDevice();
    if (device == nullptr) {
        status_bar_.setError("No audio device available.");
        return;
    }
    iceberg::rendering::ConfigSetup cfg;
    try {
        cfg = iceberg::experiment::slot_layout(experiment_.slots.front());
    } catch (const std::exception& e) {
        status_bar_.setError("The loudspeaker layout is not readable: " +
                             juce::String::fromUTF8(e.what()));
        return;
    }
    constexpr double kBurst = 0.6, kGap = 0.3, kFade = 0.02;
    constexpr float kRms = 0.0316f;                       // -30 dBFS
    const double fs = device->getCurrentSampleRate();
    const auto n_burst = static_cast<Eigen::Index>(kBurst * fs);
    const auto n_step  = static_cast<Eigen::Index>((kBurst + kGap) * fs);
    const auto n_fade  = static_cast<Eigen::Index>(kFade * fs);

    // The active loudspeakers by output channel (0-based ring index).
    test_ring_.clear();
    for (Eigen::Index k = 0; k < cfg.active_ls_numbers.size(); ++k) {
        test_ring_.push_back(cfg.active_ls_numbers(k) - 1);
    }
    std::sort(test_ring_.begin(), test_ring_.end());
    test_step_seconds_ = kBurst + kGap;

    auto buffer = std::make_shared<iceberg::Signal>();
    buffer->sample_rate = fs;
    buffer->samples = Eigen::MatrixXf::Zero(
        n_step * static_cast<Eigen::Index>(test_ring_.size()), cfg.ls_array.size());
    juce::Random random(1);
    // Uniform noise in [-1, 1] has an rms of 1 / sqrt(3).
    const float scale = kRms * std::sqrt(3.0f);
    for (size_t i = 0; i < test_ring_.size(); ++i) {
        const auto start = n_step * static_cast<Eigen::Index>(i);
        for (Eigen::Index n = 0; n < n_burst; ++n) {
            const Eigen::Index edge = std::min(n, n_burst - 1 - n);
            const float fade = edge < n_fade ? static_cast<float>(edge) / static_cast<float>(n_fade)
                                             : 1.0f;
            buffer->samples(start + n, test_ring_[i]) =
                scale * fade * (2.0f * random.nextFloat() - 1.0f);
        }
    }
    status_bar_.setError("");
    player_.playTest(buffer);
    if (player_.isTest()) room_panel_.setTesting(test_ring_.front());
    updatePlaybackButtons();
}

// The session page, refreshed by the timer: what plays and how far it is,
// and the checks again when the device's outputs change.
void MainComponent::updateSession() {
    if (page_ != Page::Session) return;
    const int n = static_cast<int>(experiment_.slots.size());
    const int idx = player_.currentSlotIndex();
    if (player_.isPlaying() && idx >= 0 && idx < n) {
        const auto& s = experiment_.slots[static_cast<size_t>(idx)];
        const double dur = player_.currentSlotDurationSec();
        session_panel_.setNowPlaying(
            "PLAYING " + juce::String(idx + 1) + " OF " + juce::String(n),
            juce::String::fromUTF8(s.name.c_str()),
            juce::String(s.source_angle_deg, 0) + " deg, " + juce::String(s.level_db, 1) +
                (s.use_full_scale ? " dBFS" : " dB SPL"),
            dur > 0.0 ? player_.currentSlotPositionSec() / dur : -1.0);
    } else if (player_.isWaitingForNext()) {
        session_panel_.setNowPlaying("WAITING", "Press Next to continue", "", -1.0);
    } else {
        int rendered = 0;
        for (const auto& s : experiment_.slots) {
            if (s.is_rendered && s.output_buffer) ++rendered;
        }
        session_panel_.setNowPlaying(
            "READY", "Nothing playing",
            juce::String(rendered) + " of " + juce::String(n) + " stimuli will play.", -1.0);
    }
    juce::AudioIODevice* device = player_.getDeviceManager().getCurrentAudioDevice();
    const int outputs =
        device ? device->getActiveOutputChannels().countNumberOfSetBits() : 0;
    if (outputs != session_device_outputs_) {
        session_device_outputs_ = outputs;
        updateSessionChecks();
    }
}

// "Ready to run": the renders, the device's outputs against what the room
// (or the preview mode) needs, and the calibration.
void MainComponent::updateSessionChecks() {
    if (page_ != Page::Session) return;
    using Mark = SessionPanel::Mark;
    using Fix = SessionPanel::Fix;
    std::vector<SessionPanel::Check> checks;
    const int n = static_cast<int>(experiment_.slots.size());
    int ready = 0;
    for (const auto& s : experiment_.slots) {
        if (s.is_rendered && !s.is_stale) ++ready;
    }
    if (n == 0)          checks.push_back({Mark::Bad, "There are no stimuli.", Fix::Stimuli});
    else if (ready == n) checks.push_back({Mark::Good, "All " + juce::String(n) +
                                                           " stimuli are rendered."});
    else checks.push_back({ready == 0 ? Mark::Bad : Mark::Warn,
                           juce::String(n - ready) + " of " + juce::String(n) +
                               " stimuli are not rendered: press Render all.",
                           Fix::Stimuli});

    juce::AudioIODevice* device = player_.getDeviceManager().getCurrentAudioDevice();
    const int outputs =
        device ? device->getActiveOutputChannels().countNumberOfSetBits() : 0;
    const bool preview = output_ != Output::Loudspeakers;
    int needed = 2;
    if (!preview && n > 0) {
        try {
            needed = static_cast<int>(
                iceberg::experiment::slot_layout(experiment_.slots.front()).ls_array.size());
        } catch (...) {
            needed = -1;
        }
    }
    if (device == nullptr) {
        checks.push_back({Mark::Bad, "No audio device.", Fix::Room});
    } else if (needed < 0) {
        checks.push_back({Mark::Bad, "The loudspeaker layout is not readable.", Fix::Room});
    } else if (preview) {
        checks.push_back({outputs >= 2 ? Mark::Warn : Mark::Bad,
                          juce::String(output_ == Output::Binaural ? "Binaural" : "Stereo") +
                              " output: a preview on 2 outputs, not the loudspeakers."});
    } else if (outputs >= needed) {
        checks.push_back({Mark::Good, "The audio device has the " + juce::String(needed) +
                                          " outputs the room needs."});
    } else {
        checks.push_back({Mark::Bad, "The audio device has " + juce::String(outputs) +
                                         " outputs; the room needs " + juce::String(needed) + ".",
                          Fix::Room});
    }

    if (n > 0) {
        const auto& room = experiment_.slots.front();
        if (room.use_full_scale) {
            checks.push_back({Mark::Warn, "No calibration: levels are in dBFS, not dB SPL.",
                              Fix::Room});
        } else if (room.cal_path.has_value()) {
            checks.push_back({Mark::Good, "Calibration: " +
                                              juce::File(juce::String::fromUTF8(
                                                  room.cal_path->c_str())).getFileName() + "."});
        } else {
            checks.push_back({Mark::Bad, "Full scale is off and no calibration file is "
                                         "selected.", Fix::Room});
        }
    }
    session_panel_.setChecks(std::move(checks));
}

iceberg::experiment::Slot MainComponent::makeDefaultSlot(int slot_number) {
    iceberg::experiment::Slot s;
    s.name             = "Stimulus " + std::to_string(slot_number);
    s.source_angle_deg = 0.0;
    // Default slot uses full-scale mode (cal_path nullopt), so the
    // level field is interpreted in dBFS. -20 dBFS is a safe headroom
    // default; user adjusts via the slider.
    s.level_db         = -20.0;
    s.is_rendered      = false;
    s.is_stale         = true;
    return s;
}

void MainComponent::selectSlot(int idx) {
    current_slot_index_ = idx;
    syncFileLists();
    if (idx >= 0 && idx < static_cast<int>(experiment_.slots.size())) {
        props_panel_.setSlot(&experiment_.slots[static_cast<size_t>(idx)]);
    } else {
        props_panel_.setSlot(nullptr);
    }
    list_panel_.setSelectedIndex(idx);
}

void MainComponent::onSlotSelected(int idx) {
    if (idx == current_slot_index_) return;
    selectSlot(idx);
}

// A new stimulus, from the Stimuli page's picks: the picked signal and
// impulse response, and the angle, level and IR format of the selected
// stimulus (what the panel shows). With nothing picked it starts empty.
void MainComponent::onAddSlot() {
    const int n = static_cast<int>(experiment_.slots.size());
    iceberg::experiment::Slot slot = makeDefaultSlot(n + 1);
    if (current_slot_index_ >= 0 && current_slot_index_ < n) {
        const auto& shown = experiment_.slots[static_cast<size_t>(current_slot_index_)];
        slot.source_angle_deg = shown.source_angle_deg;
        slot.level_db         = shown.level_db;
        slot.ambisonic_format = shown.ambisonic_format;
    }
    const juce::String ir = props_panel_.pickedIr();
    if (ir.isNotEmpty()) {
        const auto exp_fs =
            iceberg::juce_app::RenderOrchestrator::getExperimentSampleRate(experiment_, -1);
        const double fs = readListedFile(ir).sample_rate;
        if (exp_fs && fs > 0.0 && std::abs(*exp_fs - fs) > 0.5) {
            juce::AlertWindow::showMessageBoxAsync(
                juce::AlertWindow::WarningIcon, "Sample rate mismatch",
                "The experiment's IRs are at " + juce::String(*exp_fs, 0) +
                    " Hz; the picked IR is at " + juce::String(fs, 0) +
                    " Hz. All stimuli play on one device, so their IRs must share a rate.");
            return;
        }
    }
    slot.signal_path = props_panel_.pickedSignal().toStdString();
    slot.ir_path     = ir.toStdString();
    experiment_.slots.push_back(std::move(slot));
    // A new stimulus plays in the experiment's room.
    if (n > 0) RoomPanel::copyRoom(experiment_.slots.front(), experiment_.slots.back());
    orchestrator_.resyncSlotCount();
    list_panel_.refresh();
    room_panel_.refresh();
    selectSlot(n);
    updateStatusCounts();
    updateRenderAllButton();
    markDirty();
}

// What the pick lists show about a file: its header, read with JUCE's
// readers (the formats a signal may come in).
MainComponent::ListedFile MainComponent::readListedFile(const juce::String& path) {
    ListedFile f;
    f.path = path;
    f.detail = "(not readable)";
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    if (std::unique_ptr<juce::AudioFormatReader> reader{formats.createReaderFor(juce::File(path))}) {
        f.sample_rate = reader->sampleRate;
        f.channels = static_cast<int>(reader->numChannels);
        const double seconds = reader->sampleRate > 0.0
            ? static_cast<double>(reader->lengthInSamples) / reader->sampleRate : 0.0;
        f.detail = juce::String(f.channels) + " ch, " + juce::String(seconds, 2) + " s, " +
                   juce::String(f.sample_rate / 1000.0, 1) + " kHz";
    }
    return f;
}

// The experiment's two lists are the truth; a slot's file that is not
// listed yet joins its list. Each path's header is read once.
void MainComponent::syncFileLists() {
    auto sync = [](std::vector<std::string>& paths, std::vector<ListedFile>& shown) {
        std::vector<ListedFile> next;
        for (const std::string& p : paths) {
            const juce::String path = juce::String::fromUTF8(p.c_str());
            const auto known = std::find_if(shown.begin(), shown.end(),
                                            [&path](const ListedFile& f) { return f.path == path; });
            next.push_back(known != shown.end() ? *known : readListedFile(path));
        }
        shown = std::move(next);
    };
    auto listSlotFile = [](std::vector<std::string>& paths, const std::string& p) {
        if (!p.empty() && std::find(paths.begin(), paths.end(), p) == paths.end()) {
            paths.push_back(p);
        }
    };
    for (const auto& s : experiment_.slots) {
        listSlotFile(experiment_.signal_files, s.signal_path);
        listSlotFile(experiment_.ir_files, s.ir_path);
    }
    sync(experiment_.signal_files, signal_files_);
    sync(experiment_.ir_files, ir_files_);
    auto items = [](const std::vector<ListedFile>& files) {
        std::vector<FilePickList::Item> out;
        for (const auto& f : files) out.push_back({f.path, f.detail});
        return out;
    };
    props_panel_.setFiles(items(signal_files_), items(ir_files_));
}

// "+ Add" of a pick list: several files at once. A file that cannot be
// read, or an IR at another rate than the experiment's, is left out and
// named. The first file added becomes the pick; nothing is assigned.
void MainComponent::onAddFiles(SlotPropertiesPanel::BrowseField field) {
    using F = SlotPropertiesPanel::BrowseField;
    const bool is_ir = field == F::IR;
    active_chooser_ = std::make_unique<juce::FileChooser>(
        is_ir ? "Add room impulse responses (.wav, B-format)" : "Add signals", juce::File{},
        is_ir ? juce::String("*.wav") : iceberg::juce_app::audio::signal_file_wildcard());
    active_chooser_->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles |
            juce::FileBrowserComponent::canSelectMultipleItems,
        [this, is_ir](const juce::FileChooser& fc) {
            juce::StringArray paths;
            for (const juce::File& file : fc.getResults()) paths.add(file.getFullPathName());
            addListedFiles(is_ir, paths);
        });
}

void MainComponent::addListedFiles(bool is_ir, const juce::StringArray& paths) {
    auto& files = is_ir ? experiment_.ir_files : experiment_.signal_files;
    const auto exp_fs =
        iceberg::juce_app::RenderOrchestrator::getExperimentSampleRate(experiment_, -1);
    juce::String first_added;
    juce::StringArray left_out;
    for (const juce::String& path : paths) {
        const juce::File file(path);
        const std::string utf8 = path.toStdString();
        if (std::find(files.begin(), files.end(), utf8) != files.end()) {
            if (first_added.isEmpty()) first_added = path;
            continue;
        }
        const ListedFile f = readListedFile(path);
        if (f.sample_rate <= 0.0) {
            left_out.add(file.getFileName() + ": cannot be read");
            continue;
        }
        if (is_ir && exp_fs && std::abs(*exp_fs - f.sample_rate) > 0.5) {
            left_out.add(file.getFileName() + ": " + juce::String(f.sample_rate, 0) +
                         " Hz, the experiment's IRs are at " + juce::String(*exp_fs, 0) + " Hz");
            continue;
        }
        files.push_back(utf8);
        if (first_added.isEmpty()) first_added = path;
        markDirty();
    }
    syncFileLists();
    if (first_added.isNotEmpty()) {
        props_panel_.setPicks(is_ir ? props_panel_.pickedSignal() : first_added,
                              is_ir ? first_added : props_panel_.pickedIr());
    }
    if (!left_out.isEmpty()) {
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                                               "Files left out",
                                               left_out.joinIntoString("\n"));
    }
}

void MainComponent::onRemoveFile(SlotPropertiesPanel::BrowseField field, const juce::String& path) {
    const bool is_ir = field == SlotPropertiesPanel::BrowseField::IR;
    for (const auto& s : experiment_.slots) {
        if (juce::String::fromUTF8((is_ir ? s.ir_path : s.signal_path).c_str()) == path) {
            status_bar_.setMessage(juce::File(path).getFileName() + " is used by " +
                                   juce::String::fromUTF8(s.name.c_str()) +
                                   ": it stays in the list.");
            return;
        }
    }
    auto& files = is_ir ? experiment_.ir_files : experiment_.signal_files;
    files.erase(std::remove(files.begin(), files.end(), path.toStdString()), files.end());
    markDirty();
    syncFileLists();
    selectSlot(current_slot_index_);   // the picks go back to the stimulus's files
}

// The picked signal and impulse response go to the selected stimulus.
void MainComponent::onAssignFiles() {
    const int idx = current_slot_index_;
    if (idx < 0 || idx >= static_cast<int>(experiment_.slots.size())) return;
    auto& slot = experiment_.slots[static_cast<size_t>(idx)];
    const std::string signal = props_panel_.pickedSignal().toStdString();
    const std::string ir     = props_panel_.pickedIr().toStdString();
    if (ir != slot.ir_path && !ir.empty()) {
        // All slots play on one device, so their IRs share a rate.
        const auto exp_fs =
            iceberg::juce_app::RenderOrchestrator::getExperimentSampleRate(experiment_, idx);
        const double fs = readListedFile(props_panel_.pickedIr()).sample_rate;
        if (exp_fs && fs > 0.0 && std::abs(*exp_fs - fs) > 0.5) {
            juce::AlertWindow::showMessageBoxAsync(
                juce::AlertWindow::WarningIcon, "Sample rate mismatch",
                "The experiment's IRs are at " + juce::String(*exp_fs, 0) +
                    " Hz; the picked IR is at " + juce::String(fs, 0) +
                    " Hz. All stimuli play on one device, so their IRs must share a rate.");
            return;
        }
    }
    slot.signal_path = signal;
    slot.ir_path = ir;
    slot.is_stale = true;
    onSlotEdited();
    selectSlot(idx);
    const int channels = readListedFile(props_panel_.pickedSignal()).channels;
    if (channels > 1) {
        status_bar_.setMessage("The signal has " + juce::String(channels) +
                               " channels: only the first is used.");
    }
}

void MainComponent::onRemoveSlot(int idx) {
    if (idx < 0 || idx >= static_cast<int>(experiment_.slots.size())) return;

    juce::AlertWindow::showOkCancelBox(
        juce::AlertWindow::QuestionIcon,
        "Remove stimulus",
        "Remove '" + juce::String(experiment_.slots[static_cast<size_t>(idx)].name) +
            "'? This cannot be undone.",
        "Remove", "Cancel", this,
        juce::ModalCallbackFunction::create([this, idx](int result) {
            if (result != 1) return;
            experiment_.slots.erase(experiment_.slots.begin() + idx);
            orchestrator_.resyncSlotCount();
            const int n = static_cast<int>(experiment_.slots.size());
            const int new_sel = (n == 0) ? -1 : std::min(idx, n - 1);
            list_panel_.refresh();
            room_panel_.refresh();
            selectSlot(new_sel);
            updateStatusCounts();
            updateMemoryLabel();
            updateRenderAllButton();
            markDirty();
        }));
}

void MainComponent::onDuplicateSlot(int idx) {
    if (idx < 0 || idx >= static_cast<int>(experiment_.slots.size())) return;

    // Deep-copy the slot via the implicit Slot copy constructor.
    // PRESERVED: ir_path, layout_path, cal_path, signal_path,
    // source_angle_deg, level_db, the default LS order and the
    // v1.0.0 options. The intent of "Duplicate" is
    // "prepare a quick variation" - typically the user changes one
    // param (angle / level) and re-renders. Clearing paths would
    // force a full re-Browse and defeat the workflow.
    // RESET: only the runtime / output fields so the copy behaves
    // as a fresh slot ready to be rendered.
    iceberg::experiment::Slot copy =
        experiment_.slots[static_cast<size_t>(idx)];
    copy.name = copy.name + " (copy)";
    copy.is_rendered = false;
    copy.is_stale    = true;
    copy.output_buffer.reset();
    copy.error_message.reset();
    copy.render_notices.clear();
    copy.trajectory_buffer.reset();
    copy.cached_metrics.reset();

    experiment_.slots.insert(experiment_.slots.begin() + idx + 1,
                             std::move(copy));
    orchestrator_.resyncSlotCount();
    list_panel_.refresh();
    room_panel_.refresh();
    selectSlot(idx + 1);
    updateStatusCounts();
    updateRenderAllButton();
    markDirty();
}

void MainComponent::onReorder(int from, int to) {
    const int n = static_cast<int>(experiment_.slots.size());
    if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;

    auto moved = std::move(experiment_.slots[static_cast<size_t>(from)]);
    experiment_.slots.erase(experiment_.slots.begin() + from);
    const int insert_pos = std::min(to,
        static_cast<int>(experiment_.slots.size()));
    experiment_.slots.insert(experiment_.slots.begin() + insert_pos,
                             std::move(moved));

    orchestrator_.resyncSlotCount();
    const int new_sel = insert_pos;
    list_panel_.refresh();
    room_panel_.refresh();   // the first slot, the room's reference, may have changed
    selectSlot(new_sel);
    updateStatusCounts();
    markDirty();
}

void MainComponent::onRenameSlot(int idx) {
    if (idx < 0 || idx >= static_cast<int>(experiment_.slots.size())) return;

    auto* aw = new juce::AlertWindow(
        "Rename stimulus",
        "Enter a new name for this stimulus:",
        juce::AlertWindow::QuestionIcon);
    aw->addTextEditor(
        "name",
        juce::String(experiment_.slots[static_cast<size_t>(idx)].name),
        juce::String());
    aw->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true,
        juce::ModalCallbackFunction::create(
            [this, idx, aw](int result) {
                if (result == 1) {
                    const auto new_name =
                        aw->getTextEditorContents("name").trim();
                    if (new_name.isNotEmpty() &&
                        idx < static_cast<int>(experiment_.slots.size())) {
                        experiment_.slots[static_cast<size_t>(idx)].name =
                            new_name.toStdString();
                        list_panel_.refresh();
                        props_panel_.refreshFromSlot();
                        markDirty();
                    }
                }
                delete aw;
            }), false);
}

void MainComponent::onSlotEdited() {
    // While the edited slot plays live, its angle drives the engine.
    if (player_.isLive() && player_.currentSlotIndex() == current_slot_index_ &&
        current_slot_index_ >= 0 &&
        current_slot_index_ < static_cast<int>(experiment_.slots.size())) {
        player_.setLiveAngle(
            experiment_.slots[static_cast<size_t>(current_slot_index_)].source_angle_deg);
    }
    if (current_slot_index_ >= 0 &&
        current_slot_index_ < static_cast<int>(experiment_.slots.size())) {
        // Slot is now stale; resync the orchestrator's mirror so the
        // badge flips immediately.
        orchestrator_.resyncSlotCount();
    }
    list_panel_.refresh();
    updateStatusCounts();
    updateRenderAllButton();
    updatePlaybackButtons();
    props_panel_.refreshFromSlot();
    markDirty();
}

// The room page changed the room on every slot: the ones it changed are
// stale, and the selected slot's panel reads the room again (the pad's
// loudspeakers, the level's unit).
void MainComponent::onRoomEdited() {
    room_device_outputs_ = -1;   // the room's loudspeakers may have changed
    orchestrator_.resyncSlotCount();
    list_panel_.refresh();
    selectSlot(current_slot_index_);
    updateStatusCounts();
    updateRenderAllButton();
    updatePlaybackButtons();
    markDirty();
}

// The room page's two files, the layout and the calibration: written to
// the first slot, then to all.
void MainComponent::onBrowseField(SlotPropertiesPanel::BrowseField field) {
    using F = SlotPropertiesPanel::BrowseField;
    if (experiment_.slots.empty() || (field != F::Layout && field != F::Calibration)) return;
    const bool layout = field == F::Layout;
    active_chooser_ = std::make_unique<juce::FileChooser>(
        layout ? "Select layout (.json)" : "Select calibration (.json)", juce::File{}, "*.json");
    active_chooser_->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this, layout](const juce::FileChooser& fc) {
            const auto file = fc.getResult();
            if (file == juce::File{} || experiment_.slots.empty()) return;
            auto& slot = experiment_.slots.front();
            const std::string p = file.getFullPathName().toStdString();
            if (layout) slot.layout_path = p;
            else        slot.cal_path = p;
            slot.is_stale = true;
            room_panel_.applyToAll();
        });
}

void MainComponent::onRenderThisSlot() {
    if (current_slot_index_ < 0) return;

    // SPL mode requires a calibration JSON. Modal warning
    // before render kick-off so the user can either choose one in Room or
    // switch back to full scale. Avoids a silent error in the
    // status bar for the single-slot interactive path. Batch
    // (Render all) emits the orchestrator's runtime_error
    // through the status bar.
    const auto& slot =
        experiment_.slots[static_cast<size_t>(current_slot_index_)];
    if (!slot.use_full_scale && !slot.cal_path.has_value()) {
        juce::AlertWindow::showMessageBoxAsync(
            juce::AlertWindow::WarningIcon,
            "Calibration required",
            "The room has 'Use full scale' off, but no calibration file "
            "is selected. Choose one in Room, or switch full scale back on.");
        return;
    }

    status_bar_.setError("");
    orchestrator_.renderSlot(current_slot_index_);
    updateRenderAllButton();
}

void MainComponent::onClearBuffer() {
    if (current_slot_index_ < 0) return;
    orchestrator_.clearSlotBuffer(current_slot_index_);
    list_panel_.refresh();
    props_panel_.refreshFromSlot();
    updateStatusCounts();
    updateMemoryLabel();
    updateRenderAllButton();
    updatePlaybackButtons();
    markDirty();
}

void MainComponent::onRenderAllStaleToggle() {
    if (orchestrator_.isAnythingRendering()) {
        orchestrator_.cancelAll();
    } else {
        // Pre-flight RAM warning: sum of estimated bytes across
        // stale slots.
        size_t projected = orchestrator_.getCurrentBufferRamBytes();
        for (size_t i = 0; i < experiment_.slots.size(); ++i) {
            if (experiment_.slots[i].is_stale)
                projected += orchestrator_.estimateRenderBytes(static_cast<int>(i));
        }
        const double projected_gb = static_cast<double>(projected) / kBytesPerGB;
        if (projected_gb > orchestrator_.getMemoryBudgetGB()) {
            juce::AlertWindow::showOkCancelBox(
                juce::AlertWindow::QuestionIcon,
                "Memory budget warning",
                "This batch is projected to use " +
                    juce::String(projected_gb, 2) + " GB of RAM, exceeding the " +
                    juce::String(orchestrator_.getMemoryBudgetGB(), 1) +
                    " GB budget. Continue?",
                "Render", "Cancel", this,
                juce::ModalCallbackFunction::create([this](int result) {
                    if (result != 1) return;
                    orchestrator_.renderAllStale();
                    updateRenderAllButton();
                }));
            return;
        }
        orchestrator_.renderAllStale();
    }
    updateRenderAllButton();
}

void MainComponent::onRenderStateChanged(
    int slot_index, iceberg::juce_app::SlotRenderState new_state) {
    // Point at the notices iceberg() returned; the slot panel
    // lists them.
    if (new_state == iceberg::juce_app::SlotRenderState::Rendered &&
        slot_index >= 0 &&
        slot_index < static_cast<int>(experiment_.slots.size())) {
        const auto& s = experiment_.slots[static_cast<size_t>(slot_index)];
        if (!s.render_notices.empty()) {
            status_bar_.setMessage(
                juce::String::fromUTF8(s.name.c_str()) + ": " +
                juce::String(static_cast<int>(s.render_notices.size())) +
                " render notice(s), see Last render on the Stimuli page.");
        }
    }
    list_panel_.refresh();
    updateStatusCounts();
    updateMemoryLabel();
    updateRenderAllButton();
    updatePlaybackButtons();
    props_panel_.refreshFromSlot();
}

void MainComponent::updateStatusCounts() {
    int ready = 0;
    int stale = 0;
    for (const auto& s : experiment_.slots) {
        if (s.is_rendered && !s.is_stale) ++ready;
        if (s.is_stale)                   ++stale;
    }
    const int n = static_cast<int>(experiment_.slots.size());
    status_bar_.setRenderCounts(ready, n, stale);
    updateSessionChecks();
}

void MainComponent::updateMemoryLabel() {
    const double used_gb =
        static_cast<double>(orchestrator_.getCurrentBufferRamBytes()) /
        kBytesPerGB;
    memory_label_.setText(
        "Memory " + juce::String(used_gb, 2) + " / " +
            juce::String(orchestrator_.getMemoryBudgetGB(), 1) + " GB",
        juce::dontSendNotification);
}

void MainComponent::updateRenderAllButton() {
    if (orchestrator_.isAnythingRendering()) {
        render_all_btn_.setButtonText("Cancel");
        return;
    }
    const int n_stale = orchestrator_.getStaleCount();
    render_all_btn_.setButtonText("Render all (" + juce::String(n_stale) + ")");
    render_all_btn_.setEnabled(n_stale > 0);
}

void MainComponent::onPlayThisSlot() {
    if (current_slot_index_ < 0) return;
    status_bar_.setError("");
    if (live_btn_.getToggleState()) {
        playLive(current_slot_index_);
        return;
    }
    player_.playSlot(current_slot_index_);
    updatePlaybackButtons();
}

// Play the slot through the live engine, preparing it first on a
// worker thread unless a preparation from the same inputs (all but the
// angle) is already there.
void MainComponent::playLive(int slot_index) {
    if (live_preparing_.load()) return;
    if (slot_index < 0 || slot_index >= static_cast<int>(experiment_.slots.size())) return;
    auto& slot = experiment_.slots[static_cast<size_t>(slot_index)];
    const std::string key = iceberg::experiment::live_inputs_key(slot);
    if (slot.live_render && slot.live_key == key) {
        player_.playSlotLive(slot_index);
        updatePlaybackButtons();
        return;
    }
    player_.stop();
    if (live_worker_.joinable()) live_worker_.join();
    live_preparing_.store(true);
    status_bar_.setPlaybackStatus("Preparing " + juce::String::fromUTF8(slot.name.c_str()) +
                                  " for live playback...");
    const iceberg::experiment::Slot snapshot = slot;
    juce::Component::SafePointer<MainComponent> safe(this);
    live_worker_ = std::thread([safe, snapshot, key, slot_index] {
        std::shared_ptr<const iceberg::rendering::LiveRender> render;
        std::string error;
        try {
            render = iceberg::experiment::prepare_slot_live(
                snapshot, iceberg::juce_app::audio::load_signal_file(snapshot.signal_path));
        } catch (const std::exception& e) {
            error = e.what();
        }
        juce::MessageManager::callAsync([safe, render, error, key, slot_index] {
            if (safe == nullptr) return;
            safe->live_preparing_.store(false);
            if (!render) {
                safe->status_bar_.setPlaybackStatus("");
                safe->status_bar_.setError("Live preparation failed: " +
                                           juce::String::fromUTF8(error.c_str()));
                return;
            }
            if (slot_index >= static_cast<int>(safe->experiment_.slots.size())) return;
            auto& s = safe->experiment_.slots[static_cast<size_t>(slot_index)];
            s.live_render = render;
            s.live_key = key;
            safe->player_.playSlotLive(slot_index);
            safe->updatePlaybackButtons();
        });
    });
}

// Render the slot along its path on the live worker, reusing the
// live preparation when only the angle changed since it was made.
void MainComponent::onRenderTrajectory() {
    if (live_preparing_.load()) return;
    const int slot_index = current_slot_index_;
    if (slot_index < 0 || slot_index >= static_cast<int>(experiment_.slots.size())) return;
    auto& slot = experiment_.slots[static_cast<size_t>(slot_index)];
    if (slot.trajectory.empty()) return;
    player_.stop();
    if (live_worker_.joinable()) live_worker_.join();
    live_preparing_.store(true);
    status_bar_.setError("");
    status_bar_.setPlaybackStatus("Rendering the trajectory of " +
                                  juce::String::fromUTF8(slot.name.c_str()) + "...");
    const iceberg::experiment::Slot snapshot = slot;
    const std::string live_key = iceberg::experiment::live_inputs_key(slot);
    const std::string traj_key = iceberg::experiment::trajectory_key(slot);
    std::shared_ptr<const iceberg::rendering::LiveRender> prepared =
        (slot.live_render && slot.live_key == live_key) ? slot.live_render : nullptr;
    juce::Component::SafePointer<MainComponent> safe(this);
    live_worker_ = std::thread([safe, snapshot, live_key, traj_key, prepared, slot_index] {
        std::shared_ptr<const iceberg::rendering::LiveRender> render = prepared;
        std::shared_ptr<iceberg::Signal> buffer;
        std::string error;
        try {
            if (!render) {
                render = iceberg::experiment::prepare_slot_live(
                    snapshot, iceberg::juce_app::audio::load_signal_file(snapshot.signal_path));
            }
            buffer = std::make_shared<iceberg::Signal>(
                iceberg::rendering::render_trajectory(render, snapshot.trajectory));
        } catch (const std::exception& e) {
            error = e.what();
        }
        juce::MessageManager::callAsync([safe, render, buffer, error, live_key, traj_key,
                                         slot_index] {
            if (safe == nullptr) return;
            safe->live_preparing_.store(false);
            safe->status_bar_.setPlaybackStatus("");
            if (!buffer) {
                safe->status_bar_.setError("Trajectory render failed: " +
                                           juce::String::fromUTF8(error.c_str()));
                return;
            }
            if (slot_index >= static_cast<int>(safe->experiment_.slots.size())) return;
            auto& s = safe->experiment_.slots[static_cast<size_t>(slot_index)];
            s.live_render = render;
            s.live_key = live_key;
            s.trajectory_buffer = buffer;
            s.trajectory_key = traj_key;
            safe->status_bar_.setMessage(juce::String::fromUTF8(s.name.c_str()) +
                                         ": trajectory rendered (moving source: no MATLAB "
                                         "reference).");
            safe->props_panel_.refreshFromSlot();
            safe->list_panel_.refresh();
            safe->updateMemoryLabel();
        });
    });
}

bool MainComponent::canExportWav(bool trajectory) const {
    if (current_slot_index_ < 0 ||
        current_slot_index_ >= static_cast<int>(experiment_.slots.size())) return false;
    const auto& s = experiment_.slots[static_cast<size_t>(current_slot_index_)];
    if (trajectory) {
        return s.trajectory_buffer != nullptr &&
               s.trajectory_key == iceberg::experiment::trajectory_key(s);
    }
    return s.is_rendered && !s.is_stale && s.output_buffer != nullptr;
}

void MainComponent::onExportWav(bool trajectory) {
    if (!canExportWav(trajectory)) return;
    const auto& slot = experiment_.slots[static_cast<size_t>(current_slot_index_)];
    const std::shared_ptr<const iceberg::Signal> buffer =
        trajectory ? std::shared_ptr<const iceberg::Signal>(slot.trajectory_buffer)
                   : std::shared_ptr<const iceberg::Signal>(slot.output_buffer);
    const juce::String base = juce::File::createLegalFileName(
        juce::String::fromUTF8(slot.name.c_str()) + (trajectory ? " trajectory" : ""));
    active_chooser_ = std::make_unique<juce::FileChooser>(
        trajectory ? "Export trajectory render (WAV)" : "Export slot render (WAV)",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile(base + ".wav"),
        "*.wav");
    active_chooser_->launchAsync(
        juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
            juce::FileBrowserComponent::warnAboutOverwriting,
        [this, buffer](const juce::FileChooser& fc) {
            const auto file = fc.getResult();
            if (file == juce::File{}) return;
            try {
                // float32, so levels above 1.0 (a calibrated render is in
                // volts) are kept, not clipped.
                iceberg::io::write_wav(file.getFullPathName().toStdString(), *buffer);
                status_bar_.setMessage("Exported " + file.getFileName() + " (" +
                                       juce::String(static_cast<int>(buffer->samples.cols())) +
                                       " channels, float32, " +
                                       juce::String(buffer->sample_rate, 0) + " Hz).");
            } catch (const std::exception& e) {
                status_bar_.setError("Export failed: " + juce::String::fromUTF8(e.what()));
            }
        });
}

void MainComponent::onPlayTrajectory() {
    if (current_slot_index_ < 0) return;
    status_bar_.setError("");
    player_.playTrajectory(current_slot_index_);
    updatePlaybackButtons();
}

void MainComponent::onLiveToggleChanged() {
    const bool on = live_btn_.getToggleState();
    if (!on && player_.isLive()) onStop();
    props_panel_.setLiveMode(on);
}

void MainComponent::onPlaySequence() {
    status_bar_.setError("");
    player_.playSequence();
    updatePlaybackButtons();
}

void MainComponent::onStop() {
    player_.stop();
    room_panel_.setTesting(-1);
    list_panel_.setCurrentlyPlayingIndex(-1);
    status_bar_.setPlaybackStatus("");
    updatePlaybackButtons();
}

void MainComponent::onNext() {
    player_.next();
    updatePlaybackButtons();
}

void MainComponent::onWaitChanged(bool wait_between, double seconds) {
    experiment_.play_options.wait_between_slots = wait_between;
    experiment_.play_options.wait_seconds = seconds;
    markDirty();
}

// ============ Dirty tracking + window title ===========================

void MainComponent::markDirty() {
    if (is_dirty_) return;
    is_dirty_ = true;
    updateWindowTitle();
}

void MainComponent::clearDirty() {
    if (!is_dirty_) return;
    is_dirty_ = false;
    updateWindowTitle();
}

// The constructor's updateWindowTitle() runs before the window holds this
// component, so the title is set again once it does.
void MainComponent::parentHierarchyChanged() {
    updateWindowTitle();
}

void MainComponent::updateWindowTitle() {
    auto* win = findParentComponentOfClass<juce::DocumentWindow>();
    if (!win) return;
    juce::String name = experiment_path_.isEmpty()
        ? juce::String("Untitled")
        : juce::File(experiment_path_).getFileNameWithoutExtension();
    win->setName(juce::String("Iceberg - ") + name +
                 (is_dirty_ ? " *" : ""));
}

// ============ Drag-drop file ==========================================

bool MainComponent::isInterestedInFileDrag(const juce::StringArray& files) {
    return files.size() == 1 &&
           files[0].endsWithIgnoreCase(".iceberg-exp");
}

void MainComponent::filesDropped(const juce::StringArray& files,
                                 int /*x*/, int /*y*/) {
    if (files.size() != 1) return;
    promptIfDirty([this, path = files[0]](bool proceed) {
        if (!proceed) return;
        loadExperimentFromPath(path);
    });
}

// ============ Dirty prompt ============================================

void MainComponent::promptIfDirty(
    std::function<void(bool)> on_decide) {
    if (!is_dirty_) { on_decide(true); return; }

    juce::AlertWindow::showYesNoCancelBox(
        juce::AlertWindow::QuestionIcon,
        "Unsaved changes",
        "The experiment has unsaved changes. Save before continuing?",
        "Save", "Discard", "Cancel", this,
        juce::ModalCallbackFunction::create(
            [this, cb = std::move(on_decide)](int result) {
                // 1 = Save, 2 = Discard, 0 = Cancel.
                if (result == 0) { cb(false); return; }
                if (result == 2) { cb(true);  return; }
                // Save first; if path empty, route through Save As.
                if (experiment_path_.isEmpty()) {
                    // Async Save As, then continue.
                    active_chooser_ = std::make_unique<juce::FileChooser>(
                        "Save Experiment As...",
                        juce::File{}, "*.iceberg-exp");
                    auto flags = juce::FileBrowserComponent::saveMode |
                                 juce::FileBrowserComponent::warnAboutOverwriting;
                    active_chooser_->launchAsync(flags,
                        [this, inner_cb = std::move(cb)](
                            const juce::FileChooser& fc) {
                            const auto f = fc.getResult();
                            if (f == juce::File{}) { inner_cb(false); return; }
                            saveExperimentToPath(f.getFullPathName());
                            inner_cb(true);
                        });
                    return;
                }
                saveExperimentToPath(experiment_path_);
                cb(true);
            }));
}

void MainComponent::canQuit(std::function<void(bool)> continuation) {
    promptIfDirty(std::move(continuation));
}

// ============ New / Open / Save / Save As =============================

void MainComponent::onNewExperiment() {
    promptIfDirty([this](bool proceed) {
        if (!proceed) return;
        player_.stop();
        orchestrator_.cancelAll();
        experiment_ = iceberg::experiment::Experiment{};
        experiment_.name = "Untitled Experiment";
        experiment_.slots.push_back(makeDefaultSlot(1));
        experiment_path_.clear();
        rebuildAfterExperimentLoad();
        clearDirty();
    });
}

void MainComponent::onOpenExperiment() {
    promptIfDirty([this](bool proceed) {
        if (!proceed) return;
        active_chooser_ = std::make_unique<juce::FileChooser>(
            "Open Experiment", juce::File{}, "*.iceberg-exp");
        auto flags = juce::FileBrowserComponent::openMode |
                     juce::FileBrowserComponent::canSelectFiles;
        active_chooser_->launchAsync(flags,
            [this](const juce::FileChooser& fc) {
                const auto f = fc.getResult();
                if (f == juce::File{}) return;
                loadExperimentFromPath(f.getFullPathName());
            });
    });
}

// The example: a phrase of speech in three simulated rooms, and once round
// the listener. Its audio is built into the app (examples/audio) and written
// beside the settings file, where the experiment's stimuli point; the
// experiment itself is untitled until saved.
void MainComponent::onOpenExample() {
    promptIfDirty([this](bool proceed) {
        if (!proceed) return;
        const juce::File folder =
            props_.getUserSettings()->getFile().getParentDirectory().getChildFile("Example");
        struct Audio { const char* name; const char* data; int size; };
        const Audio audio[] = {
            {"speech.wav", ExampleAudio::speech_wav, ExampleAudio::speech_wavSize},
            {"room_anechoic.wav", ExampleAudio::room_anechoic_wav,
             ExampleAudio::room_anechoic_wavSize},
            {"room_rt05.wav", ExampleAudio::room_rt05_wav, ExampleAudio::room_rt05_wavSize},
            {"room_rt11.wav", ExampleAudio::room_rt11_wav, ExampleAudio::room_rt11_wavSize},
        };
        for (const Audio& a : audio) {
            const juce::File file = folder.getChildFile(a.name);
            if (file.getSize() == a.size) continue;   // written before
            if (!folder.createDirectory() ||
                !file.replaceWithData(a.data, static_cast<size_t>(a.size))) {
                status_bar_.setError("The example could not be written to " +
                                     folder.getFullPathName());
                return;
            }
        }
        auto path = [&folder](const char* name) {
            return folder.getChildFile(name).getFullPathName().toStdString();
        };

        player_.stop();
        orchestrator_.cancelAll();
        experiment_ = iceberg::experiment::Experiment{};
        experiment_.name = "Example";
        struct Stimulus { const char* name; const char* room; double angle; bool anechoic; };
        const Stimulus stimuli[] = {
            {"Front, no reverberation", "room_anechoic.wav", 0.0, true},
            {"Left 60 deg, RT 0.5 s", "room_rt05.wav", 60.0, false},
            {"Behind 210 deg, RT 1.1 s", "room_rt11.wav", 210.0, false},
            {"Once round, RT 0.5 s", "room_rt05.wav", 0.0, false},
        };
        int number = 0;
        for (const Stimulus& s : stimuli) {
            iceberg::experiment::Slot slot = makeDefaultSlot(++number);
            slot.name = s.name;
            slot.signal_path = path("speech.wav");
            slot.ir_path = path(s.room);
            slot.source_angle_deg = s.angle;
            // Iceberg MATLAB renders its anechoic IR with anechoicSpecialCase.
            slot.anechoic_special_case = s.anechoic;
            experiment_.slots.push_back(std::move(slot));
        }
        // The last one also has a movement: a full turn in 4.5 s.
        experiment_.slots.back().trajectory = {{0.0, 0.0}, {4.5, 360.0}};
        experiment_path_.clear();
        rebuildAfterExperimentLoad();
        clearDirty();
        status_bar_.setError("");
        showPage(Page::Stimuli);
    });
}

void MainComponent::onSaveExperiment() {
    if (experiment_path_.isEmpty()) {
        onSaveExperimentAs();
        return;
    }
    saveExperimentToPath(experiment_path_);
}

void MainComponent::onSaveExperimentAs() {
    active_chooser_ = std::make_unique<juce::FileChooser>(
        "Save Experiment As...", juce::File{}, "*.iceberg-exp");
    auto flags = juce::FileBrowserComponent::saveMode |
                 juce::FileBrowserComponent::warnAboutOverwriting;
    active_chooser_->launchAsync(flags,
        [this](const juce::FileChooser& fc) {
            const auto f = fc.getResult();
            if (f == juce::File{}) return;
            auto path = f.getFullPathName();
            if (!path.endsWithIgnoreCase(".iceberg-exp")) {
                path += ".iceberg-exp";
            }
            saveExperimentToPath(path);
        });
}

void MainComponent::loadExperimentFromPath(const juce::String& path) {
    try {
        player_.stop();
        orchestrator_.cancelAll();
        experiment_ = iceberg::experiment::load_experiment(
            path.toStdString());
        experiment_path_ = path;
        recent_files_.addFile(juce::File(path));
        persistRecentFiles();
        if (menu_model_) menu_model_->menuItemsChanged();
        rebuildAfterExperimentLoad();
        clearDirty();
        status_bar_.setError("");
    } catch (const std::exception& e) {
        // Silently remove a missing file from Recent (per spec F).
        recent_files_.removeFile(juce::File(path));
        persistRecentFiles();
        if (menu_model_) menu_model_->menuItemsChanged();
        status_bar_.setError(juce::String("Open failed: ") + e.what());
    }
}

void MainComponent::saveExperimentToPath(const juce::String& path) {
    try {
        iceberg::experiment::save_experiment(path.toStdString(),
                                             experiment_);
        experiment_path_ = path;
        recent_files_.addFile(juce::File(path));
        persistRecentFiles();
        if (menu_model_) menu_model_->menuItemsChanged();
        clearDirty();
        status_bar_.setError("");
    } catch (const std::exception& e) {
        status_bar_.setError(juce::String("Save failed: ") + e.what());
    }
}

void MainComponent::rebuildAfterExperimentLoad() {
    orchestrator_.setExperiment(&experiment_);
    player_.setExperiment(&experiment_);
    list_panel_.setExperiment(&experiment_);
    room_panel_.setExperiment(&experiment_);
    signal_files_.clear();
    ir_files_.clear();
    syncFileLists();

    // Restore play_options to UI controls.
    session_panel_.setWait(experiment_.play_options.wait_between_slots,
                           experiment_.play_options.wait_seconds);
    // Binaural is the session's: it stays on across a load.
    if (output_ != Output::Binaural) {
        setOutput(experiment_.play_options.preparation_mode ? Output::Stereo
                                                            : Output::Loudspeakers, false);
    }

    const int sel = experiment_.slots.empty() ? -1 : 0;
    current_slot_index_ = sel;
    list_panel_.setSelectedIndex(sel);
    list_panel_.refresh();
    selectSlot(sel);
    updateStatusCounts();
    updateMemoryLabel();
    updateRenderAllButton();
    updatePlaybackButtons();
    updateWindowTitle();
}

void MainComponent::onRecentClicked(int recent_index) {
    if (recent_index < 0 ||
        recent_index >= recent_files_.getNumFiles()) return;
    const auto f = recent_files_.getFile(recent_index);
    promptIfDirty([this, path = f.getFullPathName()](bool proceed) {
        if (!proceed) return;
        loadExperimentFromPath(path);
    });
}

void MainComponent::onClearRecent() {
    recent_files_.clear();
    persistRecentFiles();
    if (menu_model_) menu_model_->menuItemsChanged();
}

// ============ Experiment menu ========================================

void MainComponent::onClearAllBuffers() {
    int n = 0;
    size_t bytes = 0;
    for (const auto& s : experiment_.slots) {
        if (s.output_buffer) {
            ++n;
            bytes += static_cast<size_t>(s.output_buffer->samples.size()) *
                     sizeof(float);
        }
    }
    if (n == 0) return;
    const double gb = static_cast<double>(bytes) / kBytesPerGB;
    juce::AlertWindow::showOkCancelBox(
        juce::AlertWindow::QuestionIcon,
        "Clear all buffers",
        "Clear " + juce::String(n) + " buffer(s) (" +
            juce::String(gb, 2) + " GB)? Cannot be undone.",
        "Clear", "Cancel", this,
        juce::ModalCallbackFunction::create([this](int result) {
            if (result != 1) return;
            for (size_t i = 0; i < experiment_.slots.size(); ++i) {
                orchestrator_.clearSlotBuffer(static_cast<int>(i));
            }
            list_panel_.refresh();
            props_panel_.refreshFromSlot();
            updateStatusCounts();
            updateMemoryLabel();
            updateRenderAllButton();
            updatePlaybackButtons();
            markDirty();
        }));
}

void MainComponent::onAudioSettings() {
    auto* sel = new juce::AudioDeviceSelectorComponent(
        player_.getDeviceManager(),
        /*minIn*/0, /*maxIn*/0, /*minOut*/0, /*maxOut*/32,
        /*showMidiInputs*/false, /*showMidiOutputs*/false,
        /*showChannels*/true, /*hideAdvanced*/false);
    sel->setSize(560, 380);

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(sel);
    opts.dialogTitle = "Audio Settings";
    opts.componentToCentreAround = this;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    auto* win = opts.launchAsync();
    if (win) {
        // Persist on close (per ajuste 4: only on close, not on
        // change events).
        win->setLookAndFeel(&getLookAndFeel());
        // The launched DialogWindow doesn't expose a "closed"
        // callback directly; instead, attach a listener on its
        // destruction by using a juce::Component::SafePointer
        // and a Timer. Simpler: poll once via async after the
        // user closes it. JUCE pattern: set a closeCallback on
        // ModalComponentManager.
        win->enterModalState(true,
            juce::ModalCallbackFunction::create(
                [this](int /*result*/) { persistDeviceState(); }),
            true);
    }
}

// Measure the room and write a calibration file. The
// window opens its own device connection (inputs and outputs) on the
// main output device; playback stops while it measures.
void MainComponent::onCalibrateRoom() {
    if (calibration_window_) {
        calibration_window_->toFront(true);
        return;
    }
    player_.stop();
    updatePlaybackButtons();
    calibration_window_ = std::make_unique<iceberg::juce_app::room_calibration::CalibrationWindow>(
        player_.getDeviceManager().createStateXml(), [this] {
            // Deleted outside its own callback.
            juce::MessageManager::callAsync([this] { calibration_window_.reset(); });
        });
}

void MainComponent::onMemoryBudget() {
    // Custom small dialog: slider 1.0..16.0 GB, step 0.5.
    auto* content = new juce::Component();
    content->setSize(360, 130);

    auto* slider = new juce::Slider();
    slider->setSliderStyle(juce::Slider::LinearHorizontal);
    slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 60, 22);
    slider->setRange(1.0, 16.0, 0.5);
    slider->setValue(orchestrator_.getMemoryBudgetGB(),
                     juce::dontSendNotification);
    slider->setTextValueSuffix(" GB");
    slider->setBounds(16, 24, 328, 28);
    content->addAndMakeVisible(slider);

    auto* lbl = new juce::Label("budget_lbl",
                                 "Maximum RAM for slot output buffers:");
    lbl->setFont(juce::FontOptions{12.0f});
    lbl->setBounds(16, 4, 328, 18);
    content->addAndMakeVisible(lbl);

    auto* apply = new juce::TextButton("Apply");
    apply->setBounds(196, 84, 70, 30);
    content->addAndMakeVisible(apply);
    auto* cancel = new juce::TextButton("Cancel");
    cancel->setBounds(274, 84, 70, 30);
    content->addAndMakeVisible(cancel);

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(content);
    opts.dialogTitle = "Memory Budget";
    opts.componentToCentreAround = this;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    auto* win = opts.launchAsync();
    apply->onClick = [this, slider, win] {
        const double v = slider->getValue();
        orchestrator_.setMemoryBudgetGB(v);
        persistMemoryBudget(v);
        updateMemoryLabel();
        if (win) win->exitModalState(1);
    };
    cancel->onClick = [win] { if (win) win->exitModalState(0); };
}

// ============ Persistence helpers ====================================

void MainComponent::persistRecentFiles() {
    auto* user = props_.getUserSettings();
    user->setValue(kPropRecentFiles, recent_files_.toString());
    props_.saveIfNeeded();
}

void MainComponent::persistDeviceState() {
    auto xml = player_.getDeviceManager().createStateXml();
    auto* user = props_.getUserSettings();
    if (xml) user->setValue(kPropDeviceState, xml->toString());
    else     user->removeValue(kPropDeviceState);
    props_.saveIfNeeded();
}

void MainComponent::persistMemoryBudget(double gb) {
    auto* user = props_.getUserSettings();
    user->setValue(kPropMemBudgetGB, gb);
    props_.saveIfNeeded();
}

// ============ MainMenu inner class ===================================

juce::StringArray MainComponent::MainMenu::getMenuBarNames() {
    return {"File", "Experiment", "View", "Calibration"};
}

juce::PopupMenu MainComponent::MainMenu::getMenuForIndex(
    int idx, const juce::String&) {
    juce::PopupMenu m;
    if (idx == 0) {
        m.addItem(1, "New Experiment");
        m.addItem(2, "Open Experiment...");
        m.addItem(7, "Open Example");
        m.addSeparator();
        m.addItem(3, "Save", !owner_.experiment_.slots.empty());
        m.addItem(4, "Save As...");
        m.addSeparator();
        m.addItem(5, "Export Stimulus Render (WAV)...", owner_.canExportWav(false));
        m.addItem(6, "Export Movement Render (WAV)...", owner_.canExportWav(true));
        m.addSeparator();
        juce::PopupMenu recent;
        const int n = owner_.recent_files_.getNumFiles();
        for (int i = 0; i < n; ++i) {
            const auto f = owner_.recent_files_.getFile(i);
            recent.addItem(100 + i, f.getFileName());
        }
        if (n > 0) recent.addSeparator();
        recent.addItem(99, "Clear Recent", n > 0);
        m.addSubMenu("Recent Experiments", recent, n > 0 || true);
        // (Quit is provided by the system app menu on macOS.)
    } else if (idx == 1) {
        m.addItem(50, "Render All Changed Stimuli",
                  owner_.orchestrator_.getStaleCount() > 0);
        m.addItem(51, "Clear All Buffers",
                  owner_.orchestrator_.getCurrentBufferRamBytes() > 0);
        m.addSeparator();
        m.addItem(52, "Audio Settings...");
        m.addItem(53, "Memory Budget...");
    } else if (idx == 2) {
        juce::PopupMenu appearance;
        appearance.addItem(70, "System", true, owner_.appearance_ == Appearance::System);
        appearance.addItem(71, "Light", true, owner_.appearance_ == Appearance::Light);
        appearance.addItem(72, "Dark", true, owner_.appearance_ == Appearance::Dark);
        m.addSubMenu("Appearance", appearance);
    } else if (idx == 3) {
        m.addItem(60, "Calibrate room (experimental)...");
    }
    return m;
}

void MainComponent::MainMenu::menuItemSelected(int item_id, int /*top*/) {
    switch (item_id) {
        case 1:  owner_.onNewExperiment();      break;
        case 2:  owner_.onOpenExperiment();     break;
        case 3:  owner_.onSaveExperiment();     break;
        case 4:  owner_.onSaveExperimentAs();   break;
        case 5:  owner_.onExportWav(false);     break;
        case 6:  owner_.onExportWav(true);      break;
        case 7:  owner_.onOpenExample();        break;
        case 50: owner_.onRenderAllStaleToggle(); break;
        case 51: owner_.onClearAllBuffers();    break;
        case 52: owner_.onAudioSettings();      break;
        case 53: owner_.onMemoryBudget();       break;
        case 60: owner_.onCalibrateRoom();      break;
        case 70: owner_.setAppearance(Appearance::System); break;
        case 71: owner_.setAppearance(Appearance::Light);  break;
        case 72: owner_.setAppearance(Appearance::Dark);   break;
        case 99: owner_.onClearRecent();        break;
        default:
            if (item_id >= 100 && item_id < 200) {
                owner_.onRecentClicked(item_id - 100);
            }
            break;
    }
}

bool MainComponent::anyRenderedSlot() const {
    for (const auto& s : experiment_.slots) {
        if (s.is_rendered && s.output_buffer) return true;
    }
    return false;
}

void MainComponent::updatePlaybackButtons() {
    const bool playing = player_.isPlaying();
    const bool waiting = player_.isWaitingForNext();
    session_panel_.setTransport(!playing && !waiting && anyRenderedSlot(), playing || waiting,
                                waiting);
    stop_btn_   .setEnabled(playing || waiting);
    // Next takes its place in the top bar only while the sequence waits.
    if (next_btn_.isVisible() != waiting) {
        next_btn_.setVisible(waiting);
        resized();
    }
    next_btn_   .setEnabled(waiting);
}

void MainComponent::updatePlaybackStatus() {
    if (!player_.isPlaying()) {
        // Don't clobber a "Sequence finished." or "Press Next" message
        // set elsewhere; only clear when there's no audio activity at
        // all (no current source AND not waiting).
        if (!player_.isWaitingForNext()) {
            // Leave whatever was last set; explicit clear happens on Stop
            // or when starting playback.
        }
        return;
    }
    const int idx = player_.currentSlotIndex();
    if (idx < 0) return;
    const double pos = player_.currentSlotPositionSec();
    const double dur = player_.currentSlotDurationSec();
    auto fmt = [](double t) {
        const int total_s = static_cast<int>(t);
        const int m = total_s / 60;
        const int s = total_s % 60;
        return juce::String(m) + ":" +
               (s < 10 ? "0" : "") + juce::String(s);
    };
    juce::String name = "Stimulus " + juce::String(idx + 1);
    if (idx >= 0 && idx < static_cast<int>(experiment_.slots.size())) {
        name = juce::String(experiment_.slots[static_cast<size_t>(idx)].name);
    }
    status_bar_.setPlaybackStatus(
        (player_.isLive() ? "Live " : "Playing ") + name + " (" + fmt(pos) + " / " +
        fmt(dur) + ")" + (player_.isLive() ? "  moving source: no MATLAB reference" : ""));
}
