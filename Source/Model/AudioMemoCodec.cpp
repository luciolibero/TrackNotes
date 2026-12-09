#include "AudioMemoCodec.h"
#include "Localization.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace tracknotes
{

namespace
{
    void resampleLinearMono (const float* src,
                             int srcCount,
                             double srcRate,
                             double dstRate,
                             int maxDstSamples,
                             std::vector<float>& outDst)
    {
        outDst.clear();
        if (src == nullptr || srcCount <= 0 || srcRate <= 100.0 || dstRate <= 100.0)
            return;

        const double ratio = srcRate / dstRate;
        int dstCount = static_cast<int> (std::floor (static_cast<double> (srcCount) / ratio));
        if (maxDstSamples > 0)
            dstCount = std::min (dstCount, maxDstSamples);

        if (dstCount <= 0)
            return;

        outDst.resize (static_cast<size_t> (dstCount));
        for (int i = 0; i < dstCount; ++i)
        {
            const double pos = static_cast<double> (i) * ratio;
            const int idx0 = std::min (srcCount - 1, static_cast<int> (pos));
            const int idx1 = std::min (srcCount - 1, idx0 + 1);
            const float frac = static_cast<float> (pos - static_cast<double> (idx0));
            outDst[static_cast<size_t> (i)] = src[idx0] * (1.0f - frac) + src[idx1] * frac;
        }
    }

    void gentleNormalizeVoice (std::vector<float>& samples)
    {
        float peak = 0.0f;
        for (float s : samples)
            peak = std::max (peak, std::abs (s));

        if (peak < 1.0e-5f)
            return;

        // If quiet (< -6 dBFS) boost gently up to -1.5 dBFS (max +18 dB), or pull down if > 0.94
        float gain = 1.0f;
        if (peak > 0.94f)
            gain = 0.92f / peak;
        else if (peak < 0.50f)
            gain = std::min (8.0f, 0.82f / peak);

        if (std::abs (gain - 1.0f) > 0.01f)
        {
            for (float& s : samples)
                s = juce::jlimit (-0.98f, 0.98f, s * gain);
        }
    }

    void initFormatManager (juce::AudioFormatManager& fm)
    {
        fm.registerBasicFormats();
    }
} // namespace

std::vector<float> AudioMemoCodec::computeWaveformPeaks (const float* samples, int numSamples, int barCount)
{
    std::vector<float> peaks (static_cast<size_t> (std::max (1, barCount)), 0.05f);
    if (samples == nullptr || numSamples <= 0 || barCount <= 0)
        return peaks;

    float globalMax = 0.001f;
    for (int b = 0; b < barCount; ++b)
    {
        const int start = (b * numSamples) / barCount;
        const int end   = std::max (start + 1, ((b + 1) * numSamples) / barCount);
        float blockPeak = 0.0f;
        for (int i = start; i < std::min (end, numSamples); ++i)
            blockPeak = std::max (blockPeak, std::abs (samples[i]));
        peaks[static_cast<size_t> (b)] = blockPeak;
        globalMax = std::max (globalMax, blockPeak);
    }

    for (float& p : peaks)
        p = juce::jlimit (0.06f, 1.0f, p / globalMax);

    return peaks;
}

bool AudioMemoCodec::encodeMonoBufferToOgg (const float* samples,
                                            int numSamples,
                                            double sourceSampleRate,
                                            const juce::String& label,
                                            AudioMemo& outMemo,
                                            juce::String* outError)
{
    if (samples == nullptr || numSamples <= 0 || sourceSampleRate <= 100.0)
    {
        if (outError != nullptr)
            *outError = tr ("Buffer audio vuoto.", "Empty audio buffer.");
        return false;
    }

    const int maxSamples = static_cast<int> (kMaxDurationSeconds * static_cast<double> (kTargetSampleRate));
    std::vector<float> resampled;
    resampleLinearMono (samples, numSamples, sourceSampleRate,
                        static_cast<double> (kTargetSampleRate), maxSamples, resampled);

    if (resampled.size() < 400)
    {
        if (outError != nullptr)
            *outError = tr ("Nota audio troppo breve.", "Audio memo is too short.");
        return false;
    }

    gentleNormalizeVoice (resampled);

    juce::AudioBuffer<float> monoBuf (1, static_cast<int> (resampled.size()));
    std::copy (resampled.begin(), resampled.end(), monoBuf.getWritePointer (0));

    juce::MemoryBlock oggBytes;
    {
        juce::OggVorbisAudioFormat oggFormat;
        std::unique_ptr<juce::OutputStream> memStream = std::make_unique<juce::MemoryOutputStream> (oggBytes, false);
        // Quality index 2 (~0.25 quality, ~48-64 kbps mono = ~6-8 KB/s, super crisp voice!)
        auto writer = oggFormat.createWriterFor (memStream,
                                                 juce::AudioFormatWriterOptions()
                                                     .withSampleRate (static_cast<double> (kTargetSampleRate))
                                                     .withNumChannels (1)
                                                     .withBitsPerSample (16)
                                                     .withQualityOptionIndex (2));
        if (writer == nullptr)
        {
            if (outError != nullptr)
                *outError = tr ("Impossibile inizializzare il codec Ogg Vorbis.",
                                "Failed to initialize Ogg Vorbis encoder.");
            return false;
        }

        if (! writer->writeFromAudioSampleBuffer (monoBuf, 0, monoBuf.getNumSamples()))
        {
            if (outError != nullptr)
                *outError = tr ("Errore durante la codifica Ogg Vorbis.", "Ogg Vorbis encoding failed.");
            return false;
        }
        writer->flush();
    }

    if (oggBytes.getSize() == 0)
    {
        if (outError != nullptr)
            *outError = tr ("Codifica audio vuota.", "Encoded audio output is empty.");
        return false;
    }

    AudioMemo memo;
    memo.id = juce::Uuid().toString();
    memo.label = label.trim().isNotEmpty()
                     ? label.trim()
                     : (tr ("Nota vocale ", "Voice memo ") + juce::Time::getCurrentTime().formatted ("%H:%M"));
    memo.sampleRate = kTargetSampleRate;
    memo.durationSeconds = static_cast<double> (resampled.size()) / static_cast<double> (kTargetSampleRate);
    memo.addedEpochMs = juce::Time::currentTimeMillis();
    memo.oggData = std::move (oggBytes);
    memo.waveformPeaks = computeWaveformPeaks (resampled.data(), static_cast<int> (resampled.size()));

    outMemo = std::move (memo);
    return true;
}

bool AudioMemoCodec::importAudioFile (const juce::File& file,
                                      AudioMemo& outMemo,
                                      juce::String* outError)
{
    if (! file.existsAsFile())
    {
        if (outError != nullptr)
            *outError = tr ("File audio non trovato.", "Audio file not found.");
        return false;
    }

    juce::AudioFormatManager fm;
    initFormatManager (fm);
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr)
    {
        if (outError != nullptr)
            *outError = tr ("Formato audio non supportato: ", "Unsupported audio format: ") + file.getFileName();
        return false;
    }

    const int maxInputSamples = static_cast<int> (std::min<juce::int64> (
        reader->lengthInSamples,
        static_cast<juce::int64> (std::ceil ((kMaxDurationSeconds + 0.5) * reader->sampleRate))));

    if (maxInputSamples <= 0)
    {
        if (outError != nullptr)
            *outError = tr ("File audio vuoto.", "Audio file is empty.");
        return false;
    }

    const int numCh = std::max (1, static_cast<int> (reader->numChannels));
    juce::AudioBuffer<float> readBuf (numCh, maxInputSamples);
    if (! reader->read (&readBuf, 0, maxInputSamples, 0, true, numCh > 1))
    {
        if (outError != nullptr)
            *outError = tr ("Errore durante la lettura del file audio.", "Failed to read audio file.");
        return false;
    }

    std::vector<float> mono (static_cast<size_t> (maxInputSamples), 0.0f);
    const float chScale = 1.0f / static_cast<float> (numCh);
    for (int ch = 0; ch < numCh; ++ch)
    {
        const float* src = readBuf.getReadPointer (ch);
        for (int i = 0; i < maxInputSamples; ++i)
            mono[static_cast<size_t> (i)] += src[i] * chScale;
    }

    return encodeMonoBufferToOgg (mono.data(), maxInputSamples, reader->sampleRate,
                                  file.getFileNameWithoutExtension(), outMemo, outError);
}

