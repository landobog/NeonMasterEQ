#pragma once

// 90s retro-cyberpunk hardware look: bevelled gunmetal chassis, chrome title, CRT screen,
// LED-ring knobs, LCD readouts, hazard stripes and rack screws.

#include <juce_gui_basics/juce_gui_basics.h>

namespace theme
{
// chassis
inline const juce::Colour bg        { 0xff0a0914 };
inline const juce::Colour panel     { 0xff1d1c36 };
inline const juce::Colour panelHi   { 0xff2e2d55 };
inline const juce::Colour panelEdge { 0xff3b3970 };
inline const juce::Colour bevelHi   { 0xff7a76c4 };
inline const juce::Colour bevelLo   { 0xff04030a };
inline const juce::Colour grid      { 0xff0e2a2e };
inline const juce::Colour gridHi    { 0xff1b5a5e };
inline const juce::Colour text      { 0xffd9dcff };
inline const juce::Colour dim       { 0xff8a8dc4 };
inline const juce::Colour lcdBg     { 0xff050806 };
inline const juce::Colour amber     { 0xffffb02e };

// neon inks
inline const juce::Colour cyan      { 0xff00f0ff };
inline const juce::Colour magenta   { 0xffff2bd6 };
inline const juce::Colour yellow    { 0xfffcee0a };
inline const juce::Colour green     { 0xff39ff88 };
inline const juce::Colour orange    { 0xffff7a2b };
inline const juce::Colour purple    { 0xff8a5cff };
inline const juce::Colour red       { 0xffff3355 };
inline const juce::Colour ice       { 0xffa8e8ff };

inline juce::Colour bandColour (int b)
{
    const juce::Colour c[8] = { cyan, magenta, yellow, green, orange, purple, red, ice };
    return c[((b % 8) + 8) % 8];
}

inline juce::Font mono (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height,
                                          bold ? juce::Font::bold : juce::Font::plain));
}

// Rectangle with the top-left and bottom-right corners cut off
inline juce::Path chamfer (juce::Rectangle<float> r, float c)
{
    juce::Path p;
    p.startNewSubPath (r.getX() + c, r.getY());
    p.lineTo (r.getRight(), r.getY());
    p.lineTo (r.getRight(), r.getBottom() - c);
    p.lineTo (r.getRight() - c, r.getBottom());
    p.lineTo (r.getX(), r.getBottom());
    p.lineTo (r.getX(), r.getY() + c);
    p.closeSubPath();
    return p;
}

