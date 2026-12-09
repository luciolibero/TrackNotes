#include "WifiQrOverlay.h"
#include "../Model/Localization.h"
#include "../Model/QrCodeGenerator.h"
#include "Theme.h"

#include <algorithm>

namespace tracknotes
{

WifiQrOverlay::WifiQrOverlay()
{
    setVisible (false);
    setWantsKeyboardFocus (true);

    closeIconButton.onClick = [this] { closeAndStopServer(); };
    addAndMakeVisible (closeIconButton);

    urlBox.setReadOnly (true);
    urlBox.setMultiLine (false);
    urlBox.setFont (juce::Font (juce::FontOptions (12.0f)));
    urlBox.setIndents (8, 5);
    addAndMakeVisible (urlBox);

    copyUrlButton.setColour (juce::TextButton::buttonColourId, theme::accent);
    copyUrlButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    copyUrlButton.onClick = [this]
    {
        if (urlBox.getText().isNotEmpty())
            juce::SystemClipboard::copyTextToClipboard (urlBox.getText());
    };
    addAndMakeVisible (copyUrlButton);

    closeButton.onClick = [this] { closeAndStopServer(); };
    addAndMakeVisible (closeButton);

    server.onUploadEvent = [this] (const WifiUploadServer::UploadEvent& ev)
    {
        juce::String kindStr = (ev.kind == WifiUploadServer::UploadEvent::Kind::Photo)
                                   ? tr ("Foto -> ", "Photo -> ")
                                   : ((ev.kind == WifiUploadServer::UploadEvent::Kind::AudioMemo)
                                          ? tr ("Audio -> ", "Audio -> ")
                                          : tr ("Nota -> ", "Note -> "));
        lastEventSummary = kindStr + ev.trackHeading + ": " + ev.summary;
        if (onUploadReceived)
            onUploadReceived (ev);
        repaint();
    };

    server.onServerStopped = [this]
    {
        repaint();
    };

    refreshLanguage();
}

WifiQrOverlay::~WifiQrOverlay()
{
    stopTimer();
    server.stopServer();
}

void WifiQrOverlay::refreshLanguage()
{
    closeIconButton.setTooltip (tr ("Chiudi e ferma server Wi-Fi (Esc)", "Close and stop Wi-Fi server (Esc)"));
    copyUrlButton.setButtonText (tr ("Copia URL", "Copy URL"));
    copyUrlButton.setTooltip (tr ("Copia il link locale negli appunti", "Copy local Wi-Fi link to clipboard"));
    closeButton.setButtonText (tr ("Chiudi & Disattiva", "Close & Stop"));
    repaint();
}

void WifiQrOverlay::openForInstance (int defaultInstanceNumber)
{
    lastEventSummary.clear();
    serverFailed = ! server.startServer (defaultInstanceNumber);

    if (! serverFailed)
    {
        const auto url = server.getSessionUrl();
        urlBox.setText (url, juce::dontSendNotification);
        const auto matrix = QrCodeGenerator::encodeText (url);
        qrImage = QrCodeGenerator::renderToImage (matrix, 224, 4);
        startTimer (1000);
    }
    else
    {
        urlBox.setText (tr ("Impossibile avviare il server locale (porta bloccata).",
                            "Unable to start local HTTP server (port unavailable)."),
                        juce::dontSendNotification);
        qrImage = {};
    }

    refreshLanguage();
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
    resized();
    repaint();
}

void WifiQrOverlay::closeAndStopServer()
{
    stopTimer();
    server.stopServer();
    setVisible (false);
}

void WifiQrOverlay::timerCallback()
{
    if (! server.isRunning())
    {
        stopTimer();
        repaint();
        return;
    }
    repaint();
}

juce::Rectangle<int> WifiQrOverlay::getCardBounds() const
{
    const int w = std::clamp (getWidth() - 56, 520, 650);
    const int h = std::clamp (getHeight() - 48, 370, 440);
    return juce::Rectangle<int> (0, 0, w, h).withCentre (getLocalBounds().getCentre());
}

void WifiQrOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xdc0b0d13));

    auto card = getCardBounds();
    const float radius = 10.0f;

    g.setColour (juce::Colours::black.withAlpha (0.48f));
    g.fillRoundedRectangle (card.toFloat().expanded (2.0f).translated (0.0f, 4.0f), radius + 2.0f);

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

    auto badge = juce::Rectangle<float> (static_cast<float> (header.getX() + 16),
                                         static_cast<float> (header.getCentreY() - 15),
                                         32.0f, 30.0f);
    g.setColour (theme::accent);
    g.fillRoundedRectangle (badge, 7.0f);
    g.setColour (juce::Colours::white);
    g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
    g.drawText ("QR", badge, juce::Justification::centred, false);

    auto titleArea = header.withTrimmedLeft (58).withTrimmedRight (52).reduced (0, 8);
    g.setColour (theme::textPrimary);
    g.setFont (juce::Font (juce::FontOptions (15.5f, juce::Font::bold)));
    g.drawText (tr ("TrackNotes by CQLab \xe2\x80\x94 Live Room Wi-Fi",
                    "TrackNotes by CQLab \xe2\x80\x94 Live Room Wi-Fi"),
                titleArea.removeFromTop (22), juce::Justification::centredLeft, false);

    g.setColour (theme::textSecondary);
    g.setFont (juce::Font (juce::FontOptions (11.5f)));
    g.drawText (tr ("Stessa rete Wi-Fi  \xc2\xb7  Zero cloud, zero app  \xc2\xb7  Invia foto, note vocali e testo a qualsiasi traccia DAW",
                    "Same Wi-Fi network  \xc2\xb7  Zero cloud, zero app  \xc2\xb7  Send photos, voice memos & notes to any DAW track"),
                titleArea, juce::Justification::centredLeft, false);

    // Body area
    auto fullCard = getCardBounds();
    auto footer = fullCard.removeFromBottom (56);
    g.setColour (theme::border);
    g.drawHorizontalLine (footer.getY(), static_cast<float> (footer.getX()), static_cast<float> (footer.getRight()));

    auto body = fullCard.withTrimmedTop (56).reduced (18, 14);
    auto qrCol = body.removeFromLeft (220);
    body.removeFromLeft (18);

    // White QR card
    auto qrBox = qrCol.withSizeKeepingCentre (212, 212).toFloat();
    g.setColour (juce::Colours::white);
    g.fillRoundedRectangle (qrBox, 10.0f);
    if (qrImage.isValid())
    {
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality); // crisp pixel-perfect QR modules
        g.drawImageWithin (qrImage,
                           static_cast<int> (qrBox.getX() + 6), static_cast<int> (qrBox.getY() + 6),
                           static_cast<int> (qrBox.getWidth() - 12), static_cast<int> (qrBox.getHeight() - 12),
                           juce::RectanglePlacement::centred);
    }

    // Right column instructions & live stats
    auto info = body.withTrimmedBottom (40);

    // Live status pill
    auto statusRow = info.removeFromTop (24);
    const bool active = server.isRunning();
    g.setColour (active ? theme::success : theme::danger);
    g.fillEllipse (static_cast<float> (statusRow.getX()), static_cast<float> (statusRow.getCentreY() - 5), 10.0f, 10.0f);

    const int remSec = server.getRemainingTimeoutSeconds();
    const juce::String timerStr = juce::String (remSec / 60) + ":" + (remSec % 60 < 10 ? "0" : "") + juce::String (remSec % 60);
    const juce::String statusTxt = active
                                       ? (tr ("Server Wi-Fi attivo  \xc2\xb7  Auto-stop tra ", "Wi-Fi Server live  \xc2\xb7  Auto-stop in ") + timerStr)
                                       : tr ("Server fermo / scaduto", "Server stopped / expired");
    g.setColour (active ? theme::success : theme::danger);
    g.setFont (juce::Font (juce::FontOptions (12.2f, juce::Font::bold)));
    g.drawText (statusTxt, statusRow.withTrimmedLeft (16), juce::Justification::centredLeft, false);

    info.removeFromTop (8);

    const juce::String steps = tr (
        "1. Inquadra il QR con la fotocamera di iPhone o Android.\n\n"
        "2. Scegli sul telefono su quale traccia TrackNotes della DAW inviare (puoi cambiare traccia dalla sala ripresa!).\n\n"
        "3. Scatta foto di microfonazioni/ampli, invia note vocali o aggiungi note rapide: arrivano subito nella DAW.",
        "1. Scan this QR code with your iPhone or Android camera.\n\n"
        "2. Pick which DAW TrackNotes track to target right from your phone (switch tracks freely from the live room!).\n\n"
        "3. Snap miking/amp photos, send voice memos, or append quick notes: they land straight inside your DAW.");

    g.setColour (theme::textPrimary);
    g.setFont (juce::Font (juce::FontOptions (12.3f)));
    g.drawFittedText (steps, info.removeFromTop (136), juce::Justification::topLeft, 9, 1.0f);

    // Live counters card
    auto statsCard = info.removeFromTop (48).toFloat();
    g.setColour (theme::bgCard);
    g.fillRoundedRectangle (statsCard, 6.0f);
    g.setColour (theme::border);
    g.drawRoundedRectangle (statsCard.reduced (0.5f), 6.0f, 1.0f);

    const juce::String counts = tr ("Ricevuti:  ", "Received:  ")
        + juce::String (server.getReceivedPhotoCount()) + tr (" foto  \xc2\xb7  ", " photos  \xc2\xb7  ")
        + juce::String (server.getReceivedAudioCount()) + tr (" audio  \xc2\xb7  ", " audio  \xc2\xb7  ")
        + juce::String (server.getReceivedNoteCount())  + tr (" note", " notes");

    auto scInner = statsCard.reduced (10.0f, 5.0f).toNearestInt();
    g.setColour (theme::accent);
    g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    g.drawText (counts, scInner.removeFromTop (18), juce::Justification::centredLeft, false);

    g.setColour (lastEventSummary.isNotEmpty() ? theme::success : theme::textMuted);
    g.setFont (juce::Font (juce::FontOptions (11.2f)));
    g.drawFittedText (lastEventSummary.isNotEmpty()
                          ? lastEventSummary
                          : tr ("In attesa di invii dal telefono...", "Waiting for phone uploads..."),
                      scInner, juce::Justification::centredLeft, 1);

    g.setColour (theme::borderLight);
    g.drawRoundedRectangle (getCardBounds().toFloat().reduced (0.5f), radius, 1.0f);
}

void WifiQrOverlay::resized()
{
    auto card = getCardBounds();
    auto header = card.removeFromTop (56);
    closeIconButton.setBounds (header.removeFromRight (44).reduced (8, 13));

    auto footer = card.removeFromBottom (56).reduced (18, 12);
    closeButton.setBounds (footer.removeFromRight (148));

    auto body = card.reduced (18, 14);
    body.removeFromLeft (238);
    auto urlRow = body.removeFromBottom (28);
    copyUrlButton.setBounds (urlRow.removeFromRight (84));
    urlRow.removeFromRight (6);
    urlBox.setBounds (urlRow);
}

bool WifiQrOverlay::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        closeAndStopServer();
        return true;
    }
    return false;
}

void WifiQrOverlay::mouseDown (const juce::MouseEvent& event)
{
    if (! getCardBounds().contains (event.getPosition()))
        closeAndStopServer();
}

} // namespace tracknotes
