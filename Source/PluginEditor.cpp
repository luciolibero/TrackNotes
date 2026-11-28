#include "PluginEditor.h"
#include "Model/ImageCompressor.h"

TrackNotesAudioProcessorEditor::TrackNotesAudioProcessorEditor (TrackNotesAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p)
{
    setLookAndFeel (&lookAndFeel);

    // Top Settings Bar
    settingsBar.onTitleChanged = [this] (const juce::String& newTitle)
    {
        if (isSyncingUi)
            return;

        processorRef.setTitle (newTitle, false);
        pendingHostNotify = true;
        startTimer (350);
        updateStatusBar();
    };

    settingsBar.onPresetChanged = [this] (tracknotes::CompressionPreset preset)
    {
        if (isSyncingUi)
            return;

        processorRef.setCompressionPreset (preset);
        showStatusMessage ("Preset compressione impostato: " + tracknotes::CompressionSettings::getPresetDisplayName (preset));
    };

    settingsBar.getSessionInstanceCount = [this] { return processorRef.getActiveSessionInstanceCount(); };
    settingsBar.onRecompressClicked = [this] { recompressExistingImages(); };
    settingsBar.onExportCardClicked = [this] { openExportCardChooser(); };
    settingsBar.onExportPdfChosen = [this] (bool wholeSession, tracknotes::PdfContentMode mode)
    {
        openExportPdfChooser (wholeSession, mode);
    };
    settingsBar.onImportChosen = [this] (bool merge) { openImportChooser (merge); };
    settingsBar.onHelpClicked = [this] { showHelpOverlay(); };
    addAndMakeVisible (settingsBar);

    // Notes Panel
    notesHeaderLabel.setText ("NOTE TRACCIA", juce::dontSendNotification);
    notesHeaderLabel.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    notesHeaderLabel.setColour (juce::Label::textColourId, tracknotes::theme::textSecondary);
    addAndMakeVisible (notesHeaderLabel);

    clearNotesButton.setTooltip ("Svuota il testo delle note (non elimina le immagini)");
    clearNotesButton.onClick = [this]
    {
        if (notesEditor.getText().isEmpty())
            return;

        notesEditor.clear();
        processorRef.setNotes ({}, true);
        updateStatusBar();
        showStatusMessage ("Note testuali svuotate.");
    };
    addAndMakeVisible (clearNotesButton);

    notesEditor.setMultiLine (true, true);
    notesEditor.setReturnKeyStartsNewLine (true);
    notesEditor.setTabKeyUsedAsCharacter (true);
    notesEditor.setScrollbarsShown (true);
    notesEditor.setFont (juce::Font (juce::FontOptions (14.0f)));
    notesEditor.setIndents (10, 10);
    notesEditor.setLineSpacing (1.35f);
    notesEditor.setTextToShowWhenEmpty (
        "Annota qui i settaggi della traccia:\n"
        "- Microfono, posizione, distanza\n"
        "- Preamplificatore / outboard / pedali\n"
        "- Preset synth / amplificatore / accordatura\n"
        "- Note di mix o recall per sessioni future...\n\n"
        "Tutto viene salvato automaticamente nel file della DAW.",
        tracknotes::theme::textMuted);
    notesEditor.onTextChange = [this]
    {
        if (isSyncingUi)
            return;

        processorRef.setNotes (notesEditor.getText(), false);
        pendingHostNotify = true;
        startTimer (350);
        updateStatusBar();
    };
    addAndMakeVisible (notesEditor);

    // Image Gallery
    gallery.onAddImageClicked = [this] { openAddImageChooser(); };
    gallery.onImageClicked = [this] (size_t index)
    {
        auto doc = processorRef.getDocumentCopy();
        lightbox.openWithImages (doc.images, index);
    };
    gallery.onDeleteImageClicked = [this] (const juce::String& imageId)
    {
        if (processorRef.removeImage (imageId))
        {
            syncFromProcessor();
            showStatusMessage ("Immagine rimossa dalla scheda.");
        }
    };
    gallery.onMoveImageClicked = [this] (size_t fromIndex, size_t toIndex)
    {
        if (processorRef.moveImage (fromIndex, toIndex))
            syncFromProcessor();
    };
    addAndMakeVisible (gallery);

    // Status bar
    brandLabel.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    brandLabel.setColour (juce::Label::textColourId, tracknotes::theme::accent);
    brandLabel.setText (juce::String::fromUTF8 ("TrackNotes \xc2\xb7 Lucio Ardito"), juce::dontSendNotification);
    addAndMakeVisible (brandLabel);

    statusMessageLabel.setFont (juce::Font (juce::FontOptions (11.5f)));
    statusMessageLabel.setColour (juce::Label::textColourId, tracknotes::theme::textSecondary);
    statusMessageLabel.setText ("Salvataggio automatico nel file della DAW attivo", juce::dontSendNotification);
    addAndMakeVisible (statusMessageLabel);

    footprintLabel.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    footprintLabel.setColour (juce::Label::textColourId, tracknotes::theme::textSecondary);
    footprintLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (footprintLabel);

    // Lightbox Overlay (always on top)
    lightbox.onCaptionChanged = [this] (const juce::String& imageId, const juce::String& newCaption)
    {
        processorRef.updateImageCaption (imageId, newCaption);
    };
    lightbox.onRotateRequested = [this] (const juce::String& imageId, tracknotes::NoteImage& updatedImage) -> bool
    {
        if (! processorRef.rotateImage90CW (imageId))
            return false;

        auto doc = processorRef.getDocumentCopy();
        if (const auto* found = doc.findImageById (imageId))
        {
            updatedImage = *found;
            updateStatusBar();
            showStatusMessage ("Immagine ruotata di 90 gradi.");
            return true;
        }
        return false;
    };
    lightbox.onDeleteRequested = [this] (const juce::String& imageId)
    {
        if (processorRef.removeImage (imageId))
        {
            syncFromProcessor();
            showStatusMessage ("Immagine rimossa dalla scheda.");
        }
    };
    lightbox.onSaveCopyRequested = [this] (const tracknotes::NoteImage& image)
    {
        openSaveImageCopyChooser (image);
    };
    lightbox.onClosed = [this]
    {
        syncFromProcessor();
    };
    addChildComponent (lightbox);
    addChildComponent (helpOverlay);

    processorRef.addDocumentListener (this);
    tracknotes::InstanceRegistry::getInstance().addListener (this);
    syncFromProcessor();

    setResizable (true, true);
    setResizeLimits (620, 440, 1600, 1100);
    setSize (900, 580);
}

