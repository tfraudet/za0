// SPDX-License-Identifier: MIT
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "ui/DisplayState.h"

namespace za0::ui {

/// 40x2 backlit dot-matrix LCD drawn from the emulated HD44780 content.
/// Glyphs come from an original 5x7 font (LcdFont.h); codes 00-0F use the CGRAM.
class LcdDisplay final : public juce::Component, private juce::Timer
{
public:
    LcdDisplay();

    void setState (const Za0DisplayState& s);
    /// Text shown instead of the emulated display (e.g. ROMs missing). Empty = none.
    void setMessage (const juce::String& line1, const juce::String& line2);

    void paint (juce::Graphics&) override;

private:
    /// Physical pixels of the screen, seen from the component's coordinates.
    struct PixelGrid
    {
        float scale = 1.0f;             // physical pixels per unit
        juce::Point<float> origin;      // position of the component in the window, in pixels
    };
    PixelGrid pixelGrid (juce::Graphics& g) const;
    void drawDots (juce::Graphics& g, juce::Rectangle<float> bounds) const;

    void timerCallback() override;
    /// 8 rows of 5 bits for a character code.
    void glyph (std::uint8_t code, std::uint8_t rows[8]) const;

    Za0DisplayState state_;
    bool showMessage_ = false;
    bool blinkPhase_ = false;
};

} // namespace za0::ui
