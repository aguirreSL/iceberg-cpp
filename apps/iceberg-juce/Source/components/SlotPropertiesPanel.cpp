#include "SlotPropertiesPanel.h"

#include "LevelRange.h"
#include "MovementEditor.h"
#include "Theme.h"
#include "experiment/slot_config.h"
#include "rendering/trajectory.h"

#include <cmath>
#include <vector>

namespace {
// ASCII-only suffix strings.
constexpr const char* kAngleSuffix = " deg";

using namespace iceberg::juce_app::level;

// ComboBox ids of the option menus.
enum FormatId { kFuMa = 1, kAmbiX, kN3D };
enum DserId { kUnity = 1, kThesis, kScale };

// Library strings (notices, error messages, paths) are UTF-8.
juce::String fromLib(const std::string& s) {
    return juce::String::fromUTF8(s.c_str());
}
}  // namespace

SlotPropertiesPanel::SlotPropertiesPanel() {
    auto styleCaption = [](juce::Label& l) {
        l.setFont(juce::FontOptions{14.0f, juce::Font::bold});
    };
    auto styleSubCaption = [](juce::Label& l) {
        l.setFont(juce::FontOptions{13.0f});
    };
    name_label_.setFont(juce::FontOptions{20.0f, juce::Font::bold});
    name_label_.setMinimumHorizontalScale(0.6f);
    addAndMakeVisible(name_label_);

    addAndMakeVisible(pad_);
    pad_.setTooltip(
        "Drag to set the source angle (0 at the top; 90 on the left counter-clockwise, on "
        "the right clockwise). Numbered dots are the loudspeakers by output channel; the lit "
        "ones carry the source now. An amber spiral is the stimulus's movement, from the "
        "outside in, start to end; while it plays, the source follows it.");
    pad_.on_angle_changed = [this](double a) {
        angle_slider_.setValue(a, juce::dontSendNotification);
        if (current_slot_) {
            current_slot_->source_angle_deg = a;
            current_slot_->is_stale = true;
            if (onSlotEdited) onSlotEdited();
        }
    };

    for (auto* l : {&angle_caption_, &level_caption_, &last_render_caption_,
                    &signal_caption_, &ir_caption_, &files_title_}) {
        styleCaption(*l);
        captions_.push_back(l);
        addAndMakeVisible(*l);
    }
    for (auto* l : {&format_caption_, &dser_caption_, &movement_label_, &files_hint_}) {
        styleSubCaption(*l);
        sub_captions_.push_back(l);
        addAndMakeVisible(*l);
    }
    format_caption_.setJustificationType(juce::Justification::centredRight);
    files_hint_.setJustificationType(juce::Justification::centredRight);
    for (auto* l : {&signal_value_, &ir_value_}) {
        l->setFont(juce::FontOptions{13.0f});
        l->setMinimumHorizontalScale(0.6f);
        l->setBorderSize(juce::BorderSize<int>(2, 8, 2, 8));
        addAndMakeVisible(*l);
    }

    addAndMakeVisible(signal_list_);
    addAndMakeVisible(ir_list_);
    signal_list_.onAdd = [this] { if (onAddFiles) onAddFiles(BrowseField::Signal); };
    ir_list_.onAdd     = [this] { if (onAddFiles) onAddFiles(BrowseField::IR); };
    signal_list_.onRemove = [this](const juce::String& path) {
        if (onRemoveFile) onRemoveFile(BrowseField::Signal, path);
    };
    ir_list_.onRemove = [this](const juce::String& path) {
        if (onRemoveFile) onRemoveFile(BrowseField::IR, path);
    };
    signal_list_.onFilesDropped = [this](const juce::StringArray& paths) {
        if (onDropFiles) onDropFiles(BrowseField::Signal, paths);
    };
    ir_list_.onFilesDropped = [this](const juce::StringArray& paths) {
        if (onDropFiles) onDropFiles(BrowseField::IR, paths);
    };
    signal_list_.onPickChanged = [this] { updateAssign(); };
    ir_list_.onPickChanged     = [this] { updateAssign(); };
    assign_btn_.setTooltip("Gives the signal and the impulse response picked above to the "
                           "selected stimulus. It then needs a new render.");
    new_btn_.setTooltip("Makes a new stimulus from the signal and the impulse response picked "
                        "above, with the angle, level and IR format shown here.");
    assign_btn_.onClick = [this] { if (onAssign) onAssign(); };
    new_btn_.onClick    = [this] { if (onNewStimulus) onNewStimulus(); };
    addAndMakeVisible(assign_btn_);
    addAndMakeVisible(new_btn_);

    angle_slider_.setSliderStyle(juce::Slider::LinearHorizontal);
    angle_slider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 80, 22);
    angle_slider_.setRange(0.0, 360.0, 0.1);
    angle_slider_.setTextValueSuffix(kAngleSuffix);
    angle_slider_.onValueChange = [this] { writeAngle(); };
    addAndMakeVisible(angle_slider_);

    level_slider_.setSliderStyle(juce::Slider::LinearHorizontal);
    level_slider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 80, 22);
    // Range / suffix re-applied per slot in syncFromSlot() based on
    // the toggle state. SPL defaults shown here so the empty-slot
    // state reads sensibly.
    level_slider_.setRange(kSplMin, kSplMax, 0.1);
    level_slider_.setTextValueSuffix(kSplSuffix);
    level_slider_.onValueChange = [this] { writeLevel(); };
    addAndMakeVisible(level_slider_);

    format_menu_.addItem("FuMa", kFuMa);
    format_menu_.addItem("AmbiX", kAmbiX);
    format_menu_.addItem("N3D", kN3D);
    format_menu_.setTooltip("The Ambisonics format of this impulse response file.");
    dser_menu_.addItem("Unity", kUnity);
    dser_menu_.addItem("Thesis (x max DSER)", kThesis);
    dser_menu_.addItem("Scale", kScale);
    for (auto* m : {&format_menu_, &dser_menu_}) {
        m->onChange = [this] { writeOptions(); };
    }
    addAndMakeVisible(format_menu_);
    advanced_btn_.setClickingTogglesState(true);
    advanced_btn_.setTooltip("The render options that rarely change: the direct sound's "
                             "scale and the anechoic case; and Clear buffer.");
    advanced_btn_.onClick = [this] { showAdvanced(advanced_btn_.getToggleState()); };
    addAndMakeVisible(advanced_btn_);
    addChildComponent(dser_menu_);
    addChildComponent(dser_value_);
    addChildComponent(anechoic_toggle_);
    addChildComponent(clear_btn_);
    dser_value_.setSliderStyle(juce::Slider::IncDecButtons);
    dser_value_.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 56, 22);
    dser_value_.setRange(0.0, 10.0, 0.01);
    dser_value_.setValue(1.0, juce::dontSendNotification);
    dser_value_.onValueChange = [this] { writeOptions(); };
    anechoic_toggle_.onClick = [this] { writeOptions(); };

    movement_label_.setMinimumHorizontalScale(0.7f);
    movement_btn_.setTooltip("Opens the movement of this stimulus: the points the source "
                             "passes, each a time and an angle. Render movement renders it; "
                             "the stimulus's own render stays at the fixed angle.");
    movement_btn_.onClick = [this] { openMovementEditor(); };
    addAndMakeVisible(movement_btn_);

    addAndMakeVisible(render_btn_);
    addAndMakeVisible(play_btn_);
    render_btn_.setTooltip("Renders this stimulus at its fixed angle. It needs a signal and "
                           "a room impulse response.");
    play_btn_.setTooltip("Plays this stimulus's render. With Live on, plays it through the "
                         "live engine. The Stereo and Binaural outputs play a preview.");
    render_btn_.onClick = [this] { if (onRenderThisSlot) onRenderThisSlot(); };
    clear_btn_ .onClick = [this] { if (onClearBuffer)    onClearBuffer(); };
    play_btn_  .onClick = [this] { if (onPlayThisSlot)   onPlayThisSlot(); };
    addChildComponent(render_traj_btn_);
    addChildComponent(play_traj_btn_);
    render_traj_btn_.setTooltip("Renders the slot with the source following its trajectory "
                                "(the live engine, offline): the same result every time. "
                                "No MATLAB reference for a moving source.");
    play_traj_btn_.setTooltip("Plays the movement render, on the output chosen at the top.");
    render_traj_btn_.onClick = [this] { if (onRenderTrajectory) onRenderTrajectory(); };
    play_traj_btn_  .onClick = [this] { if (onPlayTrajectory)   onPlayTrajectory(); };

    last_render_box_.setMultiLine(true, true);
    last_render_box_.setReadOnly(true);
    last_render_box_.setCaretVisible(false);
    last_render_box_.setScrollbarsShown(true);
    last_render_box_.setFont(juce::FontOptions{13.0f});
    addAndMakeVisible(last_render_box_);
    addAndMakeVisible(overview_);

    setControlsEnabled(false);
    applyColours();
}

