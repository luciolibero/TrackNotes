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
    ImageLightbox();

    void openWithImages (const std::vector<NoteImage>& images, size_t startIndex);
    void close();
    bool isOpen() const noexcept { return isVisible(); }
    void refreshLanguage();

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;

    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
    void mouseDoubleClick (const juce::MouseEvent& event) override;

    std::function<void (const juce::String& imageId, const juce::String& newCaption)> onCaptionChanged;
    std::function<bool (const juce::String& imageId, NoteImage& updatedImage)> onRotateRequested;
    std::function<void (const juce::String& imageId)> onDeleteRequested;
    std::function<void (const NoteImage& image)> onSaveCopyRequested;
    std::function<void ()> onClosed;

private:
    void loadCurrentImage();
    void resetZoomAndPan();
    void adjustZoom (float factor);
    void clampPan();
    juce::Rectangle<int> getCanvasBounds() const;

    std::vector<NoteImage> cachedImages;
    size_t currentIndex = 0;
    juce::Image currentDecoded;

    float zoomFactor = 1.0f;
    juce::Point<float> panOffset;
    juce::Point<int> dragStartMouse;
    juce::Point<float> dragStartPan;
    bool isDraggingImage = false;

    juce::TextEditor captionEditor;
    juce::Label metaLabel;
    juce::TextButton zoomOutButton { "-" };
    juce::TextButton zoomResetButton { "100%" };
    juce::TextButton zoomInButton { "+" };
    juce::TextButton rotateButton { "Ruota" };
    juce::TextButton saveCopyButton { "Salva JPG" };
    juce::TextButton deleteButton { "Elimina" };
    juce::TextButton closeButton { "X" };

    juce::TextButton prevButton { "<" };
    juce::TextButton nextButton { ">" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ImageLightbox)
};

} // namespace tracknotes
