#include "PluginEditor.h"
#include "Model/AudioMemoCodec.h"
#include "Model/ImageCompressor.h"
#include "Model/StudioTemplates.h"

TrackNotesAudioProcessorEditor::TrackNotesAudioProcessorEditor (TrackNotesAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p),
      sessionOverview (p.getInstanceNumber())
{
    setLookAndFeel (&lookAndFeel);

    // Top Settings Bar
    settingsBar.onViewModeChanged = [this] (bool showSession)
    {
        setSessionViewActive (showSession);
    };

    settingsBar.onTitleChanged = [this] (const juce::String& newTitle)
    {
        if (isSyncingUi)
            return;

        processorRef.setTitle (newTitle, false);
        pendingHostNotify = true;
        startTimer (kHostDebounceTimerId, 350);
        updateStatusBar();
    };

    settingsBar.onPresetChanged = [this] (tracknotes::CompressionPreset preset)
    {
        if (isSyncingUi)
            return;

        processorRef.setCompressionPreset (preset);
        showStatusMessage (tracknotes::tr ("Preset compressione impostato: ", "Compression preset set: ")
                           + tracknotes::CompressionSettings::getPresetDisplayName (preset));
    };

    settingsBar.getSessionInstanceCount = [this] { return processorRef.getActiveSessionInstanceCount(); };
    settingsBar.onRecompressClicked = [this] { recompressExistingImages(); };
    settingsBar.onExportCardClicked = [this] { openExportCardChooser(); };
    settingsBar.onExportPdfChosen = [this] (bool wholeSession, tracknotes::PdfContentMode mode)
    {
        openExportPdfChooser (wholeSession, mode);
    };
    settingsBar.onImportChosen = [this] (bool merge) { openImportChooser (merge); };
    settingsBar.onQrClicked = [this] { showWifiQrOverlay(); };
    settingsBar.onLanguageToggleClicked = []
    {
        tracknotes::Localization::getInstance().toggleLanguage();
    };
    settingsBar.onHelpClicked = [this] { showHelpOverlay(); };
    addAndMakeVisible (settingsBar);

    // Notes Panel
    notesHeaderLabel.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    notesHeaderLabel.setColour (juce::Label::textColourId, tracknotes::theme::textSecondary);
    addAndMakeVisible (notesHeaderLabel);

    templateButton.setColour (juce::TextButton::buttonColourId, tracknotes::theme::bgCard);
    templateButton.onClick = [this] { showTemplateMenu(); };
    addAndMakeVisible (templateButton);

    clearNotesButton.onClick = [this]
    {
        if (notesEditor.getText().isEmpty())
            return;

        notesEditor.clear();
        processorRef.setNotes ({}, true);
        updateStatusBar();
        showStatusMessage (tracknotes::tr ("Note testuali svuotate.", "Text notes cleared."));
    };
    addAndMakeVisible (clearNotesButton);

    statusSelector.onChange = [this]
    {
        if (isSyncingUi)
            return;

        const auto newStatus = tracknotes::clampTrackStatus (statusSelector.getSelectedId() - 1);
        processorRef.setTrackStatus (newStatus);
        updateStatusBar();
        showStatusMessage (tracknotes::tr ("Stato traccia: ", "Track status: ")
                           + tracknotes::getTrackStatusDisplayName (newStatus));
    };
    addAndMakeVisible (statusSelector);

    tagBar.onTagAdded = [this] (const juce::String& tag)
    {
        if (processorRef.addTag (tag))
        {
            syncFromProcessor();
            showStatusMessage (tracknotes::tr ("Tag aggiunto: #", "Tag added: #") + tag);
        }
    };
    tagBar.onTagRemoved = [this] (const juce::String& tag)
    {
        if (processorRef.removeTag (tag))
        {
            syncFromProcessor();
            showStatusMessage (tracknotes::tr ("Tag rimosso: #", "Tag removed: #") + tag);
        }
    };
    addAndMakeVisible (tagBar);

    notesEditor.setMultiLine (true, true);
    notesEditor.setReturnKeyStartsNewLine (true);
    notesEditor.setTabKeyUsedAsCharacter (true);
    notesEditor.setScrollbarsShown (true);
    notesEditor.setFont (juce::Font (juce::FontOptions (13.8f)));
    notesEditor.setIndents (10, 9);
    notesEditor.setLineSpacing (1.32f);
    notesEditor.onTextChange = [this]
    {
        if (isSyncingUi)
            return;

        processorRef.setNotes (notesEditor.getText(), false);
        pendingHostNotify = true;
        startTimer (kHostDebounceTimerId, 350);
        updateStatusBar();
    };
    addAndMakeVisible (notesEditor);

    checklistPanel.onItemAdded = [this] (const juce::String& text)
    {
        if (processorRef.addChecklistItem (text).isNotEmpty())
        {
            syncFromProcessor();
            resized();
        }
    };
    checklistPanel.onItemToggled = [this] (const juce::String& itemId, bool checked)
    {
        if (processorRef.setChecklistItemChecked (itemId, checked))
            syncFromProcessor();
    };
    checklistPanel.onItemRemoved = [this] (const juce::String& itemId)
    {
        if (processorRef.removeChecklistItem (itemId))
        {
            syncFromProcessor();
            resized();
        }
    };
    addAndMakeVisible (checklistPanel);

    // Image Gallery
    gallery.onAddImageClicked = [this] { openAddImageChooser(); };
    gallery.onImageClicked = [this] (size_t index)
    {
        openLightboxForImage (index);
    };
    gallery.onDeleteImageClicked = [this] (const juce::String& imageId)
    {
        if (processorRef.removeImage (imageId))
        {
            syncFromProcessor();
            showStatusMessage (tracknotes::tr ("Immagine rimossa dalla scheda.", "Image removed from track card."));
        }
    };
    gallery.onMoveImageClicked = [this] (size_t fromIndex, size_t toIndex)
    {
        if (processorRef.moveImage (fromIndex, toIndex))
            syncFromProcessor();
    };
    addAndMakeVisible (gallery);

    // Audio Memo Panel (docked neatly under Photo Gallery)
    audioMemoPanel.onToggleRecordClicked = [this] { toggleDawAudioRecording(); };
    audioMemoPanel.onImportAudioClicked  = [this] { openImportAudioChooser(); };
    audioMemoPanel.onPlayStopClicked = [this] (const juce::String& memoId)
    {
        if (processorRef.isPlayingAudioMemo() && processorRef.getPlayingAudioMemoId() == memoId)
        {
            processorRef.stopAudioMemoPlayback();
            audioMemoPanel.setPlaybackState ({}, 0.0f);
            return;
        }

        if (processorRef.playAudioMemo (memoId))
        {
            lastAudioHeartbeat = processorRef.getAudioHeartbeat();
            audioMemoPanel.setPlaybackState (memoId, 0.0f);
            startTimer (kAudioPollTimerId, 60);
            showStatusMessage (tracknotes::tr ("Riproduzione nota vocale sul bus della traccia DAW...",
                                               "Playing voice memo through DAW track output..."));
        }
    };
    audioMemoPanel.onExportWavClicked = [this] (const tracknotes::AudioMemo& memo)
    {
        openExportAudioWavChooser (memo);
    };
    audioMemoPanel.onDeleteClicked = [this] (const juce::String& memoId)
    {
        if (processorRef.removeAudioMemo (memoId))
        {
            syncFromProcessor();
            resized();
            showStatusMessage (tracknotes::tr ("Nota vocale rimossa.", "Audio memo deleted."));
        }
    };
    addAndMakeVisible (audioMemoPanel);

    // Session Overview (hidden until Session tab is selected)
    sessionOverview.onOpenLightbox = [this] (int targetInstanceNum, const std::vector<tracknotes::NoteImage>& imgs, size_t idx)
    {
        lightboxTargetInstanceNum = targetInstanceNum;
        lightbox.openWithImages (imgs, idx);
    };
    sessionOverview.onExportFilteredPdf = [this] (const std::vector<tracknotes::TrackSnapshot>& tracks,
                                                  tracknotes::PdfContentMode mode,
                                                  const juce::String& suffix)
    {
        openExportCustomTracksPdfChooser (tracks, mode, suffix);
    };
    sessionOverview.onStatusMessage = [this] (const juce::String& msg)
    {
        showStatusMessage (msg, false);
    };
    addChildComponent (sessionOverview);

    // Status bar
    brandLabel.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    brandLabel.setColour (juce::Label::textColourId, tracknotes::theme::accent);
    brandLabel.setText ("TrackNotes by CQLab", juce::dontSendNotification);
    addAndMakeVisible (brandLabel);

    statusMessageLabel.setFont (juce::Font (juce::FontOptions (11.5f)));
    statusMessageLabel.setColour (juce::Label::textColourId, tracknotes::theme::textSecondary);
    addAndMakeVisible (statusMessageLabel);

    footprintLabel.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    footprintLabel.setColour (juce::Label::textColourId, tracknotes::theme::textSecondary);
    footprintLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (footprintLabel);

    // Lightbox Overlay (always on top)
    lightbox.onCaptionChanged = [this] (const juce::String& imageId, const juce::String& newCaption)
    {
        const int targetInst = (lightboxTargetInstanceNum > 0) ? lightboxTargetInstanceNum : processorRef.getInstanceNumber();
        tracknotes::InstanceRegistry::getInstance().withProcessorByNumber (targetInst,
            [&] (TrackNotesAudioProcessor& proc) { proc.updateImageCaption (imageId, newCaption); });
    };
    lightbox.onAnnotationsChanged = [this] (const juce::String& imageId,
                                            const std::vector<tracknotes::PhotoAnnotation>& anns)
    {
        const int targetInst = (lightboxTargetInstanceNum > 0) ? lightboxTargetInstanceNum : processorRef.getInstanceNumber();
        tracknotes::InstanceRegistry::getInstance().withProcessorByNumber (targetInst,
            [&] (TrackNotesAudioProcessor& proc) { proc.setImageAnnotations (imageId, anns); });
        updateStatusBar();
    };
    lightbox.onRotateRequested = [this] (const juce::String& imageId, tracknotes::NoteImage& updatedImage) -> bool
    {
        const int targetInst = (lightboxTargetInstanceNum > 0) ? lightboxTargetInstanceNum : processorRef.getInstanceNumber();
        bool ok = false;
        tracknotes::InstanceRegistry::getInstance().withProcessorByNumber (targetInst,
            [&] (TrackNotesAudioProcessor& proc)
            {
                if (proc.rotateImage90CW (imageId))
                {
                    auto doc = proc.getDocumentCopy();
                    if (const auto* found = doc.findImageById (imageId))
                    {
                        updatedImage = *found;
                        ok = true;
                    }
                }
            });

        if (ok)
        {
            updateStatusBar();
            showStatusMessage (tracknotes::tr ("Immagine e annotazioni ruotate di 90 gradi.",
                                               "Image and annotations rotated 90 degrees."));
        }
        return ok;
    };
    lightbox.onDeleteRequested = [this] (const juce::String& imageId)
    {
        const int targetInst = (lightboxTargetInstanceNum > 0) ? lightboxTargetInstanceNum : processorRef.getInstanceNumber();
        bool removed = false;
        tracknotes::InstanceRegistry::getInstance().withProcessorByNumber (targetInst,
            [&] (TrackNotesAudioProcessor& proc) { removed = proc.removeImage (imageId); });

        if (removed)
        {
            syncFromProcessor();
            showStatusMessage (tracknotes::tr ("Immagine rimossa dalla scheda.", "Image removed from track card."));
        }
    };
    lightbox.onSaveCopyRequested = [this] (const tracknotes::NoteImage& image)
    {
        openSaveImageCopyChooser (image);
    };
    lightbox.onClosed = [this]
    {
        syncFromProcessor();
        if (sessionViewActive)
            sessionOverview.refreshFromRegistry();
    };
    addChildComponent (lightbox);

    // Wi-Fi QR Live Room Overlay
    wifiQrOverlay.onUploadReceived = [this] (const tracknotes::WifiUploadServer::UploadEvent& ev)
    {
        syncFromProcessor();
        resized();
        if (sessionViewActive)
            sessionOverview.refreshFromRegistry();
        showStatusMessage (tracknotes::tr ("Ricevuto via Wi-Fi su ", "Received via Wi-Fi on ")
                           + ev.trackHeading + ": " + ev.summary);
    };
    addChildComponent (wifiQrOverlay);

    addChildComponent (helpOverlay);

    processorRef.addDocumentListener (this);
    tracknotes::InstanceRegistry::getInstance().addListener (this);
    tracknotes::Localization::getInstance().addListener (this);

    refreshAllLanguageStrings();
    syncFromProcessor();

    setResizable (true, true);
    setResizeLimits (680, 480, 1600, 1100);
    setSize (960, 620);
}

