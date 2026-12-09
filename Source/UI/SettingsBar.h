#pragma once

#include "../Model/ImageCompressor.h"
#include "../Model/SessionPdfExporter.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace tracknotes
{

class SettingsBar final : public juce::Component
{
public:
    SettingsBar();

    void paint (juce::Graphics& g) override;
    void resized() override;

    void setTitleText (const juce::String& title, bool sendNotification = false);
    void setTitlePlaceholder (const juce::String& placeholder);
    juce::String getTitleText() const;

    void setCompressionPreset (CompressionPreset preset, bool sendNotification = false);
    void setRecompressEnabled (bool hasImages);
    void setSessionInstanceCount (size_t count);
    void setSessionViewActive (bool sessionViewActive);
    void refreshLanguage();

    std::function<size_t ()> getSessionInstanceCount;
    std::function<void (bool sessionViewActive)> onViewModeChanged;
    std::function<void (const juce::String&)> onTitleChanged;
    std::function<void (CompressionPreset)> onPresetChanged;
    std::function<void ()> onRecompressClicked;
    std::function<void ()> onExportCardClicked;
    std::function<void (bool wholeSession, PdfContentMode mode)> onExportPdfChosen;
    std::function<void (bool mergeWithExisting)> onImportChosen;
    std::function<void ()> onQrClicked;
    std::function<void ()> onLanguageToggleClicked;
    std::function<void ()> onHelpClicked;

private:
    void showExportMenu();
    void showImportMenu();
    void updateViewButtonStyles();

    size_t cachedInstanceCount = 1;
    bool isSessionView = false;

    juce::TextButton trackViewButton;
    juce::TextButton sessionViewButton;
    juce::TextEditor titleEditor;
    juce::ComboBox presetSelector;
    juce::TextButton recompressButton;
    juce::TextButton exportButton;
    juce::TextButton importButton;
    juce::TextButton qrButton;
    juce::TextButton langButton;
    juce::TextButton helpButton { "?" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsBar)
};

} // namespace tracknotes
