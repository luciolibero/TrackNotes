#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

#include <vector>

namespace tracknotes
{

enum class AnnotationType : int
{
    Arrow    = 0,
    Circle   = 1,
    Box      = 2,
    Text     = 3,
    Freehand = 4
};

inline AnnotationType clampAnnotationType (int value) noexcept
{
    if (value < 0 || value > static_cast<int> (AnnotationType::Freehand))
        return AnnotationType::Arrow;
    return static_cast<AnnotationType> (value);
}

struct PhotoAnnotation
{
    juce::String id;
    AnnotationType type = AnnotationType::Arrow;
    juce::uint32 colourARGB = 0xffffd447u; // High-contrast studio yellow

    // Normalized [0..1] image coordinates
    float x1 = 0.0f;
    float y1 = 0.0f;
    float x2 = 0.0f;
    float y2 = 0.0f;

    // Normalized [0..1] path points for Freehand strokes
    std::vector<juce::Point<float>> points;

    // Label text for Text callout annotations
    juce::String text;

    float strokeScale = 1.0f;

    juce::Colour getColour() const noexcept { return juce::Colour (colourARGB); }
    bool isValid() const noexcept;

    /** Rotates normalized coordinates 90 degrees clockwise: (x, y) -> (1 - y, x). */
    void rotate90CW() noexcept;

    static juce::Point<float> rotatePoint90CW (juce::Point<float> p) noexcept
    {
        return { juce::jlimit (0.0f, 1.0f, 1.0f - p.y),
                 juce::jlimit (0.0f, 1.0f, p.x) };
    }
};

class PhotoAnnotationRenderer final
{
public:
    static constexpr juce::uint32 kColorYellow = 0xffffd447u;
    static constexpr juce::uint32 kColorRed    = 0xffff4d5au;
    static constexpr juce::uint32 kColorCyan   = 0xff3db8ffu;
    static constexpr juce::uint32 kColorGreen  = 0xff3de085u;

    static void drawAnnotation (juce::Graphics& g,
                                juce::Rectangle<float> imageRect,
                                const PhotoAnnotation& ann,
                                bool compactForThumbnail = false);

    static void drawAnnotations (juce::Graphics& g,
                                 juce::Rectangle<float> imageRect,
                                 const std::vector<PhotoAnnotation>& annotations,
                                 bool compactForThumbnail = false);

    /** Returns a composited copy of baseImage with all vector annotations rendered crisply on top. */
    static juce::Image renderAnnotatedImage (const juce::Image& baseImage,
                                             const std::vector<PhotoAnnotation>& annotations);

    /** Renders annotations onto baseJpeg and re-encodes as JPEG (used for Save JPG & PDF export). */
    static juce::MemoryBlock renderAnnotatedJpeg (const juce::MemoryBlock& baseJpeg,
                                                  const std::vector<PhotoAnnotation>& annotations,
                                                  float jpegQuality = 0.86f);
};

} // namespace tracknotes