TrackNotesAudioProcessorEditor::~TrackNotesAudioProcessorEditor()
{
    stopTimer (kHostDebounceTimerId);
    stopTimer (kAudioPollTimerId);
    wifiQrOverlay.closeAndStopServer();

    if (processorRef.isRecordingFromDawTrack())
        processorRef.stopRecordingFromDawTrack();

    if (pendingHostNotify)
        processorRef.notifyHostStateChanged();

    tracknotes::Localization::getInstance().removeListener (this);
    tracknotes::InstanceRegistry::getInstance().removeListener (this);
    processorRef.removeDocumentListener (this);
    setLookAndFeel (nullptr);
}

void TrackNotesAudioProcessorEditor::setSessionViewActive (bool active)
{
    sessionViewActive = active;
    settingsBar.setSessionViewActive (active);

    const bool showTrack = ! active;
    notesHeaderLabel.setVisible (showTrack);
    templateButton.setVisible (showTrack);
    clearNotesButton.setVisible (showTrack);
    statusSelector.setVisible (showTrack);
    tagBar.setVisible (showTrack);
    notesEditor.setVisible (showTrack);
    checklistPanel.setVisible (showTrack);
    gallery.setVisible (showTrack);
    audioMemoPanel.setVisible (showTrack);

    sessionOverview.setVisible (active);
    if (active)
        sessionOverview.refreshFromRegistry();
    else
        syncFromProcessor();

    resized();
    repaint();
}

