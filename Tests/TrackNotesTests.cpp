#include "Model/AudioMemoCodec.h"
#include "Model/ImageCompressor.h"
#include "Model/InstanceRegistry.h"
#include "Model/Localization.h"
#include "Model/NoteDocument.h"
#include "Model/QrCodeGenerator.h"
#include "Model/SessionPdfExporter.h"
#include "Model/StudioTemplates.h"
#include "Model/WifiUploadServer.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>

#include <cmath>
#include <iostream>

namespace
{

juce::Image createSyntheticPhoto (int width, int height)
{
    juce::Image img (juce::Image::ARGB, width, height, true);
    juce::Graphics g (img);

    juce::ColourGradient grad (juce::Colour (0xff202634), 0.0f, 0.0f,
                               juce::Colour (0xff4f8cff), static_cast<float> (width), static_cast<float> (height), false);
    g.setGradientFill (grad);
    g.fillAll();

    // Draw simulated hardware knobs & panel lines
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    for (int i = 0; i < 6; ++i)
    {
        const float cx = static_cast<float> (width) * (0.15f + static_cast<float> (i) * 0.14f);
        const float cy = static_cast<float> (height) * 0.5f;
        const float r = static_cast<float> (std::min (width, height)) * 0.08f;
        g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 4.0f);
        g.drawLine (cx, cy, cx + r * 0.6f, cy - r * 0.6f, 3.0f);
    }

    return img;
}

class TrackNotesUnitTests final : public juce::UnitTest
{
public:
    TrackNotesUnitTests() : juce::UnitTest ("TrackNotes Core Tests", "TrackNotes") {}

    void runTest() override
    {
        testImageCompressionAndResizing();
        testDawStateRoundTrip();
        testCorruptStateResilience();
        testExportImportReplaceAndMerge();
        testExifOrientationAndManualRotation();
        testInstanceRegistryAndSessionPdfExport();
        testTemplatesStatusTagsChecklistAndLiveSessionEdit();
        testPhotoAnnotationsRotationAndPdfRendering();
        testAudioMemoCodecDawRecordPlaybackAndRoundTrip();
        testQrCodeGeneratorAndWifiUploadServer();
        testLocalizationItEnSwitching();
        testAudioPassThroughAndLayouts();
        testEditorInstantiationAndSnapshot();
    }

private:
    void testImageCompressionAndResizing()
    {
        beginTest ("Image compression and resizing presets");

        auto bigPhoto = createSyntheticPhoto (3200, 2400);

        // Save as PNG to measure realistic uncompressed/lossless file size
        auto tempPng = juce::File::createTempFile ("_tracknotes_test.png");
        {
            juce::FileOutputStream out (tempPng);
            juce::PNGImageFormat png;
            expect (png.writeImageToStream (bigPhoto, out));
        }

        const auto compact  = tracknotes::ImageCompressor::compressFromFile (tempPng, tracknotes::CompressionPreset::Compact);
        const auto balanced = tracknotes::ImageCompressor::compressFromFile (tempPng, tracknotes::CompressionPreset::Balanced);
        const auto high     = tracknotes::ImageCompressor::compressFromFile (tempPng, tracknotes::CompressionPreset::High);

        expect (compact.success);
        expect (balanced.success);
        expect (high.success);

        expectEquals (compact.width, 1024);
        expectEquals (compact.height, 768);
        expectEquals (balanced.width, 1600);
        expectEquals (balanced.height, 1200);
        expectEquals (high.width, 2400);
        expectEquals (high.height, 1800);

        expect (compact.jpegData.getSize() < balanced.jpegData.getSize());
        expect (balanced.jpegData.getSize() < high.jpegData.getSize());

        auto decoded = tracknotes::ImageCompressor::decodeFromMemory (balanced.jpegData);
        expect (decoded.isValid());
        expectEquals (decoded.getWidth(), 1600);
        expectEquals (decoded.getHeight(), 1200);

        // Recompress High -> Compact
        auto recompressed = tracknotes::ImageCompressor::recompressFromMemory (high.jpegData,
                                                                               tracknotes::CompressionPreset::Compact);
        expect (recompressed.success);
        expectEquals (recompressed.width, 1024);
        expectEquals (recompressed.height, 768);
        expect (recompressed.jpegData.getSize() < high.jpegData.getSize());

        tempPng.deleteFile();
    }

    void testDawStateRoundTrip()
    {
        beginTest ("DAW getStateInformation / setStateInformation round-trip");

        auto imgFile = juce::File::createTempFile ("_tracknotes_amp.png");
        {
            juce::FileOutputStream out (imgFile);
            juce::PNGImageFormat png;
            expect (png.writeImageToStream (createSyntheticPhoto (2000, 1000), out));
        }

        TrackNotesAudioProcessor sourceProc;
        sourceProc.setTitle ("Chitarra Ritmica - Marshall JCM800", false);
        sourceProc.setNotes ("Mic: SM57 a 3cm dal cono\nPreamp: Neve 1073 (+35 dB)\nTonalita': Mi minore, piu' brillante sul ritornello!", false);
        sourceProc.setCompressionPreset (tracknotes::CompressionPreset::Balanced);

        juce::String imgId;
        auto addRes = sourceProc.addImageFromFile (imgFile, &imgId);
        expect (addRes.success);
        expect (imgId.isNotEmpty());
        expect (sourceProc.updateImageCaption (imgId, "Pannello frontale JCM800"));

        // Simulate DAW saving project state
        juce::MemoryBlock dawStateChunk;
        sourceProc.getStateInformation (dawStateChunk);
        expect (dawStateChunk.getSize() > 100);

        // Simulate reopening project in a brand new plugin instance
        TrackNotesAudioProcessor restoredProc;
        restoredProc.setStateInformation (dawStateChunk.getData(), static_cast<int> (dawStateChunk.getSize()));

        const auto restoredDoc = restoredProc.getDocumentCopy();
        expectEquals (restoredDoc.title, juce::String ("Chitarra Ritmica - Marshall JCM800"));
        expect (restoredDoc.notes.contains ("Neve 1073"));
        expect (restoredDoc.notes.contains ("Tonalita': Mi minore, piu' brillante"));
        expect (restoredDoc.compressionPreset == tracknotes::CompressionPreset::Balanced);
        expectEquals (static_cast<int> (restoredDoc.images.size()), 1);

        if (! restoredDoc.images.empty())
        {
            expectEquals (restoredDoc.images[0].caption, juce::String ("Pannello frontale JCM800"));
            expectEquals (restoredDoc.images[0].width, 1600);
            expectEquals (restoredDoc.images[0].height, 800);
            expect (restoredDoc.images[0].jpegData == addRes.jpegData);
        }

        imgFile.deleteFile();
    }

