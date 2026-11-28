#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>
#include "NeonLookAndFeel.h"
#include "PluginProcessor.h"
#include "SpectrumAnalyzer.h"

// Interactive analyzer + EQ curve. Drag nodes, scroll to change Q, double-click to
// add a band / reset gain, right-click a node for shape, stereo mode and delete.
class EqDisplay : public juce::Component
{
public:
    explicit EqDisplay (NeonEqProcessor& p) : proc (p) {}

    std::function<void (int)> onSelect;

    void setSelectedBand (int b) { selected = b; repaint(); }
    int getSelectedBand() const { return selected; }
    void setRangeDb (float r) { rangeDb = r; rebuildCache(); repaint(); }
    void setAnalyzerMode (int m) { analyzerMode = m; repaint(); }   // 0 off, 1 post, 2 pre + post

    void tick()
    {
        preSpec.pull (proc.preFifo);
        postSpec.pull (proc.postFifo);
        if (analyzerMode >= 1) postSpec.compute();
        if (analyzerMode == 2) preSpec.compute();
        repaint();
    }

    //==========================================================================
    void resized() override
    {
        plot = getLocalBounds().toFloat().withTrimmedLeft (46.0f).withTrimmedBottom (24.0f)
                                         .withTrimmedTop (16.0f).withTrimmedRight (16.0f);
        rebuildCache();
    }

    void paint (juce::Graphics& g) override
    {
        if (bgCache.isNull()) return;
        g.drawImageAt (bgCache, 0, 0);

        g.saveState();
        g.reduceClipRegion (plot.toNearestInt());
        drawSpectrum (g);
        drawCurves (g);
        g.restoreState();

        drawNodes (g);
        g.drawImageAt (overlay, 0, 0);
    }

