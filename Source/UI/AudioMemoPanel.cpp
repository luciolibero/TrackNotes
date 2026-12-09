#include "AudioMemoPanel.h"
#include "../Model/AudioMemoCodec.h"
#include "../Model/ImageCompressor.h"
#include "../Model/Localization.h"
#include "Theme.h"

#include <algorithm>

namespace tracknotes
{

class AudioMemoPanel::MemoRow final : public juce::Component
{
public:
    MemoRow (const AudioMemo& m,
             bool playing,
             float progress,
             std::function<void (const juce::String&)> onPlay,
             std::function<void (const AudioMemo&)> onExport,
             std::function<void (const juce::String&)> onDelete)
        : memo (m),
          isPlaying (playing),
          playProgress (progress),
          playCb (std::move (onPlay)),
          exportCb (std::move (onExport)),
          deleteCb (std::move (onDelete))
    {
        playButton.setButtonText (isPlaying ? "[]" : ">");
        playButton.setColour (juce::TextButton::buttonColourId, isPlaying ? theme::success : theme::accent);
        playButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        playButton.setTooltip (isPlaying ? tr ("Ferma riproduzione", "Stop playback")
                                         : tr ("Riproduci sulla traccia DAW", "Play through DAW track output"));
        playButton.onClick = [this]
        {
            if (playCb)
                playCb (memo.id);
        };
        addAndMakeVisible (playButton);

        wavButton.setButtonText ("WAV");
        wavButton.setColour (juce::TextButton::buttonColourId, theme::bgCard);
        wavButton.setTooltip (tr ("Esporta questa nota vocale in WAV", "Export this voice memo as WAV"));
        wavButton.onClick = [this]
        {
            if (exportCb)
                exportCb (memo);
        };
        addAndMakeVisible (wavButton);

        delButton.setButtonText ("x");
        delButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        delButton.setColour (juce::TextButton::textColourOffId, theme::textMuted);
        delButton.setTooltip (tr ("Elimina nota vocale", "Delete audio memo"));
        delButton.onClick = [this]
        {
            if (deleteCb)
                deleteCb (memo.id);
        };
        addAndMakeVisible (delButton);
    }

    void updatePlayback (bool playing, float progress)
    {
        if (isPlaying != playing || std::abs (playProgress - progress) > 0.004f)
        {
            isPlaying = playing;
            playProgress = progress;
            playButton.setButtonText (isPlaying ? "[]" : ">");
            playButton.setColour (juce::TextButton::buttonColourId, isPlaying ? theme::success : theme::accent);
            repaint();
        }
    }

    const juce::String& getMemoId() const noexcept { return memo.id; }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f, 2.0f);
        g.setColour (isPlaying ? theme::accent.withAlpha (0.14f) : theme::bgCard);
        g.fillRoundedRectangle (b, 5.0f);
        g.setColour (isPlaying ? theme::accent : theme::border);
        g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 1.0f);

        auto mid = getLocalBounds().withTrimmedLeft (34).withTrimmedRight (68).reduced (4, 3);
        auto topRow = mid.removeFromTop (14);

        const juce::String meta = AudioMemoCodec::formatDuration (memo.durationSeconds)
                                  + juce::String::fromUTF8 (" \xc2\xb7 ")
                                  + ImageCompressor::formatByteSize (memo.getByteSize());

        const juce::Font mf (juce::FontOptions (10.2f));
        const int metaW = static_cast<int> (std::ceil (juce::GlyphArrangement::getStringWidth (mf, meta))) + 6;

        g.setFont (mf);
        g.setColour (theme::textSecondary);
        g.drawFittedText (meta, topRow.removeFromRight (metaW), juce::Justification::centredRight, 1);

        g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
        g.setColour (theme::textPrimary);
        g.drawFittedText (memo.label, topRow, juce::Justification::centredLeft, 1);

        // Waveform bar strip
        auto wf = mid.reduced (0, 2).toFloat();
        if (! memo.waveformPeaks.empty() && wf.getWidth() > 12.0f && wf.getHeight() > 4.0f)
        {
            const int bars = static_cast<int> (memo.waveformPeaks.size());
            const float step = wf.getWidth() / static_cast<float> (bars);
            const float barW = std::max (1.5f, step - 1.2f);
            const float midY = wf.getCentreY();

            for (int i = 0; i < bars; ++i)
            {
                const float frac = static_cast<float> (i) / static_cast<float> (bars);
                const float h = std::max (2.0f, memo.waveformPeaks[static_cast<size_t> (i)] * wf.getHeight());
                const float x = wf.getX() + static_cast<float> (i) * step;
                g.setColour ((isPlaying && frac <= playProgress) ? theme::success : theme::accent.withAlpha (0.72f));
                g.fillRoundedRectangle (x, midY - h * 0.5f, barW, h, 1.0f);
            }
        }
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (4, 4);
        playButton.setBounds (b.removeFromLeft (26));
        delButton.setBounds (b.removeFromRight (20));
        b.removeFromRight (2);
        wavButton.setBounds (b.removeFromRight (38));
    }

