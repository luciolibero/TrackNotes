#include "SettingsBar.h"
#include "Theme.h"

namespace tracknotes
{

SettingsBar::SettingsBar()
{
    titleEditor.setMultiLine (false);
    titleEditor.setReturnKeyStartsNewLine (false);
    titleEditor.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
    titleEditor.setTextToShowWhenEmpty ("Titolo traccia o setup (es. Voce Lead - U87 -> 1073 -> 1176)...",
                                        theme::textMuted);
    titleEditor.setIndents (10, 6);
    titleEditor.onTextChange = [this]
    {
        if (onTitleChanged)
            onTitleChanged (titleEditor.getText());
    };
    addAndMakeVisible (titleEditor);

    presetSelector.addItem (CompressionSettings::getPresetDisplayName (CompressionPreset::Compact), 1);
    presetSelector.addItem (CompressionSettings::getPresetDisplayName (CompressionPreset::Balanced), 2);
    presetSelector.addItem (CompressionSettings::getPresetDisplayName (CompressionPreset::High), 3);
    presetSelector.setSelectedId (2, juce::dontSendNotification);
    presetSelector.setTooltip ("Qualita' e ridimensionamento automatico delle immagini salvate nella DAW");
    presetSelector.onChange = [this]
    {
        if (onPresetChanged)
        {
            const auto preset = CompressionSettings::clampPreset (presetSelector.getSelectedId() - 1);
            onPresetChanged (preset);
        }
    };
    addAndMakeVisible (presetSelector);

    recompressButton.setTooltip ("Applica il preset di compressione a tutte le immagini gia' presenti");
    recompressButton.onClick = [this]
    {
        if (onRecompressClicked)
            onRecompressClicked();
    };
    addAndMakeVisible (recompressButton);

    exportButton.setTooltip ("Esporta note e immagini in un file .tracknotes riutilizzabile in altri progetti");
    exportButton.onClick = [this]
    {
        if (onExportClicked)
            onExportClicked();
    };
    addAndMakeVisible (exportButton);

    importButton.setTooltip ("Importa una scheda .tracknotes da un altro progetto");
    importButton.onClick = [this] { showImportMenu(); };
    addAndMakeVisible (importButton);

    helpButton.setTooltip ("Guida rapida all'utilizzo e supporto Ko-fi");
    helpButton.onClick = [this]
    {
        if (onHelpClicked)
            onHelpClicked();
    };
    addAndMakeVisible (helpButton);
}

void SettingsBar::paint (juce::Graphics& g)
{
    g.fillAll (theme::bgHeader);

    // Subtle bottom divider
    g.setColour (theme::border);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, static_cast<float> (getWidth()));

    // Compact studio brand badge on the left
    auto badgeArea = juce::Rectangle<float> (12.0f, (static_cast<float> (getHeight()) - 30.0f) * 0.5f, 34.0f, 30.0f);
    g.setColour (theme::accent);
    g.fillRoundedRectangle (badgeArea, 7.0f);
    g.setColour (juce::Colours::white);
    g.setFont (juce::Font (juce::FontOptions (13.5f, juce::Font::bold)));
    g.drawText ("TN", badgeArea, juce::Justification::centred, false);
}

void SettingsBar::resized()
{
    auto area = getLocalBounds().reduced (12, 10);
    area.removeFromLeft (44); // space for TN badge

    const int gap = 8;

    auto helpArea = area.removeFromRight (32);
    area.removeFromRight (gap);
    auto importArea = area.removeFromRight (70);
    area.removeFromRight (gap);
    auto exportArea = area.removeFromRight (70);
    area.removeFromRight (gap + 2);
    auto recompArea = area.removeFromRight (66);
    area.removeFromRight (gap);
    auto presetArea = area.removeFromRight (146);
    area.removeFromRight (gap + 2);

    titleEditor.setBounds (area);
    presetSelector.setBounds (presetArea);
    recompressButton.setBounds (recompArea);
    exportButton.setBounds (exportArea);
    importButton.setBounds (importArea);
    helpButton.setBounds (helpArea);
}

void SettingsBar::setTitleText (const juce::String& title, bool sendNotification)
{
    if (titleEditor.getText() != title)
        titleEditor.setText (title, sendNotification);
}

juce::String SettingsBar::getTitleText() const
{
    return titleEditor.getText();
}

void SettingsBar::setCompressionPreset (CompressionPreset preset, bool sendNotification)
{
    const int targetId = static_cast<int> (preset) + 1;
    if (presetSelector.getSelectedId() != targetId)
        presetSelector.setSelectedId (targetId,
                                      sendNotification ? juce::sendNotification : juce::dontSendNotification);
}

void SettingsBar::setRecompressEnabled (bool hasImages)
{
    recompressButton.setEnabled (hasImages);
}

void SettingsBar::showImportMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "Sostituisci scheda corrente...");
    menu.addItem (2, "Unisci a note e immagini correnti...");

    juce::Component::SafePointer<SettingsBar> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&importButton),
                        [safeThis] (int result)
                        {
                            if (safeThis == nullptr || ! safeThis->onImportChosen)
                                return;
                            if (result == 1)
                                safeThis->onImportChosen (false);
                            else if (result == 2)
                                safeThis->onImportChosen (true);
                        });
}

} // namespace tracknotes
