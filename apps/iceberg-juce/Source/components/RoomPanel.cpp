#include "RoomPanel.h"

#include "LevelRange.h"
#include "Theme.h"
#include "experiment/slot_config.h"

namespace {
// The 4 default loudspeakers. A channel menu's item id is the index here
// + 1 (ComboBox ids must be non-zero).
constexpr std::array<int, 4> kDefaultAngles = {0, 90, 180, 270};

int menuIdForAngle(int angle) {
    for (size_t i = 0; i < kDefaultAngles.size(); ++i) {
        if (kDefaultAngles[i] == angle) return static_cast<int>(i) + 1;
    }
    return 0;
}

enum ConventionId { kCounterClockwise = 1, kClockwise };

// Library strings (paths) are UTF-8.
juce::String fromLib(const std::string& s) {
    return juce::String::fromUTF8(s.c_str());
}

bool sameRoom(const iceberg::experiment::Slot& a, const iceberg::experiment::Slot& b) {
    return a.default_ls_order == b.default_ls_order && a.layout_path == b.layout_path &&
           a.cal_path == b.cal_path && a.use_full_scale == b.use_full_scale &&
           a.azimuth_convention == b.azimuth_convention;
}
}  // namespace

RoomPanel::RoomPanel() {
    title_.setFont(juce::FontOptions{20.0f, juce::Font::bold});
    intro_.setFont(juce::FontOptions{13.0f});
    mixed_note_.setFont(juce::FontOptions{13.0f});
    addAndMakeVisible(title_);
    addAndMakeVisible(intro_);
    addChildComponent(mixed_note_);
    addChildComponent(apply_all_btn_);
    apply_all_btn_.setTooltip("Copies the room shown here (the first stimulus's) to every "
                              "stimulus. The ones it changes need a new render.");
    apply_all_btn_.onClick = [this] { applyToAll(); };

    for (auto* l : {&device_caption_, &layout_caption_, &cal_caption_, &convention_caption_}) {
        l->setFont(juce::FontOptions{14.0f, juce::Font::bold});
        captions_.push_back(l);
        addAndMakeVisible(*l);
    }
    layout_file_caption_.setFont(juce::FontOptions{13.0f});
    sub_captions_.push_back(&layout_file_caption_);
    addAndMakeVisible(layout_file_caption_);
    sub_captions_.push_back(&intro_);
    device_note_.setFont(juce::FontOptions{13.0f});
    device_note_.setMinimumHorizontalScale(0.7f);
    addChildComponent(device_note_);
    for (auto* l : {&device_label_, &layout_path_label_, &cal_path_label_}) {
        l->setFont(juce::FontOptions{13.0f});
        l->setMinimumHorizontalScale(0.5f);
        l->setBorderSize(juce::BorderSize<int>(2, 8, 2, 8));
        path_labels_.push_back(l);
        addAndMakeVisible(*l);
    }

    device_btn_.setTooltip("The output device, its channels, sample rate and buffer size.");
    device_btn_.onClick = [this] { if (onAudioSettings) onAudioSettings(); };
    addAndMakeVisible(device_btn_);

    for (size_t c = 0; c < channel_menus_.size(); ++c) {
        auto& label = channel_labels_[c];
        label.setText("ch " + juce::String(static_cast<int>(c) + 1),
                      juce::dontSendNotification);
        label.setFont(juce::FontOptions{13.0f});
        label.setJustificationType(juce::Justification::centredRight);
        sub_captions_.push_back(&label);
        addAndMakeVisible(label);

        auto& menu = channel_menus_[c];
        for (size_t i = 0; i < kDefaultAngles.size(); ++i) {
            menu.addItem(juce::String(kDefaultAngles[i]) + " deg", static_cast<int>(i) + 1);
        }
        const int channel = static_cast<int>(c);
        menu.onChange = [this, channel] { writeChannelAngle(channel); };
        addAndMakeVisible(menu);
    }
    layout_browse_.onClick = [this] { if (onBrowseLayout) onBrowseLayout(); };
    layout_clear_.onClick = [this] { clearLayoutFile(); };
    addAndMakeVisible(layout_browse_);
    addAndMakeVisible(layout_clear_);

    full_scale_toggle_.setTooltip(
        "On: no calibration, a stimulus's level is in dBFS. Off: the calibration file "
        "below, and the level is in dB SPL at the listening position. Switching resets "
        "every stimulus's level to the new unit's default.");
    full_scale_toggle_.onClick = [this] { writeFullScale(); };
    addAndMakeVisible(full_scale_toggle_);
    cal_browse_.onClick = [this] { if (onBrowseCalibration) onBrowseCalibration(); };
    addAndMakeVisible(cal_browse_);
    measure_btn_.setTooltip("Opens the room calibration: it measures the microphone, each "
                            "loudspeaker's response and level, and writes a calibration file.");
    measure_btn_.onClick = [this] { if (onCalibrateRoom) onCalibrateRoom(); };
    addAndMakeVisible(measure_btn_);

    convention_menu_.addItem("Counter-clockwise (90 left)", kCounterClockwise);
    convention_menu_.addItem("Clockwise (90 right)", kClockwise);
    convention_menu_.onChange = [this] { writeConvention(); };
    addAndMakeVisible(convention_menu_);

    pad_.setSourceVisible(false);
    pad_.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(pad_);
    test_btn_.setTooltip("Plays a short burst of noise on each loudspeaker in turn, by output "
                         "channel, and lights the one playing: it should come from where the "
                         "drawing shows it. Quiet (-30 dBFS), on the loudspeakers themselves, "
                         "whatever the output is set to.");
    test_btn_.onClick = [this] { if (onTestLoudspeakers) onTestLoudspeakers(); };
    addAndMakeVisible(test_btn_);

    applyColours();
    refresh();
}

