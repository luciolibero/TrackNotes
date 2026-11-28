#pragma once

#include "../Model/ImageCompressor.h"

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
    juce::String getTitleText() const;

    void setCompressionPreset (CompressionPreset preset, bool sendNotification = false);
    void setRecompressEnabled (bool hasImages);

    std::function<void (const juce::String&)> onTitleChanged;
    std::function<void (CompressionPreset)> onPresetChanged;
    std::function<void ()> onRecompressClicked;
    std::function<void ()> onExportClicked;
    std::function<void (bool mergeWithExisting)> onImportChosen;
    std::function<void ()> onHelpClicked;

private:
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
