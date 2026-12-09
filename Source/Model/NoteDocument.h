#pragma once

#include "AudioMemo.h"
#include "ImageCompressor.h"
#include "Localization.h"
#include "NoteImage.h"

#include <juce_graphics/juce_graphics.h>

#include <vector>

namespace tracknotes
{

enum class TrackStatus : int
{
    None       = 0,
    ToRecord   = 1,
    InProgress = 2,
    Redo       = 3,
    Done       = 4
};

inline TrackStatus clampTrackStatus (int value) noexcept
{
    if (value < 0 || value > static_cast<int> (TrackStatus::Done))
        return TrackStatus::None;
    return static_cast<TrackStatus> (value);
}

inline juce::String getTrackStatusDisplayName (TrackStatus status, Language lang = Localization::getInstance().getLanguage())
{
    switch (status)
    {
        case TrackStatus::ToRecord:   return trLang (lang, "Da registrare", "To Record");
        case TrackStatus::InProgress: return trLang (lang, "In corso",      "In Progress");
        case TrackStatus::Redo:       return trLang (lang, "Da rifare",     "Redo / Fix");
        case TrackStatus::Done:       return trLang (lang, "OK",            "Done");
        case TrackStatus::None:
        default:                      return trLang (lang, "Nessuno",       "None");
    }
}

inline juce::Colour getTrackStatusColour (TrackStatus status) noexcept
{
    switch (status)
    {
        case TrackStatus::ToRecord:   return juce::Colour (0xff8c6bf0); // purple
        case TrackStatus::InProgress: return juce::Colour (0xff4e8df5); // blue
        case TrackStatus::Redo:       return juce::Colour (0xffe06b50); // warm red-orange
        case TrackStatus::Done:       return juce::Colour (0xff3db87a); // emerald green
        case TrackStatus::None:
        default:                      return juce::Colour (0xff677084); // muted slate
    }
}

struct ChecklistItem
{
    juce::String id;
    juce::String text;
    bool checked = false;
};

struct StudioTemplate;

class NoteDocument
{
public:
    static constexpr char kFileExtension[] = ".tracknotes";
    static constexpr int kFormatVersion = 1;

    juce::String title;
    juce::String notes;
    CompressionPreset compressionPreset = CompressionPreset::Balanced;
    TrackStatus status = TrackStatus::None;
    juce::StringArray tags;
    std::vector<ChecklistItem> checklist;
    std::vector<NoteImage> images;
    std::vector<AudioMemo> audioMemos;

    void clear();

    size_t getTotalImageBytes() const noexcept;
    size_t getTotalAudioMemoBytes() const noexcept;
    size_t getEstimatedStateBytes() const noexcept;

    bool hasAnyMetadataOrContent() const noexcept;

    // Tags helpers
    bool addTag (const juce::String& rawTag);
    bool removeTag (const juce::String& tag);

    // Checklist helpers
    juce::String addChecklistItem (const juce::String& text, bool checked = false);
    bool toggleChecklistItem (const juce::String& itemId);
    bool setChecklistItemChecked (const juce::String& itemId, bool checked);
    bool removeChecklistItem (const juce::String& itemId);
    int getCompletedChecklistCount() const noexcept;

    // Template application
    void applyTemplate (const StudioTemplate& tpl, bool replaceExisting);

    // Image helpers
    NoteImage* findImageById (const juce::String& imageId) noexcept;
    const NoteImage* findImageById (const juce::String& imageId) const noexcept;
    bool removeImageById (const juce::String& imageId);
    bool moveImage (size_t fromIndex, size_t toIndex);
    bool rotateImageById90CW (const juce::String& imageId);

    // Audio memo helpers
    AudioMemo* findAudioMemoById (const juce::String& memoId) noexcept;
    const AudioMemo* findAudioMemoById (const juce::String& memoId) const noexcept;
    bool removeAudioMemoById (const juce::String& memoId);
    bool renameAudioMemo (const juce::String& memoId, const juce::String& newLabel);

    int recompressAllImages (CompressionPreset newPreset);
    void mergeFrom (const NoteDocument& other);

    juce::MemoryBlock serializeToMemoryBlock() const;
    static bool deserializeFromMemoryBlock (const void* data, int sizeInBytes, NoteDocument& outDoc);

    bool saveToFile (const juce::File& targetFile) const;
    static bool loadFromFile (const juce::File& sourceFile, NoteDocument& outDoc);
};

} // namespace tracknotes