TrackNotesAudioProcessorEditor::~TrackNotesAudioProcessorEditor()
{
    stopTimer();
    if (pendingHostNotify)
        processorRef.notifyHostStateChanged();

    tracknotes::InstanceRegistry::getInstance().removeListener (this);
    processorRef.removeDocumentListener (this);
    setLookAndFeel (nullptr);
}

void TrackNotesAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (tracknotes::theme::bgMain);

    // Notes panel card background
    if (! notesPanelBounds.isEmpty())
    {
        g.setColour (tracknotes::theme::bgPanel);
        g.fillRoundedRectangle (notesPanelBounds.toFloat(), 8.0f);
        g.setColour (tracknotes::theme::border);
        g.drawRoundedRectangle (notesPanelBounds.toFloat().reduced (0.5f), 8.0f, 1.0f);
    }

    // Bottom status bar background
    auto footer = getLocalBounds().removeFromBottom (26);
    g.setColour (tracknotes::theme::bgHeader);
    g.fillRect (footer);
    g.setColour (tracknotes::theme::border);
    g.drawHorizontalLine (footer.getY(), 0.0f, static_cast<float> (getWidth()));
}

void TrackNotesAudioProcessorEditor::paintOverChildren (juce::Graphics& g)
{
    if (! isDragOver)
        return;

    auto bounds = getLocalBounds().reduced (10).toFloat();
    g.setColour (tracknotes::theme::bgMain.withAlpha (0.82f));
    g.fillRoundedRectangle (bounds, 10.0f);

    juce::Path dashed;
    dashed.addRoundedRectangle (bounds.reduced (4.0f), 8.0f);
    const float dashes[2] = { 8.0f, 6.0f };
    juce::PathStrokeType stroke (2.2f);
    stroke.createDashedStroke (dashed, dashed, dashes, 2);
    g.setColour (tracknotes::theme::accent);
    g.fillPath (dashed);

    g.setColour (tracknotes::theme::textPrimary);
    g.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    g.drawText ("Rilascia immagini o file .tracknotes qui",
                bounds, juce::Justification::centred, false);
}

void TrackNotesAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    settingsBar.setBounds (area.removeFromTop (52));

    auto footer = area.removeFromBottom (26).reduced (12, 2);
    footer.removeFromRight (14); // clearance for resizable corner handle
    brandLabel.setBounds (footer.removeFromLeft (168));
    footer.removeFromLeft (8);
    footprintLabel.setBounds (footer.removeFromRight (320));
    statusMessageLabel.setBounds (footer);

    auto body = area.reduced (12, 10);
    const int gap = 12;

    if (body.getWidth() >= 680)
    {
        const int notesWidth = juce::jlimit (250, 440, static_cast<int> (body.getWidth() * 0.43f));
        notesPanelBounds = body.removeFromLeft (notesWidth);
        body.removeFromLeft (gap);
        gallery.setBounds (body);
    }
    else
    {
        const int notesHeight = static_cast<int> (body.getHeight() * 0.44f);
        notesPanelBounds = body.removeFromTop (notesHeight);
        body.removeFromTop (gap);
        gallery.setBounds (body);
    }

    auto notesInner = notesPanelBounds.reduced (10, 8);
    auto notesTop = notesInner.removeFromTop (28);
    clearNotesButton.setBounds (notesTop.removeFromRight (64));
    notesHeaderLabel.setBounds (notesTop);
    notesInner.removeFromTop (6);
    notesEditor.setBounds (notesInner);

    lightbox.setBounds (getLocalBounds());
    helpOverlay.setBounds (getLocalBounds());
}

void TrackNotesAudioProcessorEditor::showHelpOverlay()
{
    helpOverlay.open();
}

bool TrackNotesAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& path : files)
    {
        juce::File f (path);
        if (isSupportedImageFile (f) || isCardFile (f))
            return true;
    }
    return false;
}

void TrackNotesAudioProcessorEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    isDragOver = true;
    repaint();
}

void TrackNotesAudioProcessorEditor::fileDragExit (const juce::StringArray&)
{
    isDragOver = false;
    repaint();
}

void TrackNotesAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    isDragOver = false;
    repaint();

    juce::Array<juce::File> fileList;
    for (const auto& path : files)
        fileList.add (juce::File (path));

    handleDroppedOrSelectedFiles (fileList);
}

void TrackNotesAudioProcessorEditor::documentChangedFromHost()
{
    if (lightbox.isOpen())
        lightbox.close();
    syncFromProcessor();
    showStatusMessage ("Scheda caricata dal progetto DAW.");
}

void TrackNotesAudioProcessorEditor::instanceCountChanged (size_t)
{
    updateStatusBar();
}

void TrackNotesAudioProcessorEditor::timerCallback()
{
    stopTimer();
    if (pendingHostNotify)
    {
        pendingHostNotify = false;
        processorRef.notifyHostStateChanged();
    }
}

void TrackNotesAudioProcessorEditor::syncFromProcessor()
{
    const juce::ScopedValueSetter<bool> guard (isSyncingUi, true);
    const auto doc = processorRef.getDocumentCopy();

    settingsBar.setTitleText (doc.title, false);
    const auto dawName = processorRef.getDawTrackName().trim();
    if (dawName.isNotEmpty())
        settingsBar.setTitlePlaceholder ("Traccia DAW: " + dawName + " (inserisci titolo opzionale)...");
    else
        settingsBar.setTitlePlaceholder ("Titolo traccia o setup (es. Voce Lead - U87 -> 1073 -> 1176)...");

    settingsBar.setCompressionPreset (doc.compressionPreset, false);
    settingsBar.setRecompressEnabled (! doc.images.empty());

    if (notesEditor.getText() != doc.notes)
        notesEditor.setText (doc.notes, juce::dontSendNotification);

    gallery.setImages (doc.images);
    updateStatusBar();
}

