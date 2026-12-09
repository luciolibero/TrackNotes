#include "HelpOverlay.h"
#include "../Model/Localization.h"
#include "Theme.h"

namespace tracknotes
{

namespace
{
    struct HelpStep
    {
        const char* titleIt;
        const char* bodyIt;
        const char* titleEn;
        const char* bodyEn;
    };

    constexpr HelpStep kHelpSteps[] =
    {
        {
            "1. Salvataggio automatico nella DAW + Template & Checklist",
            "Note, stato traccia, tag, checklist e foto vengono salvati nel progetto DAW con latenza zero. Usa 'Template' per inserire setup pronti o salvare i tuoi.",
            "1. Native DAW Recall + Studio Templates & Checklist",
            "Notes, track status, tags, recall checklist and photos are stored inside the DAW project with zero latency. Use 'Template' for presets or save your own."
        },
        {
            "2. Panoramica Live Sessione (tab Sessione)",
            "Clicca 'Sessione (N)' in alto per vedere, cercare, filtrare per stato/tag e modificare live tutte le tracce TrackNotes da un'unica finestra.",
            "2. Live Session Overview (Session tab)",
            "Click 'Session (N)' at the top to browse, search, filter by status/tags and live-edit all TrackNotes tracks across the DAW from one window."
        },
        {
            "3. Foto, Lightbox & Annotazioni grafiche (v1.4.0)",
            "Trascina foto o clicca '+ Aggiungi' (EXIF auto + 3 preset). Nel Lightbox: zoom 500%, rotazione 90°, Freccia/Cerchio/Box/Testo/Matita (salvati anche in JPG e PDF!).",
            "3. Photos, Lightbox & Vector Annotations (v1.4.0)",
            "Drop photos or click '+ Add' (auto-EXIF + 3 presets). In Lightbox: 500% zoom, 90° rotate, Arrow/Circle/Box/Text/Draw tools (exported to JPG & PDF!)."
        },
        {
            "4. Live Room QR Wi-Fi, Audio Memo & Export PDF (v2.0.0)",
            "Clicca 'QR' per inviare foto, note vocali e testo dallo smartphone a qualsiasi traccia (Wi-Fi locale, zero cloud), registra Audio Memo dal bus DAW ed esporta il PDF!",
            "4. Live Room Wi-Fi QR, Audio Memos & Session PDF (v2.0.0)",
            "Click 'QR' to send photos, voice memos & notes from your phone to any DAW track (local Wi-Fi, zero cloud), record DAW bus Audio Memos, and export Session PDFs!"
        }
    };

