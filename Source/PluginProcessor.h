#pragma once

#include "Model/AudioMemoCodec.h"
#include "Model/InstanceRegistry.h"
#include "Model/NoteDocument.h"
#include "Model/StudioTemplates.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <vector>

class TrackNotesAudioProcessor final : public juce::AudioProcessor,
                                       private juce::AsyncUpdater
{
public:
    class Listener
    {
    public:
        virtual ~Listener() = default;
        virtual void documentChangedFromHost() = 0;
    };

    TrackNotesAudioProcessor();
    ~TrackNotesAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    bool supportsDoublePrecisionProcessing() const override { return true; }

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    //==============================================================================
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void updateTrackProperties (const TrackProperties& properties) override;

    //==============================================================================
    // Thread-safe document API for UI, Session Overview, Wi-Fi Companion, and tests
    int getInstanceNumber() const noexcept { return instanceNumber; }
    tracknotes::NoteDocument getDocumentCopy() const;
    tracknotes::TrackSnapshot captureTrackSnapshot() const;
    std::vector<tracknotes::TrackSnapshot> captureAllSessionSnapshots() const;
    size_t getActiveSessionInstanceCount() const;
    juce::String getDawTrackName() const;

    void setTitle (const juce::String& newTitle, bool notifyHost = true, bool notifyLocalEditors = false);
    void setNotes (const juce::String& newNotes, bool notifyHost = true, bool notifyLocalEditors = false);
    void appendQuickNote (const juce::String& noteText, bool notifyLocalEditors = true);
    void setCompressionPreset (tracknotes::CompressionPreset preset);

    void setTrackStatus (tracknotes::TrackStatus newStatus, bool notifyLocalEditors = false);
    bool addTag (const juce::String& rawTag, bool notifyLocalEditors = false);
    bool removeTag (const juce::String& tag, bool notifyLocalEditors = false);

    juce::String addChecklistItem (const juce::String& text, bool notifyLocalEditors = false);
    bool setChecklistItemChecked (const juce::String& itemId, bool checked, bool notifyLocalEditors = false);
    bool toggleChecklistItem (const juce::String& itemId, bool notifyLocalEditors = false);
    bool removeChecklistItem (const juce::String& itemId, bool notifyLocalEditors = false);

    void applyTemplate (const tracknotes::StudioTemplate& tpl, bool replaceExisting, bool notifyLocalEditors = false);

    tracknotes::CompressedImageResult addImageFromFile (const juce::File& file,
                                                        juce::String* outImageId = nullptr);
    tracknotes::CompressedImageResult addImageFromMemory (const void* data,
                                                          size_t sizeBytes,
                                                          const juce::String& caption,
                                                          juce::String* outImageId = nullptr,
                                                          bool notifyLocalEditors = true);
    bool updateImageCaption (const juce::String& imageId, const juce::String& newCaption);
    bool setImageAnnotations (const juce::String& imageId,
                              const std::vector<tracknotes::PhotoAnnotation>& annotations);
    bool removeImage (const juce::String& imageId);
    bool moveImage (size_t fromIndex, size_t toIndex);
    bool rotateImage90CW (const juce::String& imageId);
    int recompressAllImages (tracknotes::CompressionPreset preset);

    //==============================================================================
    // Audio Memo API (DAW Bus Recording + Multi-Format Import + Lock-Free Bus Playback)
    bool addAudioMemoFromFile (const juce::File& file,
                               juce::String* outError = nullptr,
                               bool notifyLocalEditors = false);
    bool addAudioMemoFromMemory (const void* data,
                                 size_t sizeBytes,
                                 const juce::String& fileExtensionHint,
                                 const juce::String& label,
                                 juce::String* outError = nullptr,
                                 bool notifyLocalEditors = true);
    bool removeAudioMemo (const juce::String& memoId);
    bool renameAudioMemo (const juce::String& memoId, const juce::String& newLabel);

    void startRecordingFromDawTrack();
    void drainRecordingFifo();
    bool stopRecordingFromDawTrack (const juce::String& label = {}, juce::String* outError = nullptr);
    bool isRecordingFromDawTrack() const noexcept { return isRecording.load (std::memory_order_acquire); }
    double getCurrentRecordingSeconds() const noexcept;
    float getRecordingInputPeak() const noexcept { return recPeakLevel.load (std::memory_order_relaxed); }

    bool playAudioMemo (const juce::String& memoId);
    void stopAudioMemoPlayback();
    bool isPlayingAudioMemo() const noexcept { return isPlayingMemo.load (std::memory_order_acquire); }
    juce::String getPlayingAudioMemoId() const;
    float getAudioMemoPlaybackProgress() const noexcept;

    uint64_t getAudioHeartbeat() const noexcept { return audioHeartbeat.load (std::memory_order_relaxed); }

    bool exportDocumentToFile (const juce::File& file) const;
    bool importDocumentFromFile (const juce::File& file, bool mergeWithExisting);
    void clearDocument();

    void notifyHostStateChanged();

    void addDocumentListener (Listener* listener);
    void removeDocumentListener (Listener* listener);

private:
    template <typename SampleType>
    void processAudioMemoHooks (juce::AudioBuffer<SampleType>& buffer);

    void handleAsyncUpdate() override;

    mutable juce::CriticalSection stateLock;
    tracknotes::NoteDocument document;
    int instanceNumber = 0;
    juce::String dawTrackName;
    juce::Colour dawTrackColour;
    bool hasDawTrackColour = false;
    juce::ListenerList<Listener> listeners;

    // Lock-free DAW bus recording state
    static constexpr int kRecFifoSize = 131072; // ~2.7s ring buffer at 48kHz
    std::atomic<double> currentSampleRate { 48000.0 };
    std::atomic<uint64_t> audioHeartbeat { 0 };
    std::atomic<bool> isRecording { false };
    std::atomic<float> recPeakLevel { 0.0f };
    juce::AbstractFifo recFifo { kRecFifoSize };
    std::vector<float> recFifoBuffer;
    juce::CriticalSection recAccumLock;
    std::vector<float> recAccumulator;
    double recSampleRate = 48000.0;

    // Non-blocking DAW bus playback state
    juce::SpinLock playbackSwapLock;
    std::vector<float> playbackSamples;
    std::atomic<int> playbackPos { 0 };
    std::atomic<int> playbackLength { 0 };
    std::atomic<bool> isPlayingMemo { false };
    juce::String activePlayingMemoId;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackNotesAudioProcessor)
};
