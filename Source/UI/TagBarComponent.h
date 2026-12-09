#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace tracknotes
{

class TagBarComponent final : public juce::Component
{
public:
    TagBarComponent();
    ~TagBarComponent() override;

    void setTags (const juce::StringArray& tags);
    void refreshLanguage();

    void resized() override;

    std::function<void (const juce::String& tag)> onTagAdded;
    std::function<void (const juce::String& tag)> onTagRemoved;

private:
    class TagChip;

    void showAddTagMenu();
    void promptCustomTag();
    void rebuildChips();

    juce::StringArray currentTags;
    std::vector<std::unique_ptr<TagChip>> chips;
    juce::TextButton addTagButton { "+ Tag" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TagBarComponent)
};

} // namespace tracknotes
