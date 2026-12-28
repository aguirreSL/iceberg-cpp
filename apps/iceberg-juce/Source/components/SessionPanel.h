#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <vector>

/// The session page beside the list of stimuli: what plays now, the three
/// transport buttons, what happens after each stimulus, and whether the
/// experiment is ready to run. It holds no experiment state: MainComponent
/// sets what it shows and gets its edits through the callbacks.
class SessionPanel : public juce::Component {
public:
    enum class Mark { Good, Warn, Bad };
    /// The page where a check that is not good is put right; a click on
    /// the check opens it.
    enum class Fix { None, Room, Stimuli };
    struct Check {
        Mark mark = Mark::Good;
        juce::String text;
        Fix fix = Fix::None;
    };

    SessionPanel();
    ~SessionPanel() override = default;

    /// What plays: a short caption, the stimulus's name, a line of detail,
    /// and how far it is (0 to 1; negative draws no bar).
    void setNowPlaying(const juce::String& caption, const juce::String& name,
                       const juce::String& detail, double progress);

    void setTransport(bool can_play, bool can_stop, bool waiting_for_next);

    /// `PlayOptions`: no wait at all, a pause of `seconds` (> 0), or the
    /// operator's Next (wait on, 0 seconds).
    void setWait(bool wait_between, double seconds);

    void setChecks(std::vector<Check> checks);

    std::function<void()> onPlay;
    std::function<void()> onStop;
    std::function<void()> onNext;
    /// The same two values as `setWait`.
    std::function<void(bool /*wait_between*/, double /*seconds*/)> onWaitChanged;
    /// A check with a `fix` was clicked.
    std::function<void(Fix)> onFix;

    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void applyColours();
    void writeWait();

    juce::Label caption_ {"cap", ""};
    juce::Label name_    {"name", ""};
    juce::Label detail_  {"detail", ""};
    double progress_ = -1.0;
    juce::Rectangle<int> progress_area_;

    juce::TextButton play_btn_ {"Play sequence"};
    juce::TextButton stop_btn_ {"Stop"};
    juce::TextButton next_btn_ {"Next"};

    juce::Label        after_caption_ {"after_cap", "After each stimulus"};
    juce::ToggleButton go_on_   {"Play the next one at once"};
    juce::ToggleButton pause_   {"Pause, then play the next (s)"};
    juce::Slider       pause_seconds_;
    juce::ToggleButton wait_me_ {"Wait until I press Next"};

    juce::Label ready_caption_ {"ready_cap", "Ready to run"};
    std::vector<Check> checks_;
    juce::Rectangle<int> checks_area_;
    // The check under the mouse that a click would act on, or -1.
    int hot_check_ = -1;
    int checkAt(juce::Point<int> position) const;

    // The cards' rectangles, set by resized() and drawn by paint().
    juce::Rectangle<int> card_now_, card_after_, card_ready_;

    juce::Label keys_ {"keys", "Space plays and stops. Right arrow: Next."};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SessionPanel)
};
