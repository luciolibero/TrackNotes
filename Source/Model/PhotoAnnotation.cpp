#include "PhotoAnnotation.h"
#include "ImageCompressor.h"

#include <algorithm>
#include <cmath>

namespace tracknotes
{

bool PhotoAnnotation::isValid() const noexcept
{
    switch (type)
    {
        case AnnotationType::Arrow:
        case AnnotationType::Circle:
        case AnnotationType::Box:
            return std::hypot (x2 - x1, y2 - y1) >= 0.004f;

        case AnnotationType::Text:
            return text.trim().isNotEmpty();

        case AnnotationType::Freehand:
            return points.size() >= 2;
    }
    return false;
}

void PhotoAnnotation::rotate90CW() noexcept
{
    const auto p1 = rotatePoint90CW ({ x1, y1 });
    const auto p2 = rotatePoint90CW ({ x2, y2 });

    if (type == AnnotationType::Circle || type == AnnotationType::Box)
    {
        // Preserve positive normalized bounding box after rotating the rectangle
        x1 = std::min (p1.x, p2.x);
        y1 = std::min (p1.y, p2.y);
        x2 = std::max (p1.x, p2.x);
        y2 = std::max (p1.y, p2.y);
    }
    else
    {
        x1 = p1.x;
        y1 = p1.y;
        x2 = p2.x;
        y2 = p2.y;
    }

    for (auto& pt : points)
        pt = rotatePoint90CW (pt);
}

namespace
{
    juce::Point<float> toCanvasPoint (juce::Rectangle<float> imageRect, float nx, float ny) noexcept
    {
        return {
            imageRect.getX() + juce::jlimit (0.0f, 1.0f, nx) * imageRect.getWidth(),
            imageRect.getY() + juce::jlimit (0.0f, 1.0f, ny) * imageRect.getHeight()
        };
    }

