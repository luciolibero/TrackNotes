#pragma once

#include "AudioMemo.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace tracknotes
{

class AudioMemoCodec final
{
public:
    static constexpr int kTargetSampleRate = 24000;
    static constexpr double kMaxDurationSeconds = 60.0;
    static constexpr int kWaveformBarCount = 48;

    static bool encodeMonoBufferToOgg (const float* samples,
                                       int numSamples,
                                       double sourceSampleRate,
                                       const juce::String& label,
                                       AudioMemo& outMemo,
                                       juce::String* outError = nullptr);

    static bool importAudioFile (const juce::File& file,
                                 AudioMemo& outMemo,
                                 juce::String* outError = nullptr);

    static bool importAudioMemory (const void* data,
                                   size_t sizeBytes,
                                   const juce::String& fileExtensionHint,
                                   const juce::String& label,
                                   AudioMemo& outMemo,
                                   juce::String* outError = nullptr);

    static bool decodeOggToMonoBuffer (const juce::MemoryBlock& oggData,
                                       double targetSampleRate,
                                       std::vector<float>& outSamples);

    static bool exportMemoToWav (const AudioMemo& memo,
                                 const juce::File& targetWavFile,
                                 juce::String* outError = nullptr);

    static std::vector<float> computeWaveformPeaks (const float* samples, int numSamples, int barCount = kWaveformBarCount);
    static juce::String formatDuration (double seconds);
    static bool isSupportedAudioExtension (const juce::File& file);
};

} // namespace tracknotes