void TrackNotesAudioProcessorEditor::updateStatusBar()
{
    const auto doc = processorRef.getDocumentCopy();
    const size_t imgCount = doc.images.size();
    const size_t estimatedBytes = doc.getEstimatedStateBytes();
    const size_t sessionCount = std::max<size_t> (1, processorRef.getActiveSessionInstanceCount());
    const auto sep = juce::String::fromUTF8 ("  \xc2\xb7  ");

    juce::String summary;
    summary << "Sessione: " << static_cast<int> (sessionCount)
            << (sessionCount == 1 ? " traccia" : " tracce")
            << sep << "DAW: " << tracknotes::ImageCompressor::formatByteSize (estimatedBytes)
            << sep << static_cast<int> (imgCount) << (imgCount == 1 ? " foto" : " foto");
    footprintLabel.setText (summary, juce::dontSendNotification);
}

void TrackNotesAudioProcessorEditor::showStatusMessage (const juce::String& message, bool isError)
{
    statusMessageLabel.setColour (juce::Label::textColourId,
                                  isError ? tracknotes::theme::danger : tracknotes::theme::success);
    statusMessageLabel.setText (message, juce::dontSendNotification);
}

void TrackNotesAudioProcessorEditor::openAddImageChooser()
{
    activeChooser = std::make_unique<juce::FileChooser> (
        "Seleziona una o piu' immagini di settaggi",
        juce::File::getSpecialLocation (juce::File::userPicturesDirectory),
        "*.png;*.jpg;*.jpeg;*.gif;*.bmp;*.tif;*.tiff");

    const auto chooserFlags = juce::FileBrowserComponent::openMode
                     | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::canSelectMultipleItems;

    juce::Component::SafePointer<TrackNotesAudioProcessorEditor> safeThis (this);
    activeChooser->launchAsync (chooserFlags, [safeThis] (const juce::FileChooser& chooser)
    {
        if (safeThis == nullptr)
            return;

        auto selected = chooser.getResults();
        if (! selected.isEmpty())
            safeThis->handleDroppedOrSelectedFiles (selected);
    });
}

void TrackNotesAudioProcessorEditor::handleDroppedOrSelectedFiles (const juce::Array<juce::File>& files)
{
    int addedImages = 0;
    size_t totalOriginalBytes = 0;
    size_t totalCompressedBytes = 0;
    juce::String lastError;
    bool importedCard = false;

    for (const auto& file : files)
    {
        if (isCardFile (file))
        {
            if (processorRef.importDocumentFromFile (file, false))
                importedCard = true;
            else
                lastError = "File .tracknotes non valido: " + file.getFileName();
            continue;
        }

        if (! isSupportedImageFile (file))
            continue;

        auto result = processorRef.addImageFromFile (file);
        if (result.success)
        {
            ++addedImages;
            totalOriginalBytes += result.originalBytes;
            totalCompressedBytes += result.jpegData.getSize();
        }
        else
        {
            lastError = result.errorMessage;
        }
    }

    syncFromProcessor();

    if (addedImages > 0)
    {
        juce::String msg;
        msg << (addedImages == 1 ? "Immagine aggiunta: " : juce::String (addedImages) + " immagini aggiunte: ")
            << tracknotes::ImageCompressor::formatByteSize (totalOriginalBytes)
            << " -> "
            << tracknotes::ImageCompressor::formatByteSize (totalCompressedBytes);

        if (totalOriginalBytes > 0 && totalCompressedBytes < totalOriginalBytes)
        {
            const int pct = juce::roundToInt (100.0 * (1.0 - static_cast<double> (totalCompressedBytes)
                                                             / static_cast<double> (totalOriginalBytes)));
            msg << " (-" << pct << "%)";
        }
        showStatusMessage (msg, false);
    }
    else if (importedCard)
    {
        showStatusMessage ("Scheda .tracknotes caricata correttamente.");
    }
    else if (lastError.isNotEmpty())
    {
        showStatusMessage (lastError, true);
    }
}

