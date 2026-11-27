#include "NoteDocument.h"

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
    size_t total = 64;
    total += title.getNumBytesAsUTF8();
    total += notes.getNumBytesAsUTF8();
    for (const auto& img : images)
        total += 64 + img.caption.getNumBytesAsUTF8() + img.getByteSize();
    return total;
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