    void testCorruptStateResilience()
    {
        beginTest ("Corrupt and empty DAW state resilience");

        tracknotes::NoteDocument doc;
        expect (! tracknotes::NoteDocument::deserializeFromMemoryBlock (nullptr, 0, doc));

        const char garbage[] = "NOT_A_VALID_TRACKNOTES_CHUNK";
        expect (! tracknotes::NoteDocument::deserializeFromMemoryBlock (garbage, static_cast<int> (sizeof (garbage)), doc));

        // Ensure existing processor state is preserved if host passes invalid state
        TrackNotesAudioProcessor proc;
        proc.setTitle ("Preserved Title", false);
        proc.setStateInformation (garbage, static_cast<int> (sizeof (garbage)));
        expectEquals (proc.getDocumentCopy().title, juce::String ("Preserved Title"));
    }

    void testExportImportReplaceAndMerge()
    {
        beginTest ("Export and import .tracknotes cards (replace & merge)");

        auto imgFile = juce::File::createTempFile ("_tracknotes_pedal.png");
        {
            juce::FileOutputStream out (imgFile);
            juce::PNGImageFormat png;
            expect (png.writeImageToStream (createSyntheticPhoto (1200, 900), out));
        }

        auto cardFile = juce::File::createTempFile ("_tracknotes_card.tracknotes");

        TrackNotesAudioProcessor procA;
        procA.setTitle ("Voce Lead", false);
        procA.setNotes ("U87 -> 1073 -> 1176 (4:1)", false);
        expect (procA.addImageFromFile (imgFile).success);
        expect (procA.exportDocumentToFile (cardFile));
        expect (cardFile.existsAsFile());

        // Replace import into fresh processor
        TrackNotesAudioProcessor procB;
        expect (procB.importDocumentFromFile (cardFile, false));
        expectEquals (procB.getDocumentCopy().title, juce::String ("Voce Lead"));
        expectEquals (static_cast<int> (procB.getDocumentCopy().images.size()), 1);

        // Merge import into processor with existing content
        TrackNotesAudioProcessor procC;
        procC.setTitle ("Cori", false);
        procC.setNotes ("Note esistenti", false);
        expect (procC.addImageFromFile (imgFile).success);
        expect (procC.importDocumentFromFile (cardFile, true));

        const auto merged = procC.getDocumentCopy();
        expectEquals (merged.title, juce::String ("Cori"));
        expect (merged.notes.contains ("Note esistenti"));
        expect (merged.notes.contains ("U87 -> 1073 -> 1176"));
        expectEquals (static_cast<int> (merged.images.size()), 2);
        expect (merged.images[0].id != merged.images[1].id);

        imgFile.deleteFile();
        cardFile.deleteFile();
    }

    void testExifOrientationAndManualRotation()
    {
        beginTest ("EXIF orientation parsing and manual 90-degree image rotation");

        // Build minimal valid JPEG SOI + APP1 Exif (Little-Endian) with Orientation = 6 (90 CW)
        const uint8_t fakeJpegLe[] = {
            0xFF, 0xD8,                   // SOI
            0xFF, 0xE1, 0x00, 0x22,       // APP1, length = 34 bytes (including 2-byte len)
            'E', 'x', 'i', 'f', 0x00, 0x00,
            'I', 'I',                     // Little-endian TIFF
            0x2A, 0x00,                   // Magic 42
            0x08, 0x00, 0x00, 0x00,       // IFD0 offset = 8
            0x01, 0x00,                   // 1 entry
            0x12, 0x01,                   // Tag 0x0112 (Orientation)
            0x03, 0x00,                   // Type SHORT
            0x01, 0x00, 0x00, 0x00,       // Count 1
            0x06, 0x00, 0x00, 0x00,       // Value 6 (90 CW)
            0x00, 0x00, 0x00, 0x00        // Next IFD = 0
        };
        expectEquals (tracknotes::ImageCompressor::parseJpegExifOrientation (fakeJpegLe, sizeof (fakeJpegLe)), 6);

        // Big-endian TIFF with Orientation = 8 (90 CCW)
        const uint8_t fakeJpegBe[] = {
            0xFF, 0xD8,
            0xFF, 0xE1, 0x00, 0x22,
            'E', 'x', 'i', 'f', 0x00, 0x00,
            'M', 'M',
            0x00, 0x2A,
            0x00, 0x00, 0x00, 0x08,
            0x00, 0x01,
            0x01, 0x12,
            0x00, 0x03,
            0x00, 0x00, 0x00, 0x01,
            0x00, 0x08, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00
        };
        expectEquals (tracknotes::ImageCompressor::parseJpegExifOrientation (fakeJpegBe, sizeof (fakeJpegBe)), 8);

        // Rotate rectangular image 90 CW through processor and verify dimensions swap
        auto rectFile = juce::File::createTempFile ("_tracknotes_rect.png");
        {
            juce::FileOutputStream out (rectFile);
            juce::PNGImageFormat png;
            expect (png.writeImageToStream (createSyntheticPhoto (1200, 600), out));
        }

        TrackNotesAudioProcessor proc;
        juce::String imgId;
        expect (proc.addImageFromFile (rectFile, &imgId).success);
        expectEquals (proc.getDocumentCopy().images[0].width, 1200);
        expectEquals (proc.getDocumentCopy().images[0].height, 600);

        expect (proc.rotateImage90CW (imgId));
        expectEquals (proc.getDocumentCopy().images[0].width, 600);
        expectEquals (proc.getDocumentCopy().images[0].height, 1200);

        rectFile.deleteFile();
    }

