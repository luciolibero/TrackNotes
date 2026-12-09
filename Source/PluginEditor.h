#pragma once

#include "Model/Localization.h"
#include "PluginProcessor.h"
#include "UI/AudioMemoPanel.h"
#include "UI/ChecklistPanel.h"
#include "UI/HelpOverlay.h"
#include "UI/ImageGalleryComponent.h"
#include "UI/ImageLightbox.h"
#include "UI/SessionOverviewComponent.h"
#include "UI/SettingsBar.h"
#include "UI/TagBarComponent.h"
#include "UI/Theme.h"
#include "UI/WifiQrOverlay.h"

#include <memory>

class TrackNotesAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                             public juce::FileDragAndDropTarget,
                                             private TrackNotesAudioProcessor::Listener,
                                             private tracknotes::InstanceRegistry::Listener,
                                             private tracknotes::Localization::Listener,
                                             private juce::MultiTimer
{
public:
    explicit TrackNotesAudioProcessorEditor (TrackNotesAudioProcessor&);
    ~TrackNotesAudioProcessorEditor() override;

    void paint (juce::Graphics& g) override;
    void paintOverChildren (juce::Graphics& g) override;
    void resized() override;

    void showHelpOverlay();
    void showWifiQrOverlay();
    void hideWifiQrOverlay();
    void openLightboxForImage (size_t imageIndex);
    void setSessionViewActive (bool active);
    bool isSessionViewActive() const noexcept { return sessionViewActive; }

    // FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    static constexpr int kHostDebounceTimerId = 1;
    static constexpr int kAudioPollTimerId = 2;

    void documentChangedFromHost() override;
    void instanceCountChanged (size_t totalInstances) override;
    void sessionDataChanged() override;
    void languageChanged (tracknotes::Language newLanguage) override;
    void timerCallback (int timerID) override;

    void syncFromProcessor();
    void refreshAllLanguageStrings();
    void updateStatusBar();
    void showStatusMessage (const juce::String& message, bool isError = false);

    void showTemplateMenu();
    void promptSaveCustomTemplate();
    void applyTemplateWithMode (const tracknotes::StudioTemplate& tpl, bool replaceExisting);

    void toggleDawAudioRecording();
    void openImportAudioChooser();
    void openExportAudioWavChooser (const tracknotes::AudioMemo& memo);

    void openAddImageChooser();
    void handleDroppedOrSelectedFiles (const juce::Array<juce::File>& files);
    void openExportCardChooser();
    void openExportPdfChooser (bool wholeSession, tracknotes::PdfContentMode mode);
    void openExportCustomTracksPdfChooser (const std::vector<tracknotes::TrackSnapshot>& tracksToExport,
                                           tracknotes::PdfContentMode mode,
                                           const juce::String& titleSuffix);
    void openImportChooser (bool mergeWithExisting);
    void openSaveImageCopyChooser (const tracknotes::NoteImage& image);
    void recompressExistingImages();

    static bool isSupportedImageFile (const juce::File& file);
    static bool isCardFile (const juce::File& file);

    TrackNotesAudioProcessor& processorRef;
    tracknotes::theme::TrackNotesLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 550 };

    tracknotes::SettingsBar settingsBar;

    // Track View controls
    juce::Label notesHeaderLabel;
    juce::TextButton templateButton;
    juce::TextButton clearNotesButton;
    juce::ComboBox statusSelector;
    tracknotes::TagBarComponent tagBar;
    juce::TextEditor notesEditor;
    tracknotes::ChecklistPanel checklistPanel;

    tracknotes::ImageGalleryComponent gallery;
    tracknotes::AudioMemoPanel audioMemoPanel;

    // Session Overview View
    tracknotes::SessionOverviewComponent sessionOverview;
    bool sessionViewActive = false;

    // Overlays
    tracknotes::ImageLightbox lightbox;
    tracknotes::WifiQrOverlay wifiQrOverlay;
    tracknotes::HelpOverlay helpOverlay;
    int lightboxTargetInstanceNum = 0;

    // Status bar
    juce::Label brandLabel;
    juce::Label statusMessageLabel;
    juce::Label footprintLabel;

    juce::Rectangle<int> notesPanelBounds;

    bool isDragOver = false;
    bool pendingHostNotify = false;
    bool isSyncingUi = false;
    uint64_t lastAudioHeartbeat = 0;

    std::unique_ptr<juce::FileChooser> activeChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackNotesAudioProcessorEditor)
};
