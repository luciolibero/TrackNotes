#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

TrackNotesAudioProcessor::TrackNotesAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      recFifoBuffer (static_cast<size_t> (kRecFifoSize), 0.0f)
{
    setLatencySamples (0);
    instanceNumber = tracknotes::InstanceRegistry::getInstance().registerProcessor (this);
}

TrackNotesAudioProcessor::~TrackNotesAudioProcessor()
{
    isRecording.store (false, std::memory_order_release);
    isPlayingMemo.store (false, std::memory_order_release);
    tracknotes::InstanceRegistry::getInstance().unregisterProcessor (this);
    cancelPendingUpdate();
}

const juce::String TrackNotesAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

void TrackNotesAudioProcessor::prepareToPlay (double sampleRate, int)
{
    setLatencySamples (0);
    if (sampleRate > 100.0)
        currentSampleRate.store (sampleRate, std::memory_order_relaxed);
}

void TrackNotesAudioProcessor::releaseResources()
{
}

bool TrackNotesAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    if (mainIn != mainOut)
        return false;

    return ! mainOut.isDisabled();
}

template <typename SampleType>
void TrackNotesAudioProcessor::processAudioMemoHooks (juce::AudioBuffer<SampleType>& buffer)
{
    audioHeartbeat.fetch_add (1, std::memory_order_relaxed);

    const int numSamples = buffer.getNumSamples();
    const int numInCh = std::min (getTotalNumInputChannels(), buffer.getNumChannels());
    const int numOutCh = std::min (getTotalNumOutputChannels(), buffer.getNumChannels());

    // 1) Optional lock-free capture from DAW track input
    if (isRecording.load (std::memory_order_acquire) && numSamples > 0 && numInCh > 0)
    {
        float blockPeak = 0.0f;
        const float chScale = 1.0f / static_cast<float> (numInCh);

        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        recFifo.prepareToWrite (numSamples, start1, size1, start2, size2);

        int srcIdx = 0;
        auto writeSlice = [&] (int dstStart, int count)
        {
            for (int i = 0; i < count; ++i, ++srcIdx)
            {
                float mono = 0.0f;
                for (int ch = 0; ch < numInCh; ++ch)
                    mono += static_cast<float> (buffer.getSample (ch, srcIdx)) * chScale;
                recFifoBuffer[static_cast<size_t> (dstStart + i)] = mono;
                blockPeak = std::max (blockPeak, std::abs (mono));
            }
        };

        if (size1 > 0) writeSlice (start1, size1);
        if (size2 > 0) writeSlice (start2, size2);
        recFifo.finishedWrite (size1 + size2);

        const float prevPeak = recPeakLevel.load (std::memory_order_relaxed);
        recPeakLevel.store (std::max (blockPeak, prevPeak * 0.85f), std::memory_order_relaxed);
    }

    // 2) Optional non-blocking playback mix onto DAW track output (0-latency bit-exact pass-through when idle)
    if (isPlayingMemo.load (std::memory_order_acquire) && numSamples > 0 && numOutCh > 0)
    {
        const juce::SpinLock::ScopedTryLockType tryLock (playbackSwapLock);
        if (tryLock.isLocked())
        {
            const int totalLen = static_cast<int> (playbackSamples.size());
            int pos = playbackPos.load (std::memory_order_relaxed);

            if (pos < totalLen)
            {
                const int toPlay = std::min (numSamples, totalLen - pos);
                for (int ch = 0; ch < numOutCh; ++ch)
                {
                    auto* dst = buffer.getWritePointer (ch);
                    for (int i = 0; i < toPlay; ++i)
                        dst[i] += static_cast<SampleType> (playbackSamples[static_cast<size_t> (pos + i)] * 0.85f);
                }
                pos += toPlay;
                playbackPos.store (pos, std::memory_order_relaxed);
            }

            if (pos >= totalLen)
                isPlayingMemo.store (false, std::memory_order_release);
        }
    }
}

void TrackNotesAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();

    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    processAudioMemoHooks (buffer);
}

void TrackNotesAudioProcessor::processBlock (juce::AudioBuffer<double>& buffer,
                                             juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();

    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    processAudioMemoHooks (buffer);
}

void TrackNotesAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer,
                                                     juce::MidiBuffer& midi)
{
    processBlock (buffer, midi);
}