    const juce::Colour kKofiAccent (0xffff5e5b);
} // namespace

HelpOverlay::HelpOverlay()
{
    setWantsKeyboardFocus (true);

    closeIconButton.onClick = [this] { close(); };
    addAndMakeVisible (closeIconButton);

    kofiButton.setColour (juce::TextButton::buttonColourId, kKofiAccent);
    kofiButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    kofiButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    kofiButton.onClick = []
    {
        juce::URL (kKofiUrl).launchInDefaultBrowser();
    };
    addAndMakeVisible (kofiButton);

    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (closeButton);

    refreshLanguage();
}

void HelpOverlay::refreshLanguage()
{
    closeIconButton.setTooltip (tr ("Chiudi guida (Esc)", "Close guide (Esc)"));
    kofiButton.setButtonText (tr ("Supporta su Ko-fi  \xc2\xb7  ko-fi.com/lucio54341",
                                  "Support on Ko-fi  \xc2\xb7  ko-fi.com/lucio54341"));
    kofiButton.setTooltip (tr ("Apri la pagina Ko-fi di CQLab nel browser",
                               "Open CQLab's Ko-fi page in your browser"));
    closeButton.setButtonText (tr ("Chiudi", "Close"));
    closeButton.setTooltip (tr ("Chiudi guida", "Close guide"));
    repaint();
}

void HelpOverlay::open()
{
    refreshLanguage();
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
    resized();
    repaint();
}

void HelpOverlay::close()
{
    setVisible (false);
}

juce::Rectangle<int> HelpOverlay::getCardBounds() const
{
    const int w = std::clamp (getWidth() - 56, 480, 640);
    const int h = std::clamp (getHeight() - 48, 370, 456);
    return juce::Rectangle<int> (0, 0, w, h).withCentre (getLocalBounds().getCentre());
}

void HelpOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xdc0b0d13));

    auto card = getCardBounds();
    const float radius = 10.0f;

    // Subtle drop shadow
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (card.toFloat().expanded (2.0f).translated (0.0f, 4.0f), radius + 2.0f);

    // Card surface
    g.setColour (theme::bgPanel);
    g.fillRoundedRectangle (card.toFloat(), radius);

    // Header band
    auto header = card.removeFromTop (56);
    {
        g.saveState();
        juce::Path clip;
        clip.addRoundedRectangle (getCardBounds().toFloat(), radius);
        g.reduceClipRegion (clip);

        g.setColour (theme::bgHeader);
        g.fillRect (header);
        g.setColour (theme::border);
        g.drawHorizontalLine (header.getBottom() - 1,
                              static_cast<float> (header.getX()),
                              static_cast<float> (header.getRight()));
        g.restoreState();
    }

    // TN badge in header
    auto badge = juce::Rectangle<float> (static_cast<float> (header.getX() + 16),
                                         static_cast<float> (header.getCentreY() - 15),
                                         32.0f, 30.0f);
    g.setColour (theme::accent);
    g.fillRoundedRectangle (badge, 7.0f);
    g.setColour (juce::Colours::white);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText ("TN", badge, juce::Justification::centred, false);

    auto titleArea = header.withTrimmedLeft (58).withTrimmedRight (52).reduced (0, 8);
    g.setColour (theme::textPrimary);
    g.setFont (juce::Font (juce::FontOptions (15.5f, juce::Font::bold)));
    g.drawText (tr ("TrackNotes \xe2\x80\x94 Guida rapida", "TrackNotes \xe2\x80\x94 Quick Guide"),
                titleArea.removeFromTop (22),
                juce::Justification::centredLeft, false);

    g.setColour (theme::textSecondary);
    g.setFont (juce::Font (juce::FontOptions (11.5f)));
    g.drawText (juce::String::fromUTF8 ("TrackNotes by CQLab  \xc2\xb7  VST3 / AU / AAX  \xc2\xb7  v2.0.0"),
                titleArea,
                juce::Justification::centredLeft, false);

    // Footer band
    auto fullCard = getCardBounds();
    auto footer = fullCard.removeFromBottom (58);
    g.setColour (theme::border);
    g.drawHorizontalLine (footer.getY(),
                          static_cast<float> (footer.getX()),
                          static_cast<float> (footer.getRight()));

    // Steps body
    auto body = fullCard.withTrimmedTop (56).reduced (18, 12);
    const int stepCount = static_cast<int> (std::size (kHelpSteps));
    const int rowGap = 8;
    const int rowHeight = (body.getHeight() - rowGap * (stepCount - 1)) / stepCount;

    for (int i = 0; i < stepCount; ++i)
    {
        auto row = body.removeFromTop (rowHeight);
        if (i + 1 < stepCount)
            body.removeFromTop (rowGap);

        g.setColour (theme::bgCard);
        g.fillRoundedRectangle (row.toFloat(), 6.0f);
        g.setColour (theme::border);
        g.drawRoundedRectangle (row.toFloat().reduced (0.5f), 6.0f, 1.0f);

        auto inner = row.reduced (12, 6);
        g.setColour (theme::accent);
        g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
        g.drawText (tr (kHelpSteps[i].titleIt, kHelpSteps[i].titleEn),
                    inner.removeFromTop (18),
                    juce::Justification::centredLeft, false);

        g.setColour (theme::textPrimary);
        g.setFont (juce::Font (juce::FontOptions (11.8f)));
        g.drawFittedText (tr (kHelpSteps[i].bodyIt, kHelpSteps[i].bodyEn),
                          inner,
                          juce::Justification::topLeft, 3, 1.0f);
    }

    // Outer card border
    g.setColour (theme::borderLight);
    g.drawRoundedRectangle (getCardBounds().toFloat().reduced (0.5f), radius, 1.0f);
}

void HelpOverlay::resized()
{
    auto card = getCardBounds();
    auto header = card.removeFromTop (56);
    closeIconButton.setBounds (header.removeFromRight (44).reduced (8, 13));

    auto footer = card.removeFromBottom (58).reduced (18, 12);
    closeButton.setBounds (footer.removeFromRight (88));
    footer.removeFromRight (10);
    kofiButton.setBounds (footer.removeFromLeft (juce::jmin (290, footer.getWidth())));
}

bool HelpOverlay::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }
    return false;
}

void HelpOverlay::mouseDown (const juce::MouseEvent& event)
{
    if (! getCardBounds().contains (event.getPosition()))
        close();
}

} // namespace tracknotes
