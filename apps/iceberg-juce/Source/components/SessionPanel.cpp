#include "SessionPanel.h"

#include "Theme.h"

namespace {
constexpr double kDefaultPause = 1.0;
constexpr int kCheckRow = 44;
}  // namespace

SessionPanel::SessionPanel() {
    caption_.setFont(juce::FontOptions{12.0f, juce::Font::bold});
    name_.setFont(juce::FontOptions{36.0f, juce::Font::bold});
    name_.setMinimumHorizontalScale(0.5f);
    detail_.setFont(juce::FontOptions{15.0f});
    keys_.setFont(juce::FontOptions{13.0f});
    for (auto* l : {&caption_, &name_, &detail_, &keys_}) addAndMakeVisible(*l);
    for (auto* l : {&after_caption_, &ready_caption_}) {
        l->setFont(juce::FontOptions{14.0f, juce::Font::bold});
        addAndMakeVisible(*l);
    }

    play_btn_.onClick = [this] { if (onPlay) onPlay(); };
    stop_btn_.onClick = [this] { if (onStop) onStop(); };
    next_btn_.onClick = [this] { if (onNext) onNext(); };
    next_btn_.setTooltip("Plays the next stimulus, when the sequence waits for you.");
    for (auto* b : {&play_btn_, &stop_btn_, &next_btn_}) addAndMakeVisible(*b);

    for (auto* t : {&go_on_, &pause_, &wait_me_}) {
        t->setRadioGroupId(2);
        t->onClick = [this] { writeWait(); };
        addAndMakeVisible(*t);
    }
    pause_seconds_.setSliderStyle(juce::Slider::IncDecButtons);
    pause_seconds_.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 50, 22);
    pause_seconds_.setRange(0.1, 60.0, 0.1);
    pause_seconds_.setValue(kDefaultPause, juce::dontSendNotification);
    pause_seconds_.onValueChange = [this] { writeWait(); };
    addAndMakeVisible(pause_seconds_);

    setWait(true, 0.0);
    setNowPlaying("", "Nothing playing", "", -1.0);
    applyColours();
}

void SessionPanel::lookAndFeelChanged() {
    applyColours();
}

void SessionPanel::applyColours() {
    const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
    for (auto* l : {&name_, &after_caption_, &ready_caption_}) {
        l->setColour(juce::Label::textColourId, p.text);
    }
    for (auto* l : {&caption_, &detail_, &keys_}) {
        l->setColour(juce::Label::textColourId, p.text_dim);
    }
    iceberg::juce_app::style_primary(play_btn_);
    repaint();
}

void SessionPanel::setNowPlaying(const juce::String& caption, const juce::String& name,
                                 const juce::String& detail, double progress) {
    caption_.setText(caption, juce::dontSendNotification);
    name_.setText(name, juce::dontSendNotification);
    detail_.setText(detail, juce::dontSendNotification);
    if (progress != progress_) {
        progress_ = progress;
        repaint(progress_area_);
    }
}

void SessionPanel::setTransport(bool can_play, bool can_stop, bool waiting_for_next) {
    play_btn_.setEnabled(can_play);
    stop_btn_.setEnabled(can_stop);
    next_btn_.setEnabled(waiting_for_next);
}

void SessionPanel::setWait(bool wait_between, double seconds) {
    go_on_  .setToggleState(!wait_between, juce::dontSendNotification);
    pause_  .setToggleState(wait_between && seconds > 0.0, juce::dontSendNotification);
    wait_me_.setToggleState(wait_between && seconds <= 0.0, juce::dontSendNotification);
    if (seconds > 0.0) pause_seconds_.setValue(seconds, juce::dontSendNotification);
    pause_seconds_.setEnabled(pause_.getToggleState());
}

void SessionPanel::writeWait() {
    pause_seconds_.setEnabled(pause_.getToggleState());
    if (!onWaitChanged) return;
    if (go_on_.getToggleState())      onWaitChanged(false, 0.0);
    else if (pause_.getToggleState()) onWaitChanged(true, pause_seconds_.getValue());
    else                              onWaitChanged(true, 0.0);
}

void SessionPanel::setChecks(std::vector<Check> checks) {
    checks_ = std::move(checks);
    hot_check_ = -1;
    repaint(checks_area_);
}

// The index of the check at `position` that has somewhere to go, or -1.
int SessionPanel::checkAt(juce::Point<int> position) const {
    if (!checks_area_.contains(position)) return -1;
    const int row = (position.y - checks_area_.getY()) / kCheckRow;
    if (row < 0 || row >= static_cast<int>(checks_.size())) return -1;
    const Check& check = checks_[static_cast<size_t>(row)];
    return check.fix != Fix::None && check.mark != Mark::Good ? row : -1;
}

void SessionPanel::mouseMove(const juce::MouseEvent& e) {
    const int hot = checkAt(e.getPosition());
    setMouseCursor(hot >= 0 ? juce::MouseCursor::PointingHandCursor
                            : juce::MouseCursor::NormalCursor);
    if (hot == hot_check_) return;
    hot_check_ = hot;
    repaint(checks_area_);
}

void SessionPanel::mouseExit(const juce::MouseEvent&) {
    setMouseCursor(juce::MouseCursor::NormalCursor);
    if (hot_check_ < 0) return;
    hot_check_ = -1;
    repaint(checks_area_);
}