void TrackNotesAudioProcessor::processBlockBypassed (juce::AudioBuffer<double>& buffer,
                                                     juce::MidiBuffer& midi)
{
    processBlock (buffer, midi);
}

juce::AudioProcessorEditor* TrackNotesAudioProcessor::createEditor()
{
    return new TrackNotesAudioProcessorEditor (*this);
}

void TrackNotesAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const juce::ScopedLock lock (stateLock);
    destData = document.serializeToMemoryBlock();
}

void TrackNotesAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    tracknotes::NoteDocument loaded;
    if (! tracknotes::NoteDocument::deserializeFromMemoryBlock (data, sizeInBytes, loaded))
        return;

    stopAudioMemoPlayback();

    {
        const juce::ScopedLock lock (stateLock);
        document = std::move (loaded);
    }

    triggerAsyncUpdate();
    tracknotes::InstanceRegistry::getInstance().notifySessionDataChanged();
}

void TrackNotesAudioProcessor::updateTrackProperties (const TrackProperties& properties)
{
    {
        const juce::ScopedLock lock (stateLock);
        if (properties.name.has_value())
            dawTrackName = *properties.name;
        if (properties.colourARGB.has_value())
        {
            dawTrackColour = juce::Colour (*properties.colourARGB);
            hasDawTrackColour = true;
        }
    }

    triggerAsyncUpdate();
    tracknotes::InstanceRegistry::getInstance().notifySessionDataChanged();
}

tracknotes::NoteDocument TrackNotesAudioProcessor::getDocumentCopy() const
{
    const juce::ScopedLock lock (stateLock);
    return document;
}

tracknotes::TrackSnapshot TrackNotesAudioProcessor::captureTrackSnapshot() const
{
    const juce::ScopedLock lock (stateLock);
    tracknotes::TrackSnapshot snap;
    snap.instanceNumber = instanceNumber;
    snap.dawTrackName = dawTrackName;
    snap.dawTrackColour = dawTrackColour;
    snap.hasDawTrackColour = hasDawTrackColour;
    snap.document = document;
    return snap;
}

std::vector<tracknotes::TrackSnapshot> TrackNotesAudioProcessor::captureAllSessionSnapshots() const
{
    return tracknotes::InstanceRegistry::getInstance().captureAllSnapshots();
}

size_t TrackNotesAudioProcessor::getActiveSessionInstanceCount() const
{
    return tracknotes::InstanceRegistry::getInstance().getInstanceCount();
}

juce::String TrackNotesAudioProcessor::getDawTrackName() const
{
    const juce::ScopedLock lock (stateLock);
    return dawTrackName;
}

void TrackNotesAudioProcessor::setTitle (const juce::String& newTitle, bool notifyHost, bool notifyLocalEditors)
{
    bool changed = false;
    {
        const juce::ScopedLock lock (stateLock);
        if (document.title != newTitle)
        {
            document.title = newTitle;
            changed = true;
        }
    }

    if (changed)
    {
        if (notifyHost)
            notifyHostStateChanged();
        else
            tracknotes::InstanceRegistry::getInstance().notifySessionDataChanged();

        if (notifyLocalEditors)
            triggerAsyncUpdate();
    }
}

void TrackNotesAudioProcessor::setNotes (const juce::String& newNotes, bool notifyHost, bool notifyLocalEditors)
{
    bool changed = false;
    {
        const juce::ScopedLock lock (stateLock);
        if (document.notes != newNotes)
        {
            document.notes = newNotes;
            changed = true;
        }
    }

    if (changed)
    {
        if (notifyHost)
            notifyHostStateChanged();
        else
            tracknotes::InstanceRegistry::getInstance().notifySessionDataChanged();

        if (notifyLocalEditors)
            triggerAsyncUpdate();
    }
}

void TrackNotesAudioProcessor::appendQuickNote (const juce::String& noteText, bool notifyLocalEditors)
{
    const auto clean = noteText.trim();
    if (clean.isEmpty())
        return;

    {
        const juce::ScopedLock lock (stateLock);
        if (document.notes.trim().isNotEmpty())
            document.notes << "\n";
        document.notes << "[" << juce::Time::getCurrentTime().formatted ("%H:%M") << "] " << clean;
    }

    notifyHostStateChanged();
    if (notifyLocalEditors)
        triggerAsyncUpdate();
}