void TrackNotesAudioProcessorEditor::refreshAllLanguageStrings()
{
    settingsBar.refreshLanguage();
    gallery.refreshLanguage();
    audioMemoPanel.refreshLanguage();
    lightbox.refreshLanguage();
    wifiQrOverlay.refreshLanguage();
    helpOverlay.refreshLanguage();
    tagBar.refreshLanguage();
    checklistPanel.refreshLanguage();
    sessionOverview.refreshLanguage();

    notesHeaderLabel.setText (tracknotes::tr ("NOTE TRACCIA", "TRACK NOTES"), juce::dontSendNotification);
    templateButton.setButtonText (tracknotes::tr ("Template v", "Templates v"));
    templateButton.setTooltip (tracknotes::tr ("Inserisci un template da studio o salva quello corrente",
                                               "Insert a studio template or save the current setup as a custom template"));

    clearNotesButton.setButtonText (tracknotes::tr ("Svuota", "Clear"));
    clearNotesButton.setTooltip (tracknotes::tr ("Svuota il testo delle note (non elimina le immagini)",
                                                 "Clear text notes (keeps attached photos)"));

    const int prevStatus = statusSelector.getSelectedId();
    statusSelector.clear (juce::dontSendNotification);
    statusSelector.addItem (tracknotes::tr ("Stato: Nessuno", "Status: None"), 1);
    statusSelector.addItem (tracknotes::getTrackStatusDisplayName (tracknotes::TrackStatus::ToRecord),   2);
    statusSelector.addItem (tracknotes::getTrackStatusDisplayName (tracknotes::TrackStatus::InProgress), 3);
    statusSelector.addItem (tracknotes::getTrackStatusDisplayName (tracknotes::TrackStatus::Redo),       4);
    statusSelector.addItem (tracknotes::getTrackStatusDisplayName (tracknotes::TrackStatus::Done),       5);
    statusSelector.setSelectedId (prevStatus > 0 ? prevStatus : 1, juce::dontSendNotification);
    statusSelector.setTooltip (tracknotes::tr ("Stato di lavorazione della traccia (visibile in Sessione e PDF)",
                                               "Track workflow status (shown in Session Overview and PDF)"));

    notesEditor.setTextToShowWhenEmpty (
        tracknotes::tr (
            "Annota qui i settaggi della traccia (oppure usa 'Template v'):\n"
            "- Microfono, posizione, distanza\n"
            "- Preamplificatore / outboard / pedali\n"
            "- Preset synth / amplificatore / accordatura\n"
            "- Note di mix o recall per sessioni future...\n\n"
            "Tutto viene salvato automaticamente nel file della DAW.",
            "Write your track recall notes here (or use 'Templates v'):\n"
            "- Microphone, placement, distance\n"
            "- Preamp / outboard / pedals\n"
            "- Synth patch / amp settings / tuning\n"
            "- Mix notes or session recall details...\n\n"
            "Everything is automatically saved inside your DAW project."),
        tracknotes::theme::textMuted);
    notesEditor.repaint();

    statusMessageLabel.setText (tracknotes::tr ("Salvataggio automatico nel file della DAW attivo",
                                                "Auto-save inside DAW session active"),
                                juce::dontSendNotification);

    syncFromProcessor();
    updateStatusBar();
    repaint();
}

void TrackNotesAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (tracknotes::theme::bgMain);

    if (! sessionViewActive && ! notesPanelBounds.isEmpty())
    {
        g.setColour (tracknotes::theme::bgPanel);
        g.fillRoundedRectangle (notesPanelBounds.toFloat(), 8.0f);
        g.setColour (tracknotes::theme::border);
        g.drawRoundedRectangle (notesPanelBounds.toFloat().reduced (0.5f), 8.0f, 1.0f);
    }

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
    g.drawText (tracknotes::tr ("Rilascia immagini, file audio (memo) o .tracknotes qui",
                                "Drop photos, audio memos, or .tracknotes files here"),
                bounds, juce::Justification::centred, false);
}

void TrackNotesAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    settingsBar.setBounds (area.removeFromTop (52));

    auto footer = area.removeFromBottom (26).reduced (12, 2);
    footer.removeFromRight (14); // clearance for resizable corner handle
    brandLabel.setBounds (footer.removeFromLeft (162));
    footer.removeFromLeft (8);
    footprintLabel.setBounds (footer.removeFromRight (340));
    statusMessageLabel.setBounds (footer);

    if (sessionViewActive)
    {
        sessionOverview.setBounds (area);
        notesPanelBounds = {};
    }
    else
    {
        auto body = area.reduced (12, 10);
        const int gap = 10;

        juce::Rectangle<int> rightCol;
        if (body.getWidth() >= 660)
        {
            const int notesWidth = juce::jlimit (290, 470, static_cast<int> (body.getWidth() * 0.44f));
            notesPanelBounds = body.removeFromLeft (notesWidth);
            body.removeFromLeft (gap);
            rightCol = body;
        }
        else
        {
            const int notesHeight = static_cast<int> (body.getHeight() * 0.46f);
            notesPanelBounds = body.removeFromTop (notesHeight);
            body.removeFromTop (gap);
            rightCol = body;
        }

        // Right column: Photo Gallery on top + compact AudioMemoPanel docked below
        const int memoH = audioMemoPanel.getPreferredHeight (std::max (42, rightCol.getHeight() / 3));
        audioMemoPanel.setBounds (rightCol.removeFromBottom (memoH));
        rightCol.removeFromBottom (8);
        gallery.setBounds (rightCol);

        // Left column: Notes header + Status/Tags + Notes editor + Checklist
        auto notesInner = notesPanelBounds.reduced (10, 8);
        auto notesTop = notesInner.removeFromTop (26);
        clearNotesButton.setBounds (notesTop.removeFromRight (58));
        notesTop.removeFromRight (6);
        templateButton.setBounds (notesTop.removeFromRight (88));
        notesTop.removeFromRight (6);
        notesHeaderLabel.setBounds (notesTop);

        notesInner.removeFromTop (6);
        auto metaRow = notesInner.removeFromTop (25);
        statusSelector.setBounds (metaRow.removeFromLeft (130));
        metaRow.removeFromLeft (6);
        tagBar.setBounds (metaRow);

        notesInner.removeFromTop (6);
        const int maxChecklistH = std::max (46, notesInner.getHeight() / 3);
        const int chkH = checklistPanel.getPreferredHeight (maxChecklistH);
        checklistPanel.setBounds (notesInner.removeFromBottom (chkH));
        notesInner.removeFromBottom (6);

        notesEditor.setBounds (notesInner);
    }

    lightbox.setBounds (getLocalBounds());
    wifiQrOverlay.setBounds (getLocalBounds());
    helpOverlay.setBounds (getLocalBounds());
}

void TrackNotesAudioProcessorEditor::showHelpOverlay()
{
    helpOverlay.open();
}

void TrackNotesAudioProcessorEditor::showWifiQrOverlay()
{
    wifiQrOverlay.openForInstance (processorRef.getInstanceNumber());
}

void TrackNotesAudioProcessorEditor::hideWifiQrOverlay()
{
    wifiQrOverlay.closeAndStopServer();
}

void TrackNotesAudioProcessorEditor::openLightboxForImage (size_t imageIndex)
{
    lightboxTargetInstanceNum = processorRef.getInstanceNumber();
    auto doc = processorRef.getDocumentCopy();
    if (! doc.images.empty())
        lightbox.openWithImages (doc.images, std::min (imageIndex, doc.images.size() - 1));
}

bool TrackNotesAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& path : files)
    {
        juce::File f (path);
        if (isSupportedImageFile (f) || isCardFile (f) || tracknotes::AudioMemoCodec::isSupportedAudioExtension (f))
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
    resized();
    if (sessionViewActive)
        sessionOverview.refreshFromRegistry();
    showStatusMessage (tracknotes::tr ("Scheda sincronizzata dalla DAW.", "Track card synced from DAW."));
}