private:
    AudioMemo memo;
    bool isPlaying = false;
    float playProgress = 0.0f;
    std::function<void (const juce::String&)> playCb;
    std::function<void (const AudioMemo&)> exportCb;
    std::function<void (const juce::String&)> deleteCb;

    juce::TextButton playButton;
    juce::TextButton wavButton;
    juce::TextButton delButton;
};

class AudioMemoPanel::ListContent final : public juce::Component
{
public:
    void setRows (std::vector<std::unique_ptr<MemoRow>> newRows)
    {
        rows.clear();
        for (auto& r : newRows)
        {
            addAndMakeVisible (r.get());
            rows.push_back (std::move (r));
        }
        resized();
    }

    void updatePlayback (const juce::String& playingId, float progress)
    {
        for (auto& r : rows)
            r->updatePlayback (playingId.isNotEmpty() && r->getMemoId() == playingId, progress);
    }

    int getRequiredHeight() const noexcept
    {
        return static_cast<int> (rows.size()) * kRowHeight;
    }

    void resized() override
    {
        int y = 0;
        const int w = getWidth();
        for (auto& r : rows)
        {
            r->setBounds (0, y, w, kRowHeight);
            y += kRowHeight;
        }
    }

    static constexpr int kRowHeight = 36;

private:
    std::vector<std::unique_ptr<MemoRow>> rows;
};

