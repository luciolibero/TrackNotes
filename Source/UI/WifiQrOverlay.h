#pragma once

#include "../Model/WifiUploadServer.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace tracknotes
{

class WifiQrOverlay final : public juce::Component,
                            private juce::Timer
{
public:
    WifiQrOverlay();
    ~WifiQrOverlay() override;

    void openForInstance (int defaultInstanceNumber);
    void closeAndStopServer();
    bool isOpen() const noexcept { return isVisible(); }
    void refreshLanguage();

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;
    void mouseDown (const juce::MouseEvent& event) override;

    std::function<void (const WifiUploadServer::UploadEvent&)> onUploadReceived;

private:
    void timerCallback() override;
    juce::Rectangle<int> getCardBounds() const;

    WifiUploadServer server;
    juce::Image qrImage;
    juce::String lastEventSummary;
    bool serverFailed = false;

    juce::TextButton closeIconButton { "X" };
    juce::TextEditor urlBox;
    juce::TextButton copyUrlButton;
    juce::TextButton closeButton;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WifiQrOverlay)
};

} // namespace tracknotes
