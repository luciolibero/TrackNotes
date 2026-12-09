#include "SessionPdfExporter.h"
#include "Localization.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace tracknotes
{

namespace
{
    constexpr float kPageWidth  = 595.28f; // A4 width in pt
    constexpr float kPageHeight = 841.89f; // A4 height in pt
    constexpr float kMarginX    = 42.0f;
    constexpr float kMarginTop  = 42.0f;
    constexpr float kMarginBot  = 48.0f;
    constexpr float kContentW   = kPageWidth - 2.0f * kMarginX;

    std::string fmtNum (float v)
    {
        char buf[32];
        std::snprintf (buf, sizeof (buf), "%.2f", static_cast<double> (v));
        return buf;
    }

    // Converts UTF-8 juce::String to PDF WinAnsiEncoding bytes and escapes PDF string delimiters.
    std::string toPdfWinAnsiEscaped (const juce::String& text)
    {
        std::string out;
        out.reserve (text.getNumBytesAsUTF8() + 16);

        auto ptr = text.getCharPointer();
        while (! ptr.isEmpty())
        {
            const juce::juce_wchar cp = ptr.getAndAdvance();
            uint8_t b = '?';

            if (cp >= 0x20 && cp <= 0x7E)
                b = static_cast<uint8_t> (cp);
            else if (cp >= 0xA0 && cp <= 0xFF)
                b = static_cast<uint8_t> (cp);
            else if (cp == 0x20AC) b = 0x80; // Euro sign
            else if (cp == 0x2026) b = 0x85; // Ellipsis
            else if (cp == 0x2018) b = 0x91; // Left single quote
            else if (cp == 0x2019) b = 0x92; // Right single quote
            else if (cp == 0x201C) b = 0x93; // Left double quote
            else if (cp == 0x201D) b = 0x94; // Right double quote
            else if (cp == 0x2022) b = 0x95; // Bullet
            else if (cp == 0x2013) b = 0x96; // En dash
            else if (cp == 0x2014) b = 0x97; // Em dash
            else if (cp == '\t')   b = ' ';
            else if (cp < 0x20)    continue;

            if (b == '(' || b == ')' || b == '\\')
            {
                out.push_back ('\\');
                out.push_back (static_cast<char> (b));
            }
            else
            {
                out.push_back (static_cast<char> (b));
            }
        }

        return out;
    }

    // Conservative character-width estimate for Helvetica / Helvetica-Bold in points.
    float estimateCharWidth (juce::juce_wchar cp, float fontSize, bool bold) noexcept
    {
        float factor = bold ? 0.57f : 0.53f;
        switch (cp)
        {
            case ' ': case 'i': case 'l': case 'I': case '!': case '|':
            case '.': case ',': case ':': case ';': case '\'': case '`':
                factor = bold ? 0.30f : 0.28f;
                break;
            case 'f': case 'j': case 'r': case 't': case '(': case ')':
            case '[': case ']': case '-': case '/':
                factor = bold ? 0.36f : 0.34f;
                break;
            case 'm': case 'w': case 'M': case 'W': case '@': case '%':
            case 0x2014:
                factor = bold ? 0.86f : 0.82f;
                break;
            default:
                if (cp >= 'A' && cp <= 'Z')
                    factor = bold ? 0.70f : 0.66f;
                break;
        }
        return fontSize * factor;
    }

    float estimateStringWidth (const juce::String& s, float fontSize, bool bold) noexcept
    {
        float width = 0.0f;
        auto ptr = s.getCharPointer();
        while (! ptr.isEmpty())
            width += estimateCharWidth (ptr.getAndAdvance(), fontSize, bold);
        return width;
    }

    std::vector<juce::String> wrapParagraphs (const juce::String& text,
                                              float maxWidthPt,
                                              float fontSize,
                                              bool bold)
    {
        std::vector<juce::String> result;
        const auto normalized = text.replace ("\r\n", "\n").replace ("\r", "\n");
        const auto paragraphs = juce::StringArray::fromLines (normalized);

        for (const auto& para : paragraphs)
        {
            const auto trimmedRight = para.trimEnd();
            if (trimmedRight.isEmpty())
            {
                result.emplace_back();
                continue;
            }

            // Preserve leading indentation as spaces (tabs -> 4 spaces)
            const auto expanded = trimmedRight.replace ("\t", "    ");
            juce::String currentLine;
            float currentWidth = 0.0f;

            int idx = 0;
            const int len = expanded.length();

            while (idx < len)
            {
                // Extract next token (either a run of spaces or a word)
                const int start = idx;
                const bool isSpace = (expanded[idx] == ' ');
                while (idx < len && (expanded[idx] == ' ') == isSpace)
                    ++idx;

                auto token = expanded.substring (start, idx);
                const float tokenWidth = estimateStringWidth (token, fontSize, bold);

                if (currentLine.isEmpty())
                {
                    if (! isSpace || start == 0)
                    {
                        if (tokenWidth <= maxWidthPt)
                        {
                            currentLine = token;
                            currentWidth = tokenWidth;
                        }
                        else
                        {
                            // Hard-break very long unspaced token (e.g. long URL)
                            juce::String piece;
                            float pieceW = 0.0f;
                            auto p = token.getCharPointer();
                            while (! p.isEmpty())
                            {
                                const auto ch = p.getAndAdvance();
                                const float cw = estimateCharWidth (ch, fontSize, bold);
                                if (piece.isNotEmpty() && pieceW + cw > maxWidthPt)
                                {
                                    result.push_back (piece);
                                    piece.clear();
                                    pieceW = 0.0f;
                                }
                                piece << ch;
                                pieceW += cw;
                            }
                            currentLine = piece;
                            currentWidth = pieceW;
                        }
                    }
                }
                else if (currentWidth + tokenWidth <= maxWidthPt)
                {
                    currentLine << token;
                    currentWidth += tokenWidth;
                }
                else
                {
                    result.push_back (currentLine.trimEnd());
                    currentLine.clear();
                    currentWidth = 0.0f;

                    if (! isSpace)
                    {
                        if (tokenWidth <= maxWidthPt)
                        {
                            currentLine = token;
                            currentWidth = tokenWidth;
                        }
                        else
                        {
                            juce::String piece;
                            float pieceW = 0.0f;
                            auto p = token.getCharPointer();
                            while (! p.isEmpty())
                            {
                                const auto ch = p.getAndAdvance();
                                const float cw = estimateCharWidth (ch, fontSize, bold);
                                if (piece.isNotEmpty() && pieceW + cw > maxWidthPt)
                                {
                                    result.push_back (piece);
                                    piece.clear();
                                    pieceW = 0.0f;
                                }
                                piece << ch;
                                pieceW += cw;
                            }
                            currentLine = piece;
                            currentWidth = pieceW;
                        }
                    }
                }
            }

            if (currentLine.isNotEmpty())
                result.push_back (currentLine.trimEnd());
        }

        return result;
    }

    juce::String truncateToWidth (const juce::String& text, float maxWidthPt, float fontSize, bool bold)
    {
        if (estimateStringWidth (text, fontSize, bold) <= maxWidthPt)
            return text;

        const juce::String ellipsis = "...";
        const float ellipsisW = estimateStringWidth (ellipsis, fontSize, bold);
        juce::String out;
        float w = 0.0f;
        auto p = text.getCharPointer();
        while (! p.isEmpty())
        {
            const auto ch = p.getAndAdvance();
            const float cw = estimateCharWidth (ch, fontSize, bold);
            if (w + cw + ellipsisW > maxWidthPt)
                break;
            out << ch;
            w += cw;
        }
        return out.trimEnd() + ellipsis;
    }

    bool isValidJpegBytes (const juce::MemoryBlock& block) noexcept
    {
        if (block.getSize() < 4)
            return false;
        const auto* bytes = static_cast<const uint8_t*> (block.getData());
        return bytes[0] == 0xFF && bytes[1] == 0xD8;
    }

    struct EmbeddedImage
    {
        std::string resourceName; // e.g. "Im1"
        int width = 0;
        int height = 0;
        juce::MemoryBlock jpegData;
    };

    struct PageBuilder
    {
        std::string content;
        std::vector<size_t> usedImageIndices;

        void setFillRgb (float r, float g, float b)
        {
            content += fmtNum (r) + " " + fmtNum (g) + " " + fmtNum (b) + " rg\n";
        }

        void setStrokeRgb (float r, float g, float b)
        {
            content += fmtNum (r) + " " + fmtNum (g) + " " + fmtNum (b) + " RG\n";
        }

        void setLineWidth (float w)
        {
            content += fmtNum (w) + " w\n";
        }

        // Top-down coordinates (yTop = distance from top of page) converted to PDF bottom-up coords.
        void fillRect (float x, float yTop, float w, float h)
        {
            const float yBottom = kPageHeight - yTop - h;
            content += fmtNum (x) + " " + fmtNum (yBottom) + " " + fmtNum (w) + " " + fmtNum (h) + " re f\n";
        }

        void strokeRect (float x, float yTop, float w, float h)
        {
            const float yBottom = kPageHeight - yTop - h;
            content += fmtNum (x) + " " + fmtNum (yBottom) + " " + fmtNum (w) + " " + fmtNum (h) + " re S\n";
        }

        void drawHLine (float x1, float x2, float yTop)
        {
            const float y = kPageHeight - yTop;
            content += fmtNum (x1) + " " + fmtNum (y) + " m " + fmtNum (x2) + " " + fmtNum (y) + " l S\n";
        }

        void drawText (const char* fontName, float fontSize, float x, float yBaselineFromTop, const juce::String& text)
        {
            const float y = kPageHeight - yBaselineFromTop;
            content += "BT /" + std::string (fontName) + " " + fmtNum (fontSize) + " Tf "
                     + fmtNum (x) + " " + fmtNum (y) + " Td ("
                     + toPdfWinAnsiEscaped (text) + ") Tj ET\n";
        }

        void drawImage (size_t imageIndex, const std::string& resourceName, float x, float yTop, float w, float h)
        {
            if (std::find (usedImageIndices.begin(), usedImageIndices.end(), imageIndex) == usedImageIndices.end())
                usedImageIndices.push_back (imageIndex);

            const float yBottom = kPageHeight - yTop - h;
            content += "q "
                     + fmtNum (w) + " 0 0 " + fmtNum (h) + " "
                     + fmtNum (x) + " " + fmtNum (yBottom) + " cm "
                     + "/" + resourceName + " Do Q\n";
        }
    };
} // namespace

juce::String SessionPdfExporter::getContentModeDisplayName (PdfContentMode mode)
{
    switch (mode)
    {
        case PdfContentMode::NotesAndImages: return tr ("Note + Immagini", "Notes + Images");
        case PdfContentMode::NotesOnly:      return tr ("Solo Note",       "Notes Only");
        case PdfContentMode::ImagesOnly:     return tr ("Solo Immagini",   "Images Only");
    }
    return tr ("Note + Immagini", "Notes + Images");
}

bool SessionPdfExporter::exportToPdf (const juce::File& targetFile,
                                      const std::vector<TrackSnapshot>& tracks,
                                      const PdfExportOptions& options,
                                      juce::String* outError)
{
    auto pdfBytes = generatePdfBytes (tracks, options, outError);
    if (pdfBytes.getSize() == 0)
        return false;

    if (! targetFile.replaceWithData (pdfBytes.getData(), pdfBytes.getSize()))
    {
        if (outError != nullptr)
            *outError = tr ("Impossibile scrivere il file PDF: ", "Unable to write PDF file: ") + targetFile.getFileName();
        return false;
    }

    return true;
}

juce::MemoryBlock SessionPdfExporter::generatePdfBytes (const std::vector<TrackSnapshot>& tracks,
                                                        const PdfExportOptions& options,
                                                        juce::String* outError)
{
    if (tracks.empty())
    {
        if (outError != nullptr)
            *outError = "Nessuna traccia disponibile da esportare.";
        return {};
    }

    const bool includeNotes  = (options.contentMode != PdfContentMode::ImagesOnly);
    const bool includeImages = (options.contentMode != PdfContentMode::NotesOnly);

    size_t totalImagesCount = 0;
    for (const auto& t : tracks)
        totalImagesCount += t.document.images.size();

    std::vector<PageBuilder> pages;
    std::vector<EmbeddedImage> embeddedImages;

    auto startNewPage = [&] () -> float
    {
        pages.emplace_back();
        return kMarginTop;
    };

    float cursorY = startNewPage();

    auto ensureSpace = [&] (float requiredHeight)
    {
        if (cursorY + requiredHeight > kPageHeight - kMarginBot)
            cursorY = startNewPage();
    };

    // =========================================================================
    // Page 1 Cover / Session Header Banner
    // =========================================================================
    {
        auto& p = pages.back();
        const float bannerH = 66.0f;

        p.setFillRgb (0.10f, 0.12f, 0.16f);
        p.fillRect (kMarginX, cursorY, kContentW, bannerH);

        // Left electric-blue accent strip
        p.setFillRgb (0.31f, 0.55f, 1.0f);
        p.fillRect (kMarginX, cursorY, 5.0f, bannerH);

        // Compact TN badge
        p.setFillRgb (0.31f, 0.55f, 1.0f);
        p.fillRect (kMarginX + 16.0f, cursorY + 17.0f, 30.0f, 30.0f);
        p.setFillRgb (1.0f, 1.0f, 1.0f);
        p.drawText ("F2", 12.0f, kMarginX + 22.5f, cursorY + 36.0f, "TN");

        const auto heading = options.sessionTitle.trim().isNotEmpty()
                                 ? options.sessionTitle.trim()
                                 : "TRACKNOTES - SESSION RECALL SHEET";
        p.setFillRgb (0.95f, 0.96f, 0.98f);
        p.drawText ("F2", 14.5f, kMarginX + 56.0f, cursorY + 29.0f,
                    truncateToWidth (heading, kContentW - 72.0f, 14.5f, true));

        const auto nowStr = juce::Time::getCurrentTime().formatted ("%d/%m/%Y %H:%M");
        juce::String sub;
        sub << "TrackNotes by CQLab  " << juce::String::fromUTF8 ("\xc2\xb7") << "  " << nowStr
            << "  " << juce::String::fromUTF8 ("\xc2\xb7") << "  "
            << static_cast<int> (tracks.size())
            << (tracks.size() == 1 ? tr (" traccia", " track") : tr (" tracce", " tracks"))
            << "  " << juce::String::fromUTF8 ("\xc2\xb7") << "  "
            << static_cast<int> (totalImagesCount)
            << (totalImagesCount == 1 ? tr (" immagine", " image") : tr (" immagini", " images"))
            << "  " << juce::String::fromUTF8 ("\xc2\xb7") << "  "
            << getContentModeDisplayName (options.contentMode);

        p.setFillRgb (0.68f, 0.74f, 0.84f);
        p.drawText ("F1", 9.0f, kMarginX + 56.0f, cursorY + 48.0f,
                    truncateToWidth (sub, kContentW - 72.0f, 9.0f, false));

        cursorY += bannerH + 18.0f;
    }

    // =========================================================================
    // Render Each Track Section
    // =========================================================================
    for (size_t tIdx = 0; tIdx < tracks.size(); ++tIdx)
    {
        const auto& track = tracks[tIdx];
        const auto& doc = track.document;

        // Keep track header together with at least 48pt of body content
        ensureSpace (76.0f);

        // Track section header bar
        {
            auto& p = pages.back();
            const float headerH = 28.0f;

            p.setFillRgb (0.94f, 0.96f, 0.98f);
            p.fillRect (kMarginX, cursorY, kContentW, headerH);

            p.setStrokeRgb (0.83f, 0.87f, 0.92f);
            p.setLineWidth (0.6f);
            p.strokeRect (kMarginX, cursorY, kContentW, headerH);

            // Track color accent bar (DAW colour if provided, else TrackNotes blue)
            if (track.hasDawTrackColour)
            {
                p.setFillRgb (track.dawTrackColour.getFloatRed(),
                              track.dawTrackColour.getFloatGreen(),
                              track.dawTrackColour.getFloatBlue());
            }
            else
            {
                p.setFillRgb (0.24f, 0.49f, 0.94f);
            }
            p.fillRect (kMarginX, cursorY, 4.5f, headerH);

            // Right summary pill text + optional colored Status badge
            float rightUsedW = 10.0f;

            juce::String meta;
            if (doc.notes.trim().isNotEmpty())
                meta << tr ("Note", "Notes");
            if (! doc.checklist.empty())
            {
                if (meta.isNotEmpty())
                    meta << " " << juce::String::fromUTF8 ("\xc2\xb7") << " ";
                meta << doc.getCompletedChecklistCount() << "/" << static_cast<int> (doc.checklist.size()) << " chk";
            }
            if (! doc.images.empty())
            {
                if (meta.isNotEmpty())
                    meta << " " << juce::String::fromUTF8 ("\xc2\xb7") << " ";
                meta << static_cast<int> (doc.images.size())
                     << (doc.images.size() == 1 ? tr (" foto", " photo") : tr (" foto", " photos"));
            }
            if (meta.isEmpty())
                meta = tr ("Vuota", "Empty");

            const float metaW = estimateStringWidth (meta, 8.2f, false);
            p.setFillRgb (0.42f, 0.48f, 0.57f);
            p.drawText ("F1", 8.2f, kMarginX + kContentW - metaW - rightUsedW, cursorY + 17.5f, meta);
            rightUsedW += metaW + 10.0f;

            if (doc.status != TrackStatus::None)
            {
                const auto statusLabel = getTrackStatusDisplayName (doc.status);
                const float badgeTextW = estimateStringWidth (statusLabel, 7.8f, true);
                const float badgeW = badgeTextW + 12.0f;
                const float badgeH = 15.0f;
                const float badgeX = kMarginX + kContentW - rightUsedW - badgeW;
                const float badgeY = cursorY + (headerH - badgeH) * 0.5f;
                const auto statusCol = getTrackStatusColour (doc.status);

                p.setFillRgb (statusCol.getFloatRed(), statusCol.getFloatGreen(), statusCol.getFloatBlue());
                p.fillRect (badgeX, badgeY, badgeW, badgeH);
                p.setFillRgb (1.0f, 1.0f, 1.0f);
                p.drawText ("F2", 7.8f, badgeX + 6.0f, badgeY + 10.5f, statusLabel);
                rightUsedW += badgeW + 10.0f;
            }

            const juce::String trackBadge = "#" + juce::String (static_cast<int> (tIdx + 1));
            const juce::String titleText = trackBadge + "  " + track.getDisplayHeading();

            p.setFillRgb (0.10f, 0.13f, 0.19f);
            p.drawText ("F2", 11.5f, kMarginX + 12.0f, cursorY + 18.0f,
                        truncateToWidth (titleText, std::max (120.0f, kContentW - rightUsedW - 22.0f), 11.5f, true));

            cursorY += headerH + 9.0f;
        }

        bool renderedAnythingForTrack = false;

        // 0) Tags line (when notes are included)
        if (includeNotes && ! doc.tags.isEmpty())
        {
            renderedAnythingForTrack = true;
            ensureSpace (18.0f);
            juce::String tagLine;
            for (int ti = 0; ti < doc.tags.size(); ++ti)
            {
                if (ti > 0)
                    tagLine << "   ";
                tagLine << "#" << doc.tags[ti];
            }

            auto& p = pages.back();
            p.setFillRgb (0.24f, 0.45f, 0.85f);
            p.drawText ("F2", 8.4f, kMarginX + 8.0f, cursorY + 9.0f,
                        truncateToWidth (tagLine, kContentW - 16.0f, 8.4f, true));
            cursorY += 16.0f;
        }

        // 1) Text Notes
        if (includeNotes && doc.notes.trim().isNotEmpty())
        {
            renderedAnythingForTrack = true;
            const float fontSize = 9.8f;
            const float lineHeight = 14.2f;
            const float textX = kMarginX + 8.0f;
            const float textMaxW = kContentW - 16.0f;

            const auto lines = wrapParagraphs (doc.notes, textMaxW, fontSize, false);

            for (const auto& line : lines)
            {
                if (line.isEmpty())
                {
                    cursorY += lineHeight * 0.55f;
                    continue;
                }

                ensureSpace (lineHeight + 2.0f);
                auto& p = pages.back();
                p.setFillRgb (0.14f, 0.17f, 0.22f);
                p.drawText ("F1", fontSize, textX, cursorY + fontSize, line);
                cursorY += lineHeight;
            }

            cursorY += 8.0f;
        }

        // 1b) Recall Checklist (when notes are included)
        if (includeNotes && ! doc.checklist.empty())
        {
            renderedAnythingForTrack = true;
            ensureSpace (22.0f);
            {
                auto& p = pages.back();
                const juce::String chkHeader = "CHECKLIST ("
                    + juce::String (doc.getCompletedChecklistCount()) + "/"
                    + juce::String (static_cast<int> (doc.checklist.size())) + ")";
                p.setFillRgb (0.36f, 0.42f, 0.52f);
                p.drawText ("F2", 8.2f, kMarginX + 8.0f, cursorY + 9.0f, chkHeader);
                cursorY += 14.0f;
            }

            const float fontSize = 9.2f;
            const float lineHeight = 13.5f;
            for (const auto& item : doc.checklist)
            {
                ensureSpace (lineHeight + 2.0f);
                auto& p = pages.back();
                const juce::String prefix = item.checked ? "[x]  " : "[ ]  ";
                if (item.checked)
                    p.setFillRgb (0.20f, 0.56f, 0.36f);
                else
                    p.setFillRgb (0.16f, 0.19f, 0.25f);

                p.drawText ("F1", fontSize, kMarginX + 12.0f, cursorY + fontSize,
                            truncateToWidth (prefix + item.text, kContentW - 24.0f, fontSize, false));
                cursorY += lineHeight;
            }

            cursorY += 8.0f;
        }

        // 1c) Attached Audio Memos summary (when notes are included)
        if (includeNotes && ! doc.audioMemos.empty())
        {
            renderedAnythingForTrack = true;
            ensureSpace (22.0f);
            {
                auto& p = pages.back();
                const juce::String amHeader = "AUDIO MEMO (" + juce::String (static_cast<int> (doc.audioMemos.size())) + ")";
                p.setFillRgb (0.36f, 0.42f, 0.52f);
                p.drawText ("F2", 8.2f, kMarginX + 8.0f, cursorY + 9.0f, amHeader);
                cursorY += 14.0f;
            }

            const float fontSize = 9.0f;
            const float lineHeight = 13.0f;
            for (const auto& memo : doc.audioMemos)
            {
                ensureSpace (lineHeight + 2.0f);
                auto& p = pages.back();
                const int sec = std::max (0, juce::roundToInt (memo.durationSeconds));
                const juce::String dur = juce::String (sec / 60) + ":" + (sec % 60 < 10 ? "0" : "") + juce::String (sec % 60);
                const juce::String line = "- " + (memo.label.trim().isNotEmpty() ? memo.label.trim() : "Audio Memo")
                                        + " (" + dur + ", " + ImageCompressor::formatByteSize (memo.getByteSize()) + ")";
                p.setFillRgb (0.20f, 0.25f, 0.34f);
                p.drawText ("F1", fontSize, kMarginX + 12.0f, cursorY + fontSize,
                            truncateToWidth (line, kContentW - 24.0f, fontSize, false));
                cursorY += lineHeight;
            }

            cursorY += 8.0f;
        }

        // 2) Embedded Setting Images (direct JPEG /DCTDecode)
        if (includeImages && ! doc.images.empty())
        {
            std::vector<const NoteImage*> validImages;
            validImages.reserve (doc.images.size());
            for (const auto& img : doc.images)
                if (img.isValid() && isValidJpegBytes (img.jpegData))
                    validImages.push_back (&img);

            if (! validImages.empty())
            {
                renderedAnythingForTrack = true;

                const bool singleImage = (validImages.size() == 1);
                const int cols = singleImage ? 1 : 2;
                const float colGap = 12.0f;
                const float cardW = singleImage
                                        ? std::min (kContentW, 380.0f)
                                        : (kContentW - colGap) * 0.5f;
                const float maxImgH = singleImage ? 235.0f : 168.0f;
                const float captionAreaH = 26.0f;
                const float cardPad = 6.0f;

                for (size_t i = 0; i < validImages.size(); i += static_cast<size_t> (cols))
                {
                    const size_t rowEnd = std::min (validImages.size(), i + static_cast<size_t> (cols));

                    // Compute uniform row card height based on tallest image in this row
                    float rowImgAreaH = 80.0f;
                    for (size_t j = i; j < rowEnd; ++j)
                    {
                        const auto* img = validImages[j];
                        const float availW = cardW - 2.0f * cardPad;
                        const float aspect = static_cast<float> (img->height) / static_cast<float> (std::max (1, img->width));
                        const float scaledH = std::min (maxImgH, availW * aspect);
                        rowImgAreaH = std::max (rowImgAreaH, scaledH);
                    }

                    const float rowCardH = cardPad + rowImgAreaH + captionAreaH;
                    ensureSpace (rowCardH + 10.0f);

                    auto& p = pages.back();

                    for (size_t j = i; j < rowEnd; ++j)
                    {
                        const auto* img = validImages[j];
                        const int col = static_cast<int> (j - i);
                        const float cardX = singleImage
                                                ? (kMarginX + (kContentW - cardW) * 0.5f)
                                                : (kMarginX + static_cast<float> (col) * (cardW + colGap));

                        // Register image XObject (composite vector annotations on the fly when present)
                        const size_t imgIndex = embeddedImages.size();
                        EmbeddedImage emb;
                        emb.resourceName = "Im" + std::to_string (imgIndex + 1);
                        emb.width = img->width;
                        emb.height = img->height;
                        emb.jpegData = img->annotations.empty()
                                           ? img->jpegData
                                           : PhotoAnnotationRenderer::renderAnnotatedJpeg (img->jpegData, img->annotations, 0.86f);
                        embeddedImages.push_back (std::move (emb));

                        // Card frame
                        p.setFillRgb (0.98f, 0.985f, 0.995f);
                        p.fillRect (cardX, cursorY, cardW, rowCardH);
                        p.setStrokeRgb (0.84f, 0.87f, 0.92f);
                        p.setLineWidth (0.6f);
                        p.strokeRect (cardX, cursorY, cardW, rowCardH);

                        // Fit image preserving exact aspect ratio inside (cardW - 2*pad) x rowImgAreaH
                        const float boxW = cardW - 2.0f * cardPad;
                        const float boxH = rowImgAreaH;
                        const float scale = std::min (boxW / static_cast<float> (img->width),
                                                      boxH / static_cast<float> (img->height));
                        const float drawW = static_cast<float> (img->width) * scale;
                        const float drawH = static_cast<float> (img->height) * scale;
                        const float drawX = cardX + cardPad + (boxW - drawW) * 0.5f;
                        const float drawY = cursorY + cardPad + (boxH - drawH) * 0.5f;

                        // Subtle dark backdrop behind image
                        p.setFillRgb (0.10f, 0.12f, 0.15f);
                        p.fillRect (cardX + cardPad, cursorY + cardPad, boxW, boxH);

                        p.drawImage (imgIndex, embeddedImages[imgIndex].resourceName, drawX, drawY, drawW, drawH);

                        // Caption & dimensions
                        const auto caption = img->caption.trim().isNotEmpty() ? img->caption.trim() : "Settaggio";
                        const auto dims = juce::String (img->width) + "x" + juce::String (img->height);
                        const float dimsW = estimateStringWidth (dims, 7.5f, false);
                        const float captionY = cursorY + cardPad + boxH + 15.0f;

                        p.setFillRgb (0.14f, 0.17f, 0.22f);
                        p.drawText ("F2", 8.5f, cardX + cardPad + 2.0f, captionY,
                                    truncateToWidth (caption, boxW - dimsW - 10.0f, 8.5f, true));

                        p.setFillRgb (0.45f, 0.50f, 0.58f);
                        p.drawText ("F1", 7.5f, cardX + cardW - cardPad - dimsW - 2.0f, captionY, dims);
                    }

                    cursorY += rowCardH + 10.0f;
                }
            }
        }

        if (! renderedAnythingForTrack)
        {
            ensureSpace (22.0f);
            auto& p = pages.back();
            p.setFillRgb (0.50f, 0.55f, 0.62f);
            juce::String emptyMsg = tr ("(Nessun contenuto per questa traccia)", "(No content for this track)");
            if (options.contentMode == PdfContentMode::NotesOnly)
                emptyMsg = tr ("(Nessuna nota testuale per questa traccia)", "(No text notes for this track)");
            else if (options.contentMode == PdfContentMode::ImagesOnly)
                emptyMsg = tr ("(Nessuna immagine allegata per questa traccia)", "(No attached images for this track)");
            p.drawText ("F3", 9.0f, kMarginX + 8.0f, cursorY + 10.0f, emptyMsg);
            cursorY += 20.0f;
        }

        cursorY += 10.0f;
    }

    // =========================================================================
    // Stamp Footers on Every Page
    // =========================================================================
    const int totalPages = static_cast<int> (pages.size());
    for (int i = 0; i < totalPages; ++i)
    {
        auto& p = pages[static_cast<size_t> (i)];
        const float footerLineY = kPageHeight - 34.0f;
        const float footerTextY = kPageHeight - 20.0f;

        p.setStrokeRgb (0.85f, 0.88f, 0.92f);
        p.setLineWidth (0.5f);
        p.drawHLine (kMarginX, kPageWidth - kMarginX, footerLineY);

        p.setFillRgb (0.46f, 0.51f, 0.60f);
        p.drawText ("F1", 8.0f, kMarginX, footerTextY,
                    juce::String::fromUTF8 ("TrackNotes by CQLab  \xc2\xb7  ko-fi.com/lucio54341"));

        const juce::String pageNum = tr ("Pagina ", "Page ") + juce::String (i + 1) + " / " + juce::String (totalPages);
        const float numW = estimateStringWidth (pageNum, 8.0f, false);
        p.drawText ("F1", 8.0f, kPageWidth - kMarginX - numW, footerTextY, pageNum);
    }

    // =========================================================================
    // Assemble Standard PDF 1.4 Document with Exact XRef Table
    // =========================================================================
    // Object numbering:
    //   1: Catalog
    //   2: Pages
    //   3: Font F1 (Helvetica / WinAnsiEncoding)
    //   4: Font F2 (Helvetica-Bold / WinAnsiEncoding)
    //   5: Font F3 (Helvetica-Oblique / WinAnsiEncoding)
    //   6 .. 6 + numImages - 1: Image XObjects
    //   next: pairs of (Page object, Page content stream object)
    const int firstImageObj = 6;
    const int firstPageObj  = firstImageObj + static_cast<int> (embeddedImages.size());

    juce::MemoryBlock pdfData;
    juce::MemoryOutputStream out (pdfData, false);

    // Header with binary marker comment (PDF 1.4 standard)
    out.writeText ("%PDF-1.4\n", false, false, nullptr);
    const uint8_t binComment[6] = { '%', 0xE2, 0xE3, 0xCF, 0xD3, '\n' };
    out.write (binComment, sizeof (binComment));

    std::vector<size_t> objOffsets;
    objOffsets.push_back (0); // Object 0 (free)

    auto beginObj = [&] (int objNum)
    {
        if (static_cast<size_t> (objNum) >= objOffsets.size())
            objOffsets.resize (static_cast<size_t> (objNum) + 1, 0);
        objOffsets[static_cast<size_t> (objNum)] = static_cast<size_t> (out.getDataSize());
        out.writeText (juce::String (objNum) + " 0 obj\n", false, false, nullptr);
    };

    auto endObj = [&] ()
    {
        out.writeText ("endobj\n", false, false, nullptr);
    };

    // 1: Catalog
    beginObj (1);
    out.writeText ("<< /Type /Catalog /Pages 2 0 R >>\n", false, false, nullptr);
    endObj();

    // 2: Pages
    beginObj (2);
    {
        std::string kids;
        for (int i = 0; i < totalPages; ++i)
            kids += std::to_string (firstPageObj + i * 2) + " 0 R ";

        out.writeText ("<< /Type /Pages /Kids [ " + juce::String (kids)
                       + "] /Count " + juce::String (totalPages) + " >>\n",
                       false, false, nullptr);
    }
    endObj();

    // 3..5: Built-in Type1 Fonts with WinAnsiEncoding (full Italian accents)
    beginObj (3);
    out.writeText ("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>\n",
                   false, false, nullptr);
    endObj();

    beginObj (4);
    out.writeText ("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>\n",
                   false, false, nullptr);
    endObj();

    beginObj (5);
    out.writeText ("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Oblique /Encoding /WinAnsiEncoding >>\n",
                   false, false, nullptr);
    endObj();

    // Image XObjects (native JPEG /DCTDecode)
    for (size_t i = 0; i < embeddedImages.size(); ++i)
    {
        const auto& img = embeddedImages[i];
        beginObj (firstImageObj + static_cast<int> (i));
        juce::String dict;
        dict << "<< /Type /XObject /Subtype /Image"
             << " /Width " << img.width
             << " /Height " << img.height
             << " /ColorSpace /DeviceRGB"
             << " /BitsPerComponent 8"
             << " /Filter /DCTDecode"
             << " /Length " << static_cast<juce::int64> (img.jpegData.getSize())
             << " >>\nstream\n";
        out.writeText (dict, false, false, nullptr);
        out.write (img.jpegData.getData(), img.jpegData.getSize());
        out.writeText ("\nendstream\n", false, false, nullptr);
        endObj();
    }

    // Page & Content Stream Objects
    for (int i = 0; i < totalPages; ++i)
    {
        const auto& page = pages[static_cast<size_t> (i)];
        const int pageObjNum = firstPageObj + i * 2;
        const int contentObjNum = pageObjNum + 1;

        std::string xobjDict;
        if (! page.usedImageIndices.empty())
        {
            xobjDict = " /XObject << ";
            for (size_t imgIdx : page.usedImageIndices)
            {
                xobjDict += "/" + embeddedImages[imgIdx].resourceName + " "
                          + std::to_string (firstImageObj + static_cast<int> (imgIdx)) + " 0 R ";
            }
            xobjDict += ">>";
        }

        beginObj (pageObjNum);
        juce::String pageDict;
        pageDict << "<< /Type /Page /Parent 2 0 R"
                 << " /MediaBox [ 0 0 " << fmtNum (kPageWidth) << " " << fmtNum (kPageHeight) << " ]"
                 << " /Resources << /Font << /F1 3 0 R /F2 4 0 R /F3 5 0 R >>"
                 << juce::String (xobjDict) << " >>"
                 << " /Contents " << contentObjNum << " 0 R >>\n";
        out.writeText (pageDict, false, false, nullptr);
        endObj();

        beginObj (contentObjNum);
        juce::String streamHeader;
        streamHeader << "<< /Length " << static_cast<juce::int64> (page.content.size()) << " >>\nstream\n";
        out.writeText (streamHeader, false, false, nullptr);
        out.write (page.content.data(), page.content.size());
        out.writeText ("\nendstream\n", false, false, nullptr);
        endObj();
    }

    // Cross-reference table
    const size_t xrefOffset = static_cast<size_t> (out.getDataSize());
    const int totalObjects = static_cast<int> (objOffsets.size());

    out.writeText ("xref\n0 " + juce::String (totalObjects) + "\n", false, false, nullptr);
    out.writeText ("0000000000 65535 f \n", false, false, nullptr);

    for (int i = 1; i < totalObjects; ++i)
    {
        char entry[32];
        std::snprintf (entry, sizeof (entry), "%010zu 00000 n \n", objOffsets[static_cast<size_t> (i)]);
        out.writeText (entry, false, false, nullptr);
    }

    // Trailer
    juce::String trailer;
    trailer << "trailer\n<< /Size " << totalObjects
            << " /Root 1 0 R >>\nstartxref\n"
            << static_cast<juce::int64> (xrefOffset)
            << "\n%%EOF\n";
    out.writeText (trailer, false, false, nullptr);
    out.flush();

    return pdfData;
}

} // namespace tracknotes