void TrackNotesAudioProcessorEditor::openExportCardChooser()
{
    auto doc = processorRef.getDocumentCopy();
    juce::String defaultName = doc.title.trim().isNotEmpty()
                                   ? juce::File::createLegalFileName (doc.title.trim())
                                   : "SchedaTraccia";
    if (! defaultName.endsWithIgnoreCase (tracknotes::NoteDocument::kFileExtension))
        defaultName << tracknotes::NoteDocument::kFileExtension;

    auto initialFile = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                           .getChildFile (defaultName);

    activeChooser = std::make_unique<juce::FileChooser> (
        "Esporta scheda TrackNotes",
        initialFile,
        "*.tracknotes");

    const auto chooserFlags = juce::FileBrowserComponent::saveMode
                     | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::warnAboutOverwriting;

    juce::Component::SafePointer<TrackNotesAudioProcessorEditor> safeThis (this);
    activeChooser->launchAsync (chooserFlags, [safeThis] (const juce::FileChooser& chooser)
    {
        if (safeThis == nullptr)
            return;

        auto target = chooser.getResult();
        if (target == juce::File())
            return;

        if (! target.hasFileExtension (tracknotes::NoteDocument::kFileExtension))
            target = target.withFileExtension (tracknotes::NoteDocument::kFileExtension);

        if (safeThis->processorRef.exportDocumentToFile (target))
            safeThis->showStatusMessage ("Scheda esportata in " + target.getFileName());
        else
            safeThis->showStatusMessage ("Errore durante l'esportazione della scheda.", true);
    });
}

void TrackNotesAudioProcessorEditor::openExportPdfChooser (bool wholeSession, tracknotes::PdfContentMode mode)
{
    const auto dateTag = juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M");
    juce::String defaultName;

    if (wholeSession)
    {
        defaultName = "TrackNotes_Sessione_" + dateTag + ".pdf";
    }
    else
    {
        const auto snap = processorRef.captureTrackSnapshot();
        defaultName = juce::File::createLegalFileName (snap.getDisplayHeading()) + ".pdf";
    }

    auto initialFile = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                           .getChildFile (defaultName);

    activeChooser = std::make_unique<juce::FileChooser> (
        wholeSession ? "Esporta PDF di tutta la sessione DAW" : "Esporta PDF della traccia corrente",
        initialFile,
        "*.pdf");

    const auto chooserFlags = juce::FileBrowserComponent::saveMode
                     | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::warnAboutOverwriting;

    juce::Component::SafePointer<TrackNotesAudioProcessorEditor> safeThis (this);
    activeChooser->launchAsync (chooserFlags, [safeThis, wholeSession, mode] (const juce::FileChooser& chooser)
    {
        if (safeThis == nullptr)
            return;

        auto target = chooser.getResult();
        if (target == juce::File())
            return;

        if (! target.hasFileExtension (".pdf"))
            target = target.withFileExtension (".pdf");

        std::vector<tracknotes::TrackSnapshot> tracks;
        if (wholeSession)
            tracks = safeThis->processorRef.captureAllSessionSnapshots();
        else
            tracks.push_back (safeThis->processorRef.captureTrackSnapshot());

        tracknotes::PdfExportOptions opts;
        opts.contentMode = mode;
        opts.sessionTitle = wholeSession
                                ? "TRACKNOTES - SESSION RECALL SHEET"
                                : ("TRACKNOTES - " + tracks.front().getDisplayHeading());

        juce::String error;
        if (tracknotes::SessionPdfExporter::exportToPdf (target, tracks, opts, &error))
        {
            const auto fileBytes = static_cast<size_t> (std::max<juce::int64> (0, target.getSize()));
            juce::String msg;
            msg << "PDF esportato (" << static_cast<int> (tracks.size())
                << (tracks.size() == 1 ? " traccia, " : " tracce, ")
                << tracknotes::ImageCompressor::formatByteSize (fileBytes)
                << "): " << target.getFileName();
            safeThis->showStatusMessage (msg, false);
        }
        else
        {
            safeThis->showStatusMessage (error.isNotEmpty() ? error : "Errore durante l'esportazione PDF.", true);
        }
    });
}

