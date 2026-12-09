#include "ImageCompressor.h"

#include <algorithm>
#include <cmath>

namespace tracknotes
{

CompressionSettings CompressionSettings::fromPreset (CompressionPreset preset) noexcept
{
    switch (preset)
    {
        case CompressionPreset::Compact:  return { 1024, 0.68f };
        case CompressionPreset::Balanced: return { 1600, 0.78f };
        case CompressionPreset::High:     return { 2400, 0.88f };
    }

    return { 1600, 0.78f };
}

juce::String CompressionSettings::getPresetDisplayName (CompressionPreset preset)
{
    switch (preset)
    {
        case CompressionPreset::Compact:  return "Compatto (1024px)";
        case CompressionPreset::Balanced: return "Bilanciato (1600px)";
        case CompressionPreset::High:     return "Alta (2400px)";
    }

    return "Bilanciato (1600px)";
}

CompressionPreset CompressionSettings::clampPreset (int rawValue) noexcept
{
    if (rawValue <= static_cast<int> (CompressionPreset::Compact))
        return CompressionPreset::Compact;
    if (rawValue >= static_cast<int> (CompressionPreset::High))
        return CompressionPreset::High;
    return CompressionPreset::Balanced;
}

CompressedImageResult ImageCompressor::compressFromFile (const juce::File& file,
                                                         CompressionPreset preset)
{
    CompressedImageResult result;

    if (! file.existsAsFile())
    {
        result.errorMessage = "File non trovato: " + file.getFileName();
        return result;
    }

    const auto fileSize = static_cast<size_t> (std::max<juce::int64> (0, file.getSize()));

    juce::MemoryBlock rawBytes;
    if (! file.loadFileAsData (rawBytes) || rawBytes.getSize() == 0)
    {
        result.errorMessage = "Impossibile leggere il file: " + file.getFileName();
        return result;
    }

    auto image = juce::ImageFileFormat::loadFrom (rawBytes.getData(), rawBytes.getSize());
    if (! image.isValid())
    {
        result.errorMessage = "Formato immagine non supportato: " + file.getFileName();
        return result;
    }

    const int exifOrientation = parseJpegExifOrientation (rawBytes.getData(), rawBytes.getSize());
    if (exifOrientation != 1)
        image = applyExifOrientation (image, exifOrientation);

    return compressImage (image, preset, fileSize);
}

CompressedImageResult ImageCompressor::compressFromMemory (const void* data,
                                                           size_t sizeBytes,
                                                           CompressionPreset preset)
{
    CompressedImageResult result;
    if (data == nullptr || sizeBytes == 0)
    {
        result.errorMessage = "Dati immagine vuoti.";
        return result;
    }

    auto image = juce::ImageFileFormat::loadFrom (data, sizeBytes);
    if (! image.isValid())
    {
        result.errorMessage = "Formato immagine non supportato.";
        return result;
    }

    const int exifOrientation = parseJpegExifOrientation (data, sizeBytes);
    if (exifOrientation != 1)
        image = applyExifOrientation (image, exifOrientation);

    return compressImage (image, preset, sizeBytes);
}

CompressedImageResult ImageCompressor::compressImage (const juce::Image& sourceImage,
                                                      CompressionPreset preset,
                                                      size_t originalBytes)
{
    CompressedImageResult result;

    if (! sourceImage.isValid() || sourceImage.getWidth() <= 0 || sourceImage.getHeight() <= 0)
    {
        result.errorMessage = "Immagine non valida.";
        return result;
    }

    const auto settings = CompressionSettings::fromPreset (preset);
    const int origW = sourceImage.getWidth();
    const int origH = sourceImage.getHeight();
    const int longestSide = std::max (origW, origH);

    int targetW = origW;
    int targetH = origH;

    if (longestSide > settings.maxDimension)
    {
        const double scale = static_cast<double> (settings.maxDimension) / static_cast<double> (longestSide);
        targetW = std::max (1, static_cast<int> (std::lround (origW * scale)));
        targetH = std::max (1, static_cast<int> (std::lround (origH * scale)));
    }

    // Flatten onto an opaque dark slate background so PNGs with transparency encode cleanly to JPEG.
    juce::Image flattened (juce::Image::RGB, targetW, targetH, false);
    {
        juce::Graphics g (flattened);
        g.fillAll (juce::Colour (0xff1a1d24));
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (sourceImage,
                     0, 0, targetW, targetH,
                     0, 0, origW, origH);
    }

    juce::JPEGImageFormat jpegFormat;
    jpegFormat.setQuality (settings.jpegQuality);

    juce::MemoryBlock outputBlock;
    {
        juce::MemoryOutputStream stream (outputBlock, false);
        if (! jpegFormat.writeImageToStream (flattened, stream))
        {
            result.errorMessage = "Errore durante la compressione JPEG.";
            return result;
        }
    }

    result.success = true;
    result.jpegData = std::move (outputBlock);
    result.width = targetW;
    result.height = targetH;
    result.originalWidth = origW;
    result.originalHeight = origH;
    result.originalBytes = originalBytes;
    return result;
}

CompressedImageResult ImageCompressor::recompressFromMemory (const juce::MemoryBlock& encodedBytes,
                                                             CompressionPreset preset)
{
    CompressedImageResult result;
    if (encodedBytes.getSize() == 0)
    {
        result.errorMessage = "Dati immagine vuoti.";
        return result;
    }

    auto decoded = decodeFromMemory (encodedBytes);
    if (! decoded.isValid())
    {
        result.errorMessage = "Impossibile decodificare l'immagine esistente.";
        return result;
    }

    return compressImage (decoded, preset, encodedBytes.getSize());
}

CompressedImageResult ImageCompressor::rotateFromMemory90CW (const juce::MemoryBlock& encodedBytes,
                                                             CompressionPreset preset)
{
    CompressedImageResult result;
    if (encodedBytes.getSize() == 0)
    {
        result.errorMessage = "Dati immagine vuoti.";
        return result;
    }

    auto decoded = decodeFromMemory (encodedBytes);
    if (! decoded.isValid())
    {
        result.errorMessage = "Impossibile decodificare l'immagine esistente.";
        return result;
    }

    auto rotated = applyExifOrientation (decoded, 6); // 90 deg clockwise
    return compressImage (rotated, preset, encodedBytes.getSize());
}

int ImageCompressor::parseJpegExifOrientation (const void* data, size_t sizeBytes) noexcept
{
    if (data == nullptr || sizeBytes < 12)
        return 1;

    const auto* bytes = static_cast<const uint8_t*> (data);
    // Check JPEG SOI marker (0xFF 0xD8)
    if (bytes[0] != 0xFF || bytes[1] != 0xD8)
        return 1;

    auto readU16 = [] (const uint8_t* p, bool littleEndian) noexcept -> uint16_t
    {
        return littleEndian
                   ? static_cast<uint16_t> (p[0] | (static_cast<uint16_t> (p[1]) << 8))
                   : static_cast<uint16_t> ((static_cast<uint16_t> (p[0]) << 8) | p[1]);
    };

    auto readU32 = [] (const uint8_t* p, bool littleEndian) noexcept -> uint32_t
    {
        return littleEndian
                   ? (static_cast<uint32_t> (p[0])
                      | (static_cast<uint32_t> (p[1]) << 8)
                      | (static_cast<uint32_t> (p[2]) << 16)
                      | (static_cast<uint32_t> (p[3]) << 24))
                   : ((static_cast<uint32_t> (p[0]) << 24)
                      | (static_cast<uint32_t> (p[1]) << 16)
                      | (static_cast<uint32_t> (p[2]) << 8)
                      | static_cast<uint32_t> (p[3]));
    };

    size_t pos = 2;
    while (pos + 4 <= sizeBytes)
    {
        if (bytes[pos] != 0xFF)
            break;

        const uint8_t marker = bytes[pos + 1];
        if (marker == 0xDA || marker == 0xD9) // SOS or EOI
            break;

        const uint16_t segLen = readU16 (bytes + pos + 2, false);
        if (segLen < 2 || pos + 2 + segLen > sizeBytes)
            break;

        if (marker == 0xE1 && segLen >= 16) // APP1
        {
            const uint8_t* seg = bytes + pos + 4;
            const size_t segDataLen = static_cast<size_t> (segLen - 2);
            if (segDataLen >= 14
                && seg[0] == 'E' && seg[1] == 'x' && seg[2] == 'i' && seg[3] == 'f'
                && seg[4] == 0 && seg[5] == 0)
            {
                const uint8_t* tiff = seg + 6;
                const size_t tiffLen = segDataLen - 6;
                if (tiffLen < 8)
                    return 1;

                const bool le = (tiff[0] == 'I' && tiff[1] == 'I');
                const bool be = (tiff[0] == 'M' && tiff[1] == 'M');
                if (! le && ! be)
                    return 1;

                if (readU16 (tiff + 2, le) != 42)
                    return 1;

                const uint32_t ifdOffset = readU32 (tiff + 4, le);
                if (ifdOffset + 2 > tiffLen)
                    return 1;

                const uint16_t numEntries = readU16 (tiff + ifdOffset, le);
                size_t entryPos = static_cast<size_t> (ifdOffset) + 2;

                for (uint16_t i = 0; i < numEntries && entryPos + 12 <= tiffLen; ++i, entryPos += 12)
                {
                    const uint16_t tag = readU16 (tiff + entryPos, le);
                    if (tag == 0x0112) // Orientation
                    {
                        const int val = static_cast<int> (readU16 (tiff + entryPos + 8, le));
                        if (val >= 1 && val <= 8)
                            return val;
                        return 1;
                    }
                }
            }
        }

        pos += 2 + static_cast<size_t> (segLen);
    }

    return 1;
}

juce::Image ImageCompressor::applyExifOrientation (const juce::Image& image, int orientation)
{
    if (! image.isValid() || orientation <= 1 || orientation > 8)
        return image;

    const int w = image.getWidth();
    const int h = image.getHeight();
    const bool swapDims = (orientation == 5 || orientation == 6 || orientation == 7 || orientation == 8);
    const int outW = swapDims ? h : w;
    const int outH = swapDims ? w : h;

    juce::Image result (image.getFormat(), outW, outH, false);
    juce::Graphics g (result);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

    juce::AffineTransform t;
    switch (orientation)
    {
        case 2: // Flip horizontal
            t = juce::AffineTransform::scale (-1.0f, 1.0f).translated (static_cast<float> (w), 0.0f);
            break;
        case 3: // Rotate 180
            t = juce::AffineTransform::rotation (juce::MathConstants<float>::pi)
                    .translated (static_cast<float> (w), static_cast<float> (h));
            break;
        case 4: // Flip vertical
            t = juce::AffineTransform::scale (1.0f, -1.0f).translated (0.0f, static_cast<float> (h));
            break;
        case 5: // Transpose (rotate 90 CW + flip horizontal)
            t = juce::AffineTransform::scale (1.0f, -1.0f)
                    .rotated (juce::MathConstants<float>::halfPi);
            break;
        case 6: // Rotate 90 CW
            t = juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi)
                    .translated (static_cast<float> (h), 0.0f);
            break;
        case 7: // Transverse (rotate 90 CCW + flip horizontal)
            t = juce::AffineTransform::scale (1.0f, -1.0f)
                    .rotated (-juce::MathConstants<float>::halfPi)
                    .translated (static_cast<float> (h), static_cast<float> (w));
            break;
        case 8: // Rotate 90 CCW
            t = juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi)
                    .translated (0.0f, static_cast<float> (w));
            break;
        default:
            return image;
    }

    g.drawImageTransformed (image, t);
    return result;
}

juce::Image ImageCompressor::decodeFromMemory (const juce::MemoryBlock& encodedBytes)
{
    if (encodedBytes.getSize() == 0)
        return {};

    return juce::ImageFileFormat::loadFrom (encodedBytes.getData(), encodedBytes.getSize());
}

juce::String ImageCompressor::formatByteSize (size_t bytes)
{
    if (bytes < 1024)
        return juce::String (static_cast<juce::uint64> (bytes)) + " B";

    const double kb = static_cast<double> (bytes) / 1024.0;
    if (kb < 1024.0)
    {
        if (kb < 10.0)
            return juce::String (kb, 1) + " KB";
        return juce::String (juce::roundToInt (kb)) + " KB";
    }

    const double mb = kb / 1024.0;
    return juce::String (mb, 2) + " MB";
}

} // namespace tracknotes
