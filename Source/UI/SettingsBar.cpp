#include "SettingsBar.h"
#include "../Model/Localization.h"
#include "Theme.h"

namespace tracknotes
{

SettingsBar::SettingsBar()
{
    trackViewButton.onClick = [this]
    {
        if (isSessionView)
        {
            setSessionViewActive (false);
            if (onViewModeChanged)
                onViewModeChanged (false);
        }
    };
    addAndMakeVisible (trackViewButton);

    sessionViewButton.onClick = [this]
    {
        if (! isSessionView)
        {
            setSessionViewActive (true);
            if (onViewModeChanged)
                onViewModeChanged (true);
        }
    };
    addAndMakeVisible (sessionViewButton);

    titleEditor.setMultiLine (false);
    titleEditor.setReturnKeyStartsNewLine (false);
    titleEditor.setFont (juce::Font (juce::FontOptions (14.5f, juce::Font::bold)));
    titleEditor.setIndents (10, 6);
    titleEditor.onTextChange = [this]
    {
        if (onTitleChanged)
            onTitleChanged (titleEditor.getText());
    };
    addAndMakeVisible (titleEditor);

    presetSelector.onChange = [this]
    {
        if (onPresetChanged)
        {
            const auto preset = CompressionSettings::clampPreset (presetSelector.getSelectedId() - 1);
            onPresetChanged (preset);
        }
    };
    addAndMakeVisible (presetSelector);

    recompressButton.onClick = [this]
    {
        if (onRecompressClicked)
            onRecompressClicked();
    };
    addAndMakeVisible (recompressButton);

    exportButton.onClick = [this] { showExportMenu(); };
    addAndMakeVisible (exportButton);

    importButton.onClick = [this] { showImportMenu(); };
    addAndMakeVisible (importButton);

    qrButton.setColour (juce::TextButton::buttonColourId, theme::success.withAlpha (0.22f));
    qrButton.setColour (juce::TextButton::textColourOffId, theme::success);
    qrButton.onClick = [this]
    {
        if (onQrClicked)
            onQrClicked();
    };
    addAndMakeVisible (qrButton);

    langButton.onClick = [this]
    {
        if (onLanguageToggleClicked)
            onLanguageToggleClicked();
    };
    addAndMakeVisible (langButton);

    helpButton.onClick = [this]
    {
        if (onHelpClicked)
            onHelpClicked();
    };
    addAndMakeVisible (helpButton);

    refreshLanguage();
    updateViewButtonStyles();
}

void SettingsBar::refreshLanguage()
{
    trackViewButton.setButtonText (tr ("Traccia", "Track"));
    trackViewButton.setTooltip (tr ("Vista scheda della traccia corrente", "Current track notes & photos"));

    setSessionInstanceCount (cachedInstanceCount);
    sessionViewButton.setTooltip (tr ("Panoramica live di tutte le istanze TrackNotes nella DAW",
                                      "Live overview of all TrackNotes instances in the DAW session"));

    const int prevPreset = presetSelector.getSelectedId();
    presetSelector.clear (juce::dontSendNotification);
    presetSelector.addItem (tr ("Compatto (1024px)",   "Compact (1024px)"),  1);
    presetSelector.addItem (tr ("Bilanciato (1600px)", "Balanced (1600px)"), 2);
    presetSelector.addItem (tr ("Alta (2400px)",       "High (2400px)"),     3);
    presetSelector.setSelectedId (prevPreset > 0 ? prevPreset : 2, juce::dontSendNotification);
    presetSelector.setTooltip (tr ("Qualita' e ridimensionamento automatico delle immagini salvate nella DAW",
                                   "Automatic quality and resizing for images stored inside the DAW project"));

    recompressButton.setButtonText (tr ("Ricomp.", "Recomp."));
    recompressButton.setTooltip (tr ("Applica il preset di compressione a tutte le immagini gia' presenti",
                                     "Apply the compression preset to all existing images"));

    exportButton.setButtonText (tr ("Esporta", "Export"));
    exportButton.setTooltip (tr ("Esporta questa scheda (.tracknotes) oppure genera un PDF di tutta la sessione DAW",
                                 "Export this card (.tracknotes) or generate a full DAW session PDF"));

    importButton.setButtonText (tr ("Importa", "Import"));
    importButton.setTooltip (tr ("Importa una scheda .tracknotes da un altro progetto",
                                 "Import a .tracknotes card from another project"));

    qrButton.setButtonText ("QR");
    qrButton.setTooltip (tr ("Live Room Wi-Fi QR: invia foto, note vocali e testo dallo smartphone a qualsiasi traccia DAW",
                             "Live Room Wi-Fi QR: send photos, voice memos & notes from your phone to any DAW track"));

    langButton.setButtonText (Localization::getInstance().isEnglish() ? "EN" : "IT");
    langButton.setTooltip (tr ("Cambia lingua interfaccia (Italiano / English)",
                               "Switch interface language (Italiano / English)"));

    helpButton.setTooltip (tr ("Guida rapida all'utilizzo e supporto Ko-fi",
                               "Quick guide & Ko-fi support"));
}

void SettingsBar::setSessionInstanceCount (size_t count)
{
    cachedInstanceCount = std::max<size_t> (1, count);
    sessionViewButton.setButtonText (tr ("Sessione (", "Session (")
                                     + juce::String (static_cast<int> (cachedInstanceCount)) + ")");
}

void SettingsBar::setSessionViewActive (bool sessionViewActive)
{
    isSessionView = sessionViewActive;
    updateViewButtonStyles();
    titleEditor.setVisible (! isSessionView);
    presetSelector.setVisible (! isSessionView);
    recompressButton.setVisible (! isSessionView);
    resized();
    repaint();
}

void SettingsBar::updateViewButtonStyles()
{
    trackViewButton.setColour (juce::TextButton::buttonColourId,
                               isSessionView ? theme::bgCard : theme::accent);
    trackViewButton.setColour (juce::TextButton::textColourOffId,
                               isSessionView ? theme::textSecondary : juce::Colours::white);

    sessionViewButton.setColour (juce::TextButton::buttonColourId,
                                 isSessionView ? theme::accent : theme::bgCard);
    sessionViewButton.setColour (juce::TextButton::textColourOffId,
                                 isSessionView ? juce::Colours::white : theme::textSecondary);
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

    if (isSessionView)
    {
        auto titleArea = getLocalBounds().withTrimmedLeft (230).withTrimmedRight (285);
        g.setColour (theme::textPrimary);
        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        g.drawFittedText (tr ("Panoramica Live Sessione DAW — modifica, filtra ed esporta",
                              "Live DAW Session Overview — edit, filter & export"),
                          titleArea, juce::Justification::centredLeft, 1);
    }
}

void SettingsBar::resized()
{
    auto area = getLocalBounds().reduced (12, 10);
    area.removeFromLeft (42); // space for TN badge

    const int gap = 6;

    // View mode toggle tabs
    trackViewButton.setBounds (area.removeFromLeft (62));
    area.removeFromLeft (4);
    sessionViewButton.setBounds (area.removeFromLeft (92));
    area.removeFromLeft (gap + 2);

    // Right controls
    auto helpArea = area.removeFromRight (28);
    area.removeFromRight (gap);
    auto langArea = area.removeFromRight (32);
    area.removeFromRight (gap);
    auto qrArea = area.removeFromRight (38);
    area.removeFromRight (gap);
    auto importArea = area.removeFromRight (60);
    area.removeFromRight (gap);
    auto exportArea = area.removeFromRight (60);
    area.removeFromRight (gap + 2);

    helpButton.setBounds (helpArea);
    langButton.setBounds (langArea);
    qrButton.setBounds (qrArea);
    importButton.setBounds (importArea);
    exportButton.setBounds (exportArea);

    if (! isSessionView)
    {
        auto recompArea = area.removeFromRight (58);
        area.removeFromRight (gap);
        auto presetArea = area.removeFromRight (132);
        area.removeFromRight (gap);

        recompressButton.setBounds (recompArea);
        presetSelector.setBounds (presetArea);
        titleEditor.setBounds (area);
    }
}

void SettingsBar::setTitleText (const juce::String& title, bool sendNotification)
{
    if (titleEditor.getText() != title)
        titleEditor.setText (title, sendNotification);
}

void SettingsBar::setTitlePlaceholder (const juce::String& placeholder)
{
    titleEditor.setTextToShowWhenEmpty (placeholder, theme::textMuted);
    titleEditor.repaint();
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

void SettingsBar::showExportMenu()
{
    const size_t count = getSessionInstanceCount ? std::max<size_t> (1, getSessionInstanceCount()) : 1;
    const juce::String countLabel = " (" + juce::String (static_cast<int> (count))
                                    + (count == 1 ? tr (" traccia)", " track)") : tr (" tracce)", " tracks)"));

    juce::PopupMenu menu;
    menu.addSectionHeader (tr ("PDF Sessione DAW", "DAW Session PDF") + countLabel);
    menu.addItem (10, tr ("Esporta PDF Sessione - Note + Immagini...", "Export Session PDF - Notes + Images..."));
    menu.addItem (11, tr ("Esporta PDF Sessione - Solo Note...",       "Export Session PDF - Notes Only..."));
    menu.addItem (12, tr ("Esporta PDF Sessione - Solo Immagini...",   "Export Session PDF - Images Only..."));
    menu.addSeparator();
    menu.addSectionHeader (tr ("Solo questa traccia", "Current track only"));
    menu.addItem (20, tr ("Esporta PDF traccia corrente (Note + Immagini)...", "Export current track PDF (Notes + Images)..."));
    menu.addItem (1,  tr ("Esporta scheda riutilizzabile (.tracknotes)...",    "Export reusable card (.tracknotes)..."));

    juce::Component::SafePointer<SettingsBar> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportButton),
                        [safeThis] (int result)
                        {
                            if (safeThis == nullptr)
                                return;

                            if (result == 1 && safeThis->onExportCardClicked)
                                safeThis->onExportCardClicked();
                            else if (result == 10 && safeThis->onExportPdfChosen)
                                safeThis->onExportPdfChosen (true, PdfContentMode::NotesAndImages);
                            else if (result == 11 && safeThis->onExportPdfChosen)
                                safeThis->onExportPdfChosen (true, PdfContentMode::NotesOnly);
                            else if (result == 12 && safeThis->onExportPdfChosen)
                                safeThis->onExportPdfChosen (true, PdfContentMode::ImagesOnly);
                            else if (result == 20 && safeThis->onExportPdfChosen)
                                safeThis->onExportPdfChosen (false, PdfContentMode::NotesAndImages);
                        });
}

void SettingsBar::showImportMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, tr ("Sostituisci scheda corrente...",         "Replace current card..."));
    menu.addItem (2, tr ("Unisci a note e immagini correnti...",  "Merge into current notes & images..."));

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