void SlotPropertiesPanel::lookAndFeelChanged() {
    applyColours();
}

// The colours set on this panel's widgets; buttons, sliders and menus take
// the look and feel's scheme.
void SlotPropertiesPanel::applyColours() {
    const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
    name_label_.setColour(juce::Label::textColourId, p.text);
    for (juce::Label* l : captions_) l->setColour(juce::Label::textColourId, p.text);
    for (juce::Label* l : sub_captions_) l->setColour(juce::Label::textColourId, p.text_dim);
    for (juce::Label* l : {&signal_value_, &ir_value_}) {
        l->setColour(juce::Label::backgroundColourId, p.field);
        l->setColour(juce::Label::outlineColourId, p.outline);
    }
    iceberg::juce_app::style_primary(render_btn_);
    syncOwnFiles();   // the two values' text colour
    last_render_box_.setColour(juce::TextEditor::backgroundColourId, p.field);
    last_render_box_.setColour(juce::TextEditor::outlineColourId, p.outline);
    last_render_box_.setColour(juce::TextEditor::textColourId, p.text_dim);
    // A TextEditor keeps the colour its text was set with; set it again.
    last_render_box_.applyColourToAllText(p.text_dim);
    repaint();
}

void SlotPropertiesPanel::paint(juce::Graphics& g) {
    g.fillAll(iceberg::juce_app::theme().window);
    for (const auto& card : {card_own_, card_source_, card_files_, card_render_}) {
        iceberg::juce_app::paint_card(g, card);
    }
}