void TrackNotesAudioProcessor::setCompressionPreset (tracknotes::CompressionPreset preset)
{
    bool changed = false;
    {
        const juce::ScopedLock lock (stateLock);
        if (document.compressionPreset != preset)
        {
            document.compressionPreset = preset;
            changed = true;
        }
    }

    if (changed)
        notifyHostStateChanged();
}

void TrackNotesAudioProcessor::setTrackStatus (tracknotes::TrackStatus newStatus, bool notifyLocalEditors)
{
    bool changed = false;
    {
        const juce::ScopedLock lock (stateLock);
        if (document.status != newStatus)
        {
            document.status = newStatus;
            changed = true;
        }
    }

    if (changed)
    {
        notifyHostStateChanged();
        if (notifyLocalEditors)
            triggerAsyncUpdate();
    }
}

bool TrackNotesAudioProcessor::addTag (const juce::String& rawTag, bool notifyLocalEditors)
{
    bool added = false;
    {
        const juce::ScopedLock lock (stateLock);
        added = document.addTag (rawTag);
    }

    if (added)
    {
        notifyHostStateChanged();
        if (notifyLocalEditors)
            triggerAsyncUpdate();
    }
    return added;
}

bool TrackNotesAudioProcessor::removeTag (const juce::String& tag, bool notifyLocalEditors)
{
    bool removed = false;
    {
        const juce::ScopedLock lock (stateLock);
        removed = document.removeTag (tag);
    }

    if (removed)
    {
        notifyHostStateChanged();
        if (notifyLocalEditors)
            triggerAsyncUpdate();
    }
    return removed;
}

juce::String TrackNotesAudioProcessor::addChecklistItem (const juce::String& text, bool notifyLocalEditors)
{
    juce::String createdId;
    {
        const juce::ScopedLock lock (stateLock);
        createdId = document.addChecklistItem (text, false);
    }

    if (createdId.isNotEmpty())
    {
        notifyHostStateChanged();
        if (notifyLocalEditors)
            triggerAsyncUpdate();
    }
    return createdId;
}

bool TrackNotesAudioProcessor::setChecklistItemChecked (const juce::String& itemId,
                                                        bool checked,
                                                        bool notifyLocalEditors)
{
    bool changed = false;
    {
        const juce::ScopedLock lock (stateLock);
        changed = document.setChecklistItemChecked (itemId, checked);
    }

    if (changed)
    {
        notifyHostStateChanged();
        if (notifyLocalEditors)
            triggerAsyncUpdate();
    }
    return changed;
}

bool TrackNotesAudioProcessor::toggleChecklistItem (const juce::String& itemId, bool notifyLocalEditors)
{
    bool changed = false;
    {
        const juce::ScopedLock lock (stateLock);
        changed = document.toggleChecklistItem (itemId);
    }

    if (changed)
    {
        notifyHostStateChanged();
        if (notifyLocalEditors)
            triggerAsyncUpdate();
    }
    return changed;
}

bool TrackNotesAudioProcessor::removeChecklistItem (const juce::String& itemId, bool notifyLocalEditors)
{
    bool removed = false;
    {
        const juce::ScopedLock lock (stateLock);
        removed = document.removeChecklistItem (itemId);
    }

    if (removed)
    {
        notifyHostStateChanged();
        if (notifyLocalEditors)
            triggerAsyncUpdate();
    }
    return removed;
}

void TrackNotesAudioProcessor::applyTemplate (const tracknotes::StudioTemplate& tpl,
                                              bool replaceExisting,
                                              bool notifyLocalEditors)
{
    {
        const juce::ScopedLock lock (stateLock);
        document.applyTemplate (tpl, replaceExisting);
    }

    notifyHostStateChanged();
    if (notifyLocalEditors)
        triggerAsyncUpdate();
}

tracknotes::CompressedImageResult TrackNotesAudioProcessor::addImageFromFile (const juce::File& file,
                                                                              juce::String* outImageId)
{
    tracknotes::CompressionPreset preset = tracknotes::CompressionPreset::Balanced;
    {
        const juce::ScopedLock lock (stateLock);
        preset = document.compressionPreset;
    }

    auto compressed = tracknotes::ImageCompressor::compressFromFile (file, preset);
    if (! compressed.success)
        return compressed;

    tracknotes::NoteImage img;
    img.id = juce::Uuid().toString();
    img.caption = file.getFileNameWithoutExtension();
    img.width = compressed.width;
    img.height = compressed.height;
    img.addedEpochMs = juce::Time::currentTimeMillis();
    img.jpegData = compressed.jpegData;

    if (outImageId != nullptr)
        *outImageId = img.id;

    {
        const juce::ScopedLock lock (stateLock);
        document.images.push_back (std::move (img));
    }

    notifyHostStateChanged();
    return compressed;
}