void RoomPanel::lookAndFeelChanged() {
    applyColours();
}

void RoomPanel::applyColours() {
    const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
    title_.setColour(juce::Label::textColourId, p.text);
    mixed_note_.setColour(juce::Label::textColourId, p.warn_text);
    device_note_.setColour(juce::Label::textColourId, p.error);
    for (juce::Label* l : captions_) l->setColour(juce::Label::textColourId, p.text);
    for (juce::Label* l : sub_captions_) l->setColour(juce::Label::textColourId, p.text_dim);
    for (juce::Label* l : path_labels_) {
        l->setColour(juce::Label::textColourId, p.text_dim);
        l->setColour(juce::Label::backgroundColourId, p.field);
        l->setColour(juce::Label::outlineColourId, p.outline);
    }
    repaint();
}

void RoomPanel::paint(juce::Graphics& g) {
    g.fillAll(iceberg::juce_app::theme().window);
    for (const auto& card : {card_device_, card_layout_, card_cal_, card_angles_, card_pad_}) {
        iceberg::juce_app::paint_card(g, card);
    }
}

void RoomPanel::resized() {
    using iceberg::juce_app::kCardGap;
    using iceberg::juce_app::kCardPadding;
    auto area = getLocalBounds().reduced(20, 14);
    title_.setBounds(area.removeFromTop(28));
    intro_.setBounds(area.removeFromTop(20));
    area.removeFromTop(10);
    if (mixed_note_.isVisible()) {
        auto row = area.removeFromTop(28);
        apply_all_btn_.setBounds(row.removeFromRight(170));
        row.removeFromRight(8);
        mixed_note_.setBounds(row);
        area.removeFromTop(10);
    }

    // The settings in a column of cards on the left; the drawing of the
    // loudspeakers takes the rest of the page.
    auto left = area.removeFromLeft(juce::jlimit(520, 620, area.getWidth() * 11 / 20));
    area.removeFromLeft(kCardGap);

    const bool note = device_note_.isVisible();
    card_device_ = left.removeFromTop(20 + 28 + (note ? 22 : 0) + 2 * kCardPadding);
    {
        auto inner = card_device_.reduced(kCardPadding);
        device_caption_.setBounds(inner.removeFromTop(20));
        auto row = inner.removeFromTop(28);
        device_btn_.setBounds(row.removeFromRight(90));
        row.removeFromRight(8);
        device_label_.setBounds(row);
        if (note) device_note_.setBounds(inner.removeFromTop(22));
    }
    left.removeFromTop(kCardGap);

    card_layout_ = left.removeFromTop(20 + 4 + 26 + 8 + 26 + 2 * kCardPadding);
    {
        auto inner = card_layout_.reduced(kCardPadding);
        layout_caption_.setBounds(inner.removeFromTop(20));
        inner.removeFromTop(4);
        auto row = inner.removeFromTop(26);
        const int each = row.getWidth() / static_cast<int>(channel_menus_.size());
        for (size_t c = 0; c < channel_menus_.size(); ++c) {
            auto cell = row.removeFromLeft(each);
            channel_labels_[c].setBounds(cell.removeFromLeft(34));
            cell.removeFromLeft(4);
            channel_menus_[c].setBounds(cell.removeFromLeft(std::min(cell.getWidth() - 8, 100)));
        }
        inner.removeFromTop(8);
        row = inner.removeFromTop(26);
        layout_file_caption_.setBounds(row.removeFromLeft(150));
        layout_browse_.setBounds(row.removeFromRight(80));
        row.removeFromRight(8);
        layout_clear_.setBounds(row.removeFromRight(60));
        row.removeFromRight(8);
        layout_path_label_.setBounds(row);
    }
    left.removeFromTop(kCardGap);

    card_cal_ = left.removeFromTop(20 + 26 + 28 + 8 + 28 + 2 * kCardPadding);
    {
        auto inner = card_cal_.reduced(kCardPadding);
        cal_caption_.setBounds(inner.removeFromTop(20));
        full_scale_toggle_.setBounds(inner.removeFromTop(26));
        auto row = inner.removeFromTop(28);
        cal_browse_.setBounds(row.removeFromRight(80));
        row.removeFromRight(8);
        cal_path_label_.setBounds(row);
        inner.removeFromTop(8);
        measure_btn_.setBounds(inner.removeFromTop(28).removeFromLeft(270));
    }
    left.removeFromTop(kCardGap);

    card_angles_ = left.removeFromTop(20 + 4 + 26 + 2 * kCardPadding);
    {
        auto inner = card_angles_.reduced(kCardPadding);
        convention_caption_.setBounds(inner.removeFromTop(20));
        inner.removeFromTop(4);
        convention_menu_.setBounds(inner.removeFromTop(26).removeFromLeft(270));
    }

    // The drawing: as large a square as the card holds, the test under it.
    card_pad_ = area;
    {
        auto inner = card_pad_.reduced(kCardPadding);
        auto test_row = inner.removeFromBottom(30);
        inner.removeFromBottom(8);
        const int size = juce::jlimit(160, 560, std::min(inner.getWidth(), inner.getHeight()));
        pad_.setBounds(inner.withSizeKeepingCentre(size, size));
        test_btn_.setBounds(test_row.withSizeKeepingCentre(std::min(test_row.getWidth(), 260), 30));
    }
}

