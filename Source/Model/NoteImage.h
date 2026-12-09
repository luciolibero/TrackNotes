#pragma once

#include "PhotoAnnotation.h"

#include <juce_core/juce_core.h>

#include <vector>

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
    std::vector<PhotoAnnotation> annotations;

    size_t getByteSize() const noexcept { return jpegData.getSize(); }
    bool isValid() const noexcept { return jpegData.getSize() > 0 && width > 0 && height > 0; }
};

} // namespace tracknotes