void TrackNotesAudioProcessorEditor::instanceCountChanged (size_t totalInstances)
{
    settingsBar.setSessionInstanceCount (totalInstances);
    updateStatusBar();
    if (sessionViewActive)
        sessionOverview.refreshFromRegistry();
}

void TrackNotesAudioProcessorEditor::sessionDataChanged()
{
    updateStatusBar();
    if (sessionViewActive)
        sessionOverview.refreshFromRegistry();
}

void TrackNotesAudioProcessorEditor::languageChanged (tracknotes::Language)
{
    refreshAllLanguageStrings();
}

void TrackNotesAudioProcessorEditor::timerCallback (int timerID)
{
    if (timerID == kHostDebounceTimerId)
    {
        stopTimer (kHostDebounceTimerId);
        if (pendingHostNotify)
        {
            pendingHostNotify = false;
            processorRef.notifyHostStateChanged();
        }
        return;
    }

    if (timerID == kAudioPollTimerId)
    {
        if (processorRef.isRecordingFromDawTrack())
        {
            processorRef.drainRecordingFifo();
            audioMemoPanel.setRecordingState (true,
                                              processorRef.getCurrentRecordingSeconds(),
                                              processorRef.getRecordingInputPeak());

            // Auto-finalize if 60s limit reached inside drainRecordingFifo()
            if (! processorRef.isRecordingFromDawTrack())
            {
                juce::String err;
                if (processorRef.stopRecordingFromDawTrack ({}, &err))
                {
                    syncFromProcessor();
                    resized();
                    showStatusMessage (tracknotes::tr ("Nota vocale salvata (limite 60s raggiunto).",
                                                       "Voice memo saved (60s limit reached)."));
                }
            }
            return;
        }

        if (processorRef.isPlayingAudioMemo())
        {
            audioMemoPanel.setPlaybackState (processorRef.getPlayingAudioMemoId(),
                                             processorRef.getAudioMemoPlaybackProgress());
            return;
        }

        audioMemoPanel.setRecordingState (false, 0.0, 0.0f);
        audioMemoPanel.setPlaybackState ({}, 0.0f);
        stopTimer (kAudioPollTimerId);
    }
}

void TrackNotesAudioProcessorEditor::toggleDawAudioRecording()
{
    if (processorRef.isRecordingFromDawTrack())
    {
        stopTimer (kAudioPollTimerId);
        juce::String err;
        const bool ok = processorRef.stopRecordingFromDawTrack ({}, &err);
        audioMemoPanel.setRecordingState (false, 0.0, 0.0f);
        syncFromProcessor();
        resized();

        if (ok)
            showStatusMessage (tracknotes::tr ("Nota vocale registrata e compressa nella DAW!",
                                               "Voice memo recorded & compressed in DAW!"));
        else
            showStatusMessage (err.isNotEmpty()
                                   ? err
                                   : tracknotes::tr ("Registrazione troppo breve o nessun segnale audio.",
                                                     "Recording too short or no audio signal."),
                               true);
        return;
    }

    processorRef.startRecordingFromDawTrack();
    audioMemoPanel.setRecordingState (true, 0.0, 0.0f);
    startTimer (kAudioPollTimerId, 60);
    showStatusMessage (tracknotes::tr ("Registrazione dal bus DAW attiva (max 60s) — clicca Stop per salvare.",
                                       "Recording from DAW track bus (max 60s) — click Stop to save."));
}

