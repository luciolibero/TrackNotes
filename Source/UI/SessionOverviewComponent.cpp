#include "SessionOverviewComponent.h"
#include "../Model/ImageCompressor.h"
#include "../Model/Localization.h"
#include "../PluginProcessor.h"
#include "Theme.h"

namespace tracknotes
{

class SessionOverviewComponent::TrackRowCard final : public juce::Component
{
public:
    TrackRowCard (const TrackSnapshot& snap,
                  bool isSelected,
                  bool isCurrentHost,
                  std::function<void (int)> onClick)
        : snapshot (snap),
          selected (isSelected),
          currentHost (isCurrentHost),
          clickCallback (std::move (onClick))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (2.0f, 3.0f);

        g.setColour (selected ? theme::accent.withAlpha (0.18f)
                              : (hovered ? theme::bgCardHover : theme::bgCard));
        g.fillRoundedRectangle (b, 7.0f);

        g.setColour (selected ? theme::accent : theme::border);
        g.drawRoundedRectangle (b.reduced (0.5f), 7.0f, selected ? 1.5f : 1.0f);

        // Left DAW color accent bar
        const auto accentCol = snapshot.hasDawTrackColour ? snapshot.dawTrackColour : theme::accent;
        g.setColour (accentCol);
        g.fillRoundedRectangle (b.getX() + 1.0f, b.getY() + 1.0f, 4.5f, b.getHeight() - 2.0f, 2.0f);

        auto inner = b.reduced (12.0f, 6.0f).withTrimmedLeft (3.0f);
        auto topRow = inner.removeFromTop (20.0f);

        // Status badge on top-right
        if (snapshot.document.status != TrackStatus::None)
        {
            const auto statusStr = getTrackStatusDisplayName (snapshot.document.status);
            const juce::Font sf (juce::FontOptions (10.2f, juce::Font::bold));
            const float bw = std::min (96.0f, juce::GlyphArrangement::getStringWidth (sf, statusStr) + 12.0f);
            auto badge = topRow.removeFromRight (bw).reduced (0.0f, 2.0f);
            g.setColour (getTrackStatusColour (snapshot.document.status));
            g.fillRoundedRectangle (badge, 4.0f);
            g.setColour (juce::Colours::white);
            g.setFont (sf);
            g.drawFittedText (statusStr, badge.toNearestInt(), juce::Justification::centred, 1);
            topRow.removeFromRight (6.0f);
        }

        if (currentHost)
        {
            const auto curLabel = tr ("Questa", "Current");
            const juce::Font cf (juce::FontOptions (9.8f, juce::Font::bold));
            const float cw = juce::GlyphArrangement::getStringWidth (cf, curLabel) + 10.0f;
            auto curBadge = topRow.removeFromRight (cw).reduced (0.0f, 2.5f);
            g.setColour (theme::bgInput);
            g.fillRoundedRectangle (curBadge, 4.0f);
            g.setColour (theme::accent);
            g.setFont (cf);
            g.drawFittedText (curLabel, curBadge.toNearestInt(), juce::Justification::centred, 1);
            topRow.removeFromRight (6.0f);
        }

        g.setColour (theme::textPrimary);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawFittedText (snapshot.getDisplayHeading(), topRow.toNearestInt(), juce::Justification::centredLeft, 1);

        // Metadata line
        juce::String meta;
        const auto imgCount = snapshot.document.images.size();
        const auto chkTotal = snapshot.document.checklist.size();
        const auto chkDone  = snapshot.document.getCompletedChecklistCount();

