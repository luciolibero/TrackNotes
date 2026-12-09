#pragma once

#include "../Model/NoteDocument.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace tracknotes
{

class ChecklistPanel final : public juce::Component
{
public:
    ChecklistPanel();
    ~ChecklistPanel() override;

    void setItems (const std::vector<ChecklistItem>& items);
    void refreshLanguage();

    int getPreferredHeight (int maxHeight) const noexcept;

    void paint (juce::Graphics& g) override;
    void resized() override;

    std::function<void (const juce::String& text)> onItemAdded;
    std::function<void (const juce::String& itemId, bool checked)> onItemToggled;
    std::function<void (const juce::String& itemId)> onItemRemoved;

private:
    class RowComponent;
    class ContentComponent;

    void submitNewItem();
    void rebuildRows();

    std::vector<ChecklistItem> currentItems;

    juce::Label headerLabel;
    juce::Viewport viewport;
    std::unique_ptr<ContentComponent> content;
    juce::TextEditor addInput;
    juce::TextButton addButton { "+" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChecklistPanel)
};

} // namespace tracknotes
