#include "Model/ImageCompressor.h"
#include "Model/InstanceRegistry.h"
#include "Model/NoteDocument.h"
#include "Model/SessionPdfExporter.h"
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

    void testEditorInstantiationAndSnapshot()
    {
        beginTest ("Plugin editor instantiation, resize, and rendering");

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
        proc.setTitle ("Voce Lead - Catena Hardware", false);
        proc.setNotes (
            "Microfono: Neumann U87 (Cardioide, pad OFF)\n"
            "Preamp: Neve 1073 - Gain +40dB, HPF 80Hz\n"
            "Compressore: 1176 Rev A - Ratio 4:1, Attack 3, Release 7\n"
            "Note: distanza 18cm dal pop filter. Ripetere stesso gain sui ritornelli.",
            false);

        juce::String id1, id2;
        expect (proc.addImageFromFile (imgFile1, &id1).success);
        expect (proc.addImageFromFile (imgFile2, &id2).success);
        expect (proc.updateImageCaption (id1, "1176 Rev A - Settaggio"));
        expect (proc.updateImageCaption (id2, "Neve 1073 + EQ"));

        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        expect (editor != nullptr);

        if (editor != nullptr)
        {
            editor->setBounds (0, 0, 900, 580);
            auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds());
            expect (snapshot.isValid());
            expectEquals (snapshot.getWidth(), 900);
            expectEquals (snapshot.getHeight(), 580);

            const auto snapshotPath = juce::SystemStats::getEnvironmentVariable ("TRACKNOTES_SNAPSHOT_PATH", {});
            if (snapshotPath.isNotEmpty())
            {
                juce::File outFile (snapshotPath);
                outFile.deleteFile();
                juce::FileOutputStream out (outFile);
                juce::PNGImageFormat png;
                expect (png.writeImageToStream (snapshot, out));
            }

            // Verify Help overlay with Ko-fi link renders cleanly
            if (auto* tnEditor = dynamic_cast<TrackNotesAudioProcessorEditor*> (editor.get()))
            {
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
            editor->setBounds (0, 0, 640, 480);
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
