#include "TagBarComponent.h"
#include "../Model/Localization.h"
#include "../Model/StudioTemplates.h"
#include "Theme.h"

namespace tracknotes
{

class TagBarComponent::TagChip final : public juce::Component,
                                       public juce::SettableTooltipClient
{
public:
    TagChip (const juce::String& tagText, std::function<void (const juce::String&)> onRemove)
        : tag (tagText), removeCallback (std::move (onRemove))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip (tr ("Clicca per rimuovere il tag #", "Click to remove tag #") + tag);
    }

    int getPreferredWidth() const
    {
        const juce::Font font (juce::FontOptions (11.2f, juce::Font::bold));
        const int textW = static_cast<int> (std::ceil (juce::GlyphArrangement::getStringWidth (font, "#" + tag + "  x")));
        return juce::jlimit (48, 150, textW + 14);
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (hovered ? theme::danger.withAlpha (0.24f) : theme::accent.withAlpha (0.18f));
        g.fillRoundedRectangle (b, 10.0f);
        g.setColour (hovered ? theme::danger.withAlpha (0.75f) : theme::accent.withAlpha (0.55f));
        g.drawRoundedRectangle (b, 10.0f, 1.0f);

        g.setFont (juce::Font (juce::FontOptions (11.2f, juce::Font::bold)));
        g.setColour (hovered ? juce::Colours::white : theme::textPrimary);
        g.drawFittedText ("#" + tag + "  x", getLocalBounds().reduced (6, 0), juce::Justification::centred, 1);
    }

    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hovered = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (getLocalBounds().contains (e.getPosition()) && removeCallback)
            removeCallback (tag);
    }

private:
    juce::String tag;
    std::function<void (const juce::String&)> removeCallback;
    bool hovered = false;
};

TagBarComponent::TagBarComponent()
{
    addTagButton.setColour (juce::TextButton::buttonColourId, theme::bgCard);
    addTagButton.onClick = [this] { showAddTagMenu(); };
    addAndMakeVisible (addTagButton);
    refreshLanguage();
}

TagBarComponent::~TagBarComponent() = default;

void TagBarComponent::setTags (const juce::StringArray& tags)
{
    currentTags = tags;
    rebuildChips();
    resized();
}

void TagBarComponent::refreshLanguage()
{
    addTagButton.setButtonText ("+ Tag");
    addTagButton.setTooltip (tr ("Aggiungi tag rapido o personalizzato", "Add quick or custom tag"));
}

void TagBarComponent::resized()
{
    const int h = getHeight();
    const int chipH = juce::jmin (22, h);
    const int y = (h - chipH) / 2;
    const int maxW = getWidth();
    const int addBtnW = 54;
    const int gap = 5;

    int x = 0;
    for (auto& chip : chips)
    {
        const int cw = chip->getPreferredWidth();
        if (x + cw + gap + addBtnW <= maxW)
        {
            chip->setVisible (true);
            chip->setBounds (x, y, cw, chipH);
            x += cw + gap;
        }
        else
        {
            chip->setVisible (false);
        }
    }

    addTagButton.setBounds (x, y, juce::jmin (addBtnW, std::max (36, maxW - x)), chipH);
}

void TagBarComponent::rebuildChips()
{
    chips.clear();
    for (const auto& t : currentTags)
    {
        auto chip = std::make_unique<TagChip> (t, [this] (const juce::String& tagToRemove)
        {
            if (onTagRemoved)
                onTagRemoved (tagToRemove);
        });
        addAndMakeVisible (chip.get());
        chips.push_back (std::move (chip));
    }
}

void TagBarComponent::showAddTagMenu()
{
    juce::PopupMenu menu;
    const auto suggestions = StudioTemplates::getSuggestedQuickTags();

    menu.addSectionHeader (tr ("Tag rapidi da studio", "Quick studio tags"));
    for (int i = 0; i < suggestions.size(); ++i)
    {
        const bool alreadyAdded = currentTags.contains (suggestions[i], true);
        menu.addItem (100 + i, "#" + suggestions[i], ! alreadyAdded, alreadyAdded);
    }

    menu.addSeparator();
    menu.addItem (1, tr ("Nuovo tag personalizzato...", "Custom tag..."));

    juce::Component::SafePointer<TagBarComponent> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addTagButton),
                        [safeThis, suggestions] (int result)
                        {
                            if (safeThis == nullptr)
                                return;

                            if (result == 1)
                            {
                                safeThis->promptCustomTag();
                            }
                            else if (result >= 100 && result < 100 + suggestions.size())
                            {
                                if (safeThis->onTagAdded)
                                    safeThis->onTagAdded (suggestions[result - 100]);
                            }
                        });
}

void TagBarComponent::promptCustomTag()
{
    auto* aw = new juce::AlertWindow (tr ("Nuovo Tag", "New Tag"),
                                      tr ("Inserisci un tag breve (es. Room, Crunch, Overdub):",
                                          "Enter a short tag (e.g. Room, Crunch, Overdub):"),
                                      juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("tag", "", tr ("Tag:", "Tag:"));
    aw->addButton (tr ("Aggiungi", "Add"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton (tr ("Annulla", "Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<TagBarComponent> safeThis (this);
    aw->enterModalState (true,
                         juce::ModalCallbackFunction::create ([safeThis, aw] (int result)
                         {
                             if (result == 1 && safeThis != nullptr)
                             {
                                 const auto val = aw->getTextEditorContents ("tag").trim();
                                 if (val.isNotEmpty() && safeThis->onTagAdded)
                                     safeThis->onTagAdded (val);
                             }
                         }),
                         true);
}

} // namespace tracknotes
