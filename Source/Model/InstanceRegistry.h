#pragma once

#include "NoteDocument.h"

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>

#include <cstdint>
#include <vector>

class TrackNotesAudioProcessor;

namespace tracknotes
{

struct TrackSnapshot
{
    int instanceNumber = 0;
    juce::String dawTrackName;
    juce::Colour dawTrackColour;
    bool hasDawTrackColour = false;
    NoteDocument document;

    juce::String getDisplayHeading() const;
    bool hasContent() const noexcept;
};

class InstanceRegistry final : private juce::AsyncUpdater
{
public:
    class Listener
    {
    public:
        virtual ~Listener() = default;
        virtual void instanceCountChanged (size_t totalInstances) = 0;
    };

    static InstanceRegistry& getInstance();

    int registerProcessor (TrackNotesAudioProcessor* processor);
    void unregisterProcessor (TrackNotesAudioProcessor* processor);

    size_t getInstanceCount() const;
    std::vector<TrackSnapshot> captureAllSnapshots() const;

    void addListener (Listener* listener);
    void removeListener (Listener* listener);

private:
    InstanceRegistry() = default;
    ~InstanceRegistry() override;

    void handleAsyncUpdate() override;

    struct Entry
    {
        TrackNotesAudioProcessor* processor = nullptr;
        int instanceNumber = 0;
    };

    mutable juce::CriticalSection lock;
    std::vector<Entry> entries;
    int nextInstanceNumber = 1;
    juce::ListenerList<Listener> listeners;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstanceRegistry)
};

} // namespace tracknotes
