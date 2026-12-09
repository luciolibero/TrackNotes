#include "PluginProcessor.h"
#include "PluginEditor.h"

TrackNotesAudioProcessor::TrackNotesAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    setLatencySamples (0);
    instanceNumber = tracknotes::InstanceRegistry::getInstance().registerProcessor (this);
}

TrackNotesAudioProcessor::~TrackNotesAudioProcessor()
{
    tracknotes::InstanceRegistry::getInstance().unregisterProcessor (this);
    cancelPendingUpdate();
}

const juce::String TrackNotesAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

void TrackNotesAudioProcessor::prepareToPlay (double, int)
{
    setLatencySamples (0);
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

void TrackNotesAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();

    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());
}

void TrackNotesAudioProcessor::processBlock (juce::AudioBuffer<double>& buffer,
                                             juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();

    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());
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