void SlotPropertiesPanel::resized() {
    using iceberg::juce_app::kCardGap;
    using iceberg::juce_app::kCardPadding;
    auto area = getLocalBounds().reduced(16, 12);

    // The stimulus's name, and on the right what to do with it.
    {
        auto row = area.removeFromTop(32);
        for (auto* b : {&play_traj_btn_, &render_traj_btn_}) {
            if (!b->isVisible()) continue;
            b->setBounds(row.removeFromRight(130));
            row.removeFromRight(8);
        }
        play_btn_.setBounds(row.removeFromRight(100));
        row.removeFromRight(8);
        render_btn_.setBounds(row.removeFromRight(100));
        row.removeFromRight(12);
        name_label_.setBounds(row);
    }
    area.removeFromTop(kCardGap);

    // What this stimulus plays: its signal, and its impulse response with
    // that file's format.
    constexpr int kCaption = 76;
    card_own_ = area.removeFromTop(26 + 6 + 26 + 2 * kCardPadding);
    {
        auto inner = card_own_.reduced(kCardPadding);
        auto row = inner.removeFromTop(26);
        signal_caption_.setBounds(row.removeFromLeft(kCaption));
        signal_value_.setBounds(row);
        inner.removeFromTop(6);
        row = inner.removeFromTop(26);
        ir_caption_.setBounds(row.removeFromLeft(kCaption));
        format_menu_.setBounds(row.removeFromRight(100));
        row.removeFromRight(6);
        format_caption_.setBounds(row.removeFromRight(70));
        row.removeFromRight(6);
        ir_value_.setBounds(row);
    }
    area.removeFromTop(kCardGap);

    // The last render keeps the bottom; the files' card a fixed height
    // above it; the source's card takes what is left, so a taller window
    // gives the pad the room.
    constexpr int kRenderCard = 118;
    constexpr int kFilesCard = 176;
    card_render_ = area.removeFromBottom(kRenderCard);
    area.removeFromBottom(kCardGap);
    card_files_ = area.removeFromBottom(kFilesCard);
    area.removeFromBottom(kCardGap);
    card_source_ = area;

    // The pad on the left (square), with angle, level, the path and the
    // advanced options beside it.
    {
        auto inner = card_source_.reduced(kCardPadding);
        const int pad_size = juce::jlimit(120, 380, inner.getHeight());
        pad_.setBounds(inner.removeFromLeft(pad_size).removeFromTop(pad_size));
        inner.removeFromLeft(16);
        auto col = inner.removeFromTop(210);
        col.setWidth(std::min(col.getWidth(), 620));
        auto slider_row = col.removeFromTop(28);
        angle_caption_.setBounds(slider_row.removeFromLeft(110));
        angle_slider_ .setBounds(slider_row);
        col.removeFromTop(6);
        slider_row = col.removeFromTop(28);
        level_caption_.setBounds(slider_row.removeFromLeft(110));
        level_slider_ .setBounds(slider_row);
        col.removeFromTop(12);
        {
            auto r = col.removeFromTop(26);
            movement_btn_.setBounds(r.removeFromRight(140));
            r.removeFromRight(8);
            movement_label_.setBounds(r);
        }
        col.removeFromTop(14);
        {
            auto r = col.removeFromTop(24);
            advanced_btn_.setBounds(r.removeFromLeft(100));
            clear_btn_.setBounds(r.removeFromRight(110));
        }
        col.removeFromTop(6);
        dser_caption_.setBounds(col.removeFromTop(18));
        {
            auto r = col.removeFromTop(24);
            dser_menu_.setBounds(r.removeFromLeft(160));
            r.removeFromLeft(6);
            dser_value_.setBounds(r.removeFromLeft(100));
            r.removeFromLeft(12);
            anechoic_toggle_.setBounds(r);
        }
    }

    // The experiment's signals and room impulse responses, side by side;
    // under them what to do with the two picks.
    {
        auto inner = card_files_.reduced(kCardPadding);
        auto buttons = inner.removeFromBottom(28);
        new_btn_.setBounds(buttons.removeFromRight(120));
        buttons.removeFromRight(8);
        assign_btn_.setBounds(buttons.removeFromRight(190));
        buttons.removeFromRight(10);
        files_title_.setBounds(buttons.removeFromLeft(130));
        files_hint_.setBounds(buttons);
        inner.removeFromBottom(8);
        const int half = (inner.getWidth() - 16) / 2;
        signal_list_.setBounds(inner.removeFromLeft(half));
        inner.removeFromLeft(16);
        ir_list_.setBounds(inner);
    }

    // The render's channels on the left, what it reported on the right.
    {
        auto inner = card_render_.reduced(kCardPadding);
        last_render_caption_.setBounds(inner.removeFromTop(18));
        inner.removeFromTop(4);
        last_render_box_.setBounds(inner.removeFromRight(inner.getWidth() * 2 / 5));
        inner.removeFromRight(10);
        overview_.setBounds(inner);
    }
}