bool AudioMemoCodec::importAudioMemory (const void* data,
                                        size_t sizeBytes,
                                        const juce::String& fileExtensionHint,
                                        const juce::String& label,
                                        AudioMemo& outMemo,
                                        juce::String* outError)
{
    if (data == nullptr || sizeBytes == 0)
    {
        if (outError != nullptr)
            *outError = tr ("Dati audio vuoti.", "Empty audio data.");
        return false;
    }

    auto ext = fileExtensionHint.trim().toLowerCase();
    if (ext.isEmpty())
        ext = ".wav";
    if (! ext.startsWithChar ('.'))
        ext = "." + ext;

    auto tempFile = juce::File::createTempFile ("_tracknotes_memo" + ext);
    if (! tempFile.replaceWithData (data, sizeBytes))
    {
        if (outError != nullptr)
            *outError = tr ("Impossibile decodificare i dati audio.", "Unable to decode audio payload.");
        return false;
    }

    const bool ok = importAudioFile (tempFile, outMemo, outError);
    tempFile.deleteFile();
    if (ok && label.trim().isNotEmpty())
        outMemo.label = label.trim();
    return ok;
}

bool AudioMemoCodec::decodeOggToMonoBuffer (const juce::MemoryBlock& oggData,
                                            double targetSampleRate,
                                            std::vector<float>& outSamples)
{
    outSamples.clear();
    if (oggData.getSize() == 0 || targetSampleRate <= 100.0)
        return false;

    juce::OggVorbisAudioFormat oggFormat;
    auto memIn = std::make_unique<juce::MemoryInputStream> (oggData, false);
    std::unique_ptr<juce::AudioFormatReader> reader (oggFormat.createReaderFor (memIn.release(), true));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return false;

    const int numSamples = static_cast<int> (std::min<juce::int64> (reader->lengthInSamples, 24000 * 65));
    juce::AudioBuffer<float> buf (1, numSamples);
    if (! reader->read (&buf, 0, numSamples, 0, true, false))
        return false;

    resampleLinearMono (buf.getReadPointer (0), numSamples, reader->sampleRate, targetSampleRate, 0, outSamples);
    return ! outSamples.empty();
}

