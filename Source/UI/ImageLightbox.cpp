#include "ImageLightbox.h"
#include "Theme.h"
#include "../Model/ImageCompressor.h"
#include "../Model/Localization.h"

#include <algorithm>

namespace tracknotes
{

ImageLightbox::ImageLightbox()
{
    setVisible (false);
    setWantsKeyboardFocus (true);

    captionEditor.setMultiLine (false);
    captionEditor.setReturnKeyStartsNewLine (false);
    captionEditor.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
    captionEditor.setTextToShowWhenEmpty ("Aggiungi didascalia (es. Settaggi compressore 1176)...", theme::textMuted);
    captionEditor.setIndents (8, 5);
    captionEditor.onTextChange = [this]
    {
        if (currentIndex < cachedImages.size())
        {
            auto& img = cachedImages[currentIndex];
            img.caption = captionEditor.getText();
            if (onCaptionChanged)
                onCaptionChanged (img.id, img.caption);
        }
    };
    addAndMakeVisible (captionEditor);

    metaLabel.setFont (juce::Font (juce::FontOptions (12.0f)));
    metaLabel.setColour (juce::Label::textColourId, theme::textSecondary);
    metaLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (metaLabel);

    zoomOutButton.setTooltip ("Riduci zoom");
    zoomOutButton.onClick = [this] { adjustZoom (1.0f / 1.25f); };
    addAndMakeVisible (zoomOutButton);

    zoomResetButton.setTooltip ("Adatta alla finestra");
    zoomResetButton.onClick = [this] { resetZoomAndPan(); };
    addAndMakeVisible (zoomResetButton);

    zoomInButton.setTooltip ("Aumenta zoom");
    zoomInButton.onClick = [this] { adjustZoom (1.25f); };
    addAndMakeVisible (zoomInButton);

    rotateButton.setTooltip ("Ruota l'immagine di 90 gradi in senso orario");
    rotateButton.onClick = [this]
    {
        if (currentIndex >= cachedImages.size() || ! onRotateRequested)
            return;

        NoteImage updated;
        if (onRotateRequested (cachedImages[currentIndex].id, updated))
        {
            cachedImages[currentIndex] = std::move (updated);
            loadCurrentImage();
        }
    };
    addAndMakeVisible (rotateButton);

    saveCopyButton.setTooltip ("Salva una copia JPEG di questa immagine su disco");
    saveCopyButton.onClick = [this]
    {
        if (currentIndex < cachedImages.size() && onSaveCopyRequested)
            onSaveCopyRequested (cachedImages[currentIndex]);
    };
    addAndMakeVisible (saveCopyButton);

    deleteButton.setColour (juce::TextButton::buttonColourId, theme::danger);
    deleteButton.setTooltip ("Rimuovi questa immagine dalla scheda della traccia");
    deleteButton.onClick = [this]
    {
        if (currentIndex >= cachedImages.size())
            return;

        const auto idToRemove = cachedImages[currentIndex].id;
        cachedImages.erase (cachedImages.begin() + static_cast<std::ptrdiff_t> (currentIndex));

        if (onDeleteRequested)
            onDeleteRequested (idToRemove);

        if (cachedImages.empty())
        {
            close();
        }
        else
        {
            if (currentIndex >= cachedImages.size())
                currentIndex = cachedImages.size() - 1;
            loadCurrentImage();
        }
    };
    addAndMakeVisible (deleteButton);

    closeButton.setTooltip ("Chiudi anteprima (Esc)");
    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (closeButton);

    prevButton.setTooltip ("Immagine precedente");
    prevButton.onClick = [this]
    {
        if (cachedImages.size() > 1)
        {
            currentIndex = (currentIndex == 0) ? (cachedImages.size() - 1) : (currentIndex - 1);
            loadCurrentImage();
        }
    };
    addAndMakeVisible (prevButton);

    nextButton.setTooltip ("Immagine successiva");
    nextButton.onClick = [this]
    {
        if (cachedImages.size() > 1)
        {
            currentIndex = (currentIndex + 1) % cachedImages.size();
            loadCurrentImage();
        }
    };
    addAndMakeVisible (nextButton);

    refreshLanguage();
}

void ImageLightbox::refreshLanguage()
{
    captionEditor.setTextToShowWhenEmpty (tr ("Aggiungi didascalia (es. Settaggi compressore 1176)...",
                                              "Add caption (e.g. 1176 compressor settings)..."),
                                          theme::textMuted);
    zoomOutButton.setTooltip (tr ("Riduci zoom", "Zoom out"));
    zoomResetButton.setTooltip (tr ("Adatta alla finestra", "Fit to window"));
    zoomInButton.setTooltip (tr ("Aumenta zoom", "Zoom in"));
    rotateButton.setButtonText (tr ("Ruota", "Rotate"));
    rotateButton.setTooltip (tr ("Ruota l'immagine di 90 gradi in senso orario",
                                 "Rotate image 90 degrees clockwise"));
    saveCopyButton.setButtonText (tr ("Salva JPG", "Save JPG"));
    saveCopyButton.setTooltip (tr ("Salva una copia JPEG di questa immagine su disco",
                                   "Save a JPEG copy of this image to disk"));
    deleteButton.setButtonText (tr ("Elimina", "Delete"));
    deleteButton.setTooltip (tr ("Rimuovi questa immagine dalla scheda della traccia",
                                 "Remove this image from this track card"));
    closeButton.setTooltip (tr ("Chiudi anteprima (Esc)", "Close preview (Esc)"));
    prevButton.setTooltip (tr ("Immagine precedente", "Previous image"));
    nextButton.setTooltip (tr ("Immagine successiva", "Next image"));
    captionEditor.repaint();
}

void ImageLightbox::openWithImages (const std::vector<NoteImage>& images, size_t startIndex)
{
    if (images.empty())
        return;

    cachedImages = images;
    currentIndex = std::min (startIndex, cachedImages.size() - 1);

    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
    loadCurrentImage();
}

void ImageLightbox::close()
{
    setVisible (false);
    currentDecoded = {};
    cachedImages.clear();
    if (onClosed)
        onClosed();
}

void ImageLightbox::loadCurrentImage()
{
    if (currentIndex >= cachedImages.size())
    {
        currentDecoded = {};
        return;
    }

    const auto& img = cachedImages[currentIndex];
    currentDecoded = ImageCompressor::decodeFromMemory (img.jpegData);
    captionEditor.setText (img.caption, juce::dontSendNotification);

    const auto sep = juce::String::fromUTF8 ("  \xc2\xb7  ");
    juce::String meta;
    meta << static_cast<int> (currentIndex + 1) << "/" << static_cast<int> (cachedImages.size())
         << sep << img.width << "x" << img.height
         << sep << ImageCompressor::formatByteSize (img.getByteSize());
    metaLabel.setText (meta, juce::dontSendNotification);

    const bool multi = cachedImages.size() > 1;
    prevButton.setVisible (multi);
    nextButton.setVisible (multi);

    resetZoomAndPan();
}

void ImageLightbox::resetZoomAndPan()
{
    zoomFactor = 1.0f;
    panOffset = {};
    zoomResetButton.setButtonText ("100%");
    repaint();
}

void ImageLightbox::adjustZoom (float factor)
{
    zoomFactor = juce::jlimit (1.0f, 5.0f, zoomFactor * factor);
    if (zoomFactor <= 1.01f)
    {
        zoomFactor = 1.0f;
        panOffset = {};
    }
    else
    {
        clampPan();
    }

    zoomResetButton.setButtonText (juce::String (juce::roundToInt (zoomFactor * 100.0f)) + "%");
    repaint();
}

void ImageLightbox::clampPan()
{
    const auto canvas = getCanvasBounds().toFloat();
    const float maxPanX = std::max (0.0f, (canvas.getWidth() * (zoomFactor - 1.0f)) * 0.55f);
    const float maxPanY = std::max (0.0f, (canvas.getHeight() * (zoomFactor - 1.0f)) * 0.55f);
    panOffset.x = juce::jlimit (-maxPanX, maxPanX, panOffset.x);
    panOffset.y = juce::jlimit (-maxPanY, maxPanY, panOffset.y);
}

juce::Rectangle<int> ImageLightbox::getCanvasBounds() const
{
    return getLocalBounds().withTrimmedTop (56).reduced (54, 16);
}

void ImageLightbox::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xea0b0d13));

    // Top bar
    auto topBar = getLocalBounds().removeFromTop (52);
    g.setColour (theme::bgHeader);
    g.fillRect (topBar);
    g.setColour (theme::border);
    g.drawHorizontalLine (topBar.getBottom() - 1, 0.0f, static_cast<float> (getWidth()));

    // Image canvas
    auto canvas = getCanvasBounds();
    g.setColour (theme::bgInput);
    g.fillRoundedRectangle (canvas.toFloat(), 8.0f);
    g.setColour (theme::border);
    g.drawRoundedRectangle (canvas.toFloat(), 8.0f, 1.0f);

    if (currentDecoded.isValid())
    {
        g.saveState();
        g.reduceClipRegion (canvas.reduced (2));

        const float imgW = static_cast<float> (currentDecoded.getWidth());
        const float imgH = static_cast<float> (currentDecoded.getHeight());
        const float fitScale = std::min (static_cast<float> (canvas.getWidth() - 16) / imgW,
                                         static_cast<float> (canvas.getHeight() - 16) / imgH);
        const float drawW = imgW * fitScale * zoomFactor;
        const float drawH = imgH * fitScale * zoomFactor;

        const float cx = static_cast<float> (canvas.getCentreX()) + panOffset.x;
        const float cy = static_cast<float> (canvas.getCentreY()) + panOffset.y;

        juce::Rectangle<float> dest (cx - drawW * 0.5f, cy - drawH * 0.5f, drawW, drawH);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (currentDecoded, dest, juce::RectanglePlacement::stretchToFit);

        g.restoreState();
    }
    else
    {
        g.setColour (theme::textMuted);
        g.setFont (juce::Font (juce::FontOptions (14.0f)));
        g.drawText ("Immagine non disponibile", canvas, juce::Justification::centred, false);
    }

    // Subtle bottom hint
    g.setColour (theme::textMuted);
    g.setFont (juce::Font (juce::FontOptions (11.5f)));
    g.drawText (juce::String::fromUTF8 ("Rotella mouse: zoom  \xc2\xb7  Doppio clic: 2x / adatta  \xc2\xb7  Trascina per spostare  \xc2\xb7  Esc per chiudere"),
                getLocalBounds().removeFromBottom (18),
                juce::Justification::centred, false);
}