void TrackNotesAudioProcessorEditor::openImportChooser (bool mergeWithExisting)
{
    activeChooser = std::make_unique<juce::FileChooser> (
        mergeWithExisting ? "Unisci scheda TrackNotes" : "Importa scheda TrackNotes",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
        "*.tracknotes");

    const auto chooserFlags = juce::FileBrowserComponent::openMode
                     | juce::FileBrowserComponent::canSelectFiles;

    juce::Component::SafePointer<TrackNotesAudioProcessorEditor> safeThis (this);
    activeChooser->launchAsync (chooserFlags, [safeThis, mergeWithExisting] (const juce::FileChooser& chooser)
    {
        if (safeThis == nullptr)
            return;

        auto source = chooser.getResult();
        if (source == juce::File())
            return;

        if (safeThis->processorRef.importDocumentFromFile (source, mergeWithExisting))
        {
            safeThis->syncFromProcessor();
            safeThis->showStatusMessage (mergeWithExisting
                                             ? "Scheda unita a note e immagini correnti."
                                             : "Scheda importata da " + source.getFileName());
        }
        else
        {
            safeThis->showStatusMessage ("Impossibile leggere il file .tracknotes selezionato.", true);
        }
    });
}

void TrackNotesAudioProcessorEditor::openSaveImageCopyChooser (const tracknotes::NoteImage& image)
{
    auto jpegCopy = image.jpegData;
    juce::String fileName = image.caption.trim().isNotEmpty()
                                ? juce::File::createLegalFileName (image.caption.trim())
                                : "settaggio";
    fileName << ".jpg";

    auto initialFile = juce::File::getSpecialLocation (juce::File::userPicturesDirectory)
                           .getChildFile (fileName);

    activeChooser = std::make_unique<juce::FileChooser> (
        "Salva copia JPEG",
        initialFile,
        "*.jpg;*.jpeg");

    const auto chooserFlags = juce::FileBrowserComponent::saveMode
                     | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::warnAboutOverwriting;

    juce::Component::SafePointer<TrackNotesAudioProcessorEditor> safeThis (this);
    activeChooser->launchAsync (chooserFlags, [safeThis, jpegCopy] (const juce::FileChooser& chooser)
    {
        if (safeThis == nullptr)
            return;

        auto target = chooser.getResult();
        if (target == juce::File())
            return;

        if (! target.hasFileExtension (".jpg") && ! target.hasFileExtension (".jpeg"))
            target = target.withFileExtension (".jpg");

        if (target.replaceWithData (jpegCopy.getData(), jpegCopy.getSize()))
            safeThis->showStatusMessage ("Copia immagine salvata: " + target.getFileName());
        else
            safeThis->showStatusMessage ("Errore durante il salvataggio della copia.", true);
    });
}

void TrackNotesAudioProcessorEditor::recompressExistingImages()
{
    const auto beforeDoc = processorRef.getDocumentCopy();
    if (beforeDoc.images.empty())
        return;

    const size_t beforeBytes = beforeDoc.getTotalImageBytes();
    const int updated = processorRef.recompressAllImages (beforeDoc.compressionPreset);
    const auto afterDoc = processorRef.getDocumentCopy();
    const size_t afterBytes = afterDoc.getTotalImageBytes();

    syncFromProcessor();

    juce::String msg;
    msg << "Ricompattate " << updated << " immagini: "
        << tracknotes::ImageCompressor::formatByteSize (beforeBytes)
        << " -> "
        << tracknotes::ImageCompressor::formatByteSize (afterBytes);
    showStatusMessage (msg);
}

bool TrackNotesAudioProcessorEditor::isSupportedImageFile (const juce::File& file)
{
    return file.existsAsFile()
        && file.hasFileExtension ("png;jpg;jpeg;gif;bmp;tif;tiff");
}

bool TrackNotesAudioProcessorEditor::isCardFile (const juce::File& file)
{
    return file.existsAsFile()
        && file.hasFileExtension (tracknotes::NoteDocument::kFileExtension);
}