inline void glowStroke (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width)
{
    g.setColour (c.withAlpha (0.07f));
    g.strokePath (p, juce::PathStrokeType (width * 5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c.withAlpha (0.16f));
    g.strokePath (p, juce::PathStrokeType (width * 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
// Raised (or sunken) hardware plate with light top/left and dark bottom/right edges
inline void bevelRect (juce::Graphics& g, juce::Rectangle<float> r, float radius, bool raised, juce::Colour face)
{
    g.setGradientFill (juce::ColourGradient (raised ? face.brighter (0.16f) : face.darker (0.35f), 0.0f, r.getY(),
                                             raised ? face.darker (0.28f) : face.darker (0.08f), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, radius);

    const auto in = r.reduced (1.0f);
    g.setColour (raised ? bevelHi.withAlpha (0.85f) : bevelLo);
    g.drawLine (in.getX() + radius, in.getY(), in.getRight() - radius, in.getY(), 1.5f);
    g.drawLine (in.getX(), in.getY() + radius, in.getX(), in.getBottom() - radius, 1.5f);
    g.setColour (raised ? bevelLo : bevelHi.withAlpha (0.55f));
    g.drawLine (in.getX() + radius, in.getBottom(), in.getRight() - radius, in.getBottom(), 1.5f);
    g.drawLine (in.getRight(), in.getY() + radius, in.getRight(), in.getBottom() - radius, 1.5f);
    g.setColour (bevelLo);
    g.drawRoundedRectangle (r, radius, 1.0f);
}

inline void screw (juce::Graphics& g, juce::Point<float> c, float angle = 0.6f, float r = 3.3f)
{
    g.setGradientFill (juce::ColourGradient (bevelHi.brighter (0.35f), c.x - r, c.y - r, bevelLo, c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (bevelLo);
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 1.0f);
    g.drawLine (c.x - r * 0.7f * std::cos (angle), c.y - r * 0.7f * std::sin (angle),
                c.x + r * 0.7f * std::cos (angle), c.y + r * 0.7f * std::sin (angle), 1.3f);
}

inline void led (juce::Graphics& g, juce::Point<float> c, float r, juce::Colour col, bool on)
{
    if (on)
    {
        g.setColour (col.withAlpha (0.16f));
        g.fillEllipse (c.x - r * 2.7f, c.y - r * 2.7f, r * 5.4f, r * 5.4f);
        g.setColour (col.withAlpha (0.32f));
        g.fillEllipse (c.x - r * 1.7f, c.y - r * 1.7f, r * 3.4f, r * 3.4f);
    }
    g.setColour (on ? col : col.darker (0.88f));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (on ? 0.55f : 0.10f));
    g.fillEllipse (c.x - r * 0.5f, c.y - r * 0.65f, r * 0.8f, r * 0.5f);
}

// Recessed LCD window with faint scanlines
inline void lcdWell (juce::Graphics& g, juce::Rectangle<float> r, float radius = 3.0f)
{
    g.setColour (lcdBg);
    g.fillRoundedRectangle (r, radius);
    g.setColour (juce::Colours::black.withAlpha (0.9f));
    g.drawLine (r.getX() + 1.0f, r.getY() + 1.0f, r.getRight() - 1.0f, r.getY() + 1.0f, 2.0f);
    g.drawLine (r.getX() + 1.0f, r.getY() + 1.0f, r.getX() + 1.0f, r.getBottom() - 1.0f, 2.0f);
    g.setColour (bevelHi.withAlpha (0.45f));
    g.drawLine (r.getX() + 1.0f, r.getBottom() - 0.5f, r.getRight() - 1.0f, r.getBottom() - 0.5f, 1.0f);
    g.drawLine (r.getRight() - 0.5f, r.getY() + 1.0f, r.getRight() - 0.5f, r.getBottom() - 1.0f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    for (float y = r.getY() + 2.0f; y < r.getBottom() - 1.0f; y += 2.0f)
        g.drawHorizontalLine ((int) y, r.getX() + 2.0f, r.getRight() - 2.0f);
}

inline void hazardStripes (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.saveState();
    g.reduceClipRegion (r.toNearestInt());
    g.setColour (juce::Colour (0xffe9c900));
    g.fillRect (r);
    g.setColour (juce::Colour (0xff0b0a14));
    for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 16.0f)
    {
        juce::Path p;
        p.addQuadrilateral (x, r.getBottom(), x + 8.0f, r.getBottom(), x + 8.0f + r.getHeight(), r.getY(), x + r.getHeight(), r.getY());
        g.fillPath (p);
    }
    g.restoreState();
}

// Slanted chrome logo: hard "horizon" in the gradient, magenta extrusion, dark outline
inline void chromeText (juce::Graphics& g, const juce::String& text, juce::Point<float> origin, float fontHeight)
{
    juce::GlyphArrangement ga;
    const float baseline = origin.y + fontHeight * 0.85f;
    ga.addLineOfText (mono (fontHeight, true), text, origin.x, baseline);
    juce::Path p;
    ga.createPath (p);
    p.applyTransform (juce::AffineTransform::shear (-0.22f, 0.0f).translated (0.22f * baseline, 0.0f));
    const auto b = p.getBounds();

    for (int i = 5; i >= 1; --i)
    {
        g.setColour (juce::Colour (0xffb0158f).withMultipliedBrightness (0.55f + 0.09f * (float) (5 - i)));
        g.fillPath (p, juce::AffineTransform::translation ((float) i * 0.8f, (float) i * 0.8f));
    }
    g.setColour (bevelLo);
    g.strokePath (p, juce::PathStrokeType (3.6f, juce::PathStrokeType::mitered));

    juce::ColourGradient chrome (juce::Colour (0xfff4ffff), 0.0f, b.getY(), juce::Colour (0xffff9be8), 0.0f, b.getBottom(), false);
    chrome.addColour (0.28, juce::Colour (0xff35f3ff));
    chrome.addColour (0.49, juce::Colour (0xff1666c8));
    chrome.addColour (0.51, juce::Colour (0xffffffff));
    chrome.addColour (0.64, juce::Colour (0xffff3fd0));
    g.setGradientFill (chrome);
    g.fillPath (p);
}

// Raised hardware panel with title plate and corner screws
inline void panelBox (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, juce::Colour accent)
{
    bevelRect (g, r, 4.0f, true, panel);

    g.setColour (juce::Colours::white.withAlpha (0.025f));
    for (float y = r.getY() + 3.0f; y < r.getBottom() - 3.0f; y += 4.0f)
        g.drawHorizontalLine ((int) y, r.getX() + 3.0f, r.getRight() - 3.0f);

    const float tw = juce::jmin (r.getWidth() - 56.0f, 26.0f + (float) title.length() * 7.3f);
    const juce::Rectangle<float> plate (r.getX() + 22.0f, r.getY() + 7.0f, tw, 18.0f);
    lcdWell (g, plate, 2.0f);
    led (g, { plate.getX() + 8.0f, plate.getCentreY() }, 2.6f, accent, true);
    g.setColour (accent);
    g.setFont (mono (11.0f, true));
    g.drawText (title, plate.withTrimmedLeft (17.0f), juce::Justification::centredLeft);

    screw (g, { r.getX() + 9.0f, r.getY() + 9.0f }, 0.5f);
    screw (g, { r.getRight() - 9.0f, r.getY() + 9.0f }, 2.1f);
    screw (g, { r.getX() + 9.0f, r.getBottom() - 9.0f }, 1.2f);
    screw (g, { r.getRight() - 9.0f, r.getBottom() - 9.0f }, 0.1f);
}
} // namespace theme

//==============================================================================
class NeonLookAndFeel : public juce::LookAndFeel_V4
{
public:
    NeonLookAndFeel()
    {
        setColour (juce::PopupMenu::backgroundColourId, theme::lcdBg);
        setColour (juce::PopupMenu::textColourId, theme::amber);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::magenta.withAlpha (0.45f));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::PopupMenu::headerTextColourId, theme::cyan);
        setColour (juce::ComboBox::textColourId, theme::amber);
        setColour (juce::Label::textColourId, theme::text);
        setColour (juce::Slider::textBoxTextColourId, theme::amber);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::TextEditor::backgroundColourId, theme::lcdBg);
        setColour (juce::TextEditor::textColourId, theme::amber);
        setColour (juce::TextEditor::highlightColourId, theme::magenta.withAlpha (0.5f));
        setColour (juce::TextEditor::outlineColourId, theme::amber);
        setColour (juce::TextEditor::focusedOutlineColourId, theme::cyan);
        setColour (juce::CaretComponent::caretColourId, theme::amber);
    }

    juce::Font getLabelFont (juce::Label&) override { return theme::mono (12.0f, true); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return theme::mono (12.5f, true); }
    juce::Font getPopupMenuFont() override { return theme::mono (14.0f, true); }

    // ---- knob: LED ring around a knurled metal knob ----
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
        const float size = juce::jmin (b.getWidth(), b.getHeight());
        const auto c = b.getCentre();
        const float R = size * 0.5f;
        const float ledR = juce::jmax (1.5f, R * 0.045f);
        const float ringR = R - ledR - 1.0f;
        const float bodyR = ringR - ledR - 4.5f;
        const bool active = s.isEnabled(), hot = s.isMouseOverOrDragging();
        const auto accent = active ? s.findColour (juce::Slider::rotarySliderFillColourId) : theme::dim;
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zero = bipolar ? (float) s.valueToProportionOfLength (0.0) : 0.0f;
        const int n = size > 78.0f ? 21 : 15;

        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) (n - 1);
            const float a = startAngle + t * (endAngle - startAngle);
            const juce::Point<float> p (c.x + ringR * std::sin (a), c.y - ringR * std::cos (a));
            const float eps = 0.5f / (float) (n - 1);
            const bool lit = bipolar ? (pos >= zero ? (t >= zero - eps && t <= pos + eps)
                                                    : (t <= zero + eps && t >= pos - eps))
                                     : (t <= pos + eps);
            theme::led (g, p, ledR, accent, lit && active);
        }

        // knurled collar
        g.setColour (theme::bevelLo);
        g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour (theme::panelHi.brighter (0.25f));
        for (int i = 0; i < 30; ++i)
        {
            const float a = (float) i * juce::MathConstants<float>::twoPi / 30.0f;
            g.drawLine (c.x + (bodyR - 3.2f) * std::sin (a), c.y - (bodyR - 3.2f) * std::cos (a),
                        c.x + bodyR * std::sin (a), c.y - bodyR * std::cos (a), 1.5f);
        }

        // metal cap + recessed top
        const float capR = bodyR - 3.2f;
        g.setGradientFill (juce::ColourGradient (theme::bevelHi.brighter (0.4f), c.x - capR * 0.7f, c.y - capR * 0.8f,
                                                 theme::bevelLo.brighter (0.12f), c.x + capR * 0.8f, c.y + capR * 0.9f, false));
        g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
        const float topR = capR * 0.68f;
        g.setGradientFill (juce::ColourGradient (theme::panel.darker (0.45f), c.x - topR, c.y - topR,
                                                 theme::panelHi.brighter (0.25f), c.x + topR, c.y + topR, false));
        g.fillEllipse (c.x - topR, c.y - topR, topR * 2.0f, topR * 2.0f);
        g.setColour (theme::bevelLo);
        g.drawEllipse (c.x - topR, c.y - topR, topR * 2.0f, topR * 2.0f, 1.2f);
        g.setColour (accent.withAlpha (hot ? 0.8f : 0.0f));
        g.drawEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f, 1.0f);

        // pointer
        const float a = startAngle + pos * (endAngle - startAngle);
        const juce::Point<float> p0 (c.x + topR * 0.2f * std::sin (a), c.y - topR * 0.2f * std::cos (a));
        const juce::Point<float> p1 (c.x + capR * 0.96f * std::sin (a), c.y - capR * 0.96f * std::cos (a));
        g.setColour (accent.withAlpha (0.25f));
        g.drawLine ({ p0, p1 }, 5.0f);
        g.setColour (accent.brighter (hot ? 0.5f : 0.2f));
        g.drawLine ({ p0, p1 }, 2.4f);
    }

    // ---- chunky push buttons with a lamp ----
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const auto accent = b.findColour (juce::ToggleButton::tickColourId);
        const bool on = b.getToggleState();
        const auto face = on ? accent.interpolatedWith (theme::bg, 0.82f)
                             : theme::panelHi.interpolatedWith (theme::bg, highlighted ? 0.15f : 0.35f);
        theme::bevelRect (g, r, 3.0f, ! (on || down), face);

        auto textArea = r;
        if (r.getWidth() >= 56.0f)
        {
            theme::led (g, { r.getX() + 11.0f, r.getCentreY() }, 3.3f, accent, on);
            textArea = textArea.withTrimmedLeft (18.0f);
        }
        const float dy = (on || down) ? 1.0f : 0.0f;
        g.setFont (theme::mono (11.5f, true));
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawText (b.getButtonText(), textArea.translated (1.0f, 1.0f + dy), juce::Justification::centred);
        g.setColour (on ? accent.brighter (0.55f) : theme::dim);
        g.drawText (b.getButtonText(), textArea.translated (0.0f, dy), juce::Justification::centred);
    }

    // ---- LCD drop-downs ----
    void drawComboBox (juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (1.0f);
        const auto accent = box.findColour (juce::ComboBox::outlineColourId);
        theme::lcdWell (g, r, 3.0f);
        g.setColour (accent.withAlpha (box.isMouseOver() ? 0.9f : 0.55f));
        g.fillRect (r.getX() + 3.0f, r.getBottom() - 3.0f, r.getWidth() - 6.0f, 1.2f);

        auto ab = r.removeFromRight ((float) h - 4.0f).reduced (2.0f);
        theme::bevelRect (g, ab, 2.0f, ! down, theme::panelHi);
        juce::Path tri;
        const auto c = ab.getCentre();
        tri.addTriangle (c.x - 4.0f, c.y - 2.0f, c.x + 4.0f, c.y - 2.0f, c.x, c.y + 3.0f);
        g.setColour (accent);
        g.fillPath (tri);
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 2, box.getWidth() - box.getHeight() - 10, box.getHeight() - 4);
        label.setFont (getComboBoxFont (box));
        label.setColour (juce::Label::textColourId, box.findColour (juce::ComboBox::outlineColourId).brighter (0.25f));
    }

    // slider value read-outs are LCD windows with amber digits
    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        if (dynamic_cast<juce::Slider*> (l.getParentComponent()) != nullptr)
        {
            theme::lcdWell (g, l.getLocalBounds().toFloat().reduced (1.0f), 2.0f);
            if (! l.isBeingEdited())
            {
                g.setColour (theme::amber);
                g.setFont (theme::mono (11.5f, true));
                g.drawText (l.getText(), l.getLocalBounds().reduced (2, 0), juce::Justification::centred);
            }
            return;
        }
        LookAndFeel_V4::drawLabel (g, l);
    }
};