void TrackNotesAudioProcessorEditor::openImportAudioChooser()
{
    activeChooser = std::make_unique<juce::FileChooser> (
        tracknotes::tr ("Importa nota vocale (WAV, MP3, M4A, OGG, FLAC)",
                        "Import voice memo (WAV, MP3, M4A, OGG, FLAC)"),
        juce::File::getSpecialLocation (juce::File::userMusicDirectory),
        "*.wav;*.aif;*.aiff;*.ogg;*.flac;*.mp3;*.m4a");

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

void TrackNotesAudioProcessorEditor::openExportAudioWavChooser (const tracknotes::AudioMemo& memo)
{
    juce::String fileName = memo.label.trim().isNotEmpty()
                                ? juce::File::createLegalFileName (memo.label.trim())
                                : "AudioMemo";
    if (! fileName.endsWithIgnoreCase (".wav"))
        fileName << ".wav";

    auto initialFile = juce::File::getSpecialLocation (juce::File::userMusicDirectory)
                           .getChildFile (fileName);

    activeChooser = std::make_unique<juce::FileChooser> (
        tracknotes::tr ("Esporta Nota Vocale in WAV", "Export Voice Memo as WAV"),
        initialFile,
        "*.wav");

    const auto chooserFlags = juce::FileBrowserComponent::saveMode
                     | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::warnAboutOverwriting;

    juce::Component::SafePointer<TrackNotesAudioProcessorEditor> safeThis (this);
    activeChooser->launchAsync (chooserFlags, [safeThis, memo] (const juce::FileChooser& chooser)
    {
        if (safeThis == nullptr)
            return;

        auto target = chooser.getResult();
        if (target == juce::File())
            return;

        if (! target.hasFileExtension (".wav"))
            target = target.withFileExtension (".wav");

        juce::String err;
        if (tracknotes::AudioMemoCodec::exportMemoToWav (memo, target, &err))
            safeThis->showStatusMessage (tracknotes::tr ("Nota vocale esportata: ", "Audio memo exported: ") + target.getFileName());
        else
            safeThis->showStatusMessage (err.isNotEmpty() ? err : tracknotes::tr ("Errore export WAV.", "WAV export failed."), true);
    });
}

void TrackNotesAudioProcessorEditor::syncFromProcessor()
{
    const juce::ScopedValueSetter<bool> guard (isSyncingUi, true);
    const auto doc = processorRef.getDocumentCopy();

    settingsBar.setTitleText (doc.title, false);
    const auto dawName = processorRef.getDawTrackName().trim();
    if (dawName.isNotEmpty())
        settingsBar.setTitlePlaceholder (tracknotes::tr ("Traccia DAW: ", "DAW Track: ") + dawName
                                         + tracknotes::tr (" (titolo opzionale)...", " (optional title)..."));
    else
        settingsBar.setTitlePlaceholder (tracknotes::tr ("Titolo traccia o setup (es. Voce Lead - U87 -> 1073 -> 1176)...",
                                                         "Track title or setup (e.g. Lead Vocal - U87 -> 1073 -> 1176)..."));

    settingsBar.setCompressionPreset (doc.compressionPreset, false);
    settingsBar.setRecompressEnabled (! doc.images.empty());
    settingsBar.setSessionInstanceCount (processorRef.getActiveSessionInstanceCount());

    statusSelector.setSelectedId (static_cast<int> (doc.status) + 1, juce::dontSendNotification);
    tagBar.setTags (doc.tags);

    if (notesEditor.getText() != doc.notes)
        notesEditor.setText (doc.notes, juce::dontSendNotification);

    checklistPanel.setItems (doc.checklist);
    gallery.setImages (doc.images);
    audioMemoPanel.setMemos (doc.audioMemos);
    updateStatusBar();
}

void TrackNotesAudioProcessorEditor::updateStatusBar()
{
    const auto doc = processorRef.getDocumentCopy();
    const size_t imgCount = doc.images.size();
    const size_t memoCount = doc.audioMemos.size();
    const size_t estimatedBytes = doc.getEstimatedStateBytes();
    const size_t sessionCount = std::max<size_t> (1, processorRef.getActiveSessionInstanceCount());
    const auto sep = juce::String::fromUTF8 ("  \xc2\xb7  ");

    juce::String summary;
    summary << tracknotes::tr ("Sessione: ", "Session: ") << static_cast<int> (sessionCount)
            << (sessionCount == 1 ? tracknotes::tr (" traccia", " track") : tracknotes::tr (" tracce", " tracks"))
            << sep << "DAW: " << tracknotes::ImageCompressor::formatByteSize (estimatedBytes)
            << sep << static_cast<int> (imgCount)
            << (imgCount == 1 ? tracknotes::tr (" foto", " photo") : tracknotes::tr (" foto", " photos"));
    if (memoCount > 0)
        summary << sep << static_cast<int> (memoCount) << " audio";
    footprintLabel.setText (summary, juce::dontSendNotification);
}

void TrackNotesAudioProcessorEditor::showStatusMessage (const juce::String& message, bool isError)
{
    statusMessageLabel.setColour (juce::Label::textColourId,
                                  isError ? tracknotes::theme::danger : tracknotes::theme::success);
    statusMessageLabel.setText (message, juce::dontSendNotification);
}

void TrackNotesAudioProcessorEditor::showTemplateMenu()
{
    const auto builtIns = tracknotes::StudioTemplates::getBuiltInTemplates();
    const auto userTpls = tracknotes::StudioTemplates::getUserTemplates();
    const bool hasExistingNotes = processorRef.getDocumentCopy().notes.trim().isNotEmpty();

    juce::PopupMenu menu;
    menu.addSectionHeader (tracknotes::tr ("Template da studio integrati", "Built-in studio templates"));

    for (size_t i = 0; i < builtIns.size(); ++i)
    {
        const int baseId = 100 + static_cast<int> (i) * 2;
        if (! hasExistingNotes)
        {
            menu.addItem (baseId, builtIns[i].name);
        }
        else
        {
            juce::PopupMenu sub;
            sub.addItem (baseId,     tracknotes::tr ("Aggiungi alle note correnti", "Append to current notes"));
            sub.addItem (baseId + 1, tracknotes::tr ("Sostituisci note e checklist", "Replace notes & checklist"));
            menu.addSubMenu (builtIns[i].name, sub);
        }
    }

    if (! userTpls.empty())
    {
        menu.addSeparator();
        menu.addSectionHeader (tracknotes::tr ("I miei template salvati", "My saved templates"));

        for (size_t i = 0; i < userTpls.size(); ++i)
        {
            const int baseId = 500 + static_cast<int> (i) * 3;
            juce::PopupMenu sub;
            sub.addItem (baseId,     tracknotes::tr ("Aggiungi alle note correnti", "Append to current notes"));
            sub.addItem (baseId + 1, tracknotes::tr ("Sostituisci note e checklist", "Replace notes & checklist"));
            sub.addSeparator();
            sub.addItem (baseId + 2, tracknotes::tr ("Elimina questo template", "Delete this template"));
            menu.addSubMenu (userTpls[i].name, sub);
        }
    }

    menu.addSeparator();
    menu.addItem (1, tracknotes::tr ("Salva scheda corrente come mio template...",
                                     "Save current setup as my template..."));

    juce::Component::SafePointer<TrackNotesAudioProcessorEditor> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&templateButton),
                        [safeThis, builtIns, userTpls] (int result)
                        {
                            if (safeThis == nullptr || result == 0)
                                return;

                            if (result == 1)
                            {
                                safeThis->promptSaveCustomTemplate();
                                return;
                            }

                            if (result >= 100 && result < 500)
                            {
                                const size_t idx = static_cast<size_t> ((result - 100) / 2);
                                const bool replace = ((result - 100) % 2) == 1;
                                if (idx < builtIns.size())
                                    safeThis->applyTemplateWithMode (builtIns[idx], replace);
                                return;
                            }

                            if (result >= 500)
                            {
                                const size_t idx = static_cast<size_t> ((result - 500) / 3);
                                const int action = (result - 500) % 3;
                                if (idx < userTpls.size())
                                {
                                    if (action == 2)
                                    {
                                        if (tracknotes::StudioTemplates::deleteUserTemplate (userTpls[idx].sourceFile))
                                            safeThis->showStatusMessage (tracknotes::tr ("Template eliminato: ", "Template deleted: ") + userTpls[idx].name);
                                    }
                                    else
                                    {
                                        safeThis->applyTemplateWithMode (userTpls[idx], action == 1);
                                    }
                                }
                            }
                        });
}

