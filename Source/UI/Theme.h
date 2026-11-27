#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace tracknotes::theme
{

inline const juce::Colour bgMain        { 0xff13161c };
inline const juce::Colour bgHeader      { 0xff191d26 };
inline const juce::Colour bgPanel       { 0xff1a1e27 };
inline const juce::Colour bgInput       { 0xff101319 };
inline const juce::Colour bgCard        { 0xff222734 };
inline const juce::Colour bgCardHover   { 0xff2a3142 };
inline const juce::Colour border        { 0xff2c3344 };
inline const juce::Colour borderLight   { 0xff3b4459 };
inline const juce::Colour accent        { 0xff4f8cff };
inline const juce::Colour accentHover   { 0xff699eff };
inline const juce::Colour accentSoft    { 0x264f8cff };
inline const juce::Colour success       { 0xff38c97e };
inline const juce::Colour danger        { 0xffe05561 };
inline const juce::Colour dangerHover   { 0xffef6c77 };
inline const juce::Colour textPrimary   { 0xffedf1f7 };
inline const juce::Colour textSecondary { 0xff9aa6ba };
inline const juce::Colour textMuted     { 0xff657085 };

class TrackNotesLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    TrackNotesLookAndFeel();

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

    void drawComboBox (juce::Graphics& g,
                       int width, int height,
                       bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox& box) override;

    void fillTextEditorBackground (juce::Graphics& g,
                                   int width, int height,
                                   juce::TextEditor& textEditor) override;

    void drawTextEditorOutline (juce::Graphics& g,
                                int width, int height,
                                juce::TextEditor& textEditor) override;

    void drawScrollbar (juce::Graphics& g,
                        juce::ScrollBar& scrollbar,
                        int x, int y, int width, int height,
                        bool isScrollbarVertical,
                        int thumbStartPosition, int thumbSize,
                        bool isMouseOver, bool isMouseDown) override;

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
};

} // namespace tracknotes::theme
