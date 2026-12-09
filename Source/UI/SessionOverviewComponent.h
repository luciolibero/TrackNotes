#pragma once

#include "../Model/InstanceRegistry.h"
#include "../Model/SessionPdfExporter.h"
#include "ChecklistPanel.h"
#include "TagBarComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace tracknotes
{

class SessionOverviewComponent final : public juce::Component
{
public:
    explicit SessionOverviewComponent (int hostInstanceNumber);
    ~SessionOverviewComponent() override;

    void refreshFromRegistry();
    void refreshLanguage();

    void paint (juce::Graphics& g) override;
    void resized() override;

    std::function<void (int targetInstanceNumber, const std::vector<NoteImage>& images, size_t startIndex)> onOpenLightbox;
    std::function<void (const std::vector<TrackSnapshot>& tracksToExport, PdfContentMode mode, const juce::String& titleSuffix)> onExportFilteredPdf;
    std::function<void (const juce::String& statusMsg)> onStatusMessage;

private:
    class TrackRowCard;
    class TrackListContent;
    class MiniPhotoThumb;

    void applyFiltersAndRebuildList();
    bool matchesFilter (const TrackSnapshot& snap) const;
    void selectInstance (int instanceNumber);
    void populateDetailEditor();
    void rebuildPhotoStrip (const std::vector<NoteImage>& images);
    void showExportPdfMenu();

    int hostInstanceNum = 0;
    int selectedInstanceNum = 0;
    bool isSyncingDetail = false;

    std::vector<TrackSnapshot> allSnapshots;
    std::vector<TrackSnapshot> filteredSnapshots;

    // Top filter bar
    juce::TextEditor searchEditor;
    juce::ComboBox statusFilterBox;
    juce::TextButton exportPdfButton;
    juce::Label summaryLabel;

    // Left track list
    juce::Rectangle<int> listPanelBounds;
    juce::Viewport listViewport;
    std::unique_ptr<TrackListContent> listContent;

    // Right live detail editor
    juce::Rectangle<int> detailPanelBounds;
    juce::Label detailHeaderLabel;
    juce::ComboBox detailStatusBox;
    juce::TextEditor detailTitleEditor;
    TagBarComponent detailTagBar;
    juce::TextEditor detailNotesEditor;
    ChecklistPanel detailChecklist;
    juce::Label detailPhotosLabel;
    juce::Component photoStripContainer;
    std::vector<std::unique_ptr<MiniPhotoThumb>> photoThumbs;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SessionOverviewComponent)
};

} // namespace tracknotes