void RoomPanel::setExperiment(iceberg::experiment::Experiment* exp) {
    experiment_ = exp;
    refresh();
}

void RoomPanel::setTesting(int ring_index) {
    pad_.setHighlight(ring_index);
    const bool testing = ring_index >= 0;
    if (testing == testing_) return;
    testing_ = testing;
    test_btn_.setButtonText(testing ? "Stop the test" : "Test the loudspeakers");
}

void RoomPanel::setDeviceText(const juce::String& text) {
    device_label_.setText(text, juce::dontSendNotification);
}

void RoomPanel::setDeviceNote(const juce::String& text) {
    if (text == device_note_.getText() && device_note_.isVisible() == text.isNotEmpty()) return;
    device_note_.setText(text, juce::dontSendNotification);
    device_note_.setVisible(text.isNotEmpty());
    resized();
    repaint();
}

iceberg::experiment::Slot* RoomPanel::first() {
    return experiment_ && !experiment_->slots.empty() ? &experiment_->slots.front() : nullptr;
}

void RoomPanel::refresh() {
    const iceberg::experiment::Slot* s = first();
    const bool on = s != nullptr;
    const bool has_file = on && !s->layout_path.empty();
    const bool full_scale = !on || s->use_full_scale;

    for (size_t c = 0; c < channel_menus_.size(); ++c) {
        channel_menus_[c].setSelectedId(
            on ? menuIdForAngle(s->default_ls_order[c]) : static_cast<int>(c) + 1,
            juce::dontSendNotification);
        channel_menus_[c].setEnabled(on && !has_file);
    }
    layout_browse_.setEnabled(on);
    test_btn_.setEnabled(on);
    layout_clear_.setEnabled(has_file);
    layout_path_label_.setText(
        has_file ? juce::File(fromLib(s->layout_path)).getFileName()
                 : juce::String("(none: the 4 loudspeakers above)"),
        juce::dontSendNotification);

    full_scale_toggle_.setEnabled(on);
    full_scale_toggle_.setToggleState(full_scale, juce::dontSendNotification);
    cal_browse_.setEnabled(on && !full_scale);
    cal_path_label_.setText(
        full_scale ? juce::String("(full scale)")
        : s->cal_path ? juce::File(fromLib(*s->cal_path)).getFileName()
                      : juce::String("(no calibration selected)"),
        juce::dontSendNotification);

    const bool clockwise =
        on && s->azimuth_convention == iceberg::rendering::AzimuthConvention::Clockwise;
    convention_menu_.setEnabled(on);
    convention_menu_.setSelectedId(clockwise ? kClockwise : kCounterClockwise,
                                   juce::dontSendNotification);

    // The pad draws the layout the render uses (slot_layout).
    std::vector<double> ring = {0.0, 90.0, 180.0, 270.0};
    std::vector<int> active = {0, 1, 2, 3};
    if (on) {
        try {
            const auto cfg = iceberg::experiment::slot_layout(*s);
            ring.assign(static_cast<size_t>(cfg.ls_array.size()), 0.0);
            for (size_t i = 0; i < ring.size(); ++i) {
                ring[i] = static_cast<double>(cfg.ls_array(static_cast<Eigen::Index>(i)));
            }
            active.assign(static_cast<size_t>(cfg.active_ls_numbers.size()), 0);
            for (size_t i = 0; i < active.size(); ++i) {
                // matlab: activeLSNumbers(i)  ->  c++: active_ls_numbers(i) - 1
                active[i] = cfg.active_ls_numbers(static_cast<Eigen::Index>(i)) - 1;
            }
        } catch (...) {
            ring.clear();   // the pad says the layout is unreadable
            active.clear();
        }
    }
    pad_.setLayout(std::move(ring), std::move(active));
    pad_.setClockwise(clockwise);

    int differing = 0;
    if (on) {
        for (const auto& other : experiment_->slots) {
            if (!sameRoom(*s, other)) ++differing;
        }
    }
    if (differing > 0) {
        mixed_note_.setText(
            (differing == 1 ? juce::String("1 stimulus was")
                            : juce::String(differing) + " stimuli were") +
                " saved with another room. This is the first stimulus's; an edit here "
                "applies it to all.",
            juce::dontSendNotification);
    }
    if (mixed_note_.isVisible() != (differing > 0)) {
        mixed_note_.setVisible(differing > 0);
        apply_all_btn_.setVisible(differing > 0);
        resized();
    }
}

