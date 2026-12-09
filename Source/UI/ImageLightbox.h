#pragma once

#include "../Model/NoteImage.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace tracknotes
{

class ImageLightbox final : public juce::Component
{
public:
    enum class ToolMode : int
    {
        Pan      = 0,
        Arrow    = 1,
        Circle   = 2,
        Box      = 3,
        Text     = 4,
        Freehand = 5
    };

    ImageLightbox();
    ~ImageLightbox() override;

    void openWithImages (const std::vector<NoteImage>& images, size_t startIndex);
    void close();
    bool isOpen() const noexcept { return isVisible(); }
    void refreshLanguage();

    void setToolMode (ToolMode mode);
    ToolMode getToolMode() const noexcept { return activeTool; }

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;

    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;
    void mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
    void mouseDoubleClick (const juce::MouseEvent& event) override;

    std::function<void (const juce::String& imageId, const juce::String& newCaption)> onCaptionChanged;
    std::function<void (const juce::String& imageId, const std::vector<PhotoAnnotation>& annotations)> onAnnotationsChanged;
    std::function<bool (const juce::String& imageId, NoteImage& updatedImage)> onRotateRequested;
    std::function<void (const juce::String& imageId)> onDeleteRequested;
    std::function<void (const NoteImage& image)> onSaveCopyRequested;
    std::function<void ()> onClosed;

private:
    class ColorSwatchButton;

    void loadCurrentImage();
    void resetZoomAndPan();
    void adjustZoom (float factor);
    void clampPan();
    juce::Rectangle<int> getCanvasBounds() const;
    juce::Rectangle<float> getImageDestRect() const;
    bool screenToNormalized (juce::Point<int> screenPt, juce::Point<float>& outNorm) const;

    void updateToolButtonStyles();
    void updateAnnotationActionButtons();
    void commitAnnotationsChange();
    void undoLastAnnotation();
    void clearAllAnnotations();
    void promptTextAnnotationAt (juce::Point<float> normPos);

    std::vector<NoteImage> cachedImages;
    size_t currentIndex = 0;
    juce::Image currentDecoded;

    float zoomFactor = 1.0f;
    juce::Point<float> panOffset;
    juce::Point<int> dragStartMouse;
    juce::Point<float> dragStartPan;
    bool isDraggingImage = false;

    ToolMode activeTool = ToolMode::Pan;
    juce::uint32 activeColourARGB = PhotoAnnotationRenderer::kColorYellow;
    bool isDrawingAnnotation = false;
    PhotoAnnotation draftAnnotation;

    // Top bar controls
    juce::TextEditor captionEditor;
    juce::Label metaLabel;
    juce::TextButton zoomOutButton { "-" };
    juce::TextButton zoomResetButton { "100%" };
    juce::TextButton zoomInButton { "+" };
    juce::TextButton rotateButton;
    juce::TextButton saveCopyButton;
    juce::TextButton deleteButton;
    juce::TextButton closeButton { "X" };

    // Annotation toolbar controls
    juce::TextButton panToolButton;
    juce::TextButton arrowToolButton;
    juce::TextButton circleToolButton;
    juce::TextButton boxToolButton;
    juce::TextButton textToolButton;
    juce::TextButton freehandToolButton;

    std::unique_ptr<ColorSwatchButton> swatchYellow;
    std::unique_ptr<ColorSwatchButton> swatchRed;
    std::unique_ptr<ColorSwatchButton> swatchCyan;
    std::unique_ptr<ColorSwatchButton> swatchGreen;

    juce::TextButton undoButton;
    juce::TextButton clearAnnButton;
    juce::Label annCountLabel;

    juce::TextButton prevButton { "<" };
    juce::TextButton nextButton { ">" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ImageLightbox)
};

} // namespace tracknotes
