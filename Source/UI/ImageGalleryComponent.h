#pragma once

#include "../Model/NoteImage.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace tracknotes
{

class ImageGalleryComponent final : public juce::Component
{
public:
    ImageGalleryComponent();

    void setImages (const std::vector<NoteImage>& newImages);
    void refreshLanguage();

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent& event) override;

    std::function<void ()> onAddImageClicked;
    std::function<void (size_t index)> onImageClicked;
    std::function<void (const juce::String& imageId)> onDeleteImageClicked;
    std::function<void (size_t fromIndex, size_t toIndex)> onMoveImageClicked;

private:
    class ImageCard;

    class GridContent final : public juce::Component
    {
    public:
        GridContent();
        ~GridContent() override;

        void layoutCards (int availableWidth);
        std::vector<std::unique_ptr<ImageCard>> cards;
    };

    void rebuildCards();

    std::vector<NoteImage> images;

    juce::Label headerLabel;
    juce::TextButton addButton { "+ Aggiungi" };
    juce::Viewport viewport;
    GridContent gridContent;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ImageGalleryComponent)
};

} // namespace tracknotes