    void testInstanceRegistryAndSessionPdfExport()
    {
        beginTest ("Multi-instance DAW session registry and multi-page PDF export");

        expectEquals (static_cast<int> (tracknotes::InstanceRegistry::getInstance().getInstanceCount()), 0);

        auto photo1 = juce::File::createTempFile ("_tracknotes_pdf1.png");
        auto photo2 = juce::File::createTempFile ("_tracknotes_pdf2.png");
        auto photo3 = juce::File::createTempFile ("_tracknotes_pdf3.png");
        {
            juce::PNGImageFormat png;
            { juce::FileOutputStream out (photo1); expect (png.writeImageToStream (createSyntheticPhoto (1600, 1000), out)); }
            { juce::FileOutputStream out (photo2); expect (png.writeImageToStream (createSyntheticPhoto (1200, 900), out)); }
            { juce::FileOutputStream out (photo3); expect (png.writeImageToStream (createSyntheticPhoto (900, 1200), out)); }
        }

        {
            TrackNotesAudioProcessor p1;
            TrackNotesAudioProcessor p2;
            TrackNotesAudioProcessor p3;

            expectEquals (static_cast<int> (tracknotes::InstanceRegistry::getInstance().getInstanceCount()), 3);
            expectEquals (static_cast<int> (p1.getActiveSessionInstanceCount()), 3);

            juce::AudioProcessor::TrackProperties tp1;
            tp1.name = "Voce Lead";
            tp1.colourARGB = 0xffd94f70u;
            p1.updateTrackProperties (tp1);
            p1.setTitle ("Catena Neve + 1176", false);
            p1.setNotes (juce::String::fromUTF8 (
                "Microfono: Neumann U87 (cardioide, pad OFF, filtro 80 Hz).\n"
                "Preamp: Neve 1073 (+40 dB) -> Compressore 1176 Rev A (Ratio 4:1, Attack 3, Release 7).\n"
                "Note: ripetere la stessa distanza sul ritornello finale, pi\xc3\xb9 brillante sui 10 kHz."), false);
            juce::String id1, id2;
            expect (p1.addImageFromFile (photo1, &id1).success);
            expect (p1.addImageFromFile (photo2, &id2).success);
            expect (p1.updateImageCaption (id1, "1176 Rev A - Pannello frontale"));
            expect (p1.updateImageCaption (id2, "Neve 1073 - Gain ed EQ"));

            juce::AudioProcessor::TrackProperties tp2;
            tp2.name = "Chitarra Crunch";
            tp2.colourARGB = 0xffe89f38u;
            p2.updateTrackProperties (tp2);
            p2.setTitle ("Marshall JCM800 + SM57", false);
            p2.setNotes (juce::String::fromUTF8 (
                "Amplificatore: JCM800 2203, Preamp 6.5, Master 4, Bass 5, Mid 7, Treble 6, Presence 4.\n"
                "Microfono: Shure SM57 leggermente fuori asse a 3 cm dalla griglia."), false);
            juce::String id3;
            expect (p2.addImageFromFile (photo3, &id3).success);
            expect (p2.updateImageCaption (id3, "Posizione SM57 su cassa 4x12"));

            juce::AudioProcessor::TrackProperties tp3;
            tp3.name = "Basso DI";
            tp3.colourARGB = 0xff34b37eu;
            p3.updateTrackProperties (tp3);
            p3.setNotes ("Fender Precision 1974 -> Avalon U5 (Tone 3, Boost +12 dB). Solo note testuali.", false);

            const auto snapshots = p1.captureAllSessionSnapshots();
            expectEquals (static_cast<int> (snapshots.size()), 3);
            expectEquals (snapshots[0].dawTrackName, juce::String ("Voce Lead"));
            expectEquals (snapshots[1].dawTrackName, juce::String ("Chitarra Crunch"));
            expectEquals (snapshots[2].dawTrackName, juce::String ("Basso DI"));

            // Mode 1: Notes + Images
            tracknotes::PdfExportOptions optsAll;
            optsAll.contentMode = tracknotes::PdfContentMode::NotesAndImages;
            juce::String err;
            auto pdfAll = tracknotes::SessionPdfExporter::generatePdfBytes (snapshots, optsAll, &err);
            expect (pdfAll.getSize() > 5000);
            const auto pdfAllStr = juce::String::fromUTF8 (static_cast<const char*> (pdfAll.getData()),
                                                           static_cast<int> (std::min<size_t> (pdfAll.getSize(), 64)));
            expect (pdfAllStr.startsWith ("%PDF-1.4"));

            const auto rawAll = std::string (static_cast<const char*> (pdfAll.getData()), pdfAll.getSize());
            expect (rawAll.find ("/Filter /DCTDecode") != std::string::npos);
            expect (rawAll.find ("%%EOF") != std::string::npos);

            // Optional sample PDF dump for visual inspection
            const auto samplePdfPath = juce::SystemStats::getEnvironmentVariable ("TRACKNOTES_PDF_SAMPLE_PATH", {});
            if (samplePdfPath.isNotEmpty())
            {
                juce::File pdfOut (samplePdfPath);
                expect (tracknotes::SessionPdfExporter::exportToPdf (pdfOut, snapshots, optsAll, &err));
                expect (pdfOut.existsAsFile());
            }

            // Mode 2: Notes Only (must contain NO JPEG image XObjects)
            tracknotes::PdfExportOptions optsNotes;
            optsNotes.contentMode = tracknotes::PdfContentMode::NotesOnly;
            auto pdfNotes = tracknotes::SessionPdfExporter::generatePdfBytes (snapshots, optsNotes, &err);
            expect (pdfNotes.getSize() > 1000);
            expect (pdfNotes.getSize() < pdfAll.getSize());
            const auto rawNotes = std::string (static_cast<const char*> (pdfNotes.getData()), pdfNotes.getSize());
            expect (rawNotes.find ("/Filter /DCTDecode") == std::string::npos);

            // Mode 3: Images Only (must embed JPEGs)
            tracknotes::PdfExportOptions optsImages;
            optsImages.contentMode = tracknotes::PdfContentMode::ImagesOnly;
            auto pdfImages = tracknotes::SessionPdfExporter::generatePdfBytes (snapshots, optsImages, &err);
            expect (pdfImages.getSize() > 5000);
            const auto rawImages = std::string (static_cast<const char*> (pdfImages.getData()), pdfImages.getSize());
            expect (rawImages.find ("/Filter /DCTDecode") != std::string::npos);
        }

        // All 3 processors destroyed -> registry must be back to 0
        expectEquals (static_cast<int> (tracknotes::InstanceRegistry::getInstance().getInstanceCount()), 0);

        photo1.deleteFile();
        photo2.deleteFile();
        photo3.deleteFile();
    }

