#include "MovementEditor.h"

#include "Theme.h"

#include <cmath>

namespace {
juce::String fromLib(const std::string& s) {
    return juce::String::fromUTF8(s.c_str());
}
}  // namespace

// One point: its time and its angle, each a field to type in (the number as
// it is, no rounding to a step), and Remove.
class MovementEditor::Row : public juce::Component {
public:
    Row() {
        const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
        for (auto* l : {&time_, &angle_}) {
            l->setEditable(true);
            l->setFont(juce::FontOptions{13.0f});
            l->setJustificationType(juce::Justification::centredRight);
            l->setColour(juce::Label::textColourId, p.text);
            l->setColour(juce::Label::backgroundColourId, p.field);
            l->setColour(juce::Label::outlineColourId, p.outline);
            addAndMakeVisible(*l);
        }
        time_.setTooltip("When the source is at this point, in seconds. Click to type.");
        angle_.setTooltip("Where the source is then, in degrees. Not wrapped: from 0 to 270 "
                          "it passes 90 and 180, from 0 to -90 it goes the other way. Click "
                          "to type.");
        remove_.setTooltip("Removes this point.");
        addAndMakeVisible(remove_);
    }
    void resized() override {
        auto r = getLocalBounds().reduced(6, 3);
        remove_.setBounds(r.removeFromRight(70));
        r.removeFromRight(10);
        time_.setBounds(r.removeFromLeft(r.getWidth() / 2 - 5));
        r.removeFromLeft(10);
        angle_.setBounds(r);
    }
    void set(double time_s, double angle_deg) {
        time_.setText(juce::String(time_s) + " s", juce::dontSendNotification);
        angle_.setText(juce::String(angle_deg) + " deg", juce::dontSendNotification);
    }
    juce::Label time_, angle_;
    juce::TextButton remove_ {"Remove"};
};

MovementEditor::MovementEditor(Points points, double angle_deg, std::vector<double> ring,
                               std::vector<int> active, bool clockwise)
    : points_(std::move(points)), angle_deg_(angle_deg) {
    pad_.setLayout(std::move(ring), std::move(active));
    pad_.setClockwise(clockwise);
    pad_.setAngle(angle_deg_);
    pad_.on_angle_changed = [this](double a) { angle_deg_ = a; };
    addAndMakeVisible(pad_);

    for (auto* l : {&pad_hint_, &move_caption_, &hold_caption_, &text_caption_}) {
        l->setFont(juce::FontOptions{12.0f});
        addAndMakeVisible(*l);
    }
    points_caption_.setFont(juce::FontOptions{13.0f, juce::Font::bold});
    addAndMakeVisible(points_caption_);
    message_.setFont(juce::FontOptions{12.0f});
    addAndMakeVisible(message_);

    list_.setRowHeight(30);
    list_.setOutlineThickness(1);
    addAndMakeVisible(list_);

    for (auto* s : {&move_, &hold_}) {
        s->setSliderStyle(juce::Slider::IncDecButtons);
        s->setIncDecButtonsMode(juce::Slider::incDecButtonsNotDraggable);
        s->setTextBoxStyle(juce::Slider::TextBoxLeft, false, 46, 22);
        addAndMakeVisible(*s);
    }
    move_.setRange(0.05, 60.0, 0.05);
    move_.setValue(1.0, juce::dontSendNotification);
    hold_.setRange(0.0, 60.0, 0.05);
    hold_.setValue(1.0, juce::dontSendNotification);
    move_.setTooltip("How long the source takes to get from the last point to the new one. It "
                     "goes the short way round; for the long way, edit the angle or the text.");
    hold_.setTooltip("How long the source stays at the new point (0: it moves on at once).");
    add_btn_.setTooltip("Adds the pad's position to the end of the path: the first point at "
                        "time 0, each next one after Move, staying for Hold.");
    add_btn_.onClick = [this] {
        try {
            take(iceberg::rendering::append_trajectory_point(points_, angle_deg_, move_.getValue(),
                                                             hold_.getValue()));
        } catch (const std::exception& e) {
            fail(fromLib(e.what()));
        }
    };
    clear_btn_.setTooltip("Removes every point: the source stays at its fixed angle.");
    clear_btn_.onClick = [this] { take({}); };
    addAndMakeVisible(add_btn_);
    addAndMakeVisible(clear_btn_);

    text_.setFont(juce::FontOptions{13.0f});
    text_.setTooltip("The same path as time:angle pairs, in seconds and degrees. Angles are "
                     "taken as written: 0:0, 3:270 turns counter-clockwise through 90 and 180; "
                     "0:0, 3:-90 goes the short way; 0:0, 4:720 goes twice round. Press Enter "
                     "to take it.");
    text_.onReturnKey = [this] {
        try {
            take(iceberg::rendering::parse_trajectory(text_.getText().toStdString()));
        } catch (const std::exception& e) {
            fail(fromLib(e.what()));
        }
    };
    addAndMakeVisible(text_);

    done_btn_.onClick = [this] {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    };
    addAndMakeVisible(done_btn_);

    const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
    for (auto* l : {&pad_hint_, &move_caption_, &hold_caption_, &text_caption_}) {
        l->setColour(juce::Label::textColourId, p.text_dim);
    }
    points_caption_.setColour(juce::Label::textColourId, p.text);
    list_.setColour(juce::ListBox::backgroundColourId, p.field);
    list_.setColour(juce::ListBox::outlineColourId, p.outline);
    text_.setColour(juce::TextEditor::backgroundColourId, p.field);
    text_.setColour(juce::TextEditor::textColourId, p.text);
    text_.setTextToShowWhenEmpty("e.g. 0:0, 2:90, 3:90, 5:-90", p.placeholder);

    setSize(800, 380);
    show();
}

