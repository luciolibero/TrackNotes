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

    std::function<size_t ()> getSessionInstanceCount;
    std::function<void (const juce::String&)> onTitleChanged;
    std::function<void (CompressionPreset)> onPresetChanged;
    std::function<void ()> onRecompressClicked;
    std::function<void ()> onExportCardClicked;
    std::function<void (bool wholeSession, PdfContentMode mode)> onExportPdfChosen;
    std::function<void (bool mergeWithExisting)> onImportChosen;
    std::function<void ()> onHelpClicked;

private:
    void showExportMenu();
    void showImportMenu();

    juce::TextEditor titleEditor;
    juce::ComboBox presetSelector;
    juce::TextButton recompressButton { "Ricomp." };
    juce::TextButton exportButton { "Esporta" };
    juce::TextButton importButton { "Importa" };
    juce::TextButton helpButton { "?" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsBar)
};

} // namespace tracknotes
