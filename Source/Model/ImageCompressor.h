#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

namespace tracknotes
{

enum class CompressionPreset : int
{
    Compact  = 0,
    Balanced = 1,
    High     = 2
};

struct CompressionSettings
{
    int maxDimension = 1600;
    float jpegQuality = 0.78f;

    static CompressionSettings fromPreset (CompressionPreset preset) noexcept;
    static juce::String getPresetDisplayName (CompressionPreset preset);
    static CompressionPreset clampPreset (int rawValue) noexcept;
};

struct CompressedImageResult
{
    bool success = false;
    juce::MemoryBlock jpegData;
    int width = 0;
    int height = 0;
    int originalWidth = 0;
    int originalHeight = 0;
    size_t originalBytes = 0;
    juce::String errorMessage;
};

class ImageCompressor
{
public:
    static CompressedImageResult compressFromFile (const juce::File& file,
                                                   CompressionPreset preset);

    static CompressedImageResult compressFromMemory (const void* data,
                                                     size_t sizeBytes,
                                                     CompressionPreset preset);

    static CompressedImageResult compressImage (const juce::Image& sourceImage,
                                                CompressionPreset preset,
                                                size_t originalBytes = 0);

    static CompressedImageResult recompressFromMemory (const juce::MemoryBlock& encodedBytes,
                                                       CompressionPreset preset);

    static CompressedImageResult rotateFromMemory90CW (const juce::MemoryBlock& encodedBytes,
                                                       CompressionPreset preset);

    static int parseJpegExifOrientation (const void* data, size_t sizeBytes) noexcept;
    static juce::Image applyExifOrientation (const juce::Image& image, int orientation);

    static juce::Image decodeFromMemory (const juce::MemoryBlock& encodedBytes);

    static juce::String formatByteSize (size_t bytes);
};

} // namespace tracknotes