// The advanced row: on when asked for, and whenever the bound slot holds
// an option that is not the default.
void SlotPropertiesPanel::showAdvanced(bool on) {
    using Kind = iceberg::rendering::DserFactor::Kind;
    const bool changed = current_slot_ != nullptr &&
                         (current_slot_->dser_factor.kind != Kind::Unity ||
                          current_slot_->anechoic_special_case);
    const bool show = on || changed;
    advanced_btn_.setToggleState(show, juce::dontSendNotification);
    for (juce::Component* c : std::initializer_list<juce::Component*>{
             &dser_caption_, &dser_menu_, &dser_value_, &anechoic_toggle_, &clear_btn_}) {
        c->setVisible(show);
    }
}

void SlotPropertiesPanel::setSlot(iceberg::experiment::Slot* slot) {
    current_slot_ = slot;
    setControlsEnabled(slot != nullptr);
    syncFromSlot();
    refreshFromSlot();
}

void SlotPropertiesPanel::refreshFromSlot() {
    // The movement pair takes room in the top row only while there is a
    // path to render.
    const bool has_path = current_slot_ != nullptr && !current_slot_->trajectory.empty();
    if (render_traj_btn_.isVisible() != has_path) {
        render_traj_btn_.setVisible(has_path);
        play_traj_btn_.setVisible(has_path);
        resized();
    }
    if (!current_slot_) {
        name_label_.setText("No stimulus selected", juce::dontSendNotification);
        overview_.setSignal(nullptr, "Add a stimulus to start.");
        last_render_caption_.setText("Last render", juce::dontSendNotification);
        render_btn_.setEnabled(false);
        clear_btn_.setEnabled(false);
        play_btn_ .setEnabled(false);
        render_traj_btn_.setEnabled(false);
        play_traj_btn_.setEnabled(false);
        last_render_box_.setText("", false);
        return;
    }
    name_label_.setText(fromLib(current_slot_->name), juce::dontSendNotification);
    const bool has_buf = current_slot_->is_rendered ||
                         current_slot_->output_buffer != nullptr;
    clear_btn_.setEnabled(has_buf);
    const bool has_files =
        !current_slot_->ir_path.empty() && !current_slot_->signal_path.empty();
    render_btn_.setEnabled(has_files);
    overview_.setSignal(current_slot_->output_buffer,
                        !has_files ? "Give this stimulus a signal and a room impulse response, "
                                     "then press Render."
                        : current_slot_->error_message ? "The render failed."
                                                       : "Not rendered yet: press Render.");
    const juce::String peak = overview_.peakText();
    last_render_caption_.setText(peak.isEmpty() ? juce::String("Last render")
                                                : "Last render  (" + peak + ")",
                                 juce::dontSendNotification);
    play_btn_ .setEnabled(live_mode_ ? has_files
                                     : current_slot_->is_rendered &&
                                           current_slot_->output_buffer != nullptr);
    render_traj_btn_.setEnabled(has_files && !current_slot_->trajectory.empty());
    play_traj_btn_.setEnabled(current_slot_->trajectory_buffer != nullptr &&
                              current_slot_->trajectory_key ==
                                  iceberg::experiment::trajectory_key(*current_slot_));

    // What iceberg() reported (MATLAB's warnings: resampling,
    // format conversion, order reduction, a suspect direct sound), or
    // why the render failed.
    juce::String text;
    if (current_slot_->error_message) {
        text = "Error: " + fromLib(*current_slot_->error_message);
    } else if (current_slot_->is_rendered) {
        if (current_slot_->render_notices.empty()) {
            text = "No notices.";
        }
        for (const auto& n : current_slot_->render_notices) {
            text += "- " + fromLib(n.message) + "\n";
        }
    }
    last_render_box_.setText(text.trimEnd(), false);
}

