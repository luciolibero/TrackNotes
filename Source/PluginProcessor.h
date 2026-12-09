#pragma once

#include "Model/InstanceRegistry.h"
#include "Model/NoteDocument.h"
#include "Model/StudioTemplates.h"

#include <juce_audio_processors/juce_audio_processors.h>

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
    // Thread-safe document API for UI, Session Overview, and tests
    int getInstanceNumber() const noexcept { return instanceNumber; }
    tracknotes::NoteDocument getDocumentCopy() const;
    tracknotes::TrackSnapshot captureTrackSnapshot() const;
    std::vector<tracknotes::TrackSnapshot> captureAllSessionSnapshots() const;
    size_t getActiveSessionInstanceCount() const;
    juce::String getDawTrackName() const;

    void setTitle (const juce::String& newTitle, bool notifyHost = true, bool notifyLocalEditors = false);
    void setNotes (const juce::String& newNotes, bool notifyHost = true, bool notifyLocalEditors = false);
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
    bool updateImageCaption (const juce::String& imageId, const juce::String& newCaption);
    bool setImageAnnotations (const juce::String& imageId,
                              const std::vector<tracknotes::PhotoAnnotation>& annotations);
    bool removeImage (const juce::String& imageId);
    bool moveImage (size_t fromIndex, size_t toIndex);
    bool rotateImage90CW (const juce::String& imageId);
    int recompressAllImages (tracknotes::CompressionPreset preset);

    bool exportDocumentToFile (const juce::File& file) const;
    bool importDocumentFromFile (const juce::File& file, bool mergeWithExisting);
    void clearDocument();

    void notifyHostStateChanged();

    void addDocumentListener (Listener* listener);
    void removeDocumentListener (Listener* listener);

private:
    void handleAsyncUpdate() override;

    mutable juce::CriticalSection stateLock;
    tracknotes::NoteDocument document;
    int instanceNumber = 0;
    juce::String dawTrackName;
    juce::Colour dawTrackColour;
    bool hasDawTrackColour = false;
    juce::ListenerList<Listener> listeners;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackNotesAudioProcessor)
};