void MovementEditor::paint(juce::Graphics& g) {
    g.fillAll(iceberg::juce_app::theme().panel);
}

void MovementEditor::resized() {
    auto area = getLocalBounds().reduced(14);
    auto left = area.removeFromLeft(240);
    pad_.setBounds(left.removeFromTop(240));
    left.removeFromTop(4);
    pad_hint_.setBounds(left.removeFromTop(32));
    area.removeFromLeft(16);

    {
        auto bottom = area.removeFromBottom(28);
        done_btn_.setBounds(bottom.removeFromRight(80));
        bottom.removeFromRight(8);
        message_.setBounds(bottom);
    }
    area.removeFromBottom(8);
    {
        auto row = area.removeFromBottom(26);
        text_caption_.setBounds(row.removeFromLeft(130));
        text_.setBounds(row);
    }
    area.removeFromBottom(10);
    {
        auto row = area.removeFromBottom(26);
        move_caption_.setBounds(row.removeFromLeft(74));
        move_.setBounds(row.removeFromLeft(96));
        row.removeFromLeft(6);
        hold_caption_.setBounds(row.removeFromLeft(78));
        hold_.setBounds(row.removeFromLeft(96));
        clear_btn_.setBounds(row.removeFromRight(56));
        row.removeFromRight(6);
        add_btn_.setBounds(row.removeFromRight(juce::jmin(84, row.getWidth())));
    }
    area.removeFromBottom(8);
    points_caption_.setBounds(area.removeFromTop(20));
    area.removeFromTop(4);
    list_.setBounds(area);
}

int MovementEditor::getNumRows() {
    return static_cast<int>(points_.size());
}

juce::Component* MovementEditor::refreshComponentForRow(int row, bool /*selected*/,
                                                        juce::Component* existing) {
    auto* r = dynamic_cast<Row*>(existing);
    if (row < 0 || row >= static_cast<int>(points_.size())) {
        delete existing;
        return nullptr;
    }
    if (r == nullptr) {
        delete existing;
        r = new Row();
    }
    const auto index = static_cast<size_t>(row);
    r->set(points_[index].time_s, points_[index].angle_deg);
    // getDoubleValue reads the leading number and ignores the unit.
    r->time_.onTextChange = [this, r, index] {
        Points next = points_;
        if (index < next.size()) next[index].time_s = r->time_.getText().getDoubleValue();
        take(next);
    };
    r->angle_.onTextChange = [this, r, index] {
        Points next = points_;
        if (index < next.size()) next[index].angle_deg = r->angle_.getText().getDoubleValue();
        take(next);
    };
    r->remove_.onClick = [this, index] {
        Points next = points_;
        if (index < next.size()) next.erase(next.begin() + static_cast<std::ptrdiff_t>(index));
        // The list rebuilds its rows; not from inside this row's own click.
        juce::Component::SafePointer<MovementEditor> safe(this);
        juce::MessageManager::callAsync([safe, next] { if (safe != nullptr) safe->take(next); });
    };
    return r;
}

// A path is what parse_trajectory accepts (times from 0 that increase): the
// candidate goes through its text form, so the rounding is the file's too.
void MovementEditor::take(const Points& candidate) {
    try {
        points_ = iceberg::rendering::parse_trajectory(
            iceberg::rendering::format_trajectory(candidate));
    } catch (const std::exception& e) {
        fail(fromLib(e.what()));
        return;
    }
    message_.setText("", juce::dontSendNotification);
    show();
    if (onChanged) onChanged(points_);
}

void MovementEditor::fail(const juce::String& why) {
    message_.setColour(juce::Label::textColourId, iceberg::juce_app::theme().error);
    message_.setText("Not taken: " + why, juce::dontSendNotification);
    show();   // the rows go back to the path as it is
}

void MovementEditor::show() {
    list_.updateContent();
    pad_.setTrajectory(points_);
    text_.setText(fromLib(iceberg::rendering::format_trajectory(points_)), false);
}
