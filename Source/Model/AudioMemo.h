#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace tracknotes
{

struct AudioMemo
{
    juce::String id;
    juce::String label;
    double durationSeconds = 0.0;
    int sampleRate = 24000;
    juce::int64 addedEpochMs = 0;
    juce::MemoryBlock oggData;
    std::vector<float> waveformPeaks;

    size_t getByteSize() const noexcept { return oggData.getSize(); }
    bool isValid() const noexcept { return oggData.getSize() > 0 && durationSeconds > 0.0; }
};

} // namespace tracknotes
