#include "ImageGalleryComponent.h"
#include "Theme.h"
#include "../Model/ImageCompressor.h"
#include "../Model/Localization.h"

#include <algorithm>

namespace tracknotes
{

class ImageGalleryComponent::ImageCard final : public juce::Component
{
public:
    ImageCard (const NoteImage& img,
               size_t idx,
               size_t totalCount,
               std::function<void (size_t)> onOpen,
               std::function<void (const juce::String&)> onDelete,
               std::function<void (size_t, size_t)> onMove)
        : imageId (img.id),
          caption (img.caption.isNotEmpty() ? img.caption : "Senza titolo"),
          sizeText (ImageCompressor::formatByteSize (img.getByteSize())),
          dimensionsText (juce::String (img.width) + "x" + juce::String (img.height)),
          index (idx),
          total (totalCount),
          annotationCount (img.annotations.size()),
          openCb (std::move (onOpen)),
          deleteCb (std::move (onDelete)),
          moveCb (std::move (onMove))
    {
        auto decoded = ImageCompressor::decodeFromMemory (img.jpegData);
        thumbnail = img.annotations.empty()
                        ? decoded
                        : PhotoAnnotationRenderer::renderAnnotatedImage (decoded, img.annotations);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);

        setupOverlayButton (moveLeftBtn, "<", tr ("Sposta a sinistra", "Move left"));
        moveLeftBtn.onClick = [this]
        {
            if (moveCb && index > 0)
                moveCb (index, index - 1);
        };

        setupOverlayButton (moveRightBtn, ">", tr ("Sposta a destra", "Move right"));
        moveRightBtn.onClick = [this]
        {
            if (moveCb && index + 1 < total)
                moveCb (index, index + 1);
        };

        setupOverlayButton (deleteBtn, "X", tr ("Elimina immagine", "Delete image"));
        deleteBtn.setColour (juce::TextButton::buttonColourId, theme::danger.withAlpha (0.9f));
        deleteBtn.onClick = [this]
        {
            if (deleteCb)
                deleteCb (imageId);
        };

        updateOverlayVisibility();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        const float radius = 8.0f;

        g.setColour (isHovered ? theme::bgCardHover : theme::bgCard);
        g.fillRoundedRectangle (bounds, radius);

        auto imageArea = getLocalBounds().reduced (6).withTrimmedBottom (34);
        g.setColour (theme::bgInput);
        g.fillRoundedRectangle (imageArea.toFloat(), 5.0f);

        if (thumbnail.isValid())
        {
            g.saveState();
            juce::Path clip;
            clip.addRoundedRectangle (imageArea.toFloat(), 5.0f);
            g.reduceClipRegion (clip);

            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            g.drawImageWithin (thumbnail,
                               imageArea.getX(), imageArea.getY(),
                               imageArea.getWidth(), imageArea.getHeight(),
                               juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize,
                               false);
            g.restoreState();
        }

        if (annotationCount > 0)
        {
            const juce::String badgeText = juce::String (static_cast<int> (annotationCount)) + " ann.";
            const juce::Font bf (juce::FontOptions (10.2f, juce::Font::bold));
            const float bw = juce::GlyphArrangement::getStringWidth (bf, badgeText) + 12.0f;
            juce::Rectangle<float> badge (static_cast<float> (imageArea.getX() + 5),
                                          static_cast<float> (imageArea.getY() + 5),
                                          bw, 17.0f);
            g.setColour (juce::Colour (0xdc10131a));
            g.fillRoundedRectangle (badge, 4.0f);
            g.setColour (juce::Colour (PhotoAnnotationRenderer::kColorYellow));
            g.drawRoundedRectangle (badge, 4.0f, 1.0f);
            g.setFont (bf);
            g.drawFittedText (badgeText, badge.toNearestInt(), juce::Justification::centred, 1);
        }

        // Caption & metadata footer
        auto footer = getLocalBounds().removeFromBottom (36).reduced (8, 4);
        auto topRow = footer.removeFromTop (16);
        auto bottomRow = footer;

        g.setColour (theme::textPrimary);
        g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
        g.drawText (caption, topRow, juce::Justification::centredLeft, true);

        g.setColour (theme::textMuted);
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.drawText (dimensionsText, bottomRow, juce::Justification::centredLeft, false);
        g.drawText (sizeText, bottomRow, juce::Justification::centredRight, false);

        g.setColour (isHovered ? theme::accent : theme::border);
        g.drawRoundedRectangle (bounds.reduced (0.5f), radius, isHovered ? 1.5f : 1.0f);
    }