void SlotPropertiesPanel::setLiveMode(bool on) {
    live_mode_ = on;
    play_btn_.setButtonText(on ? "Listen live" : "Listen");
    refreshFromSlot();
}

void SlotPropertiesPanel::syncFromSlot() {
    if (!current_slot_) {
        angle_slider_.setValue(0.0, juce::dontSendNotification);
        level_slider_.setValue(80.0, juce::dontSendNotification);
        pad_.setAngle(0.0);
        pad_.setLayout({0.0, 90.0, 180.0, 270.0}, {0, 1, 2, 3});
        pad_.setClockwise(false);
        format_menu_    .setSelectedId(kFuMa, juce::dontSendNotification);
        dser_menu_      .setSelectedId(kUnity, juce::dontSendNotification);
        dser_value_.setValue(1.0, juce::dontSendNotification);
        anechoic_toggle_.setToggleState(false, juce::dontSendNotification);
        pad_.setTrajectory({});
        syncMovement();
        signal_list_.setInUse({});
        ir_list_.setInUse({});
        syncOwnFiles();
        updateAssign();
        showAdvanced(false);
        return;
    }

    angle_slider_.setValue(current_slot_->source_angle_deg,
                           juce::dontSendNotification);

    // The level's unit follows the room's "Use full scale", which the
    // bound slot carries (LevelRange.h).
    const bool full_scale = current_slot_->use_full_scale;
    if (full_scale) {
        level_slider_.setRange(kFsMin, kFsMax, 0.1);
        level_slider_.setTextValueSuffix(kFsSuffix);
    } else {
        level_slider_.setRange(kSplMin, kSplMax, 0.1);
        level_slider_.setTextValueSuffix(kSplSuffix);
    }
    level_slider_.setValue(current_slot_->level_db,
                           juce::dontSendNotification);
    pad_.setAngle(current_slot_->source_angle_deg);

    syncOptions();
    syncLayout();
    pad_.setTrajectory(current_slot_->trajectory);
    syncMovement();

    // The lists start on the bound slot's own files.
    signal_list_.setInUse(fromLib(current_slot_->signal_path));
    ir_list_.setInUse(fromLib(current_slot_->ir_path));
    syncOwnFiles();
    setPicks(fromLib(current_slot_->signal_path), fromLib(current_slot_->ir_path));
}

void SlotPropertiesPanel::setFiles(std::vector<FilePickList::Item> signals,
                                   std::vector<FilePickList::Item> irs) {
    signal_items_ = signals;
    ir_items_ = irs;
    signal_list_.setItems(std::move(signals));
    ir_list_.setItems(std::move(irs));
    syncOwnFiles();
}