tracknotes::CompressedImageResult TrackNotesAudioProcessor::addImageFromMemory (const void* data,
                                                                                size_t sizeBytes,
                                                                                const juce::String& caption,
                                                                                juce::String* outImageId,
                                                                                bool notifyLocalEditors)
{
    tracknotes::CompressionPreset preset = tracknotes::CompressionPreset::Balanced;
    {
        const juce::ScopedLock lock (stateLock);
        preset = document.compressionPreset;
    }

    auto compressed = tracknotes::ImageCompressor::compressFromMemory (data, sizeBytes, preset);
    if (! compressed.success)
        return compressed;

    tracknotes::NoteImage img;
    img.id = juce::Uuid().toString();
    img.caption = caption.trim().isNotEmpty()
                      ? caption.trim()
                      : (tracknotes::tr ("Foto da telefono ", "Phone photo ")
                         + juce::Time::getCurrentTime().formatted ("%H:%M"));
    img.width = compressed.width;
    img.height = compressed.height;
    img.addedEpochMs = juce::Time::currentTimeMillis();
    img.jpegData = compressed.jpegData;

    if (outImageId != nullptr)
        *outImageId = img.id;

    {
        const juce::ScopedLock lock (stateLock);
        document.images.push_back (std::move (img));
    }

    notifyHostStateChanged();
    if (notifyLocalEditors)
        triggerAsyncUpdate();
    return compressed;
}

bool TrackNotesAudioProcessor::updateImageCaption (const juce::String& imageId,
                                                   const juce::String& newCaption)
{
    bool changed = false;
    {
        const juce::ScopedLock lock (stateLock);
        if (auto* img = document.findImageById (imageId))
        {
            if (img->caption != newCaption)
            {
                img->caption = newCaption;
                changed = true;
            }
        }
    }

    if (changed)
        notifyHostStateChanged();

    return changed;
}

bool TrackNotesAudioProcessor::setImageAnnotations (const juce::String& imageId,
                                                    const std::vector<tracknotes::PhotoAnnotation>& annotations)
{
    bool updated = false;
    {
        const juce::ScopedLock lock (stateLock);
        if (auto* img = document.findImageById (imageId))
        {
            img->annotations = annotations;
            updated = true;
        }
    }

    if (updated)
        notifyHostStateChanged();

    return updated;
}

bool TrackNotesAudioProcessor::removeImage (const juce::String& imageId)
{
    bool removed = false;
    {
        const juce::ScopedLock lock (stateLock);
        removed = document.removeImageById (imageId);
    }

    if (removed)
        notifyHostStateChanged();

    return removed;
}

bool TrackNotesAudioProcessor::moveImage (size_t fromIndex, size_t toIndex)
{
    bool moved = false;
    {
        const juce::ScopedLock lock (stateLock);
        moved = document.moveImage (fromIndex, toIndex);
    }

    if (moved)
        notifyHostStateChanged();

    return moved;
}

bool TrackNotesAudioProcessor::rotateImage90CW (const juce::String& imageId)
{
    bool rotated = false;
    {
        const juce::ScopedLock lock (stateLock);
        rotated = document.rotateImageById90CW (imageId);
    }

    if (rotated)
        notifyHostStateChanged();

    return rotated;
}

int TrackNotesAudioProcessor::recompressAllImages (tracknotes::CompressionPreset preset)
{
    int count = 0;
    {
        const juce::ScopedLock lock (stateLock);
        count = document.recompressAllImages (preset);
    }

    notifyHostStateChanged();
    return count;
}

bool TrackNotesAudioProcessor::addAudioMemoFromFile (const juce::File& file,
                                                     juce::String* outError,
                                                     bool notifyLocalEditors)
{
    tracknotes::AudioMemo memo;
    if (! tracknotes::AudioMemoCodec::importAudioFile (file, memo, outError))
        return false;

    {
        const juce::ScopedLock lock (stateLock);
        document.audioMemos.push_back (std::move (memo));
    }

    notifyHostStateChanged();
    if (notifyLocalEditors)
        triggerAsyncUpdate();
    return true;
}

