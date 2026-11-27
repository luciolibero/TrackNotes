#pragma once

#include <juce_core/juce_core.h>

namespace tracknotes
{

struct NoteImage
{
    juce::String id;
    juce::String caption;
    int width = 0;
    int height = 0;
    juce::int64 addedEpochMs = 0;
    juce::MemoryBlock jpegData;

    size_t getByteSize() const noexcept { return jpegData.getSize(); }
    bool isValid() const noexcept { return jpegData.getSize() > 0 && width > 0 && height > 0; }
};

} // namespace tracknotes