        if (imgCount > 0)
            meta << static_cast<int> (imgCount) << (imgCount == 1 ? tr (" foto", " photo") : tr (" foto", " photos"));
        if (chkTotal > 0)
        {
            if (meta.isNotEmpty()) meta << juce::String::fromUTF8 ("  \xc2\xb7  ");
            meta << "Checklist " << chkDone << "/" << static_cast<int> (chkTotal);
        }
        if (! snapshot.document.tags.isEmpty())
        {
            if (meta.isNotEmpty()) meta << juce::String::fromUTF8 ("  \xc2\xb7  ");
            for (int i = 0; i < std::min (3, snapshot.document.tags.size()); ++i)
            {
                if (i > 0) meta << " ";
                meta << "#" << snapshot.document.tags[i];
            }
        }
        if (meta.isEmpty())
        {
            meta = snapshot.document.notes.trim().isNotEmpty()
                       ? snapshot.document.notes.trim().replace ("\n", " ").substring (0, 64)
                       : tr ("Nessuna nota o foto", "No notes or photos yet");
        }

        g.setColour (theme::textSecondary);
        g.setFont (juce::Font (juce::FontOptions (11.2f)));
        g.drawFittedText (meta, inner.toNearestInt(), juce::Justification::centredLeft, 1);
    }

    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hovered = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (getLocalBounds().contains (e.getPosition()) && clickCallback)
            clickCallback (snapshot.instanceNumber);
    }

private:
    TrackSnapshot snapshot;
    bool selected = false;
    bool currentHost = false;
    bool hovered = false;
    std::function<void (int)> clickCallback;
};

class SessionOverviewComponent::TrackListContent final : public juce::Component
{
public:
    void setCards (std::vector<std::unique_ptr<TrackRowCard>> newCards)
    {
        cards.clear();
        for (auto& c : newCards)
        {
            addAndMakeVisible (c.get());
            cards.push_back (std::move (c));
        }
        resized();
    }

    int getRequiredHeight() const noexcept
    {
        return static_cast<int> (cards.size()) * kCardHeight + 8;
    }

    void resized() override
    {
        int y = 2;
        const int w = getWidth();
        for (auto& c : cards)
        {
            c->setBounds (0, y, w, kCardHeight);
            y += kCardHeight;
        }
    }

    static constexpr int kCardHeight = 56;

private:
    std::vector<std::unique_ptr<TrackRowCard>> cards;
};

class SessionOverviewComponent::MiniPhotoThumb final : public juce::Component,
                                                       public juce::SettableTooltipClient
{
public:
    MiniPhotoThumb (const NoteImage& img, size_t idx, std::function<void (size_t)> onOpen)
        : caption (img.caption),
          index (idx),
          openCallback (std::move (onOpen))
    {
        auto raw = ImageCompressor::decodeFromMemory (img.jpegData);
        decoded = img.annotations.empty()
                      ? raw
                      : PhotoAnnotationRenderer::renderAnnotatedImage (raw, img.annotations);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip (caption.isNotEmpty() ? caption : tr ("Apri foto nel Lightbox", "Open photo in Lightbox"));
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (theme::bgInput);
        g.fillRoundedRectangle (b, 5.0f);

        if (decoded.isValid())
        {
            g.saveState();
            juce::Path clip;
            clip.addRoundedRectangle (b.reduced (1.0f), 4.0f);
            g.reduceClipRegion (clip);
            g.drawImageWithin (decoded,
                               static_cast<int> (b.getX() + 1), static_cast<int> (b.getY() + 1),
                               static_cast<int> (b.getWidth() - 2), static_cast<int> (b.getHeight() - 2),
                               juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination,
                               false);
            g.restoreState();
        }

        g.setColour (hovered ? theme::accent : theme::border);
        g.drawRoundedRectangle (b, 5.0f, hovered ? 1.8f : 1.0f);
    }

    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hovered = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (getLocalBounds().contains (e.getPosition()) && openCallback)
            openCallback (index);
    }

private:
    juce::String caption;
    juce::Image decoded;
    size_t index = 0;
    bool hovered = false;
    std::function<void (size_t)> openCallback;
};