bool RoomPanel::copyRoom(const iceberg::experiment::Slot& from, iceberg::experiment::Slot& to) {
    if (sameRoom(from, to)) return false;
    if (to.use_full_scale != from.use_full_scale) {
        to.level_db = from.use_full_scale ? iceberg::juce_app::level::kFsDefault
                                          : iceberg::juce_app::level::kSplDefault;
    }
    to.default_ls_order = from.default_ls_order;
    to.layout_path = from.layout_path;
    to.cal_path = from.cal_path;
    to.use_full_scale = from.use_full_scale;
    to.azimuth_convention = from.azimuth_convention;
    return true;
}

void RoomPanel::applyToAll() {
    iceberg::experiment::Slot* s = first();
    if (!s) return;
    for (auto& other : experiment_->slots) {
        if (&other != s && copyRoom(*s, other)) other.is_stale = true;
    }
    refresh();
    if (onRoomEdited) onRoomEdited();
}

void RoomPanel::edited() {
    first()->is_stale = true;
    applyToAll();
}

// Picking an azimuth another channel holds swaps the two, so the order
// stays a permutation of 0/90/180/270 (what the loader and slot_layout
// accept).
void RoomPanel::writeChannelAngle(int channel) {
    iceberg::experiment::Slot* s = first();
    if (!s) return;
    const int id = channel_menus_[static_cast<size_t>(channel)].getSelectedId();
    if (id < 1 || id > static_cast<int>(kDefaultAngles.size())) return;
    const int angle = kDefaultAngles[static_cast<size_t>(id - 1)];
    auto& order = s->default_ls_order;
    const int previous = order[static_cast<size_t>(channel)];
    if (previous == angle) return;
    for (auto& a : order) {
        if (a == angle) a = previous;
    }
    order[static_cast<size_t>(channel)] = angle;
    edited();
}

void RoomPanel::clearLayoutFile() {
    iceberg::experiment::Slot* s = first();
    if (!s || s->layout_path.empty()) return;
    s->layout_path.clear();
    edited();
}

void RoomPanel::writeConvention() {
    iceberg::experiment::Slot* s = first();
    if (!s) return;
    s->azimuth_convention = convention_menu_.getSelectedId() == kClockwise
                                ? iceberg::rendering::AzimuthConvention::Clockwise
                                : iceberg::rendering::AzimuthConvention::CounterClockwise;
    edited();
}

void RoomPanel::writeFullScale() {
    iceberg::experiment::Slot* s = first();
    if (!s) return;
    const bool on = full_scale_toggle_.getToggleState();
    if (s->use_full_scale == on) return;
    s->use_full_scale = on;
    s->level_db = on ? iceberg::juce_app::level::kFsDefault
                     : iceberg::juce_app::level::kSplDefault;
    edited();
}