bool TrackNotesAudioProcessor::addAudioMemoFromMemory (const void* data,
                                                       size_t sizeBytes,
                                                       const juce::String& fileExtensionHint,
                                                       const juce::String& label,
                                                       juce::String* outError,
                                                       bool notifyLocalEditors)
{
    tracknotes::AudioMemo memo;
    if (! tracknotes::AudioMemoCodec::importAudioMemory (data, sizeBytes, fileExtensionHint, label, memo, outError))
        return false;

    {
        const juce::ScopedLock lock (stateLock);
        document.audioMemos.push_back (std::move (memo));
    }

    notifyHostStateChanged();
    if (notifyLocalEditors)
        triggerAsyncUpdate();
    return true;
}

bool TrackNotesAudioProcessor::removeAudioMemo (const juce::String& memoId)
{
    if (getPlayingAudioMemoId() == memoId)
        stopAudioMemoPlayback();

    bool removed = false;
    {
        const juce::ScopedLock lock (stateLock);
        removed = document.removeAudioMemoById (memoId);
    }

    if (removed)
        notifyHostStateChanged();

    return removed;
}

bool TrackNotesAudioProcessor::renameAudioMemo (const juce::String& memoId, const juce::String& newLabel)
{
    bool renamed = false;
    {
        const juce::ScopedLock lock (stateLock);
        renamed = document.renameAudioMemo (memoId, newLabel);
    }

    if (renamed)
        notifyHostStateChanged();

    return renamed;
}

void TrackNotesAudioProcessor::startRecordingFromDawTrack()
{
    stopAudioMemoPlayback();
    isRecording.store (false, std::memory_order_release);

    {
        const juce::ScopedLock rl (recAccumLock);
        recSampleRate = std::max (8000.0, currentSampleRate.load (std::memory_order_relaxed));
        recAccumulator.clear();
        recAccumulator.reserve (static_cast<size_t> (recSampleRate * 10.0));
    }

    recFifo.reset();
    recPeakLevel.store (0.0f, std::memory_order_relaxed);
    isRecording.store (true, std::memory_order_release);
}

void TrackNotesAudioProcessor::drainRecordingFifo()
{
    const int ready = recFifo.getNumReady();
    if (ready <= 0)
        return;

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    recFifo.prepareToRead (ready, start1, size1, start2, size2);

    bool hitLimit = false;
    {
        const juce::ScopedLock rl (recAccumLock);
        const size_t maxSamples = static_cast<size_t> (tracknotes::AudioMemoCodec::kMaxDurationSeconds * recSampleRate);

        auto appendSlice = [&] (int s, int count)
        {
            if (count <= 0 || recAccumulator.size() >= maxSamples)
                return;
            const size_t avail = std::min (static_cast<size_t> (count), maxSamples - recAccumulator.size());
            recAccumulator.insert (recAccumulator.end(),
                                   recFifoBuffer.begin() + s,
                                   recFifoBuffer.begin() + s + static_cast<std::ptrdiff_t> (avail));
        };

        appendSlice (start1, size1);
        appendSlice (start2, size2);
        hitLimit = (recAccumulator.size() >= maxSamples);
    }

    recFifo.finishedRead (size1 + size2);

    if (hitLimit)
        isRecording.store (false, std::memory_order_release);
}

bool TrackNotesAudioProcessor::stopRecordingFromDawTrack (const juce::String& label, juce::String* outError)
{
    isRecording.store (false, std::memory_order_release);
    recPeakLevel.store (0.0f, std::memory_order_relaxed);
    drainRecordingFifo();

    std::vector<float> captured;
    double sr = 48000.0;
    {
        const juce::ScopedLock rl (recAccumLock);
        captured.swap (recAccumulator);
        sr = recSampleRate;
    }

    if (captured.size() < 400)
    {
        if (outError != nullptr)
            *outError = tracknotes::tr ("Nessun segnale audio ricevuto dalla traccia DAW (attiva monitor/play).",
                                        "No audio signal captured from DAW track (enable input monitoring or play).");
        return false;
    }

    tracknotes::AudioMemo memo;
    if (! tracknotes::AudioMemoCodec::encodeMonoBufferToOgg (captured.data(),
                                                             static_cast<int> (captured.size()),
                                                             sr,
                                                             label,
                                                             memo,
                                                             outError))
    {
        return false;
    }

    {
        const juce::ScopedLock lock (stateLock);
        document.audioMemos.push_back (std::move (memo));
    }

    notifyHostStateChanged();
    return true;
}

