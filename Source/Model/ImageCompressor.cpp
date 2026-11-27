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
    auto image = juce::ImageFileFormat::loadFrom (file);

    if (! image.isValid())
    {
        result.errorMessage = "Formato immagine non supportato: " + file.getFileName();
        return result;
    }

    return compressImage (image, preset, fileSize);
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