SessionOverviewComponent::SessionOverviewComponent (int hostInstanceNumber)
    : hostInstanceNum (hostInstanceNumber),
      selectedInstanceNum (hostInstanceNumber)
{
    searchEditor.setMultiLine (false);
    searchEditor.setReturnKeyStartsNewLine (false);
    searchEditor.setFont (juce::Font (juce::FontOptions (13.0f)));
    searchEditor.setIndents (9, 5);
    searchEditor.onTextChange = [this] { applyFiltersAndRebuildList(); };
    addAndMakeVisible (searchEditor);

    statusFilterBox.onChange = [this] { applyFiltersAndRebuildList(); };
    addAndMakeVisible (statusFilterBox);

    exportPdfButton.setColour (juce::TextButton::buttonColourId, theme::accent);
    exportPdfButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    exportPdfButton.onClick = [this] { showExportPdfMenu(); };
    addAndMakeVisible (exportPdfButton);

    summaryLabel.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    summaryLabel.setColour (juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible (summaryLabel);

    listContent = std::make_unique<TrackListContent>();
    listViewport.setViewedComponent (listContent.get(), false);
    listViewport.setScrollBarsShown (true, false);
    addAndMakeVisible (listViewport);

    // Detail live editor
    detailHeaderLabel.setFont (juce::Font (juce::FontOptions (13.5f, juce::Font::bold)));
    detailHeaderLabel.setColour (juce::Label::textColourId, theme::textPrimary);
    addAndMakeVisible (detailHeaderLabel);

    detailStatusBox.onChange = [this]
    {
        if (isSyncingDetail || selectedInstanceNum <= 0)
            return;
        const auto newStatus = clampTrackStatus (detailStatusBox.getSelectedId() - 1);
        InstanceRegistry::getInstance().withProcessorByNumber (selectedInstanceNum,
            [newStatus] (TrackNotesAudioProcessor& proc) { proc.setTrackStatus (newStatus, true); });
        refreshFromRegistry();
    };
    addAndMakeVisible (detailStatusBox);

    detailTitleEditor.setMultiLine (false);
    detailTitleEditor.setReturnKeyStartsNewLine (false);
    detailTitleEditor.setFont (juce::Font (juce::FontOptions (13.5f, juce::Font::bold)));
    detailTitleEditor.setIndents (8, 5);
    detailTitleEditor.onTextChange = [this]
    {
        if (isSyncingDetail || selectedInstanceNum <= 0)
            return;
        const auto text = detailTitleEditor.getText();
        InstanceRegistry::getInstance().withProcessorByNumber (selectedInstanceNum,
            [text] (TrackNotesAudioProcessor& proc) { proc.setTitle (text, true, true); });
    };
    addAndMakeVisible (detailTitleEditor);

    detailTagBar.onTagAdded = [this] (const juce::String& tag)
    {
        if (selectedInstanceNum <= 0) return;
        InstanceRegistry::getInstance().withProcessorByNumber (selectedInstanceNum,
            [tag] (TrackNotesAudioProcessor& proc) { proc.addTag (tag, true); });
        refreshFromRegistry();
    };
    detailTagBar.onTagRemoved = [this] (const juce::String& tag)
    {
        if (selectedInstanceNum <= 0) return;
        InstanceRegistry::getInstance().withProcessorByNumber (selectedInstanceNum,
            [tag] (TrackNotesAudioProcessor& proc) { proc.removeTag (tag, true); });
        refreshFromRegistry();
    };
    addAndMakeVisible (detailTagBar);

    detailNotesEditor.setMultiLine (true, true);
    detailNotesEditor.setReturnKeyStartsNewLine (true);
    detailNotesEditor.setScrollbarsShown (true);
    detailNotesEditor.setFont (juce::Font (juce::FontOptions (13.0f)));
    detailNotesEditor.setIndents (8, 8);
    detailNotesEditor.setLineSpacing (1.3f);
    detailNotesEditor.onTextChange = [this]
    {
        if (isSyncingDetail || selectedInstanceNum <= 0)
            return;
        const auto text = detailNotesEditor.getText();
        InstanceRegistry::getInstance().withProcessorByNumber (selectedInstanceNum,
            [text] (TrackNotesAudioProcessor& proc) { proc.setNotes (text, true, true); });
    };
    addAndMakeVisible (detailNotesEditor);

    detailChecklist.onItemAdded = [this] (const juce::String& text)
    {
        if (selectedInstanceNum <= 0) return;
        InstanceRegistry::getInstance().withProcessorByNumber (selectedInstanceNum,
            [text] (TrackNotesAudioProcessor& proc) { proc.addChecklistItem (text, true); });
        refreshFromRegistry();
    };
    detailChecklist.onItemToggled = [this] (const juce::String& itemId, bool checked)
    {
        if (selectedInstanceNum <= 0) return;
        InstanceRegistry::getInstance().withProcessorByNumber (selectedInstanceNum,
            [itemId, checked] (TrackNotesAudioProcessor& proc) { proc.setChecklistItemChecked (itemId, checked, true); });
        refreshFromRegistry();
    };
    detailChecklist.onItemRemoved = [this] (const juce::String& itemId)
    {
        if (selectedInstanceNum <= 0) return;
        InstanceRegistry::getInstance().withProcessorByNumber (selectedInstanceNum,
            [itemId] (TrackNotesAudioProcessor& proc) { proc.removeChecklistItem (itemId, true); });
        refreshFromRegistry();
    };
    addAndMakeVisible (detailChecklist);

    detailPhotosLabel.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
    detailPhotosLabel.setColour (juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible (detailPhotosLabel);

    addAndMakeVisible (photoStripContainer);

    refreshLanguage();
    refreshFromRegistry();
}

SessionOverviewComponent::~SessionOverviewComponent() = default;

void SessionOverviewComponent::refreshLanguage()
{
    searchEditor.setTextToShowWhenEmpty (tr ("Cerca traccia, titolo, note, tag o checklist...",
                                             "Search track, title, notes, tags or checklist..."),
                                         theme::textMuted);

    const int prevFilter = statusFilterBox.getSelectedId();
    statusFilterBox.clear (juce::dontSendNotification);
    statusFilterBox.addItem (tr ("Tutti gli stati", "All statuses"), 1);
    statusFilterBox.addItem (getTrackStatusDisplayName (TrackStatus::ToRecord),   2);
    statusFilterBox.addItem (getTrackStatusDisplayName (TrackStatus::InProgress), 3);
    statusFilterBox.addItem (getTrackStatusDisplayName (TrackStatus::Redo),       4);
    statusFilterBox.addItem (getTrackStatusDisplayName (TrackStatus::Done),       5);
    statusFilterBox.addItem (tr ("Senza stato", "No status"),                     6);
    statusFilterBox.setSelectedId (prevFilter > 0 ? prevFilter : 1, juce::dontSendNotification);

    const int prevDetailStatus = detailStatusBox.getSelectedId();
    detailStatusBox.clear (juce::dontSendNotification);
    detailStatusBox.addItem (tr ("Stato: Nessuno", "Status: None"), 1);
    detailStatusBox.addItem (getTrackStatusDisplayName (TrackStatus::ToRecord),   2);
    detailStatusBox.addItem (getTrackStatusDisplayName (TrackStatus::InProgress), 3);
    detailStatusBox.addItem (getTrackStatusDisplayName (TrackStatus::Redo),       4);
    detailStatusBox.addItem (getTrackStatusDisplayName (TrackStatus::Done),       5);
    if (prevDetailStatus > 0)
        detailStatusBox.setSelectedId (prevDetailStatus, juce::dontSendNotification);

    exportPdfButton.setButtonText (tr ("Esporta PDF...", "Export PDF..."));
    exportPdfButton.setTooltip (tr ("Esporta PDF di tutte le tracce o solo di quelle filtrate",
                                    "Export PDF of all tracks or only the filtered tracks"));

    detailTitleEditor.setTextToShowWhenEmpty (tr ("Titolo scheda opzionale...", "Optional track title..."),
                                              theme::textMuted);
    detailNotesEditor.setTextToShowWhenEmpty (tr ("Scrivi qui le note live di questa traccia...",
                                                  "Edit live notes for this track here..."),
                                              theme::textMuted);

    detailTagBar.refreshLanguage();
    detailChecklist.refreshLanguage();
    applyFiltersAndRebuildList();
}

void SessionOverviewComponent::refreshFromRegistry()
{
    allSnapshots = InstanceRegistry::getInstance().captureAllSnapshots();
    applyFiltersAndRebuildList();
}

bool SessionOverviewComponent::matchesFilter (const TrackSnapshot& snap) const
{
    const int filterId = statusFilterBox.getSelectedId();
    if (filterId == 2 && snap.document.status != TrackStatus::ToRecord)   return false;
    if (filterId == 3 && snap.document.status != TrackStatus::InProgress) return false;
    if (filterId == 4 && snap.document.status != TrackStatus::Redo)       return false;
    if (filterId == 5 && snap.document.status != TrackStatus::Done)       return false;
    if (filterId == 6 && snap.document.status != TrackStatus::None)       return false;

    const auto query = searchEditor.getText().trim().toLowerCase();
    if (query.isEmpty())
        return true;

    if (snap.dawTrackName.toLowerCase().contains (query)) return true;
    if (snap.document.title.toLowerCase().contains (query)) return true;
    if (snap.document.notes.toLowerCase().contains (query)) return true;

    for (const auto& t : snap.document.tags)
        if (t.toLowerCase().contains (query))
            return true;

    for (const auto& item : snap.document.checklist)
        if (item.text.toLowerCase().contains (query))
            return true;

    return false;
}

void SessionOverviewComponent::applyFiltersAndRebuildList()
{
    filteredSnapshots.clear();
    for (const auto& snap : allSnapshots)
        if (matchesFilter (snap))
            filteredSnapshots.push_back (snap);

    bool selectionStillValid = false;
    for (const auto& snap : filteredSnapshots)
    {
        if (snap.instanceNumber == selectedInstanceNum)
        {
            selectionStillValid = true;
            break;
        }
    }

    if (! selectionStillValid)
        selectedInstanceNum = filteredSnapshots.empty() ? 0 : filteredSnapshots.front().instanceNumber;

    std::vector<std::unique_ptr<TrackRowCard>> cards;
    cards.reserve (filteredSnapshots.size());
    for (const auto& snap : filteredSnapshots)
    {
        cards.push_back (std::make_unique<TrackRowCard> (
            snap,
            snap.instanceNumber == selectedInstanceNum,
            snap.instanceNumber == hostInstanceNum,
            [this] (int instNum) { selectInstance (instNum); }));
    }
    listContent->setCards (std::move (cards));

    juce::String summary;
    summary << static_cast<int> (filteredSnapshots.size()) << " / " << static_cast<int> (allSnapshots.size())
            << tr (" tracce", " tracks");
    summaryLabel.setText (summary, juce::dontSendNotification);

    populateDetailEditor();
    resized();
    repaint();
}

void SessionOverviewComponent::selectInstance (int instanceNumber)
{
    if (selectedInstanceNum == instanceNumber)
        return;

    selectedInstanceNum = instanceNumber;
    applyFiltersAndRebuildList();
}

void SessionOverviewComponent::populateDetailEditor()
{
    const juce::ScopedValueSetter<bool> guard (isSyncingDetail, true);

    const TrackSnapshot* found = nullptr;
    for (const auto& snap : filteredSnapshots)
    {
        if (snap.instanceNumber == selectedInstanceNum)
        {
            found = &snap;
            break;
        }
    }

    const bool hasSel = (found != nullptr);
    detailStatusBox.setEnabled (hasSel);
    detailTitleEditor.setEnabled (hasSel);
    detailNotesEditor.setEnabled (hasSel);
    detailTagBar.setVisible (hasSel);
    detailChecklist.setVisible (hasSel);
    detailPhotosLabel.setVisible (hasSel);
    photoStripContainer.setVisible (hasSel);

    if (! hasSel)
    {
        detailHeaderLabel.setText (tr ("Nessuna traccia corrisponde ai filtri",
                                       "No tracks match the current filter"),
                                   juce::dontSendNotification);
        detailTitleEditor.clear();
        detailNotesEditor.clear();
        detailTagBar.setTags ({});
        detailChecklist.setItems ({});
        rebuildPhotoStrip ({});
        return;
    }

    detailHeaderLabel.setText (found->getDisplayHeading(), juce::dontSendNotification);
    detailStatusBox.setSelectedId (static_cast<int> (found->document.status) + 1, juce::dontSendNotification);

    if (! detailTitleEditor.hasKeyboardFocus (true) && detailTitleEditor.getText() != found->document.title)
        detailTitleEditor.setText (found->document.title, juce::dontSendNotification);

    if (! detailNotesEditor.hasKeyboardFocus (true) && detailNotesEditor.getText() != found->document.notes)
        detailNotesEditor.setText (found->document.notes, juce::dontSendNotification);

    detailTagBar.setTags (found->document.tags);
    detailChecklist.setItems (found->document.checklist);

    const auto imgCount = found->document.images.size();
    juce::String photosTxt = tr ("FOTO ALLEGATE (", "ATTACHED PHOTOS (") + juce::String (static_cast<int> (imgCount)) + ")";
    if (imgCount > 0)
        photosTxt << tr (" — clicca per zoom Lightbox", " — click to zoom in Lightbox");
    detailPhotosLabel.setText (photosTxt, juce::dontSendNotification);

    rebuildPhotoStrip (found->document.images);
}

void SessionOverviewComponent::rebuildPhotoStrip (const std::vector<NoteImage>& images)
{
    photoThumbs.clear();
    for (size_t i = 0; i < images.size(); ++i)
    {
        const int targetInst = selectedInstanceNum;
        auto thumb = std::make_unique<MiniPhotoThumb> (images[i], i, [this, targetInst, images] (size_t idx)
        {
            if (onOpenLightbox)
                onOpenLightbox (targetInst, images, idx);
        });
        photoStripContainer.addAndMakeVisible (thumb.get());
        photoThumbs.push_back (std::move (thumb));
    }

    const int thumbW = 72;
    const int thumbH = 52;
    const int gap = 6;
    int x = 0;
    for (auto& t : photoThumbs)
    {
        t->setBounds (x, 0, thumbW, thumbH);
        x += thumbW + gap;
    }
}

void SessionOverviewComponent::showExportPdfMenu()
{
    juce::PopupMenu menu;
    const bool hasFilter = (filteredSnapshots.size() != allSnapshots.size());

    if (hasFilter && ! filteredSnapshots.empty())
    {
        const juce::String fCount = " (" + juce::String (static_cast<int> (filteredSnapshots.size())) + ")";
        menu.addSectionHeader (tr ("Tracce filtrate", "Filtered tracks") + fCount);
        menu.addItem (10, tr ("Esporta PDF filtrate - Note + Immagini...", "Export filtered PDF - Notes + Images..."));
        menu.addItem (11, tr ("Esporta PDF filtrate - Solo Note...",       "Export filtered PDF - Notes Only..."));
        menu.addItem (12, tr ("Esporta PDF filtrate - Solo Immagini...",   "Export filtered PDF - Images Only..."));
        menu.addSeparator();
    }

    const juce::String aCount = " (" + juce::String (static_cast<int> (allSnapshots.size())) + ")";
    menu.addSectionHeader (tr ("Tutta la sessione DAW", "Full DAW session") + aCount);
    menu.addItem (20, tr ("Esporta PDF sessione - Note + Immagini...", "Export session PDF - Notes + Images..."));
    menu.addItem (21, tr ("Esporta PDF sessione - Solo Note...",       "Export session PDF - Notes Only..."));
    menu.addItem (22, tr ("Esporta PDF sessione - Solo Immagini...",   "Export session PDF - Images Only..."));

    juce::Component::SafePointer<SessionOverviewComponent> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportPdfButton),
                        [safeThis] (int result)
                        {
                            if (safeThis == nullptr || ! safeThis->onExportFilteredPdf)
                                return;

                            if (result == 10)
                                safeThis->onExportFilteredPdf (safeThis->filteredSnapshots, PdfContentMode::NotesAndImages, "Filtered");
                            else if (result == 11)
                                safeThis->onExportFilteredPdf (safeThis->filteredSnapshots, PdfContentMode::NotesOnly, "Filtered");
                            else if (result == 12)
                                safeThis->onExportFilteredPdf (safeThis->filteredSnapshots, PdfContentMode::ImagesOnly, "Filtered");
                            else if (result == 20)
                                safeThis->onExportFilteredPdf (safeThis->allSnapshots, PdfContentMode::NotesAndImages, {});
                            else if (result == 21)
                                safeThis->onExportFilteredPdf (safeThis->allSnapshots, PdfContentMode::NotesOnly, {});
                            else if (result == 22)
                                safeThis->onExportFilteredPdf (safeThis->allSnapshots, PdfContentMode::ImagesOnly, {});
                        });
}