void SessionPanel::mouseUp(const juce::MouseEvent& e) {
    const int hot = checkAt(e.getPosition());
    if (hot >= 0 && onFix) onFix(checks_[static_cast<size_t>(hot)].fix);
}

void SessionPanel::paint(juce::Graphics& g) {
    const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
    g.fillAll(p.window);
    for (const auto& card : {card_now_, card_after_, card_ready_}) {
        iceberg::juce_app::paint_card(g, card);
    }

    // How far the stimulus is.
    if (!progress_area_.isEmpty()) {
        const auto bar = progress_area_.toFloat();
        g.setColour(p.outline);
        g.fillRoundedRectangle(bar, 5.0f);
        if (progress_ >= 0.0) {
            g.setColour(p.ls_lit);
            g.fillRoundedRectangle(
                bar.withWidth(bar.getWidth() * static_cast<float>(juce::jlimit(0.0, 1.0, progress_))),
                5.0f);
        }
    }

    // The checks: a mark drawn as a shape (a disc, a triangle, a cross),
    // so it does not rest on colour alone, the sentence beside it and,
    // for one that is put right on another page, where to go.
    auto area = checks_area_;
    for (size_t i = 0; i < checks_.size(); ++i) {
        const Check& c = checks_[i];
        auto row = area.removeFromTop(kCheckRow);
        if (static_cast<int>(i) == hot_check_) {
            g.setColour(p.row_selected.withAlpha(0.5f));
            g.fillRoundedRectangle(row.toFloat().expanded(4.0f, 0.0f).reduced(0.0f, 1.0f), 4.0f);
        }
        const auto mark = row.removeFromLeft(22).toFloat().withSizeKeepingCentre(14.0f, 14.0f)
                              .withY(static_cast<float>(row.getY()) + 5.0f);
        switch (c.mark) {
            case Mark::Good:
                g.setColour(p.good);
                g.fillEllipse(mark);
                break;
            case Mark::Warn: {
                juce::Path tri;
                tri.addTriangle(mark.getX(), mark.getBottom(), mark.getRight(), mark.getBottom(),
                                mark.getCentreX(), mark.getY());
                g.setColour(p.warn);
                g.fillPath(tri);
                break;
            }
            case Mark::Bad:
                g.setColour(p.error);
                g.drawLine(mark.getX(), mark.getY(), mark.getRight(), mark.getBottom(), 2.5f);
                g.drawLine(mark.getX(), mark.getBottom(), mark.getRight(), mark.getY(), 2.5f);
                break;
        }
        auto text = row.reduced(4, 3);
        if (c.fix != Fix::None && c.mark != Mark::Good) {
            g.setColour(p.ls_lit);
            g.setFont(juce::FontOptions{12.0f, juce::Font::bold});
            g.drawText(c.fix == Fix::Room ? "Open Room" : "Open Stimuli",
                       text.removeFromRight(86), juce::Justification::topRight, false);
        }
        g.setColour(p.text);
        g.setFont(juce::FontOptions{13.0f});
        g.drawFittedText(c.text, text, juce::Justification::topLeft, 2, 1.0f);
    }
}

void SessionPanel::resized() {
    using iceberg::juce_app::kCardGap;
    using iceberg::juce_app::kCardPadding;
    auto area = getLocalBounds().reduced(16, 12);

    // On the right: how the sequence goes on, and the checks.
    auto right = area.removeFromRight(juce::jlimit(300, 380, area.getWidth() * 2 / 5));
    area.removeFromRight(kCardGap);
    card_after_ = right.removeFromTop(22 + 4 + 3 * 26 + 2 * kCardPadding);
    {
        auto inner = card_after_.reduced(kCardPadding);
        after_caption_.setBounds(inner.removeFromTop(22));
        inner.removeFromTop(4);
        go_on_.setBounds(inner.removeFromTop(26));
        auto row = inner.removeFromTop(26);
        pause_seconds_.setBounds(row.removeFromRight(100));
        pause_.setBounds(row);
        wait_me_.setBounds(inner.removeFromTop(26));
    }
    right.removeFromTop(kCardGap);
    card_ready_ = right;
    {
        auto inner = card_ready_.reduced(kCardPadding);
        ready_caption_.setBounds(inner.removeFromTop(22));
        inner.removeFromTop(8);
        checks_area_ = inner;
    }

    // On the left: what plays now and the transport, large enough to read
    // from across the room.
    card_now_ = area;
    {
        auto inner = card_now_.reduced(24, 20);
        keys_.setBounds(inner.removeFromBottom(20));
        caption_.setBounds(inner.removeFromTop(18));
        inner.removeFromTop(4);
        name_.setBounds(inner.removeFromTop(48));
        detail_.setBounds(inner.removeFromTop(24));
        inner.removeFromTop(20);
        progress_area_ = inner.removeFromTop(10);
        inner.removeFromTop(28);
        auto row = inner.removeFromTop(56);
        // Play takes half the row (up to 240 px), Stop and Next share the rest.
        row.setWidth(std::min(row.getWidth(), 500));
        const int quarter = (row.getWidth() - 20) / 4;
        play_btn_.setBounds(row.removeFromLeft(2 * quarter));
        row.removeFromLeft(10);
        stop_btn_.setBounds(row.removeFromLeft(quarter));
        row.removeFromLeft(10);
        next_btn_.setBounds(row.removeFromLeft(quarter));
    }
}