void ImageLightbox::resized()
{
    auto topBar = getLocalBounds().removeFromTop (52).reduced (12, 10);
    const int gap = 6;

    auto closeArea = topBar.removeFromRight (32);
    topBar.removeFromRight (gap);
    auto deleteArea = topBar.removeFromRight (66);
    topBar.removeFromRight (gap);
    auto saveArea = topBar.removeFromRight (78);
    topBar.removeFromRight (gap);
    auto rotateArea = topBar.removeFromRight (56);
    topBar.removeFromRight (gap + 4);
    auto zoomInArea = topBar.removeFromRight (28);
    topBar.removeFromRight (4);
    auto zoomResetArea = topBar.removeFromRight (52);
    topBar.removeFromRight (4);
    auto zoomOutArea = topBar.removeFromRight (28);
    topBar.removeFromRight (gap + 4);
    auto metaArea = topBar.removeFromRight (150);
    topBar.removeFromRight (gap + 4);

    captionEditor.setBounds (topBar);
    metaLabel.setBounds (metaArea);
    zoomOutButton.setBounds (zoomOutArea);
    zoomResetButton.setBounds (zoomResetArea);
    zoomInButton.setBounds (zoomInArea);
    rotateButton.setBounds (rotateArea);
    saveCopyButton.setBounds (saveArea);
    deleteButton.setBounds (deleteArea);
    closeButton.setBounds (closeArea);

    auto canvas = getCanvasBounds();
    const int navW = 34;
    const int navH = 56;
    const int navY = canvas.getCentreY() - navH / 2;
    prevButton.setBounds (10, navY, navW, navH);
    nextButton.setBounds (getWidth() - 10 - navW, navY, navW, navH);
}

