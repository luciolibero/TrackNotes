#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace tracknotes
{

class HelpOverlay final : public juce::Component
{
public:
    static constexpr const char* kKofiUrl = "https://ko-fi.com/lucio54341";

    HelpOverlay();

    void open();
    void close();
    bool isOpen() const noexcept { return isVisible(); }
    void refreshLanguage();

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;
    void mouseDown (const juce::MouseEvent& event) override;

private:
    juce::Rectangle<int> getCardBounds() const;

    juce::TextButton closeIconButton { "X" };
    juce::TextButton kofiButton;
    juce::TextButton closeButton;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HelpOverlay)
};

} // namespace tracknotes