void TrackNotesAudioProcessorEditor::applyTemplateWithMode (const tracknotes::StudioTemplate& tpl, bool replaceExisting)
{
    processorRef.applyTemplate (tpl, replaceExisting);
    syncFromProcessor();
    resized();
    showStatusMessage (tracknotes::tr ("Template applicato: ", "Template applied: ") + tpl.name);
}

void TrackNotesAudioProcessorEditor::promptSaveCustomTemplate()
{
    const auto doc = processorRef.getDocumentCopy();
    if (doc.notes.trim().isEmpty() && doc.checklist.empty() && doc.tags.isEmpty())
    {
        showStatusMessage (tracknotes::tr ("Scrivi almeno una nota o voce checklist prima di salvare il template.",
                                           "Add at least one note or checklist item before saving a template."), true);
        return;
    }

    auto* aw = new juce::AlertWindow (
        tracknotes::tr ("Salva Template Personalizzato", "Save Custom Template"),
        tracknotes::tr ("Nome del template (verra' salvato in locale per tutte le tue DAW):",
                        "Template name (saved locally across all your DAWs):"),
        juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("name", doc.title.trim(), tracknotes::tr ("Nome:", "Name:"));
    aw->addButton (tracknotes::tr ("Salva", "Save"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton (tracknotes::tr ("Annulla", "Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<TrackNotesAudioProcessorEditor> safeThis (this);
    aw->enterModalState (true,
                         juce::ModalCallbackFunction::create ([safeThis, aw, doc] (int result)
                         {
                             if (result != 1 || safeThis == nullptr)
                                 return;

                             const auto name = aw->getTextEditorContents ("name").trim();
                             if (name.isEmpty())
                                 return;

                             if (tracknotes::StudioTemplates::saveUserTemplate (name, doc))
                                 safeThis->showStatusMessage (tracknotes::tr ("Template salvato: ", "Template saved: ") + name);
                             else
                                 safeThis->showStatusMessage (tracknotes::tr ("Errore durante il salvataggio del template.",
                                                                              "Failed to save custom template."), true);
                         }),
                         true);
}

void TrackNotesAudioProcessorEditor::openAddImageChooser()
{
    activeChooser = std::make_unique<juce::FileChooser> (
        tracknotes::tr ("Seleziona una o piu' immagini di settaggi", "Select one or more setting photos"),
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
    int addedMemos = 0;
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
                lastError = tracknotes::tr ("File .tracknotes non valido: ", "Invalid .tracknotes file: ") + file.getFileName();
            continue;
        }

        if (tracknotes::AudioMemoCodec::isSupportedAudioExtension (file))
        {
            juce::String err;
            if (processorRef.addAudioMemoFromFile (file, &err, false))
                ++addedMemos;
            else
                lastError = err;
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
    resized();

    if (addedImages > 0 && addedMemos > 0)
    {
        showStatusMessage (juce::String (addedImages) + tracknotes::tr (" foto e ", " photo(s) and ")
                           + juce::String (addedMemos) + tracknotes::tr (" audio memo aggiunti.", " audio memo(s) added."));
    }
    else if (addedImages > 0)
    {
        juce::String msg;
        msg << (addedImages == 1
                    ? tracknotes::tr ("Immagine aggiunta: ", "Image added: ")
                    : juce::String (addedImages) + tracknotes::tr (" immagini aggiunte: ", " images added: "))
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
    else if (addedMemos > 0)
    {
        showStatusMessage (addedMemos == 1
                               ? tracknotes::tr ("Nota vocale compressa e salvata nella DAW.",
                                                 "Voice memo compressed and saved in DAW.")
                               : juce::String (addedMemos) + tracknotes::tr (" note vocali salvate nella DAW.",
                                                                             " voice memos saved in DAW."));
    }
    else if (importedCard)
    {
        showStatusMessage (tracknotes::tr ("Scheda .tracknotes caricata correttamente.", ".tracknotes card loaded."));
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
                                   : "TrackNotesCard";
    if (! defaultName.endsWithIgnoreCase (tracknotes::NoteDocument::kFileExtension))
        defaultName << tracknotes::NoteDocument::kFileExtension;

    auto initialFile = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                           .getChildFile (defaultName);

    activeChooser = std::make_unique<juce::FileChooser> (
        tracknotes::tr ("Esporta scheda TrackNotes", "Export TrackNotes Card"),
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
            safeThis->showStatusMessage (tracknotes::tr ("Scheda esportata in ", "Card exported to ") + target.getFileName());
        else
            safeThis->showStatusMessage (tracknotes::tr ("Errore durante l'esportazione della scheda.", "Failed to export card."), true);
    });
}

void TrackNotesAudioProcessorEditor::openExportPdfChooser (bool wholeSession, tracknotes::PdfContentMode mode)
{
    std::vector<tracknotes::TrackSnapshot> tracks;
    if (wholeSession)
        tracks = processorRef.captureAllSessionSnapshots();
    else
        tracks.push_back (processorRef.captureTrackSnapshot());

    openExportCustomTracksPdfChooser (tracks, mode, wholeSession ? juce::String() : tracks.front().getDisplayHeading());
}

void TrackNotesAudioProcessorEditor::openExportCustomTracksPdfChooser (
    const std::vector<tracknotes::TrackSnapshot>& tracksToExport,
    tracknotes::PdfContentMode mode,
    const juce::String& titleSuffix)
{
    if (tracksToExport.empty())
    {
        showStatusMessage (tracknotes::tr ("Nessuna traccia da esportare nel PDF.", "No tracks to export to PDF."), true);
        return;
    }

    const auto dateTag = juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M");
    juce::String defaultName = titleSuffix.trim().isNotEmpty()
                                   ? ("TrackNotes_" + juce::File::createLegalFileName (titleSuffix.trim()) + ".pdf")
                                   : ("TrackNotes_Session_" + dateTag + ".pdf");

    auto initialFile = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                           .getChildFile (defaultName);

    activeChooser = std::make_unique<juce::FileChooser> (
        tracknotes::tr ("Esporta PDF Sessione TrackNotes", "Export TrackNotes Session PDF"),
        initialFile,
        "*.pdf");

    const auto chooserFlags = juce::FileBrowserComponent::saveMode
                     | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::warnAboutOverwriting;

    juce::Component::SafePointer<TrackNotesAudioProcessorEditor> safeThis (this);
    activeChooser->launchAsync (chooserFlags, [safeThis, tracksToExport, mode, titleSuffix] (const juce::FileChooser& chooser)
    {
        if (safeThis == nullptr)
            return;

        auto target = chooser.getResult();
        if (target == juce::File())
            return;

        if (! target.hasFileExtension (".pdf"))
            target = target.withFileExtension (".pdf");

        tracknotes::PdfExportOptions opts;
        opts.contentMode = mode;
        opts.sessionTitle = titleSuffix.trim().isNotEmpty()
                                ? ("TRACKNOTES - " + titleSuffix.trim())
                                : "TRACKNOTES - SESSION RECALL SHEET";

        juce::String error;
        if (tracknotes::SessionPdfExporter::exportToPdf (target, tracksToExport, opts, &error))
        {
            const auto fileBytes = static_cast<size_t> (std::max<juce::int64> (0, target.getSize()));
            juce::String msg;
            msg << tracknotes::tr ("PDF esportato (", "PDF exported (") << static_cast<int> (tracksToExport.size())
                << (tracksToExport.size() == 1 ? tracknotes::tr (" traccia, ", " track, ")
                                               : tracknotes::tr (" tracce, ", " tracks, "))
                << tracknotes::ImageCompressor::formatByteSize (fileBytes)
                << "): " << target.getFileName();
            safeThis->showStatusMessage (msg, false);
        }
        else
        {
            safeThis->showStatusMessage (error.isNotEmpty()
                                             ? error
                                             : tracknotes::tr ("Errore durante l'esportazione PDF.", "PDF export failed."),
                                         true);
        }
    });
}

void TrackNotesAudioProcessorEditor::openImportChooser (bool mergeWithExisting)
{
    activeChooser = std::make_unique<juce::FileChooser> (
        mergeWithExisting ? tracknotes::tr ("Unisci scheda TrackNotes", "Merge TrackNotes Card")
                          : tracknotes::tr ("Importa scheda TrackNotes", "Import TrackNotes Card"),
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
            safeThis->resized();
            safeThis->showStatusMessage (mergeWithExisting
                                             ? tracknotes::tr ("Scheda unita a note e immagini correnti.",
                                                               "Card merged into current notes & images.")
                                             : tracknotes::tr ("Scheda importata da ", "Card imported from ") + source.getFileName());
        }
        else
        {
            safeThis->showStatusMessage (tracknotes::tr ("Impossibile leggere il file .tracknotes selezionato.",
                                                         "Unable to read the selected .tracknotes file."), true);
        }
    });
}

void TrackNotesAudioProcessorEditor::openSaveImageCopyChooser (const tracknotes::NoteImage& image)
{
    auto jpegCopy = image.annotations.empty()
                        ? image.jpegData
                        : tracknotes::PhotoAnnotationRenderer::renderAnnotatedJpeg (image.jpegData, image.annotations, 0.90f);
    juce::String fileName = image.caption.trim().isNotEmpty()
                                ? juce::File::createLegalFileName (image.caption.trim())
                                : "setting";
    fileName << ".jpg";

    auto initialFile = juce::File::getSpecialLocation (juce::File::userPicturesDirectory)
                           .getChildFile (fileName);

    activeChooser = std::make_unique<juce::FileChooser> (
        tracknotes::tr ("Salva copia JPEG", "Save JPEG Copy"),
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
            safeThis->showStatusMessage (tracknotes::tr ("Copia immagine salvata: ", "Image copy saved: ") + target.getFileName());
        else
            safeThis->showStatusMessage (tracknotes::tr ("Errore durante il salvataggio della copia.", "Failed to save image copy."), true);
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
    msg << tracknotes::tr ("Ricompattate ", "Recompressed ") << updated
        << tracknotes::tr (" immagini: ", " images: ")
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
