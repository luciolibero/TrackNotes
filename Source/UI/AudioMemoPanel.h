#pragma once

#include "../Model/AudioMemo.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace tracknotes
{

class AudioMemoPanel final : public juce::Component
{
public:
    AudioMemoPanel();
    ~AudioMemoPanel() override;

    void setMemos (const std::vector<AudioMemo>& memos);
    void setRecordingState (bool recording, double elapsedSeconds, float inputPeak);
    void setPlaybackState (const juce::String& playingMemoId, float progress01);
    void refreshLanguage();

    int getPreferredHeight (int maxHeight) const noexcept;

    void paint (juce::Graphics& g) override;
    void resized() override;

    std::function<void ()> onToggleRecordClicked;
    std::function<void ()> onImportAudioClicked;
    std::function<void (const juce::String& memoId)> onPlayStopClicked;
    std::function<void (const AudioMemo& memo)> onExportWavClicked;
    std::function<void (const juce::String& memoId)> onDeleteClicked;

private:
    class MemoRow;
    class ListContent;

    void rebuildRows();

    std::vector<AudioMemo> currentMemos;
    bool recordingActive = false;
    double recordingSeconds = 0.0;
    float recordingPeak = 0.0f;
    juce::String currentPlayingId;
    float currentPlayProgress = 0.0f;

    juce::Label headerLabel;
    juce::TextButton recordButton;
    juce::TextButton importButton;
    juce::Viewport viewport;
    std::unique_ptr<ListContent> listContent;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioMemoPanel)
};

} // namespace tracknotes
