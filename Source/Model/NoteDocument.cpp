#include "NoteDocument.h"
#include "StudioTemplates.h"

#include <juce_data_structures/juce_data_structures.h>

#include <algorithm>
#include <cstring>

namespace tracknotes
{

namespace
{
    constexpr char kMagic[4] = { 'T', 'N', 'O', 'T' };

    const juce::Identifier kRootId ("TrackNotesDoc");
    const juce::Identifier kTitleProp ("title");
    const juce::Identifier kNotesProp ("notes");
    const juce::Identifier kPresetProp ("compressionPreset");
    const juce::Identifier kStatusProp ("trackStatus");
    const juce::Identifier kTagsNode ("Tags");
    const juce::Identifier kTagNode ("Tag");
    const juce::Identifier kTagValueProp ("value");
    const juce::Identifier kChecklistNode ("Checklist");
    const juce::Identifier kChecklistItemNode ("Item");
    const juce::Identifier kChecklistTextProp ("text");
    const juce::Identifier kChecklistCheckedProp ("checked");
    const juce::Identifier kImagesNode ("Images");
    const juce::Identifier kImageNode ("Image");
    const juce::Identifier kIdProp ("id");
    const juce::Identifier kCaptionProp ("caption");
    const juce::Identifier kWidthProp ("width");
    const juce::Identifier kHeightProp ("height");
    const juce::Identifier kAddedProp ("addedEpochMs");
    const juce::Identifier kDataProp ("data");
} // namespace

void NoteDocument::clear()
{
    title.clear();
    notes.clear();
    compressionPreset = CompressionPreset::Balanced;
    status = TrackStatus::None;
    tags.clear();
    checklist.clear();
    images.clear();
}

size_t NoteDocument::getTotalImageBytes() const noexcept
{
    size_t total = 0;
    for (const auto& img : images)
        total += img.getByteSize();
    return total;
}

size_t NoteDocument::getEstimatedStateBytes() const noexcept
{
    size_t total = 96;
    total += title.getNumBytesAsUTF8();
    total += notes.getNumBytesAsUTF8();
    for (const auto& tag : tags)
        total += 16 + tag.getNumBytesAsUTF8();
    for (const auto& item : checklist)
        total += 32 + item.text.getNumBytesAsUTF8();
    for (const auto& img : images)
        total += 64 + img.caption.getNumBytesAsUTF8() + img.getByteSize();
    return total;
}

bool NoteDocument::hasAnyMetadataOrContent() const noexcept
{
    return title.trim().isNotEmpty()
        || notes.trim().isNotEmpty()
        || status != TrackStatus::None
        || ! tags.isEmpty()
        || ! checklist.empty()
        || ! images.empty();
}

bool NoteDocument::addTag (const juce::String& rawTag)
{
    auto clean = rawTag.trim();
    if (clean.startsWithChar ('#'))
        clean = clean.substring (1).trim();

    if (clean.isEmpty())
        return false;

    for (const auto& existing : tags)
        if (existing.equalsIgnoreCase (clean))
            return false;

    tags.add (clean);
    return true;
}

bool NoteDocument::removeTag (const juce::String& tag)
{
    for (int i = 0; i < tags.size(); ++i)
    {
        if (tags[i].equalsIgnoreCase (tag))
        {
            tags.remove (i);
            return true;
        }
    }
    return false;
}

juce::String NoteDocument::addChecklistItem (const juce::String& text, bool checked)
{
    const auto clean = text.trim();
    if (clean.isEmpty())
        return {};

    ChecklistItem item;
    item.id = juce::Uuid().toString();
    item.text = clean;
    item.checked = checked;
    const auto id = item.id;
    checklist.push_back (std::move (item));
    return id;
}

bool NoteDocument::toggleChecklistItem (const juce::String& itemId)
{
    for (auto& item : checklist)
    {
        if (item.id == itemId)
        {
            item.checked = ! item.checked;
            return true;
        }
    }
    return false;
}

bool NoteDocument::setChecklistItemChecked (const juce::String& itemId, bool checked)
{
    for (auto& item : checklist)
    {
        if (item.id == itemId)
        {
            if (item.checked == checked)
                return false;
            item.checked = checked;
            return true;
        }
    }
    return false;
}

bool NoteDocument::removeChecklistItem (const juce::String& itemId)
{
    auto it = std::remove_if (checklist.begin(), checklist.end(),
                              [&] (const ChecklistItem& item) { return item.id == itemId; });
    if (it == checklist.end())
        return false;

    checklist.erase (it, checklist.end());
    return true;
}

int NoteDocument::getCompletedChecklistCount() const noexcept
{
    int done = 0;
    for (const auto& item : checklist)
        if (item.checked)
            ++done;
    return done;
}

void NoteDocument::applyTemplate (const StudioTemplate& tpl, bool replaceExisting)
{
    if (replaceExisting)
    {
        notes = tpl.notes;
        tags.clear();
        checklist.clear();
    }
    else
    {
        if (tpl.notes.trim().isNotEmpty())
        {
            if (notes.trim().isNotEmpty())
                notes << "\n\n";
            notes << tpl.notes;
        }
    }

    for (const auto& t : tpl.tags)
        addTag (t);

    for (const auto& itemText : tpl.checklistItems)
    {
        const auto clean = itemText.trim();
        if (clean.isEmpty())
            continue;

        bool duplicate = false;
        for (const auto& existing : checklist)
        {
            if (existing.text.equalsIgnoreCase (clean))
            {
                duplicate = true;
                break;
            }
        }
        if (! duplicate)
            addChecklistItem (clean, false);
    }
}

NoteImage* NoteDocument::findImageById (const juce::String& imageId) noexcept
{
    for (auto& img : images)
        if (img.id == imageId)
            return &img;
    return nullptr;
}

const NoteImage* NoteDocument::findImageById (const juce::String& imageId) const noexcept
{
    for (const auto& img : images)
        if (img.id == imageId)
            return &img;
    return nullptr;
}

bool NoteDocument::removeImageById (const juce::String& imageId)
{
    auto it = std::remove_if (images.begin(), images.end(),
                              [&] (const NoteImage& img) { return img.id == imageId; });
    if (it == images.end())
        return false;

    images.erase (it, images.end());
    return true;
}

bool NoteDocument::moveImage (size_t fromIndex, size_t toIndex)
{
    if (fromIndex >= images.size() || toIndex >= images.size() || fromIndex == toIndex)
        return false;

    auto item = std::move (images[fromIndex]);
    images.erase (images.begin() + static_cast<std::ptrdiff_t> (fromIndex));
    images.insert (images.begin() + static_cast<std::ptrdiff_t> (toIndex), std::move (item));
    return true;
}

bool NoteDocument::rotateImageById90CW (const juce::String& imageId)
{
    auto* img = findImageById (imageId);
    if (img == nullptr)
        return false;

    auto rotated = ImageCompressor::rotateFromMemory90CW (img->jpegData, compressionPreset);
    if (! rotated.success)
        return false;

    img->jpegData = std::move (rotated.jpegData);
    img->width = rotated.width;
    img->height = rotated.height;
    return true;
}

int NoteDocument::recompressAllImages (CompressionPreset newPreset)
{
    compressionPreset = newPreset;
    int updatedCount = 0;

    for (auto& img : images)
    {
        auto compressed = ImageCompressor::recompressFromMemory (img.jpegData, newPreset);
        if (compressed.success)
        {
            img.jpegData = std::move (compressed.jpegData);
            img.width = compressed.width;
            img.height = compressed.height;
            ++updatedCount;
        }
    }

    return updatedCount;
}

void NoteDocument::mergeFrom (const NoteDocument& other)
{
    if (title.trim().isEmpty() && other.title.trim().isNotEmpty())
        title = other.title;

    if (status == TrackStatus::None && other.status != TrackStatus::None)
        status = other.status;

    if (other.notes.trim().isNotEmpty())
    {
        if (notes.trim().isNotEmpty())
        {
            notes << "\n\n---\n";
            if (other.title.trim().isNotEmpty())
                notes << "[" << other.title.trim() << "]\n";
        }
        notes << other.notes;
    }

    for (const auto& t : other.tags)
        addTag (t);

    for (const auto& item : other.checklist)
    {
        bool duplicate = false;
        for (const auto& existing : checklist)
        {
            if (existing.text.equalsIgnoreCase (item.text))
            {
                duplicate = true;
                break;
            }
        }
        if (! duplicate)
            addChecklistItem (item.text, item.checked);
    }

    for (const auto& srcImg : other.images)
    {
        NoteImage copy = srcImg;
        if (copy.id.isEmpty() || findImageById (copy.id) != nullptr)
            copy.id = juce::Uuid().toString();
        images.push_back (std::move (copy));
    }
}

juce::MemoryBlock NoteDocument::serializeToMemoryBlock() const
{
    juce::ValueTree root (kRootId);
    root.setProperty (kTitleProp, title, nullptr);
    root.setProperty (kNotesProp, notes, nullptr);
    root.setProperty (kPresetProp, static_cast<int> (compressionPreset), nullptr);
    root.setProperty (kStatusProp, static_cast<int> (status), nullptr);

    if (! tags.isEmpty())
    {
        juce::ValueTree tagsTree (kTagsNode);
        for (const auto& tag : tags)
        {
            if (tag.trim().isEmpty())
                continue;
            juce::ValueTree node (kTagNode);
            node.setProperty (kTagValueProp, tag.trim(), nullptr);
            tagsTree.appendChild (node, nullptr);
        }
        root.appendChild (tagsTree, nullptr);
    }

    if (! checklist.empty())
    {
        juce::ValueTree checklistTree (kChecklistNode);
        for (const auto& item : checklist)
        {
            if (item.text.trim().isEmpty())
                continue;
            juce::ValueTree node (kChecklistItemNode);
            node.setProperty (kIdProp, item.id.isNotEmpty() ? item.id : juce::Uuid().toString(), nullptr);
            node.setProperty (kChecklistTextProp, item.text, nullptr);
            node.setProperty (kChecklistCheckedProp, item.checked, nullptr);
            checklistTree.appendChild (node, nullptr);
        }
        root.appendChild (checklistTree, nullptr);
    }

    juce::ValueTree imagesTree (kImagesNode);
    for (const auto& img : images)
    {
        if (! img.isValid())
            continue;

        juce::ValueTree node (kImageNode);
        node.setProperty (kIdProp, img.id.isNotEmpty() ? img.id : juce::Uuid().toString(), nullptr);
        node.setProperty (kCaptionProp, img.caption, nullptr);
        node.setProperty (kWidthProp, img.width, nullptr);
        node.setProperty (kHeightProp, img.height, nullptr);
        node.setProperty (kAddedProp, img.addedEpochMs, nullptr);
        node.setProperty (kDataProp, juce::var (img.jpegData), nullptr);
        imagesTree.appendChild (node, nullptr);
    }
    root.appendChild (imagesTree, nullptr);

    juce::MemoryBlock output;
    juce::MemoryOutputStream stream (output, false);
    stream.write (kMagic, sizeof (kMagic));
    stream.writeInt (kFormatVersion);
    root.writeToStream (stream);
    stream.flush();

    return output;
}

bool NoteDocument::deserializeFromMemoryBlock (const void* data, int sizeInBytes, NoteDocument& outDoc)
{
    if (data == nullptr || sizeInBytes < static_cast<int> (sizeof (kMagic) + sizeof (int)))
        return false;

    juce::MemoryInputStream stream (data, static_cast<size_t> (sizeInBytes), false);

    char magic[4] = {};
    if (stream.read (magic, sizeof (magic)) != sizeof (magic))
        return false;

    if (std::memcmp (magic, kMagic, sizeof (kMagic)) != 0)
        return false;

    const int version = stream.readInt();
    if (version < 1 || version > kFormatVersion)
        return false;

    auto root = juce::ValueTree::readFromStream (stream);
    if (! root.isValid() || ! root.hasType (kRootId))
        return false;

    NoteDocument parsed;
    parsed.title = root.getProperty (kTitleProp, juce::String()).toString();
    parsed.notes = root.getProperty (kNotesProp, juce::String()).toString();
    parsed.compressionPreset = CompressionSettings::clampPreset (
        static_cast<int> (root.getProperty (kPresetProp, static_cast<int> (CompressionPreset::Balanced))));
    parsed.status = clampTrackStatus (
        static_cast<int> (root.getProperty (kStatusProp, static_cast<int> (TrackStatus::None))));

    auto tagsTree = root.getChildWithName (kTagsNode);
    if (tagsTree.isValid())
    {
        for (int i = 0; i < tagsTree.getNumChildren(); ++i)
        {
            auto node = tagsTree.getChild (i);
            if (node.hasType (kTagNode))
                parsed.addTag (node.getProperty (kTagValueProp, juce::String()).toString());
        }
    }

    auto checklistTree = root.getChildWithName (kChecklistNode);
    if (checklistTree.isValid())
    {
        for (int i = 0; i < checklistTree.getNumChildren(); ++i)
        {
            auto node = checklistTree.getChild (i);
            if (! node.hasType (kChecklistItemNode))
                continue;

            const auto text = node.getProperty (kChecklistTextProp, juce::String()).toString().trim();
            if (text.isEmpty())
                continue;

            ChecklistItem item;
            item.id = node.getProperty (kIdProp, juce::Uuid().toString()).toString();
            if (item.id.isEmpty())
                item.id = juce::Uuid().toString();
            item.text = text;
            item.checked = static_cast<bool> (node.getProperty (kChecklistCheckedProp, false));
            parsed.checklist.push_back (std::move (item));
        }
    }

    auto imagesTree = root.getChildWithName (kImagesNode);
    if (imagesTree.isValid())
    {
        const int count = imagesTree.getNumChildren();
        parsed.images.reserve (static_cast<size_t> (count));

        for (int i = 0; i < count; ++i)
        {
            auto node = imagesTree.getChild (i);
            if (! node.hasType (kImageNode))
                continue;

            const auto dataVar = node.getProperty (kDataProp);
            if (! dataVar.isBinaryData())
                continue;

            const auto* binaryBlock = dataVar.getBinaryData();
            if (binaryBlock == nullptr || binaryBlock->getSize() == 0)
                continue;

            NoteImage img;
            img.id = node.getProperty (kIdProp, juce::Uuid().toString()).toString();
            if (img.id.isEmpty())
                img.id = juce::Uuid().toString();
            img.caption = node.getProperty (kCaptionProp, juce::String()).toString();
            img.width = static_cast<int> (node.getProperty (kWidthProp, 0));
            img.height = static_cast<int> (node.getProperty (kHeightProp, 0));
            img.addedEpochMs = static_cast<juce::int64> (node.getProperty (kAddedProp, 0));
            img.jpegData = *binaryBlock;

            if (img.width <= 0 || img.height <= 0)
            {
                auto decoded = ImageCompressor::decodeFromMemory (img.jpegData);
                if (decoded.isValid())
                {
                    img.width = decoded.getWidth();
                    img.height = decoded.getHeight();
                }
            }

            if (img.isValid())
                parsed.images.push_back (std::move (img));
        }
    }

    outDoc = std::move (parsed);
    return true;
}

bool NoteDocument::saveToFile (const juce::File& targetFile) const
{
    auto block = serializeToMemoryBlock();
    return targetFile.replaceWithData (block.getData(), block.getSize());
}

bool NoteDocument::loadFromFile (const juce::File& sourceFile, NoteDocument& outDoc)
{
    if (! sourceFile.existsAsFile())
        return false;

    juce::MemoryBlock block;
    if (! sourceFile.loadFileAsData (block))
        return false;

    return deserializeFromMemoryBlock (block.getData(), static_cast<int> (block.getSize()), outDoc);
}

} // namespace tracknotes
