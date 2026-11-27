#pragma once

#include "ImageCompressor.h"
#include "NoteImage.h"

#include <vector>

namespace tracknotes
{

class NoteDocument
{
public:
    static constexpr char kFileExtension[] = ".tracknotes";
    static constexpr int kFormatVersion = 1;

    juce::String title;
    juce::String notes;
    CompressionPreset compressionPreset = CompressionPreset::Balanced;
    std::vector<NoteImage> images;

    void clear();

    size_t getTotalImageBytes() const noexcept;
    size_t getEstimatedStateBytes() const noexcept;

    NoteImage* findImageById (const juce::String& imageId) noexcept;
    const NoteImage* findImageById (const juce::String& imageId) const noexcept;
    bool removeImageById (const juce::String& imageId);
    bool moveImage (size_t fromIndex, size_t toIndex);
    bool rotateImageById90CW (const juce::String& imageId);

    int recompressAllImages (CompressionPreset newPreset);
    void mergeFrom (const NoteDocument& other);

    juce::MemoryBlock serializeToMemoryBlock() const;
    static bool deserializeFromMemoryBlock (const void* data, int sizeInBytes, NoteDocument& outDoc);

    bool saveToFile (const juce::File& targetFile) const;
    static bool loadFromFile (const juce::File& sourceFile, NoteDocument& outDoc);
};

} // namespace tracknotes