    void testAudioPassThroughAndLayouts()
    {
        beginTest ("Zero-latency transparent audio pass-through and bus layouts");

        TrackNotesAudioProcessor proc;
        expectEquals (proc.getLatencySamples(), 0);
        expectEquals (proc.getTailLengthSeconds(), 0.0);

        // Symmetric layouts accepted
        {
            juce::AudioProcessor::BusesLayout mono;
            mono.inputBuses.add (juce::AudioChannelSet::mono());
            mono.outputBuses.add (juce::AudioChannelSet::mono());
            expect (proc.isBusesLayoutSupported (mono));

            juce::AudioProcessor::BusesLayout stereo;
            stereo.inputBuses.add (juce::AudioChannelSet::stereo());
            stereo.outputBuses.add (juce::AudioChannelSet::stereo());
            expect (proc.isBusesLayoutSupported (stereo));

            juce::AudioProcessor::BusesLayout surround;
            surround.inputBuses.add (juce::AudioChannelSet::create5point1());
            surround.outputBuses.add (juce::AudioChannelSet::create5point1());
            expect (proc.isBusesLayoutSupported (surround));

            // Asymmetric layout rejected
            juce::AudioProcessor::BusesLayout asymmetric;
            asymmetric.inputBuses.add (juce::AudioChannelSet::mono());
            asymmetric.outputBuses.add (juce::AudioChannelSet::stereo());
            expect (! proc.isBusesLayoutSupported (asymmetric));
        }

        proc.prepareToPlay (48000.0, 256);

        juce::AudioBuffer<float> buffer (2, 256);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i)
                buffer.setSample (ch, i, std::sin (0.05f * static_cast<float> (i) + static_cast<float> (ch)));

        juce::AudioBuffer<float> expected;
        expected.makeCopyOf (buffer);