// The two lines that say what the bound stimulus plays: the file's name and
// its details, or what to do while it has none.
void SlotPropertiesPanel::syncOwnFiles() {
    const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
    auto show = [&p](juce::Label& label, const juce::String& path,
                     const std::vector<FilePickList::Item>& items, const char* none) {
        if (path.isEmpty()) {
            label.setText(none, juce::dontSendNotification);
            label.setColour(juce::Label::textColourId, p.text_dim);
            label.setTooltip({});
            return;
        }
        juce::String detail;
        for (const auto& item : items) {
            if (item.path == path) detail = item.detail;
        }
        label.setText(juce::File(path).getFileName() +
                          (detail.isEmpty() ? juce::String() : "     " + detail),
                      juce::dontSendNotification);
        label.setColour(juce::Label::textColourId, p.text);
        label.setTooltip(path);
    };
    const juce::String signal = current_slot_ ? fromLib(current_slot_->signal_path) : juce::String();
    const juce::String ir = current_slot_ ? fromLib(current_slot_->ir_path) : juce::String();
    show(signal_value_, signal, signal_items_,
         current_slot_ ? "None yet: pick one under Experiment files and press Assign" : "");
    show(ir_value_, ir, ir_items_,
         current_slot_ ? "None yet: pick one under Experiment files and press Assign" : "");
}

void SlotPropertiesPanel::setPicks(const juce::String& signal_path, const juce::String& ir_path) {
    signal_list_.setPick(signal_path);
    ir_list_.setPick(ir_path);
    updateAssign();
}

// Assign has something to do when a pick differs from what the bound slot has.
void SlotPropertiesPanel::updateAssign() {
    assign_btn_.setEnabled(
        current_slot_ != nullptr &&
        (signal_list_.getPick() != fromLib(current_slot_->signal_path) ||
         ir_list_.getPick() != fromLib(current_slot_->ir_path)));
}

void SlotPropertiesPanel::syncLayout() {
    if (!current_slot_) return;
    // The pad draws the layout the render uses (slot_layout), so the
    // highlighted pair is the pair that plays.
    try {
        const auto cfg = iceberg::experiment::slot_layout(*current_slot_);
        std::vector<double> ring(static_cast<size_t>(cfg.ls_array.size()));
        for (size_t i = 0; i < ring.size(); ++i) {
            ring[i] = static_cast<double>(cfg.ls_array(static_cast<Eigen::Index>(i)));
        }
        std::vector<int> active(static_cast<size_t>(cfg.active_ls_numbers.size()));
        for (size_t i = 0; i < active.size(); ++i) {
            // matlab: activeLSNumbers(i)  ->  c++: active_ls_numbers(i) - 1
            active[i] = cfg.active_ls_numbers(static_cast<Eigen::Index>(i)) - 1;
        }
        ring_ = std::move(ring);
        active_ = std::move(active);
    } catch (...) {
        ring_.clear();   // the pad says the layout is unreadable
        active_.clear();
    }
    pad_.setLayout(ring_, active_);
    clockwise_ = current_slot_->azimuth_convention ==
                 iceberg::rendering::AzimuthConvention::Clockwise;
    pad_.setClockwise(clockwise_);
}

void SlotPropertiesPanel::syncOptions() {
    if (!current_slot_) return;
    using iceberg::rendering::AmbisonicFormat;
    using Kind = iceberg::rendering::DserFactor::Kind;
    const auto& s = *current_slot_;
    format_menu_.setSelectedId(
        s.ambisonic_format == AmbisonicFormat::AmbiX ? kAmbiX
        : s.ambisonic_format == AmbisonicFormat::N3D ? kN3D : kFuMa,
        juce::dontSendNotification);
    dser_menu_.setSelectedId(
        s.dser_factor.kind == Kind::Thesis    ? kThesis
        : s.dser_factor.kind == Kind::Numeric ? kScale : kUnity,
        juce::dontSendNotification);
    dser_value_.setValue(s.dser_factor.value, juce::dontSendNotification);
    dser_value_.setEnabled(s.dser_factor.kind == Kind::Numeric);
    anechoic_toggle_.setToggleState(s.anechoic_special_case,
                                    juce::dontSendNotification);
    // A slot with a changed option opens the row; one at the defaults
    // leaves it as the user had it.
    showAdvanced(advanced_btn_.getToggleState());
}