    void resized() override
    {
        auto topRight = getLocalBounds().reduced (10).removeFromTop (24);
        deleteBtn.setBounds (topRight.removeFromRight (24));
        topRight.removeFromRight (4);
        if (index + 1 < total)
        {
            moveRightBtn.setBounds (topRight.removeFromRight (22));
            topRight.removeFromRight (4);
        }
        if (index > 0)
        {
            moveLeftBtn.setBounds (topRight.removeFromRight (22));
        }
    }

    void mouseEnter (const juce::MouseEvent&) override
    {
        isHovered = true;
        updateOverlayVisibility();
        repaint();
    }

    void mouseExit (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getEventRelativeTo (this).getPosition()))
        {
            isHovered = false;
            updateOverlayVisibility();
            repaint();
        }
    }

    void mouseUp (const juce::MouseEvent& event) override
    {
        if (event.originalComponent == this
            && event.mouseWasClicked()
            && getLocalBounds().contains (event.getPosition()))
        {
            if (openCb)
                openCb (index);
        }
    }

private:
    void setupOverlayButton (juce::TextButton& btn, const juce::String& label, const juce::String& tip)
    {
        btn.setButtonText (label);
        btn.setTooltip (tip);
        btn.setColour (juce::TextButton::buttonColourId, theme::bgHeader.withAlpha (0.88f));
        btn.addMouseListener (this, false);
        addChildComponent (btn);
    }

    void updateOverlayVisibility()
    {
        deleteBtn.setVisible (isHovered);
        moveLeftBtn.setVisible (isHovered && index > 0);
        moveRightBtn.setVisible (isHovered && index + 1 < total);
    }

    juce::String imageId;
    juce::String caption;
    juce::String sizeText;
    juce::String dimensionsText;
    size_t index = 0;
    size_t total = 0;
    size_t annotationCount = 0;
    juce::Image thumbnail;
    bool isHovered = false;

    juce::TextButton moveLeftBtn;
    juce::TextButton moveRightBtn;
    juce::TextButton deleteBtn;

    std::function<void (size_t)> openCb;
    std::function<void (const juce::String&)> deleteCb;
    std::function<void (size_t, size_t)> moveCb;
};

ImageGalleryComponent::GridContent::GridContent() = default;
ImageGalleryComponent::GridContent::~GridContent() = default;

void ImageGalleryComponent::GridContent::layoutCards (int availableWidth)
{
    const int padding = 8;
    const int gap = 10;
    const int usableWidth = std::max (140, availableWidth - padding * 2);

    int cols = 2;
    if (usableWidth >= 620)
        cols = 3;
    else if (usableWidth < 300)
        cols = 1;

    const int cardW = (usableWidth - gap * (cols - 1)) / cols;
    const int cardH = std::clamp (static_cast<int> (cardW * 0.78f) + 34, 150, 230);

    for (size_t i = 0; i < cards.size(); ++i)
    {
        const int col = static_cast<int> (i) % cols;
        const int row = static_cast<int> (i) / cols;
        const int x = padding + col * (cardW + gap);
        const int y = padding + row * (cardH + gap);
        cards[i]->setBounds (x, y, cardW, cardH);
    }

    const int rows = cards.empty() ? 0 : (static_cast<int> (cards.size()) + cols - 1) / cols;
    const int totalH = rows == 0 ? 100 : (padding * 2 + rows * cardH + (rows - 1) * gap);
    setSize (availableWidth, totalH);
}

