// SPDX-License-Identifier: MIT
#include "ui/LcdDisplay.h"

#include "ui/LcdFont.h"

#include <array>
#include <cmath>
#include <vector>

namespace za0::ui {

namespace {
constexpr int kColumns = 40;
constexpr int kRows = 2;
constexpr int kDotsX = 6;      // 5 dots + 1 gap
constexpr int kDotsY = 8;      // 7 dots + cursor line
} // namespace

LcdDisplay::LcdDisplay()
{
    setOpaque (true);
    startTimer (400);          // HD44780 blink period is ~0.4 s per phase at 270 kHz
}

void LcdDisplay::setState (const Za0DisplayState& s)
{
    state_ = s;
    showMessage_ = false;
    repaint();
}

void LcdDisplay::setMessage (const juce::String& line1, const juce::String& line2)
{
    Za0DisplayState s;
    s.chars.fill (0x20);
    const juce::String lines[2] = { line1, line2 };
    for (int r = 0; r < kRows; ++r)
        for (int c = 0; c < juce::jmin (kColumns, lines[r].length()); ++c)
            s.chars[size_t (r * kColumns + c)] = std::uint8_t (juce::jlimit (0x20, 0x7F, int (lines[r][c])));
    s.displayOn = true;
    state_ = s;
    showMessage_ = true;
    repaint();
}

void LcdDisplay::timerCallback()
{
    blinkPhase_ = ! blinkPhase_;
    if (state_.displayOn && state_.blinkOn && state_.cursorRow >= 0) repaint();
}

void LcdDisplay::glyph (std::uint8_t code, std::uint8_t rows[8]) const
{
    std::fill (rows, rows + 8, std::uint8_t (0));
    if (code < 0x10)                       // CGRAM, 08-0F mirror 00-07
    {
        for (int i = 0; i < 8; ++i) rows[i] = state_.cgram[size_t ((code & 7) * 8 + i)] & 0x1F;
    }
    else if (code >= 0x20 && code < 0x80)
    {
        for (int i = 0; i < 7; ++i) rows[i] = kLcdFont[code - 0x20][i];
    }
    else if (code == 0xFF)                 // full block
    {
        std::fill (rows, rows + 8, std::uint8_t (0x1F));
    }
}

LcdDisplay::PixelGrid LcdDisplay::pixelGrid (juce::Graphics& g) const
{
    // The transforms of the parents only scale and translate, so two points define the mapping
    // to the window; the rest of the scale (display, host) comes from the graphics context.
    const auto* top = getTopLevelComponent();
    const auto origin = top->getLocalPoint (this, juce::Point<float>());
    const float toWindow = top->getLocalPoint (this, juce::Point<float> (1.0f, 0.0f)).x - origin.x;
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (toWindow <= 0.0f || scale <= 0.0f) return {};
    return { scale, origin * (scale / toWindow) };
}

void LcdDisplay::drawDots (juce::Graphics& g, juce::Rectangle<float> b) const
{
    // The dots are only a few pixels wide: drawn as rectangles, the gaps between them come out
    // differently from one dot to the next (and from one renderer to another) and break up the
    // characters. They are drawn here pixel by pixel instead, from the exact area covered.
    // All the sizes and the vertical positions are proportional to the window, without rounding:
    // the text grows smoothly with it. Only the left edge of each character is moved to a whole
    // pixel, so that a character looks the same all along a row.
    const auto grid = pixelGrid (g);
    const auto area = b * grid.scale + grid.origin;         // in pixels of the window
    const auto pixels = area.getSmallestIntegerContainer();
    if (pixels.isEmpty()) return;

    // Text area: 40 x 2 cells, centred. The cursor line under the second row is left out of the
    // centring: it is nearly always empty, and the text would look too high.
    const float margin = area.getHeight() * 0.14f;
    const auto text = area.reduced (margin * 1.3f, margin);
    const float pitchX = text.getWidth() / float (kColumns * kDotsX - 1);
    const float rowGap = 2.2f * pitchX;
    const float pitchY = juce::jmin (pitchX * 1.12f, (text.getHeight() - rowGap) / float (kRows * kDotsY));
    const float rowPitch = float (kDotsY) * pitchY + rowGap;
    const float textHeight = rowPitch + float (kDotsY - 1) * pitchY;
    // The gaps fade out when they get too thin to be drawn evenly.
    const float gap = juce::jlimit (0.0f, 1.0f, (pitchX - 2.0f) / 2.5f);
    const float dotW = pitchX * (1.0f - 0.14f * gap), dotH = pitchY * (1.0f - 0.12f * gap);

    // Pixels covered by each dot of a character along one axis.
    struct Span { int start = 0; std::vector<float> cover; };
    const auto makeSpan = [] (float from, float to)
    {
        Span span { int (std::floor (from)), {} };
        for (int i = span.start; float (i) < to; ++i)
            span.cover.push_back (juce::jmax (0.0f, juce::jmin (to, float (i + 1)) - juce::jmax (from, float (i))));
        return span;
    };
    std::array<Span, 5> spanX;
    for (int x = 0; x < 5; ++x) spanX[size_t (x)] = makeSpan (float (x) * pitchX, float (x) * pitchX + dotW);

    const int width = pixels.getWidth(), height = pixels.getHeight();
    std::vector<float> lit (size_t (width * height)), unlit (lit.size());

    const bool on = state_.displayOn;
    const float y0 = area.getCentreY() - textHeight * 0.5f - float (pixels.getY());
    for (int r = 0; r < kRows; ++r)
    {
        const float cy = y0 + float (r) * rowPitch;
        std::array<Span, kDotsY> spanY;
        for (int y = 0; y < kDotsY; ++y)
            spanY[size_t (y)] = makeSpan (cy + float (y) * pitchY, cy + float (y) * pitchY + dotH);

        for (int c = 0; c < kColumns; ++c)
        {
            std::uint8_t rows[8];
            glyph (state_.chars[size_t (r * kColumns + c)], rows);

            const bool cursorHere = on && r == state_.cursorRow && c == state_.cursorColumn;
            if (cursorHere && state_.cursorOn) rows[7] = 0x1F;
            if (cursorHere && state_.blinkOn && blinkPhase_) std::fill (rows, rows + 8, std::uint8_t (0x1F));

            const int cx = juce::roundToInt (text.getX() + float (c * kDotsX) * pitchX) - pixels.getX();
            for (int y = 0; y < kDotsY; ++y)
                for (int x = 0; x < 5; ++x)
                {
                    auto& target = on && (rows[y] & (0x10 >> x)) ? lit : unlit;
                    const auto& sx = spanX[size_t (x)];
                    const auto& sy = spanY[size_t (y)];
                    for (size_t j = 0; j < sy.cover.size(); ++j)
                        for (size_t i = 0; i < sx.cover.size(); ++i)
                        {
                            const int px = cx + sx.start + int (i), py = sy.start + int (j);
                            if (px >= 0 && px < width && py >= 0 && py < height)
                                target[size_t (py * width + px)] += sx.cover[i] * sy.cover[j];
                        }
                }
        }
    }

    juce::Image image (juce::Image::ARGB, width, height, true, juce::SoftwareImageType());
    {
        const juce::Colour litColour (0xe0202a0c), unlitColour (0x12203000);
        juce::Image::BitmapData data (image, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                // The dots do not overlap: their contributions add up (premultiplied colours).
                const float l = lit[size_t (y * width + x)] * litColour.getFloatAlpha();
                const float u = unlit[size_t (y * width + x)] * unlitColour.getFloatAlpha();
                const auto mix = [l, u] (float a, float c) { return std::uint8_t (juce::jlimit (0, 255, juce::roundToInt ((l * a + u * c) * 255.0f))); };
                reinterpret_cast<juce::PixelARGB*> (data.getPixelPointer (x, y))->setARGB (
                    mix (1.0f, 1.0f),
                    mix (litColour.getFloatRed(), unlitColour.getFloatRed()),
                    mix (litColour.getFloatGreen(), unlitColour.getFloatGreen()),
                    mix (litColour.getFloatBlue(), unlitColour.getFloatBlue()));
            }
    }
    // One pixel of the image on one pixel of the window.
    g.setOpacity (1.0f);
    g.drawImageTransformed (image, juce::AffineTransform::translation (pixels.getPosition().toFloat() - grid.origin)
                                       .scaled (1.0f / grid.scale));
}

void LcdDisplay::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();

    // Backlight: yellow-green, slightly brighter in the middle.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb9cf3c), b.getCentreX(), b.getCentreY(),
                                             juce::Colour (0xff93ab22), b.getX(), b.getY(), true));
    g.fillRect (b);

    drawDots (g, b);

    // Smoked window: darker towards the edges, a faint reflection on top.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x00000000), b.getCentreX(), b.getCentreY(),
                                             juce::Colour (0x50000000), b.getX(), b.getCentreY(), true));
    g.fillRect (b);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x1cffffff), b.getX(), b.getY(),
                                             juce::Colour (0x00ffffff), b.getX(), b.getY() + b.getHeight() * 0.45f, false));
    g.fillRect (b);
}

} // namespace za0::ui
