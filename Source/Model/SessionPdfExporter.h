#pragma once

#include "InstanceRegistry.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace tracknotes
{

enum class PdfContentMode : int
{
    NotesAndImages = 0,
    NotesOnly      = 1,
    ImagesOnly     = 2
};

struct PdfExportOptions
{
    PdfContentMode contentMode = PdfContentMode::NotesAndImages;
    juce::String sessionTitle;
};

class SessionPdfExporter
{
public:
    static bool exportToPdf (const juce::File& targetFile,
                             const std::vector<TrackSnapshot>& tracks,
                             const PdfExportOptions& options,
                             juce::String* outError = nullptr);

    static juce::MemoryBlock generatePdfBytes (const std::vector<TrackSnapshot>& tracks,
                                               const PdfExportOptions& options,
                                               juce::String* outError = nullptr);

    static juce::String getContentModeDisplayName (PdfContentMode mode);
};

} // namespace tracknotes
