#include "FilePickList.h"

#include "Theme.h"

FilePickList::FilePickList(const juce::String& title) {
    title_.setText(title, juce::dontSendNotification);
    title_.setFont(juce::FontOptions{14.0f, juce::Font::bold});
    addAndMakeVisible(title_);
    add_btn_.setTooltip("Adds files to this list; several can be chosen at once.");
    add_btn_.onClick = [this] { if (onAdd) onAdd(); };
    addAndMakeVisible(add_btn_);
    list_.setRowHeight(26);
    list_.setOutlineThickness(1);
    addAndMakeVisible(list_);
    applyColours();
}

void FilePickList::lookAndFeelChanged() {
    applyColours();
}

void FilePickList::applyColours() {
    const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
    title_.setColour(juce::Label::textColourId, p.text);
    list_.setColour(juce::ListBox::backgroundColourId, p.field);
    list_.setColour(juce::ListBox::outlineColourId, p.outline);
    list_.repaint();
}

void FilePickList::resized() {
    auto area = getLocalBounds();
    auto top = area.removeFromTop(24);
    add_btn_.setBounds(top.removeFromRight(64).reduced(0, 1));
    title_.setBounds(top);
    area.removeFromTop(4);
    list_.setBounds(area);
}

// What an empty list says, and the frame of a drag about to drop.
void FilePickList::paintOverChildren(juce::Graphics& g) {
    const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
    const auto box = list_.getBounds();
    if (items_.empty()) {
        g.setColour(p.text_dim);
        g.setFont(juce::FontOptions{13.0f});
        g.drawFittedText("None yet. Press + Add, or drop files here.", box.reduced(8),
                         juce::Justification::centred, 2);
    }
    if (drag_over_) {
        g.setColour(p.ls_lit);
        g.drawRect(box, 2);
    }
}

// An experiment file dropped here is the window's to open, not a file of
// this list.
bool FilePickList::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const juce::String& f : files) {
        if (f.endsWithIgnoreCase(".iceberg-exp")) return false;
    }
    return !files.isEmpty();
}

void FilePickList::fileDragEnter(const juce::StringArray&, int, int) {
    drag_over_ = true;
    repaint();
}

void FilePickList::fileDragExit(const juce::StringArray&) {
    drag_over_ = false;
    repaint();
}

void FilePickList::filesDropped(const juce::StringArray& files, int, int) {
    drag_over_ = false;
    repaint();
    if (onFilesDropped) onFilesDropped(files);
}

void FilePickList::setItems(std::vector<Item> items) {
    items_ = std::move(items);
    names_.clear();
    for (const Item& item : items_) {
        const juce::File file(item.path);
        int same = 0;
        for (const Item& other : items_) {
            if (juce::File(other.path).getFileName() == file.getFileName()) ++same;
        }
        names_.add(same > 1 ? file.getParentDirectory().getFileName() + "/" + file.getFileName()
                            : file.getFileName());
    }
    list_.updateContent();
    list_.repaint();
    repaint();   // the empty list's line
}

void FilePickList::setPick(const juce::String& path) {
    pick_ = path;
    list_.repaint();
}

void FilePickList::setInUse(const juce::String& path) {
    in_use_ = path;
    list_.repaint();
}

int FilePickList::getNumRows() {
    return static_cast<int>(items_.size());
}

void FilePickList::paintListBoxItem(int row, juce::Graphics& g, int width, int height,
                                    bool /*selected*/) {
    if (row < 0 || row >= static_cast<int>(items_.size())) return;
    const Item& item = items_[static_cast<size_t>(row)];
    const iceberg::juce_app::Palette& p = iceberg::juce_app::theme();
    const bool picked = item.path == pick_;
    g.fillAll(picked ? p.row_selected : (row & 1) ? p.row_alt : p.field);
    if (picked) {   // a bar of the accent too: the fill alone is faint
        g.setColour(p.ls_lit);
        g.fillRect(0, 0, 3, height);
    }

    // The radio mark: a ring, filled when this row is the pick.
    const juce::Rectangle<float> ring(8.0f, (static_cast<float>(height) - 12.0f) / 2.0f, 12.0f, 12.0f);
    g.setColour(picked ? p.ls_lit : p.idle);
    g.drawEllipse(ring, 1.5f);
    if (picked) g.fillEllipse(ring.reduced(3.0f));

    const bool in_use = item.path == in_use_;
    const juce::String right = in_use ? juce::String("in use") : item.detail;
    g.setFont(juce::FontOptions{12.0f});
    const int right_w = juce::jmin(width / 2, juce::GlyphArrangement::getStringWidthInt(g.getCurrentFont(), right) + 12);
    g.setColour(in_use ? p.good_text : p.text_faint);
    g.drawText(right, width - right_w - 6, 0, right_w, height, juce::Justification::centredRight, true);

    g.setColour(p.text);
    g.setFont(juce::FontOptions{13.0f});
    g.drawText(names_[row], 28, 0, width - 28 - right_w - 10, height,
               juce::Justification::centredLeft, true);
}

juce::String FilePickList::getTooltipForRow(int row) {
    if (row < 0 || row >= static_cast<int>(items_.size())) return {};
    const Item& item = items_[static_cast<size_t>(row)];
    return item.path + (item.detail.isEmpty() ? juce::String() : "  (" + item.detail + ")");
}

void FilePickList::listBoxItemClicked(int row, const juce::MouseEvent& e) {
    if (row < 0 || row >= static_cast<int>(items_.size())) return;
    const juce::String path = items_[static_cast<size_t>(row)].path;
    if (e.mods.isPopupMenu()) {
        juce::PopupMenu menu;
        menu.addItem(1, "Remove from the list");
        menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&list_),
                           [this, path](int result) {
                               if (result == 1 && onRemove) onRemove(path);
                           });
        return;
    }
    if (path == pick_) return;
    pick_ = path;
    list_.repaint();
    if (onPickChanged) onPickChanged();
}
