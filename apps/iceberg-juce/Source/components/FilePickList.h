#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <vector>

/// A short list of files to pick one from: the signals, or the room impulse
/// responses, of the Stimuli page. A row carries a radio mark (the pick),
/// the file's name and, on the right, "in use" for the file the selected
/// stimulus has now, or the file's details. Picking a row changes nothing
/// in the experiment: the page's Assign and New stimulus buttons do.
///
/// Files dragged from the desktop onto the list are added like "+ Add"'s;
/// an empty list says how to fill it.
class FilePickList : public juce::Component,
                     public juce::FileDragAndDropTarget,
                     private juce::ListBoxModel {
public:
    struct Item {
        juce::String path;     // full path; the row shows the file name
        juce::String detail;   // e.g. "4 ch, 0.64 s, 44.1 kHz"
    };

    explicit FilePickList(const juce::String& title);
    ~FilePickList() override = default;

    void setItems(std::vector<Item> items);
    /// The picked file, by path; empty for none.
    void setPick(const juce::String& path);
    juce::String getPick() const { return pick_; }
    /// The file the selected stimulus uses now; empty for none.
    void setInUse(const juce::String& path);

    std::function<void()> onAdd;            // "+ Add" pressed
    /// Files dropped on the list, by full path.
    std::function<void(const juce::StringArray& /*paths*/)> onFilesDropped;
    std::function<void()> onPickChanged;
    /// Right-click > Remove from the list.
    std::function<void(const juce::String& /*path*/)> onRemove;

    void resized() override;
    void paintOverChildren(juce::Graphics& g) override;
    void lookAndFeelChanged() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent& e) override;
    juce::String getTooltipForRow(int row) override;
    void applyColours();

    std::vector<Item> items_;
    // What each row shows: the file name, with its folder in front when
    // two files of the list share the name.
    juce::StringArray names_;
    juce::String pick_;
    juce::String in_use_;
    bool drag_over_ = false;

    juce::Label      title_;
    juce::TextButton add_btn_ {"+ Add"};
    juce::ListBox    list_ {"files", this};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FilePickList)
};