        juce::MidiBuffer midi;
        proc.processBlock (buffer, midi);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i)
                expectEquals (buffer.getSample (ch, i), expected.getSample (ch, i));
    }

    void testTemplatesStatusTagsChecklistAndLiveSessionEdit()
    {
        beginTest ("Studio templates, track status, tags, checklist, and live cross-track session edit");

        // 1) Built-in templates in IT and EN
        const auto builtInIt = tracknotes::StudioTemplates::getBuiltInTemplates (tracknotes::Language::Italian);
        const auto builtInEn = tracknotes::StudioTemplates::getBuiltInTemplates (tracknotes::Language::English);
        expectEquals (static_cast<int> (builtInIt.size()), 6);
        expectEquals (static_cast<int> (builtInEn.size()), 6);
        expect (builtInIt[0].notes.isNotEmpty());
        expect (! builtInIt[0].checklistItems.isEmpty());
        expect (! builtInIt[0].tags.isEmpty());

        // 2) Apply template, toggle checklist, set status & tags, round-trip via DAW state
        TrackNotesAudioProcessor p1;
        TrackNotesAudioProcessor p2;

        juce::AudioProcessor::TrackProperties tp1;
        tp1.name = "01 Batteria";
        tp1.colourARGB = 0xffd94f70u;
        p1.updateTrackProperties (tp1);

        juce::AudioProcessor::TrackProperties tp2;
        tp2.name = "02 Chitarra";
        tp2.colourARGB = 0xffe09f3eu;
        p2.updateTrackProperties (tp2);

        p1.applyTemplate (builtInIt[0], true);
        p1.setTrackStatus (tracknotes::TrackStatus::Redo);
        expect (p1.addTag ("Sala Grande"));
        expect (! p1.addTag ("sala grande")); // case-insensitive dedup

        const auto docBefore = p1.getDocumentCopy();
        expect (docBefore.status == tracknotes::TrackStatus::Redo);
        expect (docBefore.tags.contains ("Sala Grande"));
        expect (! docBefore.checklist.empty());

        const auto firstItemId = docBefore.checklist.front().id;
        expect (p1.setChecklistItemChecked (firstItemId, true));
        expectEquals (p1.getDocumentCopy().getCompletedChecklistCount(), 1);

        // Save custom template to temp dir and reload
        auto tempDir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                           .getChildFile ("tn_tpl_test_" + juce::Uuid().toString());
        juce::File savedTplFile;
        expect (tracknotes::StudioTemplates::saveUserTemplateToDirectory (tempDir, "Mia Batteria Live", p1.getDocumentCopy(), &savedTplFile));
        expect (savedTplFile.existsAsFile());

        const auto loadedUserTpls = tracknotes::StudioTemplates::loadUserTemplatesFromDirectory (tempDir);
        expectEquals (static_cast<int> (loadedUserTpls.size()), 1);
        expectEquals (loadedUserTpls[0].name, juce::String ("Mia Batteria Live"));
        expect (loadedUserTpls[0].tags.contains ("Sala Grande"));
        expect (tracknotes::StudioTemplates::deleteUserTemplate (savedTplFile));
        tempDir.deleteRecursively();

        // DAW binary state round-trip
        juce::MemoryBlock state;
        p1.getStateInformation (state);
        TrackNotesAudioProcessor restored;
        restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

        const auto restoredDoc = restored.getDocumentCopy();
        expect (restoredDoc.status == tracknotes::TrackStatus::Redo);
        expect (restoredDoc.tags.contains ("Sala Grande"));
        expectEquals (restoredDoc.getCompletedChecklistCount(), 1);
        expectEquals (restoredDoc.checklist.size(), docBefore.checklist.size());

        // Live cross-track edit via InstanceRegistry (simulating Session Overview editing Track 2)
        const bool edited = tracknotes::InstanceRegistry::getInstance().withProcessorByNumber (
            p2.getInstanceNumber(),
            [] (TrackNotesAudioProcessor& target)
            {
                target.setTitle ("JMP 100W Crunch", true, true);
                target.setTrackStatus (tracknotes::TrackStatus::Done, true);
                target.addTag ("Crunch", true);
                target.addChecklistItem ("Allineamento fase SM57/Ribbon", true);
            });
        expect (edited);
        const auto p2Doc = p2.getDocumentCopy();
        expectEquals (p2Doc.title, juce::String ("JMP 100W Crunch"));
        expect (p2Doc.status == tracknotes::TrackStatus::Done);
        expect (p2Doc.tags.contains ("Crunch"));
        expectEquals (static_cast<int> (p2Doc.checklist.size()), 1);

        // Export PDF containing status, tags, and checklist
        tracknotes::PdfExportOptions pdfOpts;
        pdfOpts.contentMode = tracknotes::PdfContentMode::NotesAndImages;
        const auto pdfBytes = tracknotes::SessionPdfExporter::generatePdfBytes (p1.captureAllSessionSnapshots(), pdfOpts);
        expect (pdfBytes.getSize() > 500);
        const juce::String pdfText (static_cast<const char*> (pdfBytes.getData()), pdfBytes.getSize());
        expect (pdfText.contains ("CHECKLIST"));
        expect (pdfText.contains ("#Sala Grande"));
    }

    void testPhotoAnnotationsRotationAndPdfRendering()
    {
        beginTest ("Non-destructive photo annotations: TNOT round-trip, 90-deg rotation, JPG & PDF rendering");

        auto imgFile = juce::File::createTempFile ("_tracknotes_ann_test.png");
        {
            juce::FileOutputStream out (imgFile);
            juce::PNGImageFormat png;
            expect (png.writeImageToStream (createSyntheticPhoto (1200, 800), out));
        }

        TrackNotesAudioProcessor proc;
        juce::String imgId;
        expect (proc.addImageFromFile (imgFile, &imgId).success);

        std::vector<tracknotes::PhotoAnnotation> anns;
        {
            tracknotes::PhotoAnnotation arrow;
            arrow.id = "ann-arrow";
            arrow.type = tracknotes::AnnotationType::Arrow;
            arrow.colourARGB = tracknotes::PhotoAnnotationRenderer::kColorYellow;
            arrow.x1 = 0.20f; arrow.y1 = 0.25f;
            arrow.x2 = 0.45f; arrow.y2 = 0.50f;
            anns.push_back (arrow);

            tracknotes::PhotoAnnotation circle;
            circle.id = "ann-circle";
            circle.type = tracknotes::AnnotationType::Circle;
            circle.colourARGB = tracknotes::PhotoAnnotationRenderer::kColorRed;
            circle.x1 = 0.55f; circle.y1 = 0.40f;
            circle.x2 = 0.70f; circle.y2 = 0.62f;
            anns.push_back (circle);

            tracknotes::PhotoAnnotation label;
            label.id = "ann-text";
            label.type = tracknotes::AnnotationType::Text;
            label.colourARGB = tracknotes::PhotoAnnotationRenderer::kColorCyan;
            label.x1 = 0.62f; label.y1 = 0.30f;
            label.text = "Gain 6.5";
            anns.push_back (label);

            tracknotes::PhotoAnnotation freehand;
            freehand.id = "ann-free";
            freehand.type = tracknotes::AnnotationType::Freehand;
            freehand.colourARGB = tracknotes::PhotoAnnotationRenderer::kColorGreen;
            freehand.points = { { 0.10f, 0.80f }, { 0.20f, 0.78f }, { 0.30f, 0.84f } };
            anns.push_back (freehand);
        }

        expect (proc.setImageAnnotations (imgId, anns));

        // 1) DAW binary state round-trip
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        TrackNotesAudioProcessor restored;
        restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

        const auto restoredDoc = restored.getDocumentCopy();
        const auto* restoredImg = restoredDoc.findImageById (imgId);
        expect (restoredImg != nullptr);
        expectEquals (static_cast<int> (restoredImg->annotations.size()), 4);
        expectEquals (restoredImg->annotations[2].text, juce::String ("Gain 6.5"));
        expectEquals (static_cast<int> (restoredImg->annotations[3].points.size()), 3);

        // 2) Composited annotated JPEG differs from raw JPEG and decodes cleanly
        const auto annotatedJpeg = tracknotes::PhotoAnnotationRenderer::renderAnnotatedJpeg (
            restoredImg->jpegData, restoredImg->annotations, 0.88f);
        expect (annotatedJpeg.getSize() > 1000);
        const auto decodedAnn = tracknotes::ImageCompressor::decodeFromMemory (annotatedJpeg);
        expect (decodedAnn.isValid());
        expectEquals (decodedAnn.getWidth(), restoredImg->width);
        expectEquals (decodedAnn.getHeight(), restoredImg->height);

        // 3) PDF export with annotated image succeeds and embeds valid JPEG XObject
        tracknotes::PdfExportOptions pdfOpts;
        pdfOpts.contentMode = tracknotes::PdfContentMode::NotesAndImages;
        const auto pdfBytes = tracknotes::SessionPdfExporter::generatePdfBytes ({ restored.captureTrackSnapshot() }, pdfOpts);
        expect (pdfBytes.getSize() > 2000);

        // 4) 90-degree CW rotation transforms both image dimensions and normalized annotation coords
        expect (restored.rotateImage90CW (imgId));
        const auto rotDoc = restored.getDocumentCopy();
        const auto* rotImg = rotDoc.findImageById (imgId);
        expect (rotImg != nullptr);
        expectEquals (rotImg->width, restoredImg->height);
        expectEquals (rotImg->height, restoredImg->width);
        // Arrow start (0.20, 0.25) -> (1 - 0.25, 0.20) = (0.75, 0.20)
        expectWithinAbsoluteError (rotImg->annotations[0].x1, 0.75f, 0.002f);
        expectWithinAbsoluteError (rotImg->annotations[0].y1, 0.20f, 0.002f);
        // Box/Circle keeps positive normalized bounds after rotation
        expect (rotImg->annotations[1].x1 < rotImg->annotations[1].x2);
        expect (rotImg->annotations[1].y1 < rotImg->annotations[1].y2);

        imgFile.deleteFile();
    }

    void testAudioMemoCodecDawRecordPlaybackAndRoundTrip()
    {
        beginTest ("Audio Memo: DAW bus recording, Ogg Vorbis 24kHz compression, TNOT round-trip, WAV export & bus playback");

        TrackNotesAudioProcessor proc;
        proc.prepareToPlay (48000.0, 512);

        // 1) Record 1.5s of synthetic 440 Hz tone from DAW audio bus
        proc.startRecordingFromDawTrack();
        expect (proc.isRecordingFromDawTrack());

        juce::AudioBuffer<float> block (2, 512);
        juce::MidiBuffer midi;
        constexpr double sr = 48000.0;
        constexpr int totalBlocks = 141; // ~1.504s
        int sampleIndex = 0;

        for (int b = 0; b < totalBlocks; ++b)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float s = 0.45f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f
                                                  * static_cast<float> (sampleIndex) / static_cast<float> (sr));
                block.setSample (0, i, s);
                block.setSample (1, i, s);
                ++sampleIndex;
            }
            proc.processBlock (block, midi);
            if ((b % 8) == 0)
                proc.drainRecordingFifo();
        }
        proc.drainRecordingFifo();
        expect (proc.getCurrentRecordingSeconds() > 1.2);
        expect (proc.getRecordingInputPeak() > 0.1f);

        juce::String recErr;
        expect (proc.stopRecordingFromDawTrack ("Take Voce Test", &recErr));
        expect (! proc.isRecordingFromDawTrack());

        const auto doc = proc.getDocumentCopy();
        expectEquals (static_cast<int> (doc.audioMemos.size()), 1);
        const auto& memo = doc.audioMemos[0];
        expectEquals (memo.label, juce::String ("Take Voce Test"));
        expect (memo.durationSeconds > 1.2 && memo.durationSeconds < 1.8);
        expect (memo.oggData.getSize() > 1000 && memo.oggData.getSize() < 35000);
        expectEquals (static_cast<int> (memo.waveformPeaks.size()), tracknotes::AudioMemoCodec::kWaveformBarCount);

        // 2) DAW binary state round-trip
        juce::MemoryBlock state;
        proc.getStateInformation (state);

        TrackNotesAudioProcessor restored;
        restored.prepareToPlay (48000.0, 512);
        restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        const auto restoredDoc = restored.getDocumentCopy();
        expectEquals (static_cast<int> (restoredDoc.audioMemos.size()), 1);
        expectEquals (restoredDoc.audioMemos[0].id, memo.id);
        expectEquals (restoredDoc.audioMemos[0].oggData.getSize(), memo.oggData.getSize());

        // 3) WAV export & re-import round-trip
        auto wavFile = juce::File::createTempFile ("_tracknotes_memo_export.wav");
        juce::String wavErr;
        expect (tracknotes::AudioMemoCodec::exportMemoToWav (restoredDoc.audioMemos[0], wavFile, &wavErr));
        expect (wavFile.existsAsFile() && wavFile.getSize() > 20000);

        juce::String importErr;
        expect (restored.addAudioMemoFromFile (wavFile, &importErr));
        expectEquals (static_cast<int> (restored.getDocumentCopy().audioMemos.size()), 2);
        wavFile.deleteFile();

        // 4) Lock-free DAW bus playback mixes non-zero signal on silent input, then returns to bit-exact silence
        expect (restored.playAudioMemo (memo.id));
        expect (restored.isPlayingAudioMemo());

        float maxPlayAbs = 0.0f;
        for (int b = 0; b < 200 && restored.isPlayingAudioMemo(); ++b)
        {
            block.clear();
            restored.processBlock (block, midi);
            maxPlayAbs = std::max (maxPlayAbs, block.getMagnitude (0, 512));
        }
        expect (maxPlayAbs > 0.05f);
        expect (! restored.isPlayingAudioMemo());

        // After playback finishes, pass-through must be bit-exact 0.0 on silence
        block.clear();
        restored.processBlock (block, midi);
        expectEquals (block.getMagnitude (0, 512), 0.0f);

        // 5) Session PDF lists attached Audio Memos
        tracknotes::PdfExportOptions pdfOpts;
        pdfOpts.contentMode = tracknotes::PdfContentMode::NotesOnly;
        const auto pdfBytes = tracknotes::SessionPdfExporter::generatePdfBytes ({ restored.captureTrackSnapshot() }, pdfOpts);
        const juce::String pdfText (static_cast<const char*> (pdfBytes.getData()), pdfBytes.getSize());
        expect (pdfText.contains ("AUDIO MEMO"));
        expect (pdfText.contains ("Take Voce Test"));
    }

    void testQrCodeGeneratorAndWifiUploadServer()
    {
        beginTest ("QR Code ISO-18004 generator & Live Room Wi-Fi HTTP multi-track upload server");

        // 1) QR Code generation & rendering
        const auto qr = tracknotes::QrCodeGenerator::encodeText ("http://192.168.1.42:49152/?t=abc123def456");
        expect (qr.isValid());
        expect (qr.size >= 25);
        // Verify top-left 7x7 finder pattern border modules
        expect (qr.getModule (0, 0));
        expect (qr.getModule (6, 0));
        expect (qr.getModule (0, 6));
        expect (qr.getModule (6, 6));
        expect (qr.getModule (3, 3));
        expect (! qr.getModule (1, 1));

        const auto qrImg = tracknotes::QrCodeGenerator::renderToImage (qr, 212, 3);
        expect (qrImg.isValid());
        expect (qrImg.getWidth() >= 180 && qrImg.getWidth() <= 212);
        expectEquals (qrImg.getWidth(), qrImg.getHeight());

        // 2) Live Room local Wi-Fi server multi-track routing & token auth
        TrackNotesAudioProcessor p1;
        TrackNotesAudioProcessor p2;
        juce::AudioProcessor::TrackProperties tp1;
        tp1.name = "01 Kick";
        p1.updateTrackProperties (tp1);
        juce::AudioProcessor::TrackProperties tp2;
        tp2.name = "02 Guitar Amp";
        p2.updateTrackProperties (tp2);

        tracknotes::WifiUploadServer server;
        expect (server.startServer (p1.getInstanceNumber()));
        expect (server.isRunning());
        const int port = server.getPort();
        const auto token = server.getToken();
        expect (port >= 49152);
        expectEquals (token.length(), 12);

        auto sendHttpRequest = [port] (const std::string& rawReq) -> std::string
        {
            juce::StreamingSocket sock;
            if (! sock.connect ("127.0.0.1", port, 3000))
                return {};
            size_t sent = 0;
            while (sent < rawReq.size())
            {
                const int n = sock.write (rawReq.data() + sent, static_cast<int> (rawReq.size() - sent));
                if (n <= 0)
                    break;
                sent += static_cast<size_t> (n);
            }
            std::string resp;
            char buf[4096];
            while (sock.waitUntilReady (true, 3000) > 0)
            {
                const int n = sock.read (buf, sizeof (buf), false);
                if (n <= 0)
                    break;
                resp.append (buf, static_cast<size_t> (n));
            }
            sock.close();
            return resp;
        };

        // Wrong token must return 403 Forbidden
        const auto forbiddenResp = sendHttpRequest ("GET /api/tracks?t=WRONGTOKEN HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
        expect (forbiddenResp.find ("403 Forbidden") != std::string::npos);

        // Valid token GET / returns HTML mobile companion with CQLab branding
        const auto htmlResp = sendHttpRequest ("GET /?t=" + token.toStdString() + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
        expect (htmlResp.find ("200 OK") != std::string::npos);
        expect (htmlResp.find ("TrackNotes by CQLab") != std::string::npos);

        // Valid token GET /api/tracks lists both DAW tracks
        const auto tracksResp = sendHttpRequest ("GET /api/tracks?t=" + token.toStdString() + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
        expect (tracksResp.find ("200 OK") != std::string::npos);
        expect (tracksResp.find ("01 Kick") != std::string::npos);
        expect (tracksResp.find ("02 Guitar Amp") != std::string::npos);

        // POST /api/upload-photo targeting Track 2
        juce::MemoryBlock pngPayload;
        {
            juce::MemoryOutputStream mos (pngPayload, false);
            juce::PNGImageFormat png;
            expect (png.writeImageToStream (createSyntheticPhoto (640, 480), mos));
        }
        std::string photoReq = "POST /api/upload-photo?t=" + token.toStdString()
                               + "&inst=" + std::to_string (p2.getInstanceNumber())
                               + "&caption=SM57%20Off-Axis HTTP/1.1\r\n"
                               + "Host: 127.0.0.1\r\n"
                               + "Content-Length: " + std::to_string (pngPayload.getSize()) + "\r\n"
                               + "Connection: close\r\n\r\n";
        photoReq.append (static_cast<const char*> (pngPayload.getData()), pngPayload.getSize());
        const auto photoResp = sendHttpRequest (photoReq);
        expect (photoResp.find ("200 OK") != std::string::npos);
        expectEquals (static_cast<int> (p1.getDocumentCopy().images.size()), 0);
        expectEquals (static_cast<int> (p2.getDocumentCopy().images.size()), 1);
        expectEquals (p2.getDocumentCopy().images[0].caption, juce::String ("SM57 Off-Axis"));
        expectEquals (server.getReceivedPhotoCount(), 1);

        // POST /api/append-note targeting Track 2
        const std::string noteBody = "Mic a 4 cm dal bordo cono, fase controllata.";
        const std::string noteReq = "POST /api/append-note?t=" + token.toStdString()
                                    + "&inst=" + std::to_string (p2.getInstanceNumber())
                                    + " HTTP/1.1\r\n"
                                    + "Host: 127.0.0.1\r\n"
                                    + "Content-Length: " + std::to_string (noteBody.size()) + "\r\n"
                                    + "Connection: close\r\n\r\n"
                                    + noteBody;
        const auto noteResp = sendHttpRequest (noteReq);
        expect (noteResp.find ("200 OK") != std::string::npos);
        expect (p2.getDocumentCopy().notes.contains ("Mic a 4 cm dal bordo cono"));
        expectEquals (server.getReceivedNoteCount(), 1);

        server.stopServer();
        expect (! server.isRunning());
    }

    void testLocalizationItEnSwitching()
    {
        beginTest ("IT / EN localization switching");

        auto& loc = tracknotes::Localization::getInstance();
        const auto originalLang = loc.getLanguage();

        loc.setLanguage (tracknotes::Language::Italian, false);
        expectEquals (tracknotes::getTrackStatusDisplayName (tracknotes::TrackStatus::Redo), juce::String ("Da rifare"));
        expectEquals (tracknotes::SessionPdfExporter::getContentModeDisplayName (tracknotes::PdfContentMode::NotesOnly),
                      juce::String ("Solo Note"));

        loc.setLanguage (tracknotes::Language::English, false);
        expectEquals (tracknotes::getTrackStatusDisplayName (tracknotes::TrackStatus::Redo), juce::String ("Redo / Fix"));
        expectEquals (tracknotes::SessionPdfExporter::getContentModeDisplayName (tracknotes::PdfContentMode::NotesOnly),
                      juce::String ("Notes Only"));

        loc.setLanguage (originalLang, false);
    }

    void testEditorInstantiationAndSnapshot()
    {
        beginTest ("Plugin editor instantiation, resize, Track View, Audio Memo, QR Overlay, Session Overview & Annotated Lightbox rendering");

        auto imgFile1 = juce::File::createTempFile ("_tracknotes_1176.png");
        auto imgFile2 = juce::File::createTempFile ("_tracknotes_amp.png");
        {
            juce::FileOutputStream out1 (imgFile1);
            juce::PNGImageFormat png;
            expect (png.writeImageToStream (createSyntheticPhoto (1800, 1100), out1));

            juce::FileOutputStream out2 (imgFile2);
            expect (png.writeImageToStream (createSyntheticPhoto (1400, 1050), out2));
        }

        TrackNotesAudioProcessor proc;
        proc.prepareToPlay (48000.0, 512);
        juce::AudioProcessor::TrackProperties tp;
        tp.name = "01 Voce Lead";
        tp.colourARGB = 0xff4e8df5u;
        proc.updateTrackProperties (tp);
        proc.setTitle ("Catena Hardware U87", false);
        proc.setTrackStatus (tracknotes::TrackStatus::InProgress);
        proc.addTag ("Voce");
        proc.addTag ("Outboard");
        proc.setNotes (
            "Microfono: Neumann U87 (Cardioide, pad OFF)\n"
            "Preamp: Neve 1073 - Gain +40dB, HPF 80Hz\n"
            "Compressore: 1176 Rev A - Ratio 4:1, Attack 3, Release 7\n"
            "Note: distanza 18cm dal pop filter. Ripetere stesso gain sui ritornelli.",
            false);
        const auto c1 = proc.addChecklistItem ("Verifica pop filter e distanza 18cm");
        proc.setChecklistItemChecked (c1, true);
        proc.addChecklistItem ("Controllo gain ritornelli");

        // Add a realistic Audio Memo to Track 1 so Track View showcases AudioMemoPanel waveform
        {
            proc.startRecordingFromDawTrack();
            juce::AudioBuffer<float> recBuf (2, 512);
            juce::MidiBuffer midi;
            for (int b = 0; b < 90; ++b)
            {
                const float env = 0.25f + 0.55f * std::abs (std::sin (static_cast<float> (b) * 0.21f));
                for (int i = 0; i < 512; ++i)
                {
                    const float s = env * std::sin (static_cast<float> (b * 512 + i) * 0.045f);
                    recBuf.setSample (0, i, s);
                    recBuf.setSample (1, i, s);
                }
                proc.processBlock (recBuf, midi);
                if ((b % 8) == 0)
                    proc.drainRecordingFifo();
            }
            proc.drainRecordingFifo();
            expect (proc.stopRecordingFromDawTrack ("Nota Sala - Posizione U87"));
        }

        // Second track in session so Session Overview shows multiple tracks
        TrackNotesAudioProcessor proc2;
        juce::AudioProcessor::TrackProperties tp2;
        tp2.name = "02 Chitarra Crunch";
        tp2.colourARGB = 0xffe09f3eu;
        proc2.updateTrackProperties (tp2);
        proc2.setTitle ("JMP 100W + 4x12", false);
        proc2.setTrackStatus (tracknotes::TrackStatus::Redo);
        proc2.addTag ("Chitarra");
        proc2.setNotes ("SM57 + Ribbon, allineare fase prima del mix.", false);

        juce::String id1, id2;
        expect (proc.addImageFromFile (imgFile1, &id1).success);
        expect (proc.addImageFromFile (imgFile2, &id2).success);
        expect (proc.updateImageCaption (id1, "1176 Rev A - Settaggio"));
        expect (proc.updateImageCaption (id2, "Neve 1073 + EQ"));

        // Add realistic studio vector annotations to image 1
        {
            std::vector<tracknotes::PhotoAnnotation> sampleAnns;
            tracknotes::PhotoAnnotation a1;
            a1.id = "a1"; a1.type = tracknotes::AnnotationType::Arrow;
            a1.colourARGB = tracknotes::PhotoAnnotationRenderer::kColorYellow;
            a1.x1 = 0.14f; a1.y1 = 0.24f; a1.x2 = 0.28f; a1.y2 = 0.43f;
            sampleAnns.push_back (a1);

            tracknotes::PhotoAnnotation a2;
            a2.id = "a2"; a2.type = tracknotes::AnnotationType::Circle;
            a2.colourARGB = tracknotes::PhotoAnnotationRenderer::kColorRed;
            a2.x1 = 0.36f; a2.y1 = 0.36f; a2.x2 = 0.50f; a2.y2 = 0.64f;
            sampleAnns.push_back (a2);

            tracknotes::PhotoAnnotation a3;
            a3.id = "a3"; a3.type = tracknotes::AnnotationType::Text;
            a3.colourARGB = tracknotes::PhotoAnnotationRenderer::kColorYellow;
            a3.x1 = 0.19f; a3.y1 = 0.18f; a3.text = "Input +24 dB";
            sampleAnns.push_back (a3);

            tracknotes::PhotoAnnotation a4;
            a4.id = "a4"; a4.type = tracknotes::AnnotationType::Text;
            a4.colourARGB = tracknotes::PhotoAnnotationRenderer::kColorRed;
            a4.x1 = 0.43f; a4.y1 = 0.72f; a4.text = "Attack 3 / Rel 7";
            sampleAnns.push_back (a4);

            expect (proc.setImageAnnotations (id1, sampleAnns));
        }

        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        expect (editor != nullptr);

        if (editor != nullptr)
        {
            editor->setBounds (0, 0, 960, 620);
            auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds());
            expect (snapshot.isValid());
            expectEquals (snapshot.getWidth(), 960);
            expectEquals (snapshot.getHeight(), 620);

            const auto snapshotPath = juce::SystemStats::getEnvironmentVariable ("TRACKNOTES_SNAPSHOT_PATH", {});
            if (snapshotPath.isNotEmpty())
            {
                juce::File outFile (snapshotPath);
                outFile.deleteFile();
                juce::FileOutputStream out (outFile);
                juce::PNGImageFormat png;
                expect (png.writeImageToStream (snapshot, out));
            }

            // Verify QR Overlay, Session Overview tab, Annotated Lightbox, and Help overlay render cleanly
            if (auto* tnEditor = dynamic_cast<TrackNotesAudioProcessorEditor*> (editor.get()))
            {
                tnEditor->showWifiQrOverlay();
                auto qrSnap = editor->createComponentSnapshot (editor->getLocalBounds());
                expect (qrSnap.isValid());

                const auto qrSnapPath = juce::SystemStats::getEnvironmentVariable ("TRACKNOTES_QR_SNAPSHOT_PATH", {});
                if (qrSnapPath.isNotEmpty())
                {
                    juce::File outFile (qrSnapPath);
                    outFile.deleteFile();
                    juce::FileOutputStream out (outFile);
                    juce::PNGImageFormat png;
                    expect (png.writeImageToStream (qrSnap, out));
                }
                tnEditor->hideWifiQrOverlay();

                tnEditor->openLightboxForImage (0);
                auto lightboxSnap = editor->createComponentSnapshot (editor->getLocalBounds());
                expect (lightboxSnap.isValid());

                const auto lightboxSnapPath = juce::SystemStats::getEnvironmentVariable ("TRACKNOTES_LIGHTBOX_SNAPSHOT_PATH", {});
                if (lightboxSnapPath.isNotEmpty())
                {
                    juce::File outFile (lightboxSnapPath);
                    outFile.deleteFile();
                    juce::FileOutputStream out (outFile);
                    juce::PNGImageFormat png;
                    expect (png.writeImageToStream (lightboxSnap, out));
                }

                tnEditor->setSessionViewActive (true);
                expect (tnEditor->isSessionViewActive());
                auto sessionSnap = editor->createComponentSnapshot (editor->getLocalBounds());
                expect (sessionSnap.isValid());

                const auto sessionSnapPath = juce::SystemStats::getEnvironmentVariable ("TRACKNOTES_SESSION_SNAPSHOT_PATH", {});
                if (sessionSnapPath.isNotEmpty())
                {
                    juce::File outFile (sessionSnapPath);
                    outFile.deleteFile();
                    juce::FileOutputStream out (outFile);
                    juce::PNGImageFormat png;
                    expect (png.writeImageToStream (sessionSnap, out));
                }

                tnEditor->setSessionViewActive (false);
                tnEditor->showHelpOverlay();
                auto helpSnap = editor->createComponentSnapshot (editor->getLocalBounds());
                expect (helpSnap.isValid());

                const auto helpSnapPath = juce::SystemStats::getEnvironmentVariable ("TRACKNOTES_HELP_SNAPSHOT_PATH", {});
                if (helpSnapPath.isNotEmpty())
                {
                    juce::File outFile (helpSnapPath);
                    outFile.deleteFile();
                    juce::FileOutputStream out (outFile);
                    juce::PNGImageFormat png;
                    expect (png.writeImageToStream (helpSnap, out));
                }
            }

            // Also verify compact stacked layout
            editor->setBounds (0, 0, 660, 480);
            auto compactSnap = editor->createComponentSnapshot (editor->getLocalBounds());
            expect (compactSnap.isValid());
        }

        imgFile1.deleteFile();
        imgFile2.deleteFile();
    }
};

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    TrackNotesUnitTests tests;
    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTests ({ &tests });

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        const auto* res = runner.getResult (i);
        failures += res->failures;
    }

    if (failures == 0)
        std::cout << "ALL TRACKNOTES TESTS PASSED!" << std::endl;
    else
        std::cerr << "TRACKNOTES TESTS FAILED: " << failures << " failure(s)." << std::endl;

    return failures == 0 ? 0 : 1;
}
