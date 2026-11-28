#include "HelpOverlay.h"
#include "Theme.h"

#include <algorithm>

namespace tracknotes
{

namespace
{
    inline const juce::Colour kKofiAccent { 0xffff5e5b };

    struct HelpItem
    {
        const char* titleUtf8;
        const char* bodyUtf8;
    };

    constexpr HelpItem kHelpItems[] = {
        {
            "1. Salvataggio automatico nella DAW",
            "Titolo, note testuali e immagini vengono salvati direttamente nel file del progetto della DAW (nessuna cartella esterna richiesta) con audio pass-through a latenza zero."
        },
        {
            "2. Foto dei settaggi e compressione",
            "Trascina una o pi\xc3\xb9 immagini sulla finestra oppure clicca '+ Aggiungi'. Le foto da smartphone vengono raddrizzate automaticamente (EXIF) e compresse in base al preset scelto (Compatto, Bilanciato, Alta). Premi 'Ricomp.' per ottimizzare le foto gi\xc3\xa0 inserite."
        },
        {
            "3. Zoom, rotazione e didascalie",
            "Clicca una miniatura per aprirla a schermo intero: usa la rotella del mouse o il doppio clic per lo zoom, trascina per spostarti, modifica la didascalia, usa 'Ruota' (90\xc2\xb0) o 'Salva JPG' per esportare una copia."
        },
        {
            "4. Esporta PDF di tutta la sessione e schede (.tracknotes)",
            "Dal menu 'Esporta' puoi creare un PDF traccia per traccia con tutte le istanze caricate nella DAW (Note + Immagini, Solo Note o Solo Immagini) oppure esportare/importare singole schede .tracknotes tra progetti diversi."
        }
    };
} // namespace

HelpOverlay::HelpOverlay()
{
    setVisible (false);
    setWantsKeyboardFocus (true);

    closeIconButton.setTooltip ("Chiudi guida (Esc)");
    closeIconButton.onClick = [this] { close(); };
    addAndMakeVisible (closeIconButton);

    kofiButton.setButtonText (juce::String::fromUTF8 ("Supporta su Ko-fi  \xc2\xb7  ko-fi.com/lucio54341"));
    kofiButton.setColour (juce::TextButton::buttonColourId, kKofiAccent);
    kofiButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    kofiButton.setTooltip ("Apri la pagina Ko-fi di Lucio Ardito nel browser");
    kofiButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    kofiButton.onClick = []
    {
        juce::URL (kKofiUrl).launchInDefaultBrowser();
    };
    addAndMakeVisible (kofiButton);

    closeButton.setTooltip ("Chiudi guida");
    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (closeButton);
}

void HelpOverlay::open()
{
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
    const int w = std::clamp (getWidth() - 56, 460, 620);
    const int h = std::clamp (getHeight() - 48, 360, 440);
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
    g.drawText (juce::String::fromUTF8 ("TrackNotes \xe2\x80\x94 Guida rapida"),
                titleArea.removeFromTop (22),
                juce::Justification::centredLeft, false);

    g.setColour (theme::textSecondary);
    g.setFont (juce::Font (juce::FontOptions (11.5f)));
    g.drawText (juce::String::fromUTF8 ("di Lucio Ardito  \xc2\xb7  VST3 / AU / AAX  \xc2\xb7  v1.2.0"),
                titleArea,
                juce::Justification::centredLeft, false);

    // Footer band
    auto fullCard = getCardBounds();
    auto footer = fullCard.removeFromBottom (58);
    g.setColour (theme::border);
    g.drawHorizontalLine (footer.getY(),
                          static_cast<float> (footer.getX()),
                          static_cast<float> (footer.getRight()));

    // Help items body
    auto body = fullCard.withTrimmedTop (56).reduced (18, 12);
    const int itemCount = static_cast<int> (std::size (kHelpItems));
    const int rowGap = 8;
    const int rowH = (body.getHeight() - rowGap * (itemCount - 1)) / itemCount;

    for (int i = 0; i < itemCount; ++i)
    {
        auto row = body.removeFromTop (rowH);
        if (i + 1 < itemCount)
            body.removeFromTop (rowGap);

        g.setColour (theme::bgCard.withAlpha (0.55f));
        g.fillRoundedRectangle (row.toFloat(), 7.0f);
        g.setColour (theme::border.withAlpha (0.85f));
        g.drawRoundedRectangle (row.toFloat().reduced (0.5f), 7.0f, 1.0f);

        auto inner = row.reduced (12, 6);
        auto itemTitle = inner.removeFromTop (18);

        g.setColour (theme::accent);
        g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
        g.drawText (juce::String::fromUTF8 (kHelpItems[i].titleUtf8),
                    itemTitle,
                    juce::Justification::centredLeft, false);

        g.setColour (theme::textPrimary.withAlpha (0.92f));
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.drawFittedText (juce::String::fromUTF8 (kHelpItems[i].bodyUtf8),
                          inner,
                          juce::Justification::topLeft,
                          3,
                          1.0f);
    }

    // Outer card border
    g.setColour (theme::borderLight);
    g.drawRoundedRectangle (getCardBounds().toFloat().reduced (0.5f), radius, 1.2f);
}

void HelpOverlay::resized()
{
    auto card = getCardBounds();

    auto header = card.removeFromTop (56).reduced (14, 12);
    closeIconButton.setBounds (header.removeFromRight (32));

    auto footer = card.removeFromBottom (58).reduced (16, 12);
    closeButton.setBounds (footer.removeFromRight (84));
    footer.removeFromRight (10);
    kofiButton.setBounds (footer.removeFromLeft (std::min (290, footer.getWidth())));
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