ImageGalleryComponent::ImageGalleryComponent()
{
    headerLabel.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    headerLabel.setColour (juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible (headerLabel);

    addButton.setColour (juce::TextButton::buttonColourId, theme::accent);
    addButton.onClick = [this]
    {
        if (onAddImageClicked)
            onAddImageClicked();
    };
    addAndMakeVisible (addButton);

    viewport.setViewedComponent (&gridContent, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    refreshLanguage();
}

void ImageGalleryComponent::refreshLanguage()
{
    juce::String headerText = tr ("IMMAGINI SETTAGGI", "SETTING PHOTOS");
    if (! images.empty())
        headerText << " (" << static_cast<int> (images.size()) << ")";
    headerLabel.setText (headerText, juce::dontSendNotification);

    addButton.setButtonText (tr ("+ Aggiungi", "+ Add"));
    addButton.setTooltip (tr ("Seleziona una o piu' foto di settaggi (PNG, JPG, GIF, BMP)",
                              "Select one or more setting photos (PNG, JPG, GIF, BMP)"));
    repaint();
}

void ImageGalleryComponent::setImages (const std::vector<NoteImage>& newImages)
{
    images = newImages;
    rebuildCards();
    refreshLanguage();

    viewport.setVisible (! images.empty());
    resized();
    repaint();
}

void ImageGalleryComponent::rebuildCards()
{
    gridContent.removeAllChildren();
    gridContent.cards.clear();
    gridContent.cards.reserve (images.size());

    for (size_t i = 0; i < images.size(); ++i)
    {
        auto card = std::make_unique<ImageCard> (
            images[i], i, images.size(),
            [this] (size_t idx)
            {
                if (onImageClicked)
                    onImageClicked (idx);
            },
            [this] (const juce::String& id)
            {
                juce::Component::SafePointer<ImageGalleryComponent> safeThis (this);
                juce::MessageManager::callAsync ([safeThis, id]
                {
                    if (safeThis != nullptr && safeThis->onDeleteImageClicked)
                        safeThis->onDeleteImageClicked (id);
                });
            },
            [this] (size_t fromIdx, size_t toIdx)
            {
                juce::Component::SafePointer<ImageGalleryComponent> safeThis (this);
                juce::MessageManager::callAsync ([safeThis, fromIdx, toIdx]
                {
                    if (safeThis != nullptr && safeThis->onMoveImageClicked)
                        safeThis->onMoveImageClicked (fromIdx, toIdx);
                });
            });

        gridContent.addAndMakeVisible (*card);
        gridContent.cards.push_back (std::move (card));
    }
}

void ImageGalleryComponent::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (theme::bgPanel);
    g.fillRoundedRectangle (bounds, 8.0f);
    g.setColour (theme::border);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

    if (images.empty())
    {
        auto dropArea = getLocalBounds().withTrimmedTop (44).reduced (16).toFloat();

        g.setColour (theme::bgInput.withAlpha (0.75f));
        g.fillRoundedRectangle (dropArea, 8.0f);

        juce::Path dashedRect;
        dashedRect.addRoundedRectangle (dropArea.reduced (1.0f), 8.0f);
        const float dashLengths[2] = { 6.0f, 5.0f };
        juce::PathStrokeType stroke (1.4f);
        stroke.createDashedStroke (dashedRect, dashedRect, dashLengths, 2);
        g.setColour (theme::borderLight);
        g.fillPath (dashedRect);

        // Simple camera/photo glyph
        auto cx = dropArea.getCentreX();
        auto cy = dropArea.getCentreY() - 26.0f;
        juce::Rectangle<float> camBody (cx - 22.0f, cy - 14.0f, 44.0f, 30.0f);
        g.setColour (theme::textMuted);
        g.drawRoundedRectangle (camBody, 5.0f, 1.8f);
        g.drawEllipse (cx - 8.0f, cy - 7.0f, 16.0f, 16.0f, 1.8f);
        g.fillRoundedRectangle (cx - 10.0f, cy - 19.0f, 20.0f, 5.0f, 2.0f);

        g.setColour (theme::textPrimary);
        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        g.drawText (tr ("Trascina qui le immagini dei settaggi", "Drop setting photos here"),
                    dropArea.withY (cy + 22.0f).withHeight (22.0f),
                    juce::Justification::centred, false);

        g.setColour (theme::textSecondary);
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.drawText (tr ("oppure clicca qui / '+ Aggiungi' (compressione automatica per la DAW)",
                        "or click here / '+ Add' (automatic compression for DAW recall)"),
                    dropArea.withY (cy + 44.0f).withHeight (20.0f),
                    juce::Justification::centred, true);
    }
}

void ImageGalleryComponent::resized()
{
    auto area = getLocalBounds().reduced (10, 8);
    auto topRow = area.removeFromTop (28);
    addButton.setBounds (topRow.removeFromRight (96));
    headerLabel.setBounds (topRow);

    area.removeFromTop (6);
    viewport.setBounds (area);

    const int viewWidth = std::max (120, area.getWidth() - viewport.getScrollBarThickness() - 2);
    gridContent.layoutCards (viewWidth);
}

void ImageGalleryComponent::mouseUp (const juce::MouseEvent& event)
{
    if (images.empty() && event.mouseWasClicked())
    {
        auto dropArea = getLocalBounds().withTrimmedTop (44).reduced (16);
        if (dropArea.contains (event.getPosition()) && onAddImageClicked)
            onAddImageClicked();
    }
}

} // namespace tracknotes