bool ImageLightbox::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }

    if (! captionEditor.hasKeyboardFocus (true))
    {
        if (key == juce::KeyPress::leftKey && cachedImages.size() > 1)
        {
            prevButton.triggerClick();
            return true;
        }
        if (key == juce::KeyPress::rightKey && cachedImages.size() > 1)
        {
            nextButton.triggerClick();
            return true;
        }
    }

    return false;
}

void ImageLightbox::mouseDown (const juce::MouseEvent& event)
{
    if (getCanvasBounds().contains (event.getPosition()))
    {
        isDraggingImage = (zoomFactor > 1.01f);
        dragStartMouse = event.getPosition();
        dragStartPan = panOffset;
    }
    else if (event.y > 52)
    {
        close();
    }
}

void ImageLightbox::mouseDrag (const juce::MouseEvent& event)
{
    if (! isDraggingImage)
        return;

    auto delta = event.getPosition() - dragStartMouse;
    panOffset = { dragStartPan.x + static_cast<float> (delta.x),
                  dragStartPan.y + static_cast<float> (delta.y) };
    clampPan();
    repaint();
}

void ImageLightbox::mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    if (! getCanvasBounds().contains (event.getPosition()))
        return;

    if (wheel.deltaY > 0.0f)
        adjustZoom (1.15f);
    else if (wheel.deltaY < 0.0f)
        adjustZoom (1.0f / 1.15f);
}

void ImageLightbox::mouseDoubleClick (const juce::MouseEvent& event)
{
    if (! getCanvasBounds().contains (event.getPosition()))
        return;

    if (zoomFactor > 1.05f)
        resetZoomAndPan();
    else
        adjustZoom (2.2f);
}

} // namespace tracknotes