void SlotPropertiesPanel::markEdited() {
    current_slot_->is_stale = true;
    if (onSlotEdited) onSlotEdited();
}

void SlotPropertiesPanel::writeAngle() {
    if (!current_slot_) return;
    current_slot_->source_angle_deg = angle_slider_.getValue();
    pad_.setAngle(current_slot_->source_angle_deg);
    markEdited();
}

void SlotPropertiesPanel::writeLevel() {
    if (!current_slot_) return;
    current_slot_->level_db = level_slider_.getValue();
    markEdited();
}

void SlotPropertiesPanel::writeOptions() {
    if (!current_slot_) return;
    using iceberg::rendering::AmbisonicFormat;
    using Kind = iceberg::rendering::DserFactor::Kind;
    auto& s = *current_slot_;
    const int format = format_menu_.getSelectedId();
    s.ambisonic_format = format == kAmbiX ? AmbisonicFormat::AmbiX
                       : format == kN3D   ? AmbisonicFormat::N3D
                                          : AmbisonicFormat::FuMa;
    const int dser = dser_menu_.getSelectedId();
    s.dser_factor.kind = dser == kThesis ? Kind::Thesis
                       : dser == kScale  ? Kind::Numeric
                                         : Kind::Unity;
    s.dser_factor.value = dser_value_.getValue();
    dser_value_.setEnabled(s.dser_factor.kind == Kind::Numeric);
    s.anechoic_special_case = anechoic_toggle_.getToggleState();
    markEdited();
}

// A new path from the movement editor: the pad's drawing, the line and the
// slot. Leaves the static render alone (no markEdited).
void SlotPropertiesPanel::takeTrajectory(std::vector<iceberg::rendering::TrajectoryPoint> points) {
    if (!current_slot_) return;
    pad_.setTrajectory(points);
    current_slot_->trajectory = std::move(points);
    syncMovement();
    if (onSlotEdited) onSlotEdited();
}

void SlotPropertiesPanel::syncMovement() {
    if (!current_slot_ || current_slot_->trajectory.empty()) {
        movement_label_.setText("The source stays at this angle.", juce::dontSendNotification);
        return;
    }
    const auto& path = current_slot_->trajectory;
    movement_label_.setText(
        "Moves: " + juce::String(static_cast<int>(path.size())) + " points, " +
            juce::String(path.back().time_s, 1) + " s  (" +
            fromLib(iceberg::rendering::format_trajectory(path)) + ")",
        juce::dontSendNotification);
}

// The editor works on a copy and hands back every valid path; the call-out
// box owns it and closes on a click outside, so the bound slot cannot
// change under it.
void SlotPropertiesPanel::openMovementEditor() {
    if (!current_slot_) return;
    auto editor = std::make_unique<MovementEditor>(
        current_slot_->trajectory, current_slot_->source_angle_deg, ring_, active_, clockwise_);
    juce::Component::SafePointer<SlotPropertiesPanel> safe(this);
    editor->onChanged = [safe](const MovementEditor::Points& points) {
        if (safe != nullptr) safe->takeTrajectory(points);
    };
    juce::CallOutBox::launchAsynchronously(std::move(editor), movement_btn_.getScreenBounds(),
                                           nullptr);
}

void SlotPropertiesPanel::followAngle(double angle_deg) {
    following_ = true;
    pad_.setAngle(angle_deg - 360.0 * std::floor(angle_deg / 360.0));
}

void SlotPropertiesPanel::stopFollowing() {
    if (!following_) return;
    following_ = false;
    pad_.setAngle(current_slot_ ? current_slot_->source_angle_deg : 0.0);
}

void SlotPropertiesPanel::setControlsEnabled(bool on) {
    angle_slider_.setEnabled(on);
    level_slider_.setEnabled(on);
    format_menu_.setEnabled(on);
    dser_menu_.setEnabled(on);
    dser_value_.setEnabled(on);
    anechoic_toggle_.setEnabled(on);
    movement_btn_.setEnabled(on);
    pad_.setEnabled(on);
    render_btn_.setEnabled(false);  // refreshFromSlot will enable when applicable
    clear_btn_ .setEnabled(false);  // refreshFromSlot will enable when applicable
    play_btn_  .setEnabled(false);  // refreshFromSlot will enable when applicable
    // syncOptions narrows the dser scale to what the bound slot allows.
}
