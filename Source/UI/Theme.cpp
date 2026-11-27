#include "Theme.h"

namespace tracknotes::theme
{

TrackNotesLookAndFeel::TrackNotesLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, bgMain);
    setColour (juce::Label::textColourId, textPrimary);

    setColour (juce::TextButton::buttonColourId, bgCard);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, textPrimary);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);

    setColour (juce::ComboBox::backgroundColourId, bgCard);
    setColour (juce::ComboBox::textColourId, textPrimary);
    setColour (juce::ComboBox::outlineColourId, border);
    setColour (juce::ComboBox::arrowColourId, textSecondary);

    setColour (juce::PopupMenu::backgroundColourId, bgPanel);
    setColour (juce::PopupMenu::textColourId, textPrimary);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);

    setColour (juce::TextEditor::backgroundColourId, bgInput);
    setColour (juce::TextEditor::textColourId, textPrimary);
    setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.35f));
    setColour (juce::TextEditor::highlightedTextColourId, textPrimary);
    setColour (juce::TextEditor::outlineColourId, border);
    setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setColour (juce::CaretComponent::caretColourId, accent);

    setColour (juce::ScrollBar::thumbColourId, borderLight);
}

void TrackNotesLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                                  juce::Button& button,
                                                  const juce::Colour& backgroundColour,
                                                  bool shouldDrawButtonAsHighlighted,
                                                  bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const float radius = 6.0f;

    auto base = backgroundColour;
    if (! button.isEnabled())
        base = base.withAlpha (0.4f);
    else if (shouldDrawButtonAsDown)
        base = base.darker (0.15f);
    else if (shouldDrawButtonAsHighlighted)
        base = base.brighter (0.12f);

    g.setColour (base);
    g.fillRoundedRectangle (bounds, radius);

    const bool isAccent = (backgroundColour == accent || backgroundColour == danger);
    g.setColour (isAccent ? base.brighter (0.15f) : borderLight.withAlpha (0.7f));
    g.drawRoundedRectangle (bounds, radius, 1.0f);
}

void TrackNotesLookAndFeel::drawComboBox (juce::Graphics& g,
                                          int width, int height,
                                          bool isButtonDown,
                                          int, int, int, int,
                                          juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height)).reduced (0.5f);
    const float radius = 6.0f;

    g.setColour (isButtonDown ? bgCardHover : bgCard);
    g.fillRoundedRectangle (bounds, radius);

    g.setColour (box.hasKeyboardFocus (true) ? accent : borderLight.withAlpha (0.7f));
    g.drawRoundedRectangle (bounds, radius, 1.0f);

    const float arrowX = static_cast<float> (width) - 16.0f;
    const float arrowY = static_cast<float> (height) * 0.5f;
    juce::Path arrow;
    arrow.startNewSubPath (arrowX - 3.5f, arrowY - 2.0f);
    arrow.lineTo (arrowX, arrowY + 2.5f);
    arrow.lineTo (arrowX + 3.5f, arrowY - 2.0f);

    g.setColour (textSecondary);
    g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void TrackNotesLookAndFeel::fillTextEditorBackground (juce::Graphics& g,
                                                      int width, int height,
                                                      juce::TextEditor& textEditor)
{
    auto bounds = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height));
    g.setColour (textEditor.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (bounds, 6.0f);
}

void TrackNotesLookAndFeel::drawTextEditorOutline (juce::Graphics& g,
                                                   int width, int height,
                                                   juce::TextEditor& textEditor)
{
    auto bounds = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height)).reduced (0.5f);
    const bool focused = textEditor.hasKeyboardFocus (true) && ! textEditor.isReadOnly();
    g.setColour (focused ? accent : border);
    g.drawRoundedRectangle (bounds, 6.0f, focused ? 1.5f : 1.0f);
}

void TrackNotesLookAndFeel::drawScrollbar (juce::Graphics& g,
                                           juce::ScrollBar&,
                                           int x, int y, int width, int height,
                                           bool isScrollbarVertical,
                                           int thumbStartPosition, int thumbSize,
                                           bool isMouseOver, bool isMouseDown)
{
    if (thumbSize <= 0)
        return;

    juce::Rectangle<float> thumb;
    if (isScrollbarVertical)
        thumb = { static_cast<float> (x) + 2.0f, static_cast<float> (thumbStartPosition) + 2.0f,
                  static_cast<float> (width) - 4.0f, static_cast<float> (thumbSize) - 4.0f };
    else
        thumb = { static_cast<float> (thumbStartPosition) + 2.0f, static_cast<float> (y) + 2.0f,
                  static_cast<float> (thumbSize) - 4.0f, static_cast<float> (height) - 4.0f };

    auto col = (isMouseOver || isMouseDown) ? textSecondary : borderLight;
    g.setColour (col.withAlpha (0.75f));
    g.fillRoundedRectangle (thumb, 3.0f);
}

juce::Font TrackNotesLookAndFeel::getTextButtonFont (juce::TextButton&, int)
{
    return juce::Font (juce::FontOptions (13.0f, juce::Font::plain));
}

juce::Font TrackNotesLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return juce::Font (juce::FontOptions (12.5f, juce::Font::plain));
}

} // namespace tracknotes::theme