    void drawArrowShape (juce::Graphics& g,
                         juce::Point<float> start,
                         juce::Point<float> end,
                         float strokeW,
                         juce::Colour col)
    {
        const float dx = end.x - start.x;
        const float dy = end.y - start.y;
        const float len = std::hypot (dx, dy);
        if (len < 2.0f)
            return;

        const float angle = std::atan2 (dy, dx);
        const float headLen = juce::jlimit (strokeW * 3.2f, strokeW * 5.2f, len * 0.32f);
        const float headAngle = 0.44f;

        const juce::Point<float> wing1 (end.x - headLen * std::cos (angle - headAngle),
                                        end.y - headLen * std::sin (angle - headAngle));
        const juce::Point<float> wing2 (end.x - headLen * std::cos (angle + headAngle),
                                        end.y - headLen * std::sin (angle + headAngle));

        const juce::Point<float> shaftEnd (end.x - (headLen * 0.65f) * std::cos (angle),
                                           end.y - (headLen * 0.65f) * std::sin (angle));

        juce::Path head;
        head.startNewSubPath (end);
        head.lineTo (wing1);
        head.lineTo (wing2);
        head.closeSubPath();

        // Dark contrast halo for high readability over bright amp faceplates or dark cabs
        g.setColour (juce::Colours::black.withAlpha (0.68f));
        g.drawLine (start.x, start.y, shaftEnd.x, shaftEnd.y, strokeW + 2.6f);
        g.strokePath (head, juce::PathStrokeType (2.4f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));

        g.setColour (col);
        g.drawLine (start.x, start.y, shaftEnd.x, shaftEnd.y, strokeW);
        g.fillPath (head);
    }
} // namespace

void PhotoAnnotationRenderer::drawAnnotation (juce::Graphics& g,
                                              juce::Rectangle<float> imageRect,
                                              const PhotoAnnotation& ann,
                                              bool compactForThumbnail)
{
    if (imageRect.isEmpty() || ! ann.isValid())
        return;

    const float minDim = std::min (imageRect.getWidth(), imageRect.getHeight());
    const float baseStroke = juce::jlimit (compactForThumbnail ? 1.6f : 2.2f,
                                           compactForThumbnail ? 3.5f : 12.0f,
                                           minDim * 0.0075f * std::max (0.5f, ann.strokeScale));
    const auto col = ann.getColour();

    switch (ann.type)
    {
        case AnnotationType::Arrow:
        {
            const auto p1 = toCanvasPoint (imageRect, ann.x1, ann.y1);
            const auto p2 = toCanvasPoint (imageRect, ann.x2, ann.y2);
            drawArrowShape (g, p1, p2, baseStroke, col);
            break;
        }

        case AnnotationType::Circle:
        {
            const auto p1 = toCanvasPoint (imageRect, std::min (ann.x1, ann.x2), std::min (ann.y1, ann.y2));
            const auto p2 = toCanvasPoint (imageRect, std::max (ann.x1, ann.x2), std::max (ann.y1, ann.y2));
            const juce::Rectangle<float> rect (p1.x, p1.y, std::max (2.0f, p2.x - p1.x), std::max (2.0f, p2.y - p1.y));

            g.setColour (juce::Colours::black.withAlpha (0.62f));
            g.drawEllipse (rect, baseStroke + 2.4f);
            g.setColour (col);
            g.drawEllipse (rect, baseStroke);
            break;
        }

        case AnnotationType::Box:
        {
            const auto p1 = toCanvasPoint (imageRect, std::min (ann.x1, ann.x2), std::min (ann.y1, ann.y2));
            const auto p2 = toCanvasPoint (imageRect, std::max (ann.x1, ann.x2), std::max (ann.y1, ann.y2));
            const juce::Rectangle<float> rect (p1.x, p1.y, std::max (2.0f, p2.x - p1.x), std::max (2.0f, p2.y - p1.y));
            const float radius = std::min (8.0f, baseStroke * 1.6f);

            g.setColour (col.withAlpha (0.10f));
            g.fillRoundedRectangle (rect, radius);
            g.setColour (juce::Colours::black.withAlpha (0.62f));
            g.drawRoundedRectangle (rect, radius, baseStroke + 2.4f);
            g.setColour (col);
            g.drawRoundedRectangle (rect, radius, baseStroke);
            break;
        }

        case AnnotationType::Freehand:
        {
            if (ann.points.size() < 2)
                break;

            juce::Path path;
            const auto first = toCanvasPoint (imageRect, ann.points.front().x, ann.points.front().y);
            path.startNewSubPath (first);
            for (size_t i = 1; i < ann.points.size(); ++i)
                path.lineTo (toCanvasPoint (imageRect, ann.points[i].x, ann.points[i].y));

            g.setColour (juce::Colours::black.withAlpha (0.58f));
            g.strokePath (path, juce::PathStrokeType (baseStroke + 2.4f,
                                                      juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
            g.setColour (col);
            g.strokePath (path, juce::PathStrokeType (baseStroke,
                                                      juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
            break;
        }

        case AnnotationType::Text:
        {
            const auto anchor = toCanvasPoint (imageRect, ann.x1, ann.y1);
            const auto label = ann.text.trim();
            if (label.isEmpty())
                break;

            const float fontSize = juce::jlimit (compactForThumbnail ? 8.5f : 12.0f,
                                                 compactForThumbnail ? 14.0f : 38.0f,
                                                 minDim * 0.032f);
            const juce::Font font (juce::FontOptions (fontSize, juce::Font::bold));
            const float padX = fontSize * 0.55f;
            const float padY = fontSize * 0.30f;
            const float textW = juce::GlyphArrangement::getStringWidth (font, label);
            const float pillW = std::min (imageRect.getWidth() * 0.90f, textW + padX * 2.0f);
            const float pillH = fontSize + padY * 2.0f;

            // Keep pill cleanly inside imageRect
            const float px = juce::jlimit (imageRect.getX() + 2.0f,
                                           std::max (imageRect.getX() + 2.0f, imageRect.getRight() - pillW - 2.0f),
                                           anchor.x - pillW * 0.5f);
            const float py = juce::jlimit (imageRect.getY() + 2.0f,
                                           std::max (imageRect.getY() + 2.0f, imageRect.getBottom() - pillH - 2.0f),
                                           anchor.y - pillH * 0.5f);

            const juce::Rectangle<float> pill (px, py, pillW, pillH);
            const float radius = std::max (4.0f, fontSize * 0.35f);

            g.setColour (juce::Colour (0xe610131a));
            g.fillRoundedRectangle (pill, radius);
            g.setColour (col);
            g.drawRoundedRectangle (pill, radius, std::max (1.4f, baseStroke * 0.65f));

            g.setFont (font);
            g.setColour (col);
            g.drawFittedText (label, pill.reduced (padX * 0.5f, 0.0f).toNearestInt(),
                              juce::Justification::centred, 1);
            break;
        }
    }
}

void PhotoAnnotationRenderer::drawAnnotations (juce::Graphics& g,
                                               juce::Rectangle<float> imageRect,
                                               const std::vector<PhotoAnnotation>& annotations,
                                               bool compactForThumbnail)
{
    if (annotations.empty() || imageRect.isEmpty())
        return;

    g.saveState();
    g.reduceClipRegion (imageRect.toNearestInt());
    for (const auto& ann : annotations)
        drawAnnotation (g, imageRect, ann, compactForThumbnail);
    g.restoreState();
}

juce::Image PhotoAnnotationRenderer::renderAnnotatedImage (const juce::Image& baseImage,
                                                           const std::vector<PhotoAnnotation>& annotations)
{
    if (! baseImage.isValid())
        return {};

    auto copy = baseImage.createCopy();
    if (annotations.empty())
        return copy;

    juce::Graphics g (copy);
    drawAnnotations (g,
                     juce::Rectangle<float> (0.0f, 0.0f,
                                             static_cast<float> (copy.getWidth()),
                                             static_cast<float> (copy.getHeight())),
                     annotations,
                     false);
    return copy;
}

juce::MemoryBlock PhotoAnnotationRenderer::renderAnnotatedJpeg (const juce::MemoryBlock& baseJpeg,
                                                                const std::vector<PhotoAnnotation>& annotations,
                                                                float jpegQuality)
{
    if (annotations.empty())
        return baseJpeg;

    auto decoded = ImageCompressor::decodeFromMemory (baseJpeg);
    if (! decoded.isValid())
        return baseJpeg;

    auto annotated = renderAnnotatedImage (decoded, annotations);
    juce::MemoryBlock out;
    juce::MemoryOutputStream stream (out, false);
    juce::JPEGImageFormat jpeg;
    jpeg.setQuality (juce::jlimit (0.5f, 0.96f, jpegQuality));
    if (! jpeg.writeImageToStream (annotated, stream))
        return baseJpeg;

    return out;
}

} // namespace tracknotes
