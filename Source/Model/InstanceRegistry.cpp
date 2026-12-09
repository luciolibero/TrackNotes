#include "InstanceRegistry.h"
#include "Localization.h"
#include "../PluginProcessor.h"

#include <algorithm>

namespace tracknotes
{

juce::String TrackSnapshot::getDisplayHeading() const
{
    const auto track = dawTrackName.trim();
    const auto title = document.title.trim();

    if (track.isNotEmpty() && title.isNotEmpty())
    {
        if (track.equalsIgnoreCase (title))
            return title;
        return track + juce::String::fromUTF8 (" \xe2\x80\x94 ") + title;
    }

    if (title.isNotEmpty())
        return title;

    if (track.isNotEmpty())
        return track;

    return tr ("Traccia #", "Track #") + juce::String (instanceNumber);
}

bool TrackSnapshot::hasContent() const noexcept
{
    return document.hasAnyMetadataOrContent();
}

InstanceRegistry& InstanceRegistry::getInstance()
{
    static InstanceRegistry instance;
    return instance;
}

InstanceRegistry::~InstanceRegistry()
{
    cancelPendingUpdate();
}

int InstanceRegistry::registerProcessor (TrackNotesAudioProcessor* processor)
{
    if (processor == nullptr)
        return 0;

    int assignedNumber = 0;
    {
        const juce::ScopedLock sl (lock);
        for (const auto& entry : entries)
            if (entry.processor == processor)
                return entry.instanceNumber;

        assignedNumber = nextInstanceNumber++;
        entries.push_back ({ processor, assignedNumber });
    }

    countDirty.store (true);
    dataDirty.store (true);
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        triggerAsyncUpdate();

    return assignedNumber;
}

void InstanceRegistry::unregisterProcessor (TrackNotesAudioProcessor* processor)
{
    if (processor == nullptr)
        return;

    bool removed = false;
    {
        const juce::ScopedLock sl (lock);
        auto it = std::remove_if (entries.begin(), entries.end(),
                                  [processor] (const Entry& e) { return e.processor == processor; });
        if (it != entries.end())
        {
            entries.erase (it, entries.end());
            removed = true;
        }
    }

    if (removed)
    {
        countDirty.store (true);
        dataDirty.store (true);
        if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
            triggerAsyncUpdate();
    }
}

size_t InstanceRegistry::getInstanceCount() const
{
    const juce::ScopedLock sl (lock);
    return entries.size();
}

std::vector<TrackSnapshot> InstanceRegistry::captureAllSnapshots() const
{
    const juce::ScopedLock sl (lock);

    std::vector<TrackSnapshot> snapshots;
    snapshots.reserve (entries.size());

    for (const auto& entry : entries)
    {
        if (entry.processor != nullptr)
            snapshots.push_back (entry.processor->captureTrackSnapshot());
    }

    return snapshots;
}

bool InstanceRegistry::captureSnapshotByNumber (int instanceNumber, TrackSnapshot& outSnapshot) const
{
    const juce::ScopedLock sl (lock);
    for (const auto& entry : entries)
    {
        if (entry.instanceNumber == instanceNumber && entry.processor != nullptr)
        {
            outSnapshot = entry.processor->captureTrackSnapshot();
            return true;
        }
    }
    return false;
}

bool InstanceRegistry::withProcessorByNumber (int instanceNumber,
                                              const std::function<void (TrackNotesAudioProcessor&)>& fn)
{
    if (! fn)
        return false;

    const juce::ScopedLock sl (lock);
    for (const auto& entry : entries)
    {
        if (entry.instanceNumber == instanceNumber && entry.processor != nullptr)
        {
            fn (*entry.processor);
            return true;
        }
    }
    return false;
}

void InstanceRegistry::notifySessionDataChanged()
{
    dataDirty.store (true);
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        triggerAsyncUpdate();
}

void InstanceRegistry::addListener (Listener* listener)
{
    listeners.add (listener);
}

void InstanceRegistry::removeListener (Listener* listener)
{
    listeners.remove (listener);
}

void InstanceRegistry::handleAsyncUpdate()
{
    const bool notifyCount = countDirty.exchange (false);
    const bool notifyData  = dataDirty.exchange (false);

    if (notifyCount)
    {
        const auto count = getInstanceCount();
        listeners.call ([count] (Listener& l) { l.instanceCountChanged (count); });
    }

    if (notifyData)
        listeners.call ([] (Listener& l) { l.sessionDataChanged(); });
}

} // namespace tracknotes
