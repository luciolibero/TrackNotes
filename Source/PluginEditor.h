#pragma once

#include "PluginProcessor.h"
#include "UI/HelpOverlay.h"
#include "UI/ImageGalleryComponent.h"
#include "UI/ImageLightbox.h"
#include "UI/SettingsBar.h"
#include "UI/Theme.h"

#include <memory>

class TrackNotesAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                             public juce::FileDragAndDropTarget,
                                             private TrackNotesAudioProcessor::Listener,
                                             private tracknotes::InstanceRegistry::Listener,
                                             private juce::Timer
{
public:
    explicit TrackNotesAudioProcessorEditor (TrackNotesAudioProcessor&);
    ~TrackNotesAudioProcessorEditor() override;

    void paint (juce::Graphics& g) override;
    void paintOverChildren (juce::Graphics& g) override;
    void resized() override;

    void showHelpOverlay();

    // FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    void documentChangedFromHost() override;
    void instanceCountChanged (size_t totalInstances) override;
    void timerCallback() override;

    void syncFromProcessor();
    void updateStatusBar();
    void showStatusMessage (const juce::String& message, bool isError = false);

    void openAddImageChooser();
    void handleDroppedOrSelectedFiles (const juce::Array<juce::File>& files);
    void openExportCardChooser();
    void openExportPdfChooser (bool wholeSession, tracknotes::PdfContentMode mode);
    void openImportChooser (bool mergeWithExisting);
    void openSaveImageCopyChooser (const tracknotes::NoteImage& image);
    void recompressExistingImages();

    static bool isSupportedImageFile (const juce::File& file);
    static bool isCardFile (const juce::File& file);

    TrackNotesAudioProcessor& processorRef;
    tracknotes::theme::TrackNotesLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 550 };

    tracknotes::SettingsBar settingsBar;

    juce::Label notesHeaderLabel;
    juce::TextButton clearNotesButton { "Svuota" };
    juce::TextEditor notesEditor;

    tracknotes::ImageGalleryComponent gallery;
    tracknotes::ImageLightbox lightbox;
    tracknotes::HelpOverlay helpOverlay;

    juce::Label brandLabel;
    juce::Label statusMessageLabel;
    juce::Label footprintLabel;

    juce::Rectangle<int> notesPanelBounds;

    bool isDragOver = false;
    bool pendingHostNotify = false;
    bool isSyncingUi = false;

    std::unique_ptr<juce::FileChooser> activeChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackNotesAudioProcessorEditor)
};