bool AudioMemoCodec::exportMemoToWav (const AudioMemo& memo,
                                      const juce::File& targetWavFile,
                                      juce::String* outError)
{
    std::vector<float> pcm;
    if (! decodeOggToMonoBuffer (memo.oggData, static_cast<double> (kTargetSampleRate), pcm))
    {
        if (outError != nullptr)
            *outError = tr ("Impossibile decodificare la nota audio.", "Failed to decode audio memo.");
        return false;
    }

    juce::AudioBuffer<float> buf (1, static_cast<int> (pcm.size()));
    std::copy (pcm.begin(), pcm.end(), buf.getWritePointer (0));

    targetWavFile.deleteFile();
    auto rawFileStream = std::make_unique<juce::FileOutputStream> (targetWavFile);
    if (! rawFileStream->openedOk())
    {
        if (outError != nullptr)
            *outError = tr ("Impossibile scrivere il file WAV.", "Unable to write WAV file.");
        return false;
    }

    std::unique_ptr<juce::OutputStream> fileStream (std::move (rawFileStream));
    juce::WavAudioFormat wavFormat;
    auto writer = wavFormat.createWriterFor (fileStream,
                                             juce::AudioFormatWriterOptions()
                                                 .withSampleRate (static_cast<double> (kTargetSampleRate))
                                                 .withNumChannels (1)
                                                 .withBitsPerSample (16));
    if (writer == nullptr)
    {
        if (outError != nullptr)
            *outError = tr ("Errore inizializzazione writer WAV.", "Failed to create WAV writer.");
        return false;
    }

    const bool ok = writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
    writer->flush();
    return ok;
}

juce::String AudioMemoCodec::formatDuration (double seconds)
{
    const int totalSec = std::max (0, juce::roundToInt (seconds));
    const int mins = totalSec / 60;
    const int secs = totalSec % 60;
    return juce::String (mins) + ":" + (secs < 10 ? "0" : "") + juce::String (secs);
}

bool AudioMemoCodec::isSupportedAudioExtension (const juce::File& file)
{
    return file.existsAsFile()
        && file.hasFileExtension ("wav;aif;aiff;ogg;flac;mp3;m4a");
}

} // namespace tracknotes