double TrackNotesAudioProcessor::getCurrentRecordingSeconds() const noexcept
{
    const juce::ScopedLock rl (recAccumLock);
    return recSampleRate > 100.0 ? (static_cast<double> (recAccumulator.size()) / recSampleRate) : 0.0;
}

bool TrackNotesAudioProcessor::playAudioMemo (const juce::String& memoId)
{
    juce::MemoryBlock oggCopy;
    {
        const juce::ScopedLock lock (stateLock);
        const auto* memo = document.findAudioMemoById (memoId);
        if (memo == nullptr || ! memo->isValid())
            return false;
        oggCopy = memo->oggData;
    }

    const double sr = std::max (8000.0, currentSampleRate.load (std::memory_order_relaxed));
    std::vector<float> decoded;
    if (! tracknotes::AudioMemoCodec::decodeOggToMonoBuffer (oggCopy, sr, decoded) || decoded.empty())
        return false;

    {
        const juce::SpinLock::ScopedLockType sl (playbackSwapLock);
        playbackSamples = std::move (decoded);
        playbackLength.store (static_cast<int> (playbackSamples.size()), std::memory_order_relaxed);
        playbackPos.store (0, std::memory_order_relaxed);
        activePlayingMemoId = memoId;
        isPlayingMemo.store (true, std::memory_order_release);
    }

    return true;
}

void TrackNotesAudioProcessor::stopAudioMemoPlayback()
{
    isPlayingMemo.store (false, std::memory_order_release);
    const juce::SpinLock::ScopedLockType sl (playbackSwapLock);
    playbackPos.store (0, std::memory_order_relaxed);
    activePlayingMemoId.clear();
}

juce::String TrackNotesAudioProcessor::getPlayingAudioMemoId() const
{
    if (! isPlayingMemo.load (std::memory_order_acquire))
        return {};
    const juce::SpinLock::ScopedLockType sl (const_cast<juce::SpinLock&> (playbackSwapLock));
    return activePlayingMemoId;
}

float TrackNotesAudioProcessor::getAudioMemoPlaybackProgress() const noexcept
{
    if (! isPlayingMemo.load (std::memory_order_acquire))
        return 0.0f;
    const int len = playbackLength.load (std::memory_order_relaxed);
    if (len <= 0)
        return 0.0f;
    return juce::jlimit (0.0f, 1.0f,
                         static_cast<float> (playbackPos.load (std::memory_order_relaxed))
                             / static_cast<float> (len));
}

bool TrackNotesAudioProcessor::exportDocumentToFile (const juce::File& file) const
{
    const juce::ScopedLock lock (stateLock);
    return document.saveToFile (file);
}

bool TrackNotesAudioProcessor::importDocumentFromFile (const juce::File& file, bool mergeWithExisting)
{
    tracknotes::NoteDocument loaded;
    if (! tracknotes::NoteDocument::loadFromFile (file, loaded))
        return false;

    stopAudioMemoPlayback();

    {
        const juce::ScopedLock lock (stateLock);
        if (mergeWithExisting)
            document.mergeFrom (loaded);
        else
            document = std::move (loaded);
    }

    notifyHostStateChanged();
    return true;
}

void TrackNotesAudioProcessor::clearDocument()
{
    stopAudioMemoPlayback();

    {
        const juce::ScopedLock lock (stateLock);
        document.clear();
    }

    notifyHostStateChanged();
}

void TrackNotesAudioProcessor::notifyHostStateChanged()
{
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    tracknotes::InstanceRegistry::getInstance().notifySessionDataChanged();
}

void TrackNotesAudioProcessor::addDocumentListener (Listener* listener)
{
    listeners.add (listener);
}

void TrackNotesAudioProcessor::removeDocumentListener (Listener* listener)
{
    listeners.remove (listener);
}

void TrackNotesAudioProcessor::handleAsyncUpdate()
{
    listeners.call ([] (Listener& l) { l.documentChangedFromHost(); });
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TrackNotesAudioProcessor();
}