void SessionOverviewComponent::paint (juce::Graphics& g)
{
    g.fillAll (theme::bgMain);

    for (const auto& panel : { listPanelBounds, detailPanelBounds })
    {
        if (! panel.isEmpty())
        {
            g.setColour (theme::bgPanel);
            g.fillRoundedRectangle (panel.toFloat(), 8.0f);
            g.setColour (theme::border);
            g.drawRoundedRectangle (panel.toFloat().reduced (0.5f), 8.0f, 1.0f);
        }
    }
}

void SessionOverviewComponent::resized()
{
    auto area = getLocalBounds().reduced (12, 10);

    // Filter bar
    auto topBar = area.removeFromTop (32);
    exportPdfButton.setBounds (topBar.removeFromRight (118));
    topBar.removeFromRight (8);
    statusFilterBox.setBounds (topBar.removeFromRight (146));
    topBar.removeFromRight (8);
    summaryLabel.setBounds (topBar.removeFromRight (92));
    topBar.removeFromRight (8);
    searchEditor.setBounds (topBar);

    area.removeFromTop (10);

    const int gap = 12;
    const int listW = juce::jlimit (220, 360, static_cast<int> (area.getWidth() * 0.39f));
    listPanelBounds = area.removeFromLeft (listW);
    area.removeFromLeft (gap);
    detailPanelBounds = area;

    // Left list viewport
    auto listInner = listPanelBounds.reduced (6, 6);
    listViewport.setBounds (listInner);
    const int contentW = std::max (120, listViewport.getWidth() - (listViewport.isVerticalScrollBarShown() ? 10 : 2));
    listContent->setSize (contentW, std::max (listInner.getHeight(), listContent->getRequiredHeight()));

    // Right live detail panel
    auto d = detailPanelBounds.reduced (10, 8);
    auto dHead = d.removeFromTop (28);
    detailStatusBox.setBounds (dHead.removeFromRight (136));
    dHead.removeFromRight (8);
    detailHeaderLabel.setBounds (dHead);

    d.removeFromTop (6);
    detailTitleEditor.setBounds (d.removeFromTop (28));

    d.removeFromTop (6);
    detailTagBar.setBounds (d.removeFromTop (24));

    d.removeFromTop (6);
    if (! photoThumbs.empty())
    {
        auto photosArea = d.removeFromBottom (70);
        detailPhotosLabel.setBounds (photosArea.removeFromTop (16));
        photosArea.removeFromTop (2);
        photoStripContainer.setBounds (photosArea);
        d.removeFromBottom (6);
    }
    else
    {
        detailPhotosLabel.setBounds (d.removeFromBottom (16));
        photoStripContainer.setBounds (0, 0, 0, 0);
        d.removeFromBottom (4);
    }

    const int chkH = detailChecklist.getPreferredHeight (std::max (46, d.getHeight() / 2));
    detailChecklist.setBounds (d.removeFromBottom (chkH));
    d.removeFromBottom (6);

    detailNotesEditor.setBounds (d);
}

} // namespace tracknotes