    //==========================================================================
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = hitTest (e.position);
        if (h != hover) { hover = h; repaint(); }
    }

    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int hit = hitTest (e.position);
        if (hit < 0) return;
        select (hit);

        if (e.mods.isPopupMenu())
        {
            showContextMenu (hit);
            return;
        }

        dragBand = hit;
        dragPos = nodePos (hit, readBand (hit));
        lastMouse = e.position;
        for (auto* id : { "freq", "gain" })
            if (auto* p = proc.apvts.getParameter (ids::band (hit, id)))
            {
                p->beginChangeGesture();
                gestureParams.push_back (p);
            }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragBand < 0) return;
        const float scale = e.mods.isShiftDown() ? 0.1f : 1.0f;
        dragPos += (e.position - lastMouse) * scale;
        lastMouse = e.position;

        setParam (ids::band (dragBand, "freq"), (float) freqForX (dragPos.x));
        if (neon::typeHasGain (readBand (dragBand).type))
        {
            double gain = dbForY (dragPos.y);
            if (! e.mods.isShiftDown()) gain = std::round (gain * 10.0) / 10.0;
            setParam (ids::band (dragBand, "gain"), (float) gain);
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        for (auto* p : gestureParams) p->endChangeGesture();
        gestureParams.clear();
        dragBand = -1;
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int hit = hitTest (e.position);
        if (hit >= 0)
        {
            setParamWithGesture (ids::band (hit, "gain"), 0.0f);
            return;
        }
        if (! plot.contains (e.position)) return;

        for (int b = 0; b < neon::kNumBands; ++b)
        {
            if (readBand (b).on) continue;
            const double f = freqForX (e.position.x);
            const int type = f < 60.0 ? neon::LowShelf : (f > 12000.0 ? neon::HighShelf : neon::Bell);
            setParamWithGesture (ids::band (b, "type"), (float) type);
            setParamWithGesture (ids::band (b, "mode"), (float) neon::Stereo);
            setParamWithGesture (ids::band (b, "q"), type == neon::Bell ? 1.0f : 0.71f);
            setParamWithGesture (ids::band (b, "freq"), (float) f);
            setParamWithGesture (ids::band (b, "gain"), (float) std::round (dbForY (e.position.y) * 10.0) / 10.0f);
            setParamWithGesture (ids::band (b, "on"), 1.0f);
            select (b);
            return;
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        int b = hitTest (e.position);
        if (b < 0) b = hover >= 0 ? hover : selected;
        const auto bd = readBand (b);
        if (! bd.on) return;
        const float delta = w.deltaY * (w.isReversed ? -1.0f : 1.0f);
        setParamWithGesture (ids::band (b, "q"), (float) juce::jlimit (0.1, 18.0, bd.q * std::exp (delta * 1.2)));
    }

private:
    struct Band { bool on; int type, mode; double freq, gain, q; };

    Band readBand (int b) const
    {
        auto& a = proc.apvts;
        return { a.getRawParameterValue (ids::band (b, "on"))->load() > 0.5f,
                 (int) a.getRawParameterValue (ids::band (b, "type"))->load(),
                 (int) a.getRawParameterValue (ids::band (b, "mode"))->load(),
                 (double) a.getRawParameterValue (ids::band (b, "freq"))->load(),
                 (double) a.getRawParameterValue (ids::band (b, "gain"))->load(),
                 (double) a.getRawParameterValue (ids::band (b, "q"))->load() };
    }

    float rawParam (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }

    void setParam (const juce::String& id, float plain)
    {
        if (auto* p = proc.apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (plain));
    }

    void setParamWithGesture (const juce::String& id, float plain)
    {
        if (auto* p = proc.apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (plain));
            p->endChangeGesture();
        }
    }

    void select (int b)
    {
        selected = b;
        if (onSelect) onSelect (b);
        repaint();
    }

    //==========================================================================
    float xForFreq (double f) const
    {
        return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0));
    }
    double freqForX (float x) const
    {
        return 20.0 * std::pow (1000.0, juce::jlimit (0.0, 1.0, (double) ((x - plot.getX()) / plot.getWidth())));
    }
    float yForDb (double db) const { return plot.getCentreY() - (float) (db / rangeDb) * plot.getHeight() * 0.5f; }
    double dbForY (float y) const { return (plot.getCentreY() - y) / (plot.getHeight() * 0.5f) * rangeDb; }

    juce::Point<float> nodePos (int, const Band& bd) const
    {
        return { xForFreq (bd.freq), yForDb (neon::typeHasGain (bd.type) ? bd.gain : 0.0) };
    }

    int hitTest (juce::Point<float> p) const
    {
        int best = -1;
        float bestD = 14.0f;
        for (int b = 0; b < neon::kNumBands; ++b)
        {
            const auto bd = readBand (b);
            if (! bd.on) continue;
            const float d = p.getDistanceFrom (nodePos (b, bd));
            if (d < bestD) { bestD = d; best = b; }
        }
        return best;
    }

    static juce::String hzText (double f)
    {
        return f >= 1000.0 ? juce::String (f / 1000.0, 2) + " kHz" : juce::String (f, f < 100.0 ? 1 : 0) + " Hz";
    }

    void showContextMenu (int b)
    {
        const auto bd = readBand (b);
        juce::PopupMenu typeMenu, modeMenu, menu;
        const char* typeNames[] = { "Bell", "Low Shelf", "High Shelf", "Notch", "Band Pass" };
        const char* modeNames[] = { "Stereo", "Mid", "Side", "Left", "Right" };
        for (int i = 0; i < neon::NumBandTypes; ++i) typeMenu.addItem (100 + i, typeNames[i], true, i == bd.type);
        for (int i = 0; i < neon::NumBandModes; ++i) modeMenu.addItem (200 + i, modeNames[i], true, i == bd.mode);
        menu.addSubMenu ("Shape", typeMenu);
        menu.addSubMenu ("Stereo Mode", modeMenu);
        menu.addSeparator();
        menu.addItem (1, "Reset Gain");
        menu.addItem (2, "Delete Band");

        juce::Component::SafePointer<EqDisplay> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                            [safe, b] (int r)
                            {
                                if (safe == nullptr || r == 0) return;
                                if (r >= 200) safe->setParamWithGesture (ids::band (b, "mode"), (float) (r - 200));
                                else if (r >= 100) safe->setParamWithGesture (ids::band (b, "type"), (float) (r - 100));
                                else if (r == 1) safe->setParamWithGesture (ids::band (b, "gain"), 0.0f);
                                else if (r == 2) safe->setParamWithGesture (ids::band (b, "on"), 0.0f);
                                safe->repaint();
                            });
    }

    //==========================================================================
    // Static layers are cached: bezel, CRT background, synthwave floor, grid, labels, and the
    // glass overlay (scanlines, vignette, glare) that is drawn on top of everything else.
    void rebuildCache()
    {
        const int w = getWidth(), h = getHeight();
        if (w < 10 || h < 10) return;
        bgCache = juce::Image (juce::Image::ARGB, w, h, true);
        overlay = juce::Image (juce::Image::ARGB, w, h, true);
        const auto outer = getLocalBounds().toFloat().reduced (0.5f);
        const auto screen = outer.reduced (6.0f);

        {
            juce::Graphics g (bgCache);
            theme::bevelRect (g, outer, 6.0f, true, theme::panel);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff07161d), 0.0f, screen.getY(),
                                                     juce::Colour (0xff03060d), 0.0f, screen.getBottom(), false));
            g.fillRoundedRectangle (screen, 8.0f);
            g.saveState();
            g.reduceClipRegion (screen.toNearestInt());
            drawGrid (g);
            g.restoreState();

            g.setFont (theme::mono (9.5f, true));
            g.setColour (theme::amber.withAlpha (0.95f));
            g.drawText ("NMEQ-8  //  MASTER BUS ANALYZER", juce::Rectangle<float> (plot.getX() + 8.0f, plot.getY() + 3.0f, 280.0f, 12.0f),
                        juce::Justification::centredLeft);
            for (auto p : { juce::Point<float> (3.6f, 3.6f), { outer.getRight() - 3.1f, 3.6f },
                            { 3.6f, outer.getBottom() - 3.1f }, { outer.getRight() - 3.1f, outer.getBottom() - 3.1f } })
                theme::screw (g, p, 0.7f, 2.3f);
        }
        {
            juce::Graphics g (overlay);
            g.setColour (juce::Colours::black.withAlpha (0.20f));
            for (float y = screen.getY(); y < screen.getBottom(); y += 3.0f)
                g.fillRect (screen.getX(), y, screen.getWidth(), 1.0f);

            juce::ColourGradient vig (juce::Colours::transparentBlack, screen.getCentreX(), screen.getCentreY(),
                                      juce::Colours::black.withAlpha (0.36f), screen.getX(), screen.getY(), true);
            vig.addColour (0.72, juce::Colours::transparentBlack);
            g.setGradientFill (vig);
            g.fillRoundedRectangle (screen, 8.0f);

            juce::Path glare;
            glare.addQuadrilateral (screen.getX() + 8.0f, screen.getY() + 2.0f, screen.getX() + screen.getWidth() * 0.42f, screen.getY() + 2.0f,
                                    screen.getX() + screen.getWidth() * 0.26f, screen.getY() + screen.getHeight() * 0.30f,
                                    screen.getX() + 8.0f, screen.getY() + screen.getHeight() * 0.42f);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.07f), screen.getX(), screen.getY(),
                                                     juce::Colours::transparentWhite, screen.getX() + 90.0f, screen.getY() + 120.0f, false));
            g.fillPath (glare);

            g.setColour (juce::Colours::black.withAlpha (0.9f));
            g.drawRoundedRectangle (screen, 8.0f, 3.0f);
            g.setColour (theme::bevelHi.withAlpha (0.4f));
            g.drawRoundedRectangle (screen.expanded (1.5f), 9.0f, 1.0f);
        }
    }

    void drawGrid (juce::Graphics& g) const
    {
        // synthwave floor: receding perspective grid under the horizon
        g.saveState();
        g.reduceClipRegion (plot.toNearestInt());
        const float horizon = plot.getY() + plot.getHeight() * 0.64f;
        const float floorH = plot.getBottom() - horizon;
        g.setColour (theme::magenta.withAlpha (0.11f));
        for (int i = 1; i <= 9; ++i)
        {
            const float t = (float) i / 9.0f;
            g.drawHorizontalLine ((int) (horizon + floorH * t * t), plot.getX(), plot.getRight());
        }
        for (int k = -16; k <= 16; ++k)
            g.drawLine (plot.getCentreX(), horizon, plot.getCentreX() + (float) k * plot.getWidth() / 12.0f, plot.getBottom(), 1.0f);
        g.setColour (theme::magenta.withAlpha (0.25f));
        g.drawHorizontalLine ((int) horizon, plot.getX(), plot.getRight());
        g.restoreState();

        static const double freqs[] = { 20, 30, 40, 50, 60, 70, 80, 90, 100, 200, 300, 400, 500, 600, 700, 800, 900,
                                        1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000, 20000 };
        for (double f : freqs)
        {
            const bool major = f == 100 || f == 1000 || f == 10000;
            g.setColour (major ? theme::gridHi : theme::grid);
            g.drawVerticalLine ((int) xForFreq (f), plot.getY(), plot.getBottom());
        }

        g.setFont (theme::mono (10.0f, true));
        static const struct { double f; const char* t; } labels[] = {
            { 20, "20" }, { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" }, { 1000, "1k" },
            { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" }, { 20000, "20k" } };
        g.setColour (theme::amber.withAlpha (0.95f));
        for (auto& l : labels)
        {
            const float x = xForFreq (l.f);
            g.drawText (l.t, juce::Rectangle<float> (x - 18.0f, plot.getBottom() + 5.0f, 36.0f, 12.0f),
                        juce::Justification::centred);
        }

        const double step = rangeDb <= 6.0f ? 1.0 : (rangeDb <= 12.0f ? 3.0 : 6.0);
        for (double db = -rangeDb; db <= rangeDb + 0.001; db += step)
        {
            const float y = yForDb (db);
            const bool zero = std::abs (db) < 0.001;
            g.setColour (zero ? theme::gridHi.brighter (0.5f) : theme::grid);
            g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
            g.setColour (zero ? theme::cyan : theme::amber.withAlpha (0.95f));
            g.drawText ((db > 0.001 ? "+" : "") + juce::String ((int) std::round (db)),
                        juce::Rectangle<float> (8.0f, y - 6.0f, 34.0f, 12.0f), juce::Justification::centredRight);
        }
    }

    void drawSpectrum (juce::Graphics& g) const
    {
        if (analyzerMode == 0) return;
        const double sr = proc.currentSampleRate.load();

        auto build = [&] (const SpectrumAnalyzer& a, juce::Path& line)
        {
            const int cols = (int) plot.getWidth();
            for (int i = 0; i <= cols; i += 2)
            {
                const float x = plot.getX() + (float) i;
                const double f0 = freqForX (x - 1.0f), f1 = freqForX (x + 1.0f);
                const float d = a.dbInRange (f0, f1, sr) + 4.5f * (float) std::log2 (std::sqrt (f0 * f1) / 1000.0);
                const float y = plot.getBottom() - juce::jlimit (0.0f, 1.0f, (d + 100.0f) / 100.0f) * plot.getHeight();
                if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
            }
        };

        if (analyzerMode == 2)
        {
            juce::Path pre;
            build (preSpec, pre);
            g.setColour (theme::dim.withAlpha (0.75f));
            g.strokePath (pre, juce::PathStrokeType (1.0f));
        }

        juce::Path post;
        build (postSpec, post);
        juce::Path fill (post);
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.lineTo (plot.getX(), plot.getBottom());
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (theme::cyan.withAlpha (0.30f), 0.0f, plot.getY(),
                                                 theme::purple.withAlpha (0.02f), 0.0f, plot.getBottom(), false));
        g.fillPath (fill);
        g.setColour (theme::cyan.withAlpha (0.55f));
        g.strokePath (post, juce::PathStrokeType (1.2f));
    }

    void drawCurves (juce::Graphics& g) const
    {
        const int cols = (int) plot.getWidth() + 1;
        const double fs = proc.currentSampleRate.load();
        std::vector<double> cw ((size_t) cols), c2w ((size_t) cols), total ((size_t) cols, 0.0), sel ((size_t) cols, 0.0);
        for (int i = 0; i < cols; ++i)
        {
            const double w = 2.0 * neon::kPi * freqForX (plot.getX() + (float) i) / fs;
            cw[(size_t) i] = std::cos (w);
            c2w[(size_t) i] = std::cos (2.0 * w);
        }

        auto accumulate = [&] (const neon::Coeffs& c, std::vector<double>& acc)
        {
            for (int i = 0; i < cols; ++i)
                acc[(size_t) i] += 10.0 * std::log10 (std::max (1.0e-12, neon::magnitudeSq (c, cw[(size_t) i], c2w[(size_t) i])));
        };

        for (int b = 0; b < neon::kNumBands; ++b)
        {
            const auto bd = readBand (b);
            if (! bd.on) continue;
            const auto c = neon::makeBand (bd.type, fs, bd.freq, bd.q,
                                           neon::typeHasGain (bd.type) ? bd.gain + (double) proc.dynOffset[b].load() : 0.0);
            accumulate (c, total);
            if (b == selected) accumulate (c, sel);
        }
        for (int k = 0; k < 2; ++k)
        {
            const bool high = k == 0;
            if (rawParam (high ? ids::hpOn : ids::lpOn) < 0.5f) continue;
            const auto cc = neon::makeCut (high, fs, rawParam (high ? ids::hpFreq : ids::lpFreq),
                                           neon::cutOrderForSlopeIndex ((int) rawParam (high ? ids::hpSlope : ids::lpSlope)));
            for (int s = 0; s < cc.stages; ++s) accumulate (cc.c[(size_t) s], total);
        }

        auto makePath = [&] (const std::vector<double>& v)
        {
            juce::Path p;
            for (int i = 0; i < cols; ++i)
            {
                const float y = juce::jlimit (plot.getY() - 30.0f, plot.getBottom() + 30.0f, yForDb (v[(size_t) i]));
                if (i == 0) p.startNewSubPath (plot.getX(), y); else p.lineTo (plot.getX() + (float) i, y);
            }
            return p;
        };
        auto closeToZero = [&] (const juce::Path& curve)
        {
            juce::Path f (curve);
            f.lineTo (plot.getRight(), yForDb (0.0));
            f.lineTo (plot.getX(), yForDb (0.0));
            f.closeSubPath();
            return f;
        };

        const auto selBand = readBand (selected);
        if (selBand.on)
        {
            g.setColour (theme::bandColour (selected).withAlpha (0.20f));
            g.fillPath (closeToZero (makePath (sel)));
        }

        const auto curve = makePath (total);
        g.setGradientFill (juce::ColourGradient (theme::cyan.withAlpha (0.14f), plot.getX(), 0.0f,
                                                 theme::magenta.withAlpha (0.14f), plot.getRight(), 0.0f, false));
        g.fillPath (closeToZero (curve));

        const float widths[2] = { 9.0f, 5.0f };
        const float alphas[2] = { 0.07f, 0.16f };
        for (int i = 0; i < 2; ++i)
        {
            g.setGradientFill (juce::ColourGradient (theme::cyan.withAlpha (alphas[i]), plot.getX(), 0.0f,
                                                     theme::magenta.withAlpha (alphas[i]), plot.getRight(), 0.0f, false));
            g.strokePath (curve, juce::PathStrokeType (widths[i], juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        // CRT colour fringing, then the hot core
        g.setColour (theme::magenta.withAlpha (0.8f));
        g.strokePath (curve, juce::PathStrokeType (1.6f), juce::AffineTransform::translation (-1.6f, 0.0f));
        g.setColour (theme::cyan.withAlpha (0.8f));
        g.strokePath (curve, juce::PathStrokeType (1.6f), juce::AffineTransform::translation (1.6f, 0.0f));
        g.setColour (juce::Colour (0xfff2ffff));
        g.strokePath (curve, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawNodes (juce::Graphics& g) const
    {
        for (int b = 0; b < neon::kNumBands; ++b)
        {
            const auto bd = readBand (b);
            if (! bd.on) continue;
            const auto pos = nodePos (b, bd);
            const auto col = theme::bandColour (b);
            const float dyn = proc.dynOffset[b].load();
            if (std::abs (dyn) > 0.05f && neon::typeHasGain (bd.type))
            {
                const float gy = yForDb (bd.gain + (double) dyn);
                g.setColour (col.withAlpha (0.85f));
                g.drawLine (pos.x, pos.y, pos.x, gy, 1.5f);
                g.fillEllipse (pos.x - 3.5f, gy - 3.5f, 7.0f, 7.0f);
            }
            const bool sel = b == selected, hot = b == hover || b == dragBand;
            const float r = (sel || hot) ? 10.0f : 8.0f;

            g.setColour (col.withAlpha (hot ? 0.30f : 0.16f));
            g.fillEllipse (pos.x - r - 5.0f, pos.y - r - 5.0f, (r + 5.0f) * 2.0f, (r + 5.0f) * 2.0f);
            g.setColour (theme::bg);
            g.fillEllipse (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f);
            g.setColour (col);
            g.drawEllipse (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f, sel ? 2.4f : 1.5f);
            g.setFont (theme::mono (10.0f, true));
            g.drawText (juce::String (b + 1), juce::Rectangle<float> (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f),
                        juce::Justification::centred);

            if (bd.mode != neon::Stereo)
            {
                const char* letters[] = { "", "M", "S", "L", "R" };
                g.setFont (theme::mono (9.0f, true));
                g.drawText (letters[bd.mode], juce::Rectangle<float> (pos.x + r + 2.0f, pos.y - 6.0f, 12.0f, 12.0f),
                            juce::Justification::centredLeft);
            }
        }

        const int info = dragBand >= 0 ? dragBand : hover;
        if (info >= 0)
        {
            const auto bd = readBand (info);
            auto text = hzText (bd.freq);
            if (neon::typeHasGain (bd.type)) text << "  " << (bd.gain >= 0 ? "+" : "") << juce::String (bd.gain, 1) << " dB";
            text << "  Q " << juce::String (bd.q, 2);

            const auto pos = nodePos (info, bd);
            juce::Rectangle<float> box (0.0f, 0.0f, 188.0f, 20.0f);
            box.setCentre (pos.x, pos.y - 28.0f);
            box = box.withPosition (juce::jlimit (plot.getX(), plot.getRight() - box.getWidth(), box.getX()),
                                    juce::jmax (plot.getY(), box.getY()));
            const auto col = theme::bandColour (info);
            g.setColour (theme::bg.withAlpha (0.92f));
            g.fillPath (theme::chamfer (box, 5.0f));
            g.setColour (col);
            g.strokePath (theme::chamfer (box, 5.0f), juce::PathStrokeType (1.2f));
            g.setFont (theme::mono (11.0f, true));
            g.drawText (text, box, juce::Justification::centred);
        }
    }

    //==========================================================================
    NeonEqProcessor& proc;
    SpectrumAnalyzer preSpec, postSpec;
    int selected = 0, hover = -1, dragBand = -1, analyzerMode = 2;
    float rangeDb = 12.0f;
    juce::Rectangle<float> plot;
    juce::Image bgCache, overlay;
    juce::Point<float> dragPos, lastMouse;
    std::vector<juce::RangedAudioParameter*> gestureParams;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqDisplay)
};
