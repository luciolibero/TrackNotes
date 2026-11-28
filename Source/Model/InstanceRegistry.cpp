#include "InstanceRegistry.h"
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

    return "Traccia #" + juce::String (instanceNumber);
}

bool TrackSnapshot::hasContent() const noexcept
{
    return document.title.trim().isNotEmpty()
        || document.notes.trim().isNotEmpty()
        || ! document.images.empty();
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

    if (removed && juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        triggerAsyncUpdate();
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
    const auto count = getInstanceCount();
    listeners.call ([count] (Listener& l) { l.instanceCountChanged (count); });
}

} // namespace tracknotes
