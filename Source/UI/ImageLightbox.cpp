#include "ImageLightbox.h"
#include "Theme.h"
#include "../Model/ImageCompressor.h"
#include "../Model/Localization.h"

#include <algorithm>
#include <cmath>

namespace tracknotes
{

class ImageLightbox::ColorSwatchButton final : public juce::Button
{
public:
    ColorSwatchButton (juce::uint32 argb, const juce::String& name)
        : juce::Button (name), colour (argb)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setSelected (bool sel)
    {
        if (selected != sel)
        {
            selected = sel;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g, bool isHovered, bool) override
    {
        auto b = getLocalBounds().toFloat().reduced (2.0f);
        const float side = std::min (b.getWidth(), b.getHeight());
        auto circle = juce::Rectangle<float> (side, side).withCentre (b.getCentre());

        if (selected)
        {
            g.setColour (juce::Colours::white);
            g.drawEllipse (circle.expanded (1.5f), 2.0f);
        }
        else if (isHovered)
        {
            g.setColour (juce::Colours::white.withAlpha (0.55f));
            g.drawEllipse (circle.expanded (1.0f), 1.4f);
        }

        g.setColour (colour);
        g.fillEllipse (circle.reduced (1.5f));
    }

private:
    juce::Colour colour;
    bool selected = false;
};

ImageLightbox::ImageLightbox()
{
    setVisible (false);
    setWantsKeyboardFocus (true);

    captionEditor.setMultiLine (false);
    captionEditor.setReturnKeyStartsNewLine (false);
    captionEditor.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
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

    zoomOutButton.onClick = [this] { adjustZoom (1.0f / 1.25f); };
    addAndMakeVisible (zoomOutButton);

    zoomResetButton.onClick = [this] { resetZoomAndPan(); };
    addAndMakeVisible (zoomResetButton);

    zoomInButton.onClick = [this] { adjustZoom (1.25f); };
    addAndMakeVisible (zoomInButton);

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

    saveCopyButton.onClick = [this]
    {
        if (currentIndex < cachedImages.size() && onSaveCopyRequested)
            onSaveCopyRequested (cachedImages[currentIndex]);
    };
    addAndMakeVisible (saveCopyButton);

    deleteButton.setColour (juce::TextButton::buttonColourId, theme::danger);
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

    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (closeButton);

    // Annotation toolbar
    panToolButton.onClick      = [this] { setToolMode (ToolMode::Pan); };
    arrowToolButton.onClick    = [this] { setToolMode (ToolMode::Arrow); };
    circleToolButton.onClick   = [this] { setToolMode (ToolMode::Circle); };
    boxToolButton.onClick      = [this] { setToolMode (ToolMode::Box); };
    textToolButton.onClick     = [this] { setToolMode (ToolMode::Text); };
    freehandToolButton.onClick = [this] { setToolMode (ToolMode::Freehand); };

    addAndMakeVisible (panToolButton);
    addAndMakeVisible (arrowToolButton);
    addAndMakeVisible (circleToolButton);
    addAndMakeVisible (boxToolButton);
    addAndMakeVisible (textToolButton);
    addAndMakeVisible (freehandToolButton);

    auto makeSwatch = [this] (juce::uint32 argb, const char* name)
    {
        auto sw = std::make_unique<ColorSwatchButton> (argb, name);
        sw->onClick = [this, argb]
        {
            activeColourARGB = argb;
            updateToolButtonStyles();
        };
        addAndMakeVisible (sw.get());
        return sw;
    };

    swatchYellow = makeSwatch (PhotoAnnotationRenderer::kColorYellow, "Yellow");
    swatchRed    = makeSwatch (PhotoAnnotationRenderer::kColorRed,    "Red");
    swatchCyan   = makeSwatch (PhotoAnnotationRenderer::kColorCyan,   "Cyan");
    swatchGreen  = makeSwatch (PhotoAnnotationRenderer::kColorGreen,  "Green");

    undoButton.onClick = [this] { undoLastAnnotation(); };
    addAndMakeVisible (undoButton);

    clearAnnButton.onClick = [this] { clearAllAnnotations(); };
    addAndMakeVisible (clearAnnButton);

    annCountLabel.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    annCountLabel.setColour (juce::Label::textColourId, theme::textSecondary);
    annCountLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (annCountLabel);

    prevButton.onClick = [this]
    {
        if (cachedImages.size() > 1)
        {
            currentIndex = (currentIndex == 0) ? (cachedImages.size() - 1) : (currentIndex - 1);
            loadCurrentImage();
        }
    };
    addAndMakeVisible (prevButton);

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
    updateToolButtonStyles();
    updateAnnotationActionButtons();
}

ImageLightbox::~ImageLightbox() = default;

void ImageLightbox::refreshLanguage()
{
    captionEditor.setTextToShowWhenEmpty (tr ("Aggiungi didascalia (es. Settaggi compressore 1176)...",
                                              "Add caption (e.g. 1176 compressor settings)..."),
                                          theme::textMuted);
    zoomOutButton.setTooltip (tr ("Riduci zoom", "Zoom out"));
    zoomResetButton.setTooltip (tr ("Adatta alla finestra", "Fit to window"));
    zoomInButton.setTooltip (tr ("Aumenta zoom", "Zoom in"));
    rotateButton.setButtonText (tr ("Ruota", "Rotate"));
    rotateButton.setTooltip (tr ("Ruota l'immagine e tutte le annotazioni di 90 gradi in senso orario",
                                 "Rotate image and all annotations 90 degrees clockwise"));
    saveCopyButton.setButtonText (tr ("Salva JPG", "Save JPG"));
    saveCopyButton.setTooltip (tr ("Salva su disco una copia JPEG (con eventuali annotazioni sovrapposte)",
                                   "Save a JPEG copy to disk (with vector annotations composited)"));
    deleteButton.setButtonText (tr ("Elimina", "Delete"));
    deleteButton.setTooltip (tr ("Rimuovi questa immagine dalla scheda della traccia",
                                 "Remove this image from this track card"));
    closeButton.setTooltip (tr ("Chiudi anteprima (Esc)", "Close preview (Esc)"));
    prevButton.setTooltip (tr ("Immagine precedente", "Previous image"));
    nextButton.setTooltip (tr ("Immagine successiva", "Next image"));

    panToolButton.setButtonText (tr ("Pan", "Pan"));
    panToolButton.setTooltip (tr ("Modalita' Pan/Zoom: trascina l'immagine ingrandita",
                                  "Pan/Zoom mode: drag zoomed image"));

    arrowToolButton.setButtonText (tr ("Freccia", "Arrow"));
    arrowToolButton.setTooltip (tr ("Trascina per disegnare una freccia su un potenziometro o microfono",
                                    "Drag to draw an arrow pointing to a knob or mic"));

    circleToolButton.setButtonText (tr ("Cerchio", "Circle"));
    circleToolButton.setTooltip (tr ("Trascina per cerchiare un controllo o una capsula",
                                     "Drag to draw a circle around a control or mic"));

    boxToolButton.setButtonText ("Box");
    boxToolButton.setTooltip (tr ("Trascina per evidenziare una sezione del pannello/rack",
                                  "Drag to highlight a rack or faceplate section"));

    textToolButton.setButtonText (tr ("Testo", "Text"));
    textToolButton.setTooltip (tr ("Clicca sulla foto per inserire un'etichetta (es. 'Gain 6.5', 'Fase INV')",
                                   "Click on the photo to place a label (e.g. 'Gain 6.5', 'Phase INV')"));

    freehandToolButton.setButtonText (tr ("Matita", "Draw"));
    freehandToolButton.setTooltip (tr ("Disegno libero sopra la foto", "Freehand drawing on photo"));

    undoButton.setButtonText (tr ("Undo", "Undo"));
    undoButton.setTooltip (tr ("Annulla l'ultima annotazione (Ctrl+Z)", "Undo last annotation (Ctrl+Z)"));

    clearAnnButton.setButtonText (tr ("Pulisci", "Clear"));
    clearAnnButton.setTooltip (tr ("Rimuovi tutte le annotazioni da questa foto",
                                   "Clear all annotations from this photo"));

    updateAnnotationActionButtons();
    captionEditor.repaint();
    repaint();
}

void ImageLightbox::setToolMode (ToolMode mode)
{
    activeTool = mode;
    isDrawingAnnotation = false;
    setMouseCursor (activeTool == ToolMode::Pan ? juce::MouseCursor::NormalCursor
                                                : juce::MouseCursor::CrosshairCursor);
    updateToolButtonStyles();
    repaint();
}

void ImageLightbox::updateToolButtonStyles()
{
    auto styleTool = [this] (juce::TextButton& btn, ToolMode mode)
    {
        const bool active = (activeTool == mode);
        btn.setColour (juce::TextButton::buttonColourId, active ? theme::accent : theme::bgCard);
        btn.setColour (juce::TextButton::textColourOffId, active ? juce::Colours::white : theme::textSecondary);
    };

    styleTool (panToolButton,      ToolMode::Pan);
    styleTool (arrowToolButton,    ToolMode::Arrow);
    styleTool (circleToolButton,   ToolMode::Circle);
    styleTool (boxToolButton,      ToolMode::Box);
    styleTool (textToolButton,     ToolMode::Text);
    styleTool (freehandToolButton, ToolMode::Freehand);

    if (swatchYellow) swatchYellow->setSelected (activeColourARGB == PhotoAnnotationRenderer::kColorYellow);
    if (swatchRed)    swatchRed->setSelected    (activeColourARGB == PhotoAnnotationRenderer::kColorRed);
    if (swatchCyan)   swatchCyan->setSelected   (activeColourARGB == PhotoAnnotationRenderer::kColorCyan);
    if (swatchGreen)  swatchGreen->setSelected  (activeColourARGB == PhotoAnnotationRenderer::kColorGreen);
}

void ImageLightbox::updateAnnotationActionButtons()
{
    const size_t count = (currentIndex < cachedImages.size()) ? cachedImages[currentIndex].annotations.size() : 0;
    undoButton.setEnabled (count > 0);
    clearAnnButton.setEnabled (count > 0);

    if (count == 0)
        annCountLabel.setText (tr ("Nessuna annotazione", "No annotations"), juce::dontSendNotification);
    else if (count == 1)
        annCountLabel.setText (tr ("1 annotazione (PDF OK)", "1 annotation (PDF OK)"), juce::dontSendNotification);
    else
        annCountLabel.setText (juce::String (static_cast<int> (count))
                               + tr (" annotazioni (PDF OK)", " annotations (PDF OK)"),
                               juce::dontSendNotification);
}

void ImageLightbox::commitAnnotationsChange()
{
    if (currentIndex >= cachedImages.size())
        return;

    updateAnnotationActionButtons();
    if (onAnnotationsChanged)
        onAnnotationsChanged (cachedImages[currentIndex].id, cachedImages[currentIndex].annotations);
    repaint();
}

void ImageLightbox::undoLastAnnotation()
{
    if (currentIndex >= cachedImages.size())
        return;

    auto& anns = cachedImages[currentIndex].annotations;
    if (anns.empty())
        return;

    anns.pop_back();
    commitAnnotationsChange();
}

void ImageLightbox::clearAllAnnotations()
{
    if (currentIndex >= cachedImages.size())
        return;

    auto& anns = cachedImages[currentIndex].annotations;
    if (anns.empty())
        return;

    anns.clear();
    commitAnnotationsChange();
}

void ImageLightbox::promptTextAnnotationAt (juce::Point<float> normPos)
{
    auto* aw = new juce::AlertWindow (
        tr ("Etichetta sulla foto", "Photo Text Label"),
        tr ("Testo breve da posizionare in questo punto (es. Gain 6.5, Fase INV, 3 cm):",
            "Short label to place here (e.g. Gain 6.5, Phase INV, 3 cm):"),
        juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("label", "", tr ("Testo:", "Label:"));
    aw->addButton (tr ("Inserisci", "Place"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton (tr ("Annulla", "Cancel"),  0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<ImageLightbox> safeThis (this);
    const auto colourCopy = activeColourARGB;
    aw->enterModalState (true,
                         juce::ModalCallbackFunction::create ([safeThis, aw, normPos, colourCopy] (int result)
                         {
                             if (result != 1 || safeThis == nullptr)
                                 return;

                             const auto txt = aw->getTextEditorContents ("label").trim();
                             if (txt.isEmpty() || safeThis->currentIndex >= safeThis->cachedImages.size())
                                 return;

                             PhotoAnnotation ann;
                             ann.id = juce::Uuid().toString();
                             ann.type = AnnotationType::Text;
                             ann.colourARGB = colourCopy;
                             ann.x1 = normPos.x;
                             ann.y1 = normPos.y;
                             ann.text = txt;
                             safeThis->cachedImages[safeThis->currentIndex].annotations.push_back (std::move (ann));
                             safeThis->commitAnnotationsChange();
                         }),
                         true);
}

void ImageLightbox::openWithImages (const std::vector<NoteImage>& images, size_t startIndex)
{
    if (images.empty())
        return;

    cachedImages = images;
    currentIndex = std::min (startIndex, cachedImages.size() - 1);
    setToolMode (ToolMode::Pan);

    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
    loadCurrentImage();
}

void ImageLightbox::close()
{
    isDrawingAnnotation = false;
    setVisible (false);
    currentDecoded = {};
    cachedImages.clear();
    if (onClosed)
        onClosed();
}

void ImageLightbox::loadCurrentImage()
{
    isDrawingAnnotation = false;

    if (currentIndex >= cachedImages.size())
    {
        currentDecoded = {};
        updateAnnotationActionButtons();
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

    updateAnnotationActionButtons();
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
    return getLocalBounds().withTrimmedTop (94).withTrimmedBottom (18).reduced (52, 10);
}

juce::Rectangle<float> ImageLightbox::getImageDestRect() const
{
    if (! currentDecoded.isValid())
        return {};

    const auto canvas = getCanvasBounds();
    const float imgW = static_cast<float> (currentDecoded.getWidth());
    const float imgH = static_cast<float> (currentDecoded.getHeight());
    const float fitScale = std::min (static_cast<float> (canvas.getWidth() - 16) / imgW,
                                     static_cast<float> (canvas.getHeight() - 16) / imgH);
    const float drawW = imgW * fitScale * zoomFactor;
    const float drawH = imgH * fitScale * zoomFactor;

    const float cx = static_cast<float> (canvas.getCentreX()) + panOffset.x;
    const float cy = static_cast<float> (canvas.getCentreY()) + panOffset.y;

    return { cx - drawW * 0.5f, cy - drawH * 0.5f, drawW, drawH };
}

bool ImageLightbox::screenToNormalized (juce::Point<int> screenPt, juce::Point<float>& outNorm) const
{
    const auto dest = getImageDestRect();
    if (dest.isEmpty())
        return false;

    const float nx = (static_cast<float> (screenPt.x) - dest.getX()) / dest.getWidth();
    const float ny = (static_cast<float> (screenPt.y) - dest.getY()) / dest.getHeight();
    outNorm = { juce::jlimit (0.0f, 1.0f, nx), juce::jlimit (0.0f, 1.0f, ny) };
    return true;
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

    // Secondary annotation toolbar
    auto toolBar = getLocalBounds().withY (52).withHeight (38);
    g.setColour (theme::bgPanel);
    g.fillRect (toolBar);
    g.setColour (theme::border);
    g.drawHorizontalLine (toolBar.getBottom() - 1, 0.0f, static_cast<float> (getWidth()));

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

        const auto dest = getImageDestRect();
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (currentDecoded, dest, juce::RectanglePlacement::stretchToFit);

        if (currentIndex < cachedImages.size())
            PhotoAnnotationRenderer::drawAnnotations (g, dest, cachedImages[currentIndex].annotations, false);

        if (isDrawingAnnotation)
            PhotoAnnotationRenderer::drawAnnotation (g, dest, draftAnnotation, false);

        g.restoreState();
    }
    else
    {
        g.setColour (theme::textMuted);
        g.setFont (juce::Font (juce::FontOptions (14.0f)));
        g.drawText (tr ("Immagine non disponibile", "Image unavailable"),
                    canvas, juce::Justification::centred, false);
    }

    // Subtle bottom hint
    g.setColour (theme::textMuted);
    g.setFont (juce::Font (juce::FontOptions (11.2f)));
    const auto hint = (activeTool == ToolMode::Pan)
                          ? tr ("Rotella: zoom  \xc2\xb7  Doppio clic: 2x / adatta  \xc2\xb7  Scegli Freccia/Cerchio/Testo sopra per annotare  \xc2\xb7  Esc chiude",
                                "Wheel: zoom  \xc2\xb7  Double-click: 2x / fit  \xc2\xb7  Pick Arrow/Circle/Text above to annotate  \xc2\xb7  Esc to close")
                          : tr ("Trascina o clicca sulla foto per annotare (non distruttivo, esportato in JPG & PDF)  \xc2\xb7  Ctrl+Z: Undo  \xc2\xb7  Rotella: zoom",
                                "Drag or click on photo to annotate (non-destructive, exported to JPG & PDF)  \xc2\xb7  Ctrl+Z: Undo  \xc2\xb7  Wheel: zoom");
    g.drawText (hint, getLocalBounds().removeFromBottom (18), juce::Justification::centred, false);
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

    // Secondary annotation toolbar
    auto toolBar = getLocalBounds().withY (52).withHeight (38).reduced (12, 6);
    panToolButton.setBounds      (toolBar.removeFromLeft (46)); toolBar.removeFromLeft (4);
    arrowToolButton.setBounds    (toolBar.removeFromLeft (64)); toolBar.removeFromLeft (4);
    circleToolButton.setBounds   (toolBar.removeFromLeft (64)); toolBar.removeFromLeft (4);
    boxToolButton.setBounds      (toolBar.removeFromLeft (46)); toolBar.removeFromLeft (4);
    textToolButton.setBounds     (toolBar.removeFromLeft (56)); toolBar.removeFromLeft (4);
    freehandToolButton.setBounds (toolBar.removeFromLeft (58)); toolBar.removeFromLeft (12);

    const int swSize = 24;
    auto swArea = toolBar.removeFromLeft (swSize * 4 + 12);
    if (swatchYellow)
        swatchYellow->setBounds (swArea.removeFromLeft (swSize));
    swArea.removeFromLeft (4);
    if (swatchRed)
        swatchRed->setBounds (swArea.removeFromLeft (swSize));
    swArea.removeFromLeft (4);
    if (swatchCyan)
        swatchCyan->setBounds (swArea.removeFromLeft (swSize));
    swArea.removeFromLeft (4);
    if (swatchGreen)
        swatchGreen->setBounds (swArea.removeFromLeft (swSize));

    clearAnnButton.setBounds (toolBar.removeFromRight (62));
    toolBar.removeFromRight (6);
    undoButton.setBounds (toolBar.removeFromRight (56));
    toolBar.removeFromRight (10);
    annCountLabel.setBounds (toolBar);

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
        if (activeTool != ToolMode::Pan)
        {
            setToolMode (ToolMode::Pan);
            return true;
        }
        close();
        return true;
    }

    if (! captionEditor.hasKeyboardFocus (true))
    {
        if (key == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0))
        {
            undoLastAnnotation();
            return true;
        }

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
        if (activeTool == ToolMode::Pan)
        {
            isDraggingImage = (zoomFactor > 1.01f);
            dragStartMouse = event.getPosition();
            dragStartPan = panOffset;
            return;
        }

        juce::Point<float> normPt;
        if (! screenToNormalized (event.getPosition(), normPt))
            return;

        if (activeTool == ToolMode::Text)
        {
            promptTextAnnotationAt (normPt);
            return;
        }

        isDrawingAnnotation = true;
        draftAnnotation = {};
        draftAnnotation.id = juce::Uuid().toString();
        draftAnnotation.colourARGB = activeColourARGB;
        draftAnnotation.x1 = normPt.x;
        draftAnnotation.y1 = normPt.y;
        draftAnnotation.x2 = normPt.x;
        draftAnnotation.y2 = normPt.y;

        switch (activeTool)
        {
            case ToolMode::Arrow:    draftAnnotation.type = AnnotationType::Arrow; break;
            case ToolMode::Circle:   draftAnnotation.type = AnnotationType::Circle; break;
            case ToolMode::Box:      draftAnnotation.type = AnnotationType::Box; break;
            case ToolMode::Freehand:
                draftAnnotation.type = AnnotationType::Freehand;
                draftAnnotation.points.push_back (normPt);
                break;
            case ToolMode::Pan:
            case ToolMode::Text:
            default:
                isDrawingAnnotation = false;
                break;
        }
        repaint();
    }
    else if (event.y > 90)
    {
        close();
    }
}

void ImageLightbox::mouseDrag (const juce::MouseEvent& event)
{
    if (isDrawingAnnotation)
    {
        juce::Point<float> normPt;
        if (! screenToNormalized (event.getPosition(), normPt))
            return;

        if (draftAnnotation.type == AnnotationType::Freehand)
        {
            if (draftAnnotation.points.empty()
                || draftAnnotation.points.back().getDistanceFrom (normPt) >= 0.004f)
            {
                draftAnnotation.points.push_back (normPt);
            }
        }
        else
        {
            draftAnnotation.x2 = normPt.x;
            draftAnnotation.y2 = normPt.y;
        }
        repaint();
        return;
    }

    if (! isDraggingImage)
        return;

    auto delta = event.getPosition() - dragStartMouse;
    panOffset = { dragStartPan.x + static_cast<float> (delta.x),
                  dragStartPan.y + static_cast<float> (delta.y) };
    clampPan();
    repaint();
}

void ImageLightbox::mouseUp (const juce::MouseEvent&)
{
    isDraggingImage = false;

    if (! isDrawingAnnotation)
        return;

    isDrawingAnnotation = false;

    if (currentIndex < cachedImages.size() && draftAnnotation.isValid())
    {
        cachedImages[currentIndex].annotations.push_back (draftAnnotation);
        commitAnnotationsChange();
    }
    else
    {
        repaint();
    }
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
    if (activeTool != ToolMode::Pan || ! getCanvasBounds().contains (event.getPosition()))
        return;

    if (zoomFactor > 1.05f)
        resetZoomAndPan();
    else
        adjustZoom (2.2f);
}

} // namespace tracknotes
