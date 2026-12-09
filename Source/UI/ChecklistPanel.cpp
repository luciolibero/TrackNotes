#include "ChecklistPanel.h"
#include "../Model/Localization.h"
#include "Theme.h"

namespace tracknotes
{

class ChecklistPanel::RowComponent final : public juce::Component
{
public:
    RowComponent (const ChecklistItem& item,
                  std::function<void (const juce::String&, bool)> onToggle,
                  std::function<void (const juce::String&)> onRemove)
        : itemId (item.id),
          itemText (item.text),
          isChecked (item.checked),
          toggleCallback (std::move (onToggle)),
          removeCallback (std::move (onRemove))
    {
        checkbox.setToggleState (item.checked, juce::dontSendNotification);
        checkbox.setColour (juce::ToggleButton::tickColourId, theme::success);
        checkbox.setColour (juce::ToggleButton::tickDisabledColourId, theme::textMuted);
        checkbox.onClick = [this]
        {
            isChecked = checkbox.getToggleState();
            repaint();
            if (toggleCallback)
                toggleCallback (itemId, isChecked);
        };
        addAndMakeVisible (checkbox);

        deleteButton.setButtonText ("x");
        deleteButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        deleteButton.setColour (juce::TextButton::buttonOnColourId, theme::danger.withAlpha (0.25f));
        deleteButton.setColour (juce::TextButton::textColourOffId, theme::textMuted);
        deleteButton.setTooltip (tr ("Rimuovi voce checklist", "Remove checklist item"));
        deleteButton.onClick = [this]
        {
            if (removeCallback)
                removeCallback (itemId);
        };
        addAndMakeVisible (deleteButton);
    }

    void paint (juce::Graphics& g) override
    {
        auto textArea = getLocalBounds().withTrimmedLeft (26).withTrimmedRight (24);
        g.setFont (juce::Font (juce::FontOptions (12.5f)));
        g.setColour (isChecked ? theme::textMuted : theme::textPrimary);
        g.drawFittedText (itemText, textArea, juce::Justification::centredLeft, 1);

        if (isChecked)
        {
            const float textW = std::min (static_cast<float> (textArea.getWidth()),
                                          juce::GlyphArrangement::getStringWidth (juce::Font (juce::FontOptions (12.5f)), itemText));
            const float midY = static_cast<float> (textArea.getCentreY());
            g.setColour (theme::textMuted.withAlpha (0.75f));
            g.drawHorizontalLine (static_cast<int> (midY),
                                  static_cast<float> (textArea.getX()),
                                  static_cast<float> (textArea.getX()) + textW);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds();
        checkbox.setBounds (b.removeFromLeft (24));
        deleteButton.setBounds (b.removeFromRight (22).reduced (1, 2));
    }

private:
    juce::String itemId;
    juce::String itemText;
    bool isChecked = false;
    std::function<void (const juce::String&, bool)> toggleCallback;
    std::function<void (const juce::String&)> removeCallback;

    juce::ToggleButton checkbox;
    juce::TextButton deleteButton;
};

class ChecklistPanel::ContentComponent final : public juce::Component
{
public:
    void setRows (std::vector<std::unique_ptr<RowComponent>> newRows)
    {
        rows.clear();
        for (auto& r : newRows)
        {
            addAndMakeVisible (r.get());
            rows.push_back (std::move (r));
        }
        resized();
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

    static constexpr int kRowHeight = 24;

private:
    std::vector<std::unique_ptr<RowComponent>> rows;
};

ChecklistPanel::ChecklistPanel()
{
    headerLabel.setFont (juce::Font (juce::FontOptions (10.8f, juce::Font::bold)));
    headerLabel.setColour (juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible (headerLabel);

    content = std::make_unique<ContentComponent>();
    viewport.setViewedComponent (content.get(), false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    addInput.setMultiLine (false);
    addInput.setReturnKeyStartsNewLine (false);
    addInput.setFont (juce::Font (juce::FontOptions (12.5f)));
    addInput.setIndents (8, 4);
    addInput.onReturnKey = [this] { submitNewItem(); };
    addAndMakeVisible (addInput);

    addButton.setColour (juce::TextButton::buttonColourId, theme::bgCard);
    addButton.onClick = [this] { submitNewItem(); };
    addAndMakeVisible (addButton);

    refreshLanguage();
}

ChecklistPanel::~ChecklistPanel() = default;

void ChecklistPanel::setItems (const std::vector<ChecklistItem>& items)
{
    currentItems = items;
    rebuildRows();
    refreshLanguage();
    resized();
    repaint();
}

void ChecklistPanel::refreshLanguage()
{
    int done = 0;
    for (const auto& item : currentItems)
        if (item.checked)
            ++done;

    juce::String title = "CHECKLIST";
    if (! currentItems.empty())
        title << " (" << done << "/" << static_cast<int> (currentItems.size()) << ")";

    headerLabel.setText (title, juce::dontSendNotification);
    addInput.setTextToShowWhenEmpty (tr ("+ Aggiungi voce checklist (Invio)...",
                                         "+ Add recall checklist item (Enter)..."),
                                     theme::textMuted);
    addButton.setTooltip (tr ("Aggiungi voce alla checklist", "Add checklist item"));
    addInput.repaint();
}

int ChecklistPanel::getPreferredHeight (int maxHeight) const noexcept
{
    const int baseH = 18 + 26 + 10; // header + input row + padding
    const int rowsH = static_cast<int> (currentItems.size()) * ContentComponent::kRowHeight;
    if (rowsH == 0)
        return 46; // compact single add-row + subtle label
    return juce::jmin (maxHeight, baseH + juce::jmin (rowsH + 4, 110));
}

void ChecklistPanel::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (theme::bgInput.withAlpha (0.75f));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (theme::border);
    g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
}

void ChecklistPanel::resized()
{
    auto area = getLocalBounds().reduced (6, 4);
    if (currentItems.empty())
    {
        headerLabel.setVisible (false);
        viewport.setVisible (false);
        auto row = area.withSizeKeepingCentre (area.getWidth(), juce::jmin (26, area.getHeight()));
        addButton.setBounds (row.removeFromRight (28));
        row.removeFromRight (4);
        addInput.setBounds (row);
        return;
    }

    headerLabel.setVisible (true);
    viewport.setVisible (true);

    headerLabel.setBounds (area.removeFromTop (16));
    area.removeFromTop (2);

    auto inputRow = area.removeFromBottom (25);
    addButton.setBounds (inputRow.removeFromRight (28));
    inputRow.removeFromRight (4);
    addInput.setBounds (inputRow);
    area.removeFromBottom (4);

    viewport.setBounds (area);
    const int contentW = std::max (80, viewport.getWidth() - (viewport.isVerticalScrollBarShown() ? 10 : 2));
    content->setSize (contentW, std::max (area.getHeight(), content->getRequiredHeight()));
}

void ChecklistPanel::submitNewItem()
{
    const auto text = addInput.getText().trim();
    if (text.isEmpty())
        return;

    addInput.clear();
    if (onItemAdded)
        onItemAdded (text);
}

void ChecklistPanel::rebuildRows()
{
    std::vector<std::unique_ptr<RowComponent>> rows;
    rows.reserve (currentItems.size());

    for (const auto& item : currentItems)
    {
        rows.push_back (std::make_unique<RowComponent> (
            item,
            [this] (const juce::String& id, bool checked)
            {
                if (onItemToggled)
                    onItemToggled (id, checked);
            },
            [this] (const juce::String& id)
            {
                if (onItemRemoved)
                    onItemRemoved (id);
            }));
    }

    content->setRows (std::move (rows));
}

} // namespace tracknotes
