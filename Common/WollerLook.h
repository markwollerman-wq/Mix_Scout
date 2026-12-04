// WOLLER family skin: shiny black panels, neon red accents.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace woller
{
namespace Colours
{
    const juce::Colour bg       { 0xff07070a };
    const juce::Colour panel    { 0xff121216 };
    const juce::Colour panelHi  { 0xff1d1d23 };
    const juce::Colour edge     { 0xff2a2a32 };
    const juce::Colour neon     { 0xffff1a3c };
    const juce::Colour neonDim  { 0xff8a0f22 };
    const juce::Colour text     { 0xffe9e9ee };
    const juce::Colour textDim  { 0xff8c8c98 };
    const juce::Colour green    { 0xff22e07a };
    const juce::Colour yellow   { 0xffffc21a };
    const juce::Colour red      { 0xffff2a3c };

    inline juce::Colour status (int s) { return s >= 2 ? red : (s == 1 ? yellow : green); }

    // Distinct curve colours per module (role family tinted), all readable on black.
    inline juce::Colour curve (int index)
    {
        static const juce::uint32 c[] = { 0xffff1a3c, 0xff35c8ff, 0xffffc21a, 0xffb36bff, 0xff22e07a, 0xffff7a1a,
                                          0xffff5fd2, 0xff9fe8ff, 0xffd4ff3a, 0xff6b8cff, 0xffffa8a8, 0xff3affc8 };
        return juce::Colour (c[(size_t) index % (sizeof (c) / sizeof (c[0]))]);
    }
}

inline void drawGlossPanel (juce::Graphics& g, juce::Rectangle<float> r, float corner = 8.0f)
{
    juce::ColourGradient grad (Colours::panelHi, r.getX(), r.getY(), Colours::panel, r.getX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, corner);
    // top gloss
    auto gloss = r.reduced (1.0f).withHeight (std::min (r.getHeight() * 0.45f, 26.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.06f), gloss.getX(), gloss.getY(),
                                             juce::Colours::transparentWhite, gloss.getX(), gloss.getBottom(), false));
    g.fillRoundedRectangle (gloss, corner);
    g.setColour (Colours::edge);
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}

inline void drawNeonText (juce::Graphics& g, const juce::String& t, juce::Rectangle<int> r, float size,
                          juce::Justification j = juce::Justification::centredLeft, juce::Colour c = Colours::neon)
{
    g.setFont (juce::FontOptions (size, juce::Font::bold));
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (c.withAlpha (0.10f));
        g.drawText (t, r.translated (0, 0).expanded (i, 0), j, false);
        g.drawText (t, r.translated (0, 0).expanded (0, i), j, false);
    }
    g.setColour (c);
    g.drawText (t, r, j, false);
}

inline void drawLed (juce::Graphics& g, juce::Point<float> c, float radius, juce::Colour col, bool on)
{
    if (on)
    {
        g.setColour (col.withAlpha (0.25f));
        g.fillEllipse (juce::Rectangle<float> (radius * 4, radius * 4).withCentre (c));
        g.setColour (col.withAlpha (0.45f));
        g.fillEllipse (juce::Rectangle<float> (radius * 2.6f, radius * 2.6f).withCentre (c));
    }
    g.setColour (on ? col : col.withAlpha (0.25f));
    g.fillEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c));
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setColour (juce::ResizableWindow::backgroundColourId, Colours::bg);
        setColour (juce::TextButton::buttonColourId, Colours::panelHi);
        setColour (juce::TextButton::buttonOnColourId, Colours::neonDim);
        setColour (juce::TextButton::textColourOffId, Colours::text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        setColour (juce::ComboBox::backgroundColourId, Colours::panelHi);
        setColour (juce::ComboBox::textColourId, Colours::text);
        setColour (juce::ComboBox::outlineColourId, Colours::edge);
        setColour (juce::ComboBox::arrowColourId, Colours::neon);
        setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
        setColour (juce::PopupMenu::textColourId, Colours::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::neonDim);
        setColour (juce::PopupMenu::headerTextColourId, Colours::neon);
        setColour (juce::TextEditor::backgroundColourId, Colours::panelHi);
        setColour (juce::TextEditor::textColourId, Colours::text);
        setColour (juce::TextEditor::outlineColourId, Colours::edge);
        setColour (juce::TextEditor::focusedOutlineColourId, Colours::neon);
        setColour (juce::Label::textColourId, Colours::text);
        setColour (juce::Slider::rotarySliderFillColourId, Colours::neon);
        setColour (juce::Slider::rotarySliderOutlineColourId, Colours::edge);
        setColour (juce::Slider::thumbColourId, Colours::neon);
        setColour (juce::Slider::textBoxTextColourId, Colours::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::ToggleButton::textColourId, Colours::text);
        setColour (juce::ToggleButton::tickColourId, Colours::neon);
        setColour (juce::ToggleButton::tickDisabledColourId, Colours::textDim);
        setColour (juce::TooltipWindow::backgroundColourId, Colours::panel);
        setColour (juce::TooltipWindow::textColourId, Colours::text);
        setColour (juce::TooltipWindow::outlineColourId, Colours::neonDim);
        setColour (juce::ScrollBar::thumbColourId, Colours::neonDim);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = b.getToggleState();
        juce::Colour top = on ? Colours::neonDim.brighter (0.2f) : Colours::panelHi.brighter (over ? 0.15f : 0.0f);
        juce::Colour bot = on ? Colours::neonDim.darker (0.3f) : Colours::panel;
        if (down) std::swap (top, bot);
        g.setGradientFill (juce::ColourGradient (top, r.getX(), r.getY(), bot, r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (on || over ? Colours::neon.withAlpha (on ? 0.9f : 0.5f) : Colours::edge);
        g.drawRoundedRectangle (r, 6.0f, on ? 1.4f : 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override
    {
        return juce::FontOptions (std::min (14.0f, h * 0.48f), juce::Font::bold);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
        const float rad = std::min (r.getWidth(), r.getHeight()) * 0.5f;
        const auto c = r.getCentre();
        g.setGradientFill (juce::ColourGradient (Colours::panelHi.brighter (0.2f), c.x, c.y - rad,
                                                 Colours::bg, c.x, c.y + rad, false));
        g.fillEllipse (juce::Rectangle<float> (rad * 1.5f, rad * 1.5f).withCentre (c));
        juce::Path track, val;
        track.addCentredArc (c.x, c.y, rad * 0.92f, rad * 0.92f, 0, a0, a1, true);
        g.setColour (Colours::edge);
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float a = a0 + pos * (a1 - a0);
        val.addCentredArc (c.x, c.y, rad * 0.92f, rad * 0.92f, 0, a0, a, true);
        g.setColour (Colours::neon.withAlpha (0.3f));
        g.strokePath (val, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (Colours::neon);
        g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path tick;
        tick.addRectangle (-1.5f, -rad * 0.72f, 3.0f, rad * 0.32f);
        g.fillPath (tick, juce::AffineTransform::rotation (a).translated (c.x, c.y));
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        drawGlossPanel (g, juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f), 6.0f);
        juce::Path p;
        const float cx = (float) w - 14.0f, cy = h * 0.5f;
        p.addTriangle (cx - 5, cy - 3, cx + 5, cy - 3, cx, cy + 4);
        g.setColour (Colours::neon);
        g.fillPath (p);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (14.0f, juce::Font::bold); }
    juce::Font getPopupMenuFont() override { return juce::FontOptions (14.0f); }
};
} // namespace woller