AudioMemoPanel::AudioMemoPanel()
{
    headerLabel.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
    headerLabel.setColour (juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible (headerLabel);

    recordButton.onClick = [this]
    {
        if (onToggleRecordClicked)
            onToggleRecordClicked();
    };
    addAndMakeVisible (recordButton);

    importButton.setColour (juce::TextButton::buttonColourId, theme::bgCard);
    importButton.onClick = [this]
    {
        if (onImportAudioClicked)
            onImportAudioClicked();
    };
    addAndMakeVisible (importButton);

    listContent = std::make_unique<ListContent>();
    viewport.setViewedComponent (listContent.get(), false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    refreshLanguage();
}

AudioMemoPanel::~AudioMemoPanel() = default;

void AudioMemoPanel::setMemos (const std::vector<AudioMemo>& memos)
{
    currentMemos = memos;
    rebuildRows();
    refreshLanguage();
    resized();
    repaint();
}

void AudioMemoPanel::setRecordingState (bool recording, double elapsedSeconds, float inputPeak)
{
    const bool changed = (recordingActive != recording)
                         || (std::abs (recordingSeconds - elapsedSeconds) > 0.15)
                         || (recording && std::abs (recordingPeak - inputPeak) > 0.02f);
    recordingActive = recording;
    recordingSeconds = elapsedSeconds;
    recordingPeak = inputPeak;

    if (changed)
    {
        refreshLanguage();
        repaint();
    }
}

void AudioMemoPanel::setPlaybackState (const juce::String& playingMemoId, float progress01)
{
    currentPlayingId = playingMemoId;
    currentPlayProgress = progress01;
    if (listContent != nullptr)
        listContent->updatePlayback (currentPlayingId, currentPlayProgress);
}

void AudioMemoPanel::refreshLanguage()
{
    juce::String head = "AUDIO MEMO";
    if (! currentMemos.empty())
        head << " (" << static_cast<int> (currentMemos.size()) << ")";
    headerLabel.setText (head, juce::dontSendNotification);

    if (recordingActive)
    {
        recordButton.setButtonText (tr ("Stop ", "Stop ") + AudioMemoCodec::formatDuration (recordingSeconds));
        recordButton.setColour (juce::TextButton::buttonColourId, theme::danger);
        recordButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        recordButton.setTooltip (tr ("Ferma registrazione e salva nota vocale compressa nella DAW",
                                     "Stop recording and save compressed voice memo inside DAW"));
    }
    else
    {
        recordButton.setButtonText (tr ("Rec DAW", "Rec DAW"));
        recordButton.setColour (juce::TextButton::buttonColourId, theme::bgCard);
        recordButton.setColour (juce::TextButton::textColourOffId, theme::danger);
        recordButton.setTooltip (tr ("Registra nota vocale (max 60s) dal segnale della traccia DAW",
                                     "Record voice memo (max 60s) from the DAW track audio bus"));
    }

    importButton.setButtonText (tr ("+ Audio", "+ Audio"));
    importButton.setTooltip (tr ("Importa un file audio (WAV, MP3, M4A, OGG, FLAC) come nota vocale",
                                 "Import an audio file (WAV, MP3, M4A, OGG, FLAC) as a voice memo"));
}

int AudioMemoPanel::getPreferredHeight (int maxHeight) const noexcept
{
    if (currentMemos.empty())
        return 42;

    const int rowsH = static_cast<int> (currentMemos.size()) * ListContent::kRowHeight;
    return juce::jmin (maxHeight, 44 + juce::jmin (rowsH + 4, 112));
}

void AudioMemoPanel::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (theme::bgPanel);
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (recordingActive ? theme::danger : theme::border);
    g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, recordingActive ? 1.5f : 1.0f);

    if (recordingActive)
    {
        auto meter = getLocalBounds().reduced (10, 8).removeFromTop (24);
        meter.removeFromLeft (110);
        meter.removeFromRight (166);
        if (meter.getWidth() > 28)
        {
            auto bar = meter.reduced (4, 8).toFloat();
            g.setColour (theme::bgInput);
            g.fillRoundedRectangle (bar, 3.0f);
            const float lvl = juce::jlimit (0.04f, 1.0f, std::sqrt (recordingPeak));
            g.setColour (lvl > 0.85f ? theme::danger : theme::success);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * lvl), 3.0f);
        }
    }
}

void AudioMemoPanel::resized()
{
    auto area = getLocalBounds().reduced (10, 7);
    auto topRow = area.removeFromTop (26);
    importButton.setBounds (topRow.removeFromRight (66));
    topRow.removeFromRight (6);
    recordButton.setBounds (topRow.removeFromRight (84));
    topRow.removeFromRight (6);
    headerLabel.setBounds (topRow);

    if (currentMemos.empty())
    {
        viewport.setVisible (false);
        return;
    }

    viewport.setVisible (true);
    area.removeFromTop (5);
    viewport.setBounds (area);
    const int contentW = std::max (120, viewport.getWidth() - (viewport.isVerticalScrollBarShown() ? 10 : 2));
    listContent->setSize (contentW, std::max (area.getHeight(), listContent->getRequiredHeight()));
}

void AudioMemoPanel::rebuildRows()
{
    std::vector<std::unique_ptr<MemoRow>> rows;
    rows.reserve (currentMemos.size());

    for (const auto& memo : currentMemos)
    {
        const bool isPlay = currentPlayingId.isNotEmpty() && memo.id == currentPlayingId;
        rows.push_back (std::make_unique<MemoRow> (
            memo,
            isPlay,
            isPlay ? currentPlayProgress : 0.0f,
            [this] (const juce::String& id) { if (onPlayStopClicked) onPlayStopClicked (id); },
            [this] (const AudioMemo& m)     { if (onExportWavClicked) onExportWavClicked (m); },
            [this] (const juce::String& id) { if (onDeleteClicked) onDeleteClicked (id); }));
    }

    listContent->setRows (std::move (rows));
}

} // namespace tracknotes
