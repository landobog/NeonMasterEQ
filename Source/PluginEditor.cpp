#include "PluginEditor.h"

using namespace neon;

namespace
{
void fillCombo (juce::ComboBox& box, const juce::StringArray& items)
{
    box.clear (juce::dontSendNotification);
    for (int i = 0; i < items.size(); ++i) box.addItem (items[i], i + 1);
}

juce::StringArray choicesOf (juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (id))) return p->choices;
    return {};
}

// small LCD caption plate
void caption (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, juce::Colour c)
{
    theme::lcdWell (g, r, 2.0f);
    g.setColour (c);
    g.setFont (theme::mono (10.5f, true));
    g.drawText (text, r, juce::Justification::centred);
}
} // namespace

//==============================================================================
NeonEqEditor::NeonEqEditor (NeonEqProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p), display (p)
{
    setLookAndFeel (&laf);
    setSize (1260, 792);
    setResizable (false, false);

    addAndMakeVisible (display);
    display.onSelect = [this] (int b) { selectBand (b); };

    // ---- header ----
    juce::StringArray names;
    for (int i = 0; i < proc.getNumPrograms(); ++i) names.add (proc.getProgramName (i));
    fillCombo (presetBox, names);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.setColour (juce::ComboBox::outlineColourId, theme::magenta);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    fillCombo (analyzerBox, { "ANALYZER OFF", "ANALYZER POST", "ANALYZER PRE+POST" });
    analyzerBox.setSelectedId (3, juce::dontSendNotification);
    analyzerBox.setColour (juce::ComboBox::outlineColourId, theme::cyan);
    analyzerBox.onChange = [this] { display.setAnalyzerMode (analyzerBox.getSelectedId() - 1); };
    addAndMakeVisible (analyzerBox);

    fillCombo (rangeBox, { "RANGE 3 dB", "RANGE 6 dB", "RANGE 12 dB", "RANGE 24 dB" });
    rangeBox.setSelectedId (3, juce::dontSendNotification);
    rangeBox.setColour (juce::ComboBox::outlineColourId, theme::cyan);
    rangeBox.onChange = [this]
    {
        const float r[] = { 3.0f, 6.0f, 12.0f, 24.0f };
        display.setRangeDb (r[juce::jlimit (0, 3, rangeBox.getSelectedId() - 1)]);
    };
    addAndMakeVisible (rangeBox);

    setupToggle (bypassBtn, bypassAttach, ids::bypass, theme::red);
    abState[0] = proc.apvts.copyState();
    abState[1] = proc.apvts.copyState();
    for (auto* b : { &abA, &abB })
    {
        b->setColour (juce::ToggleButton::tickColourId, theme::yellow);
        b->setRadioGroupId (77);
        addAndMakeVisible (*b);
    }
    copyBtn.setColour (juce::ToggleButton::tickColourId, theme::yellow);
    copyBtn.setClickingTogglesState (false);
    abA.setToggleState (true, juce::dontSendNotification);
    abA.onClick = [this] { if (abA.getToggleState()) recallAB (0); };
    abB.onClick = [this] { if (abB.getToggleState()) recallAB (1); };
    copyBtn.onClick = [this] { abState[1 - abActive] = proc.apvts.copyState(); };
    addAndMakeVisible (copyBtn);

    // ---- band tabs ----
    for (int b = 0; b < kNumBands; ++b)
    {
        auto& t = bandTab[b];
        t.setButtonText ("BAND " + juce::String (b + 1));
        t.setColour (juce::ToggleButton::tickColourId, theme::bandColour (b));
        t.onClick = [this, b] { selectBand (b); };
        addAndMakeVisible (t);
        tabAttach[b] = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (ids::band (b, "on")), t);
    }

    // ---- selected band ----
    fillCombo (typeBox, choicesOf (proc.apvts, ids::band (0, "type")));
    fillCombo (modeBox, choicesOf (proc.apvts, ids::band (0, "mode")));
    addAndMakeVisible (typeBox);
    addAndMakeVisible (modeBox);
    setupKnob (freqKnob, "FREQ", theme::cyan);
    setupKnob (gainKnob, "GAIN", theme::cyan);
    setupKnob (qKnob, "Q", theme::cyan);
    setupKnob (dynR, "RANGE", theme::yellow);
    setupKnob (dynT, "THRESH", theme::yellow);
    setupKnob (dynA, "ATTACK", theme::yellow);
    setupKnob (dynL, "RELEASE", theme::yellow);

    // ---- cuts ----
    auto setupCut = [&] (juce::ToggleButton& on, std::unique_ptr<juce::ButtonParameterAttachment>& onA,
                         const juce::String& onId, juce::ComboBox& slope,
                         std::unique_ptr<juce::ComboBoxParameterAttachment>& slopeA, const juce::String& slopeId,
                         Knob& freq, const juce::String& freqId, juce::Colour c)
    {
        setupToggle (on, onA, onId, c);
        fillCombo (slope, choicesOf (proc.apvts, slopeId));
        slope.setColour (juce::ComboBox::outlineColourId, c);
        addAndMakeVisible (slope);
        slopeA = std::make_unique<juce::ComboBoxParameterAttachment> (*proc.apvts.getParameter (slopeId), slope);
        setupKnob (freq, "FREQ", c);
        attachKnob (freq, freqId);
    };
    setupCut (hpOn, hpOnA, ids::hpOn, hpSlope, hpSlopeA, ids::hpSlope, hpFreq, ids::hpFreq, theme::orange);
    setupCut (lpOn, lpOnA, ids::lpOn, lpSlope, lpSlopeA, ids::lpSlope, lpFreq, ids::lpFreq, theme::purple);

    // ---- master FX ----
    setupToggle (bmOnBtn, bmOnA, ids::bmOn, theme::cyan);
    setupToggle (satOnBtn, satOnA, ids::satOn, theme::orange);
    setupToggle (clipOnBtn, clipOnA, ids::clipOn, theme::red);
    setupKnob (bmFreqK, "CORNER", theme::cyan);
    setupKnob (widthK, "WIDTH", theme::magenta);
    setupKnob (clipCeilK, "CEILING", theme::red);
    setupKnob (satDriveK, "DRIVE", theme::orange);
    setupKnob (satWarmK, "WARMTH", theme::orange);
    setupKnob (satMixK, "MIX", theme::orange);
    attachKnob (bmFreqK, ids::bmFreq);
    attachKnob (widthK, ids::width);
    attachKnob (clipCeilK, ids::clipCeil);
    attachKnob (satDriveK, ids::satDrive);
    attachKnob (satWarmK, ids::satWarm);
    attachKnob (satMixK, ids::satMix);

    // ---- gain staging ----
    setupKnob (inGain, "INPUT", theme::green);
    setupKnob (outGain, "OUTPUT", theme::magenta);
    attachKnob (inGain, ids::inGain);
    attachKnob (outGain, ids::outGain);
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);

    selectBand (0);
    startTimerHz (30);
}

NeonEqEditor::~NeonEqEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void NeonEqEditor::setupKnob (Knob& k, const juce::String& name, juce::Colour c)
{
    k.slider.setColour (juce::Slider::rotarySliderFillColourId, c);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 17);
    k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    k.slider.setScrollWheelEnabled (true);
    addAndMakeVisible (k.slider);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, theme::dim);
    k.label.setFont (theme::mono (10.5f, true));
    k.label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (k.label);
}

void NeonEqEditor::attachKnob (Knob& k, const juce::String& id)
{
    k.attach.reset();
    auto* param = proc.apvts.getParameter (id);
    k.attach = std::make_unique<juce::SliderParameterAttachment> (*param, k.slider);
    k.slider.setDoubleClickReturnValue (true, (double) param->convertFrom0to1 (param->getDefaultValue()));
}

void NeonEqEditor::setupToggle (juce::ToggleButton& b, std::unique_ptr<juce::ButtonParameterAttachment>& a,
                                const juce::String& id, juce::Colour c)
{
    b.setColour (juce::ToggleButton::tickColourId, c);
    addAndMakeVisible (b);
    a = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (id), b);
}

void NeonEqEditor::selectBand (int b)
{
    selected = juce::jlimit (0, kNumBands - 1, b);
    const auto col = theme::bandColour (selected);

    typeAttach.reset();
    modeAttach.reset();
    typeAttach = std::make_unique<juce::ComboBoxParameterAttachment> (*proc.apvts.getParameter (ids::band (selected, "type")), typeBox);
    modeAttach = std::make_unique<juce::ComboBoxParameterAttachment> (*proc.apvts.getParameter (ids::band (selected, "mode")), modeBox);
    typeBox.setColour (juce::ComboBox::outlineColourId, col);
    modeBox.setColour (juce::ComboBox::outlineColourId, col);

    for (auto* k : { &freqKnob, &gainKnob, &qKnob })
        k->slider.setColour (juce::Slider::rotarySliderFillColourId, col);
    attachKnob (freqKnob, ids::band (selected, "freq"));
    attachKnob (gainKnob, ids::band (selected, "gain"));
    attachKnob (qKnob, ids::band (selected, "q"));
    attachKnob (dynR, ids::band (selected, "dynr"));
    attachKnob (dynT, ids::band (selected, "dynt"));
    attachKnob (dynA, ids::band (selected, "dyna"));
    attachKnob (dynL, ids::band (selected, "dynl"));

    display.setSelectedBand (selected);
    repaint();
}

void NeonEqEditor::recallAB (int slot)
{
    if (slot == abActive) return;
    abState[abActive] = proc.apvts.copyState();
    abActive = slot;
    proc.apvts.replaceState (abState[slot].createCopy());
    selectBand (selected);
}

void NeonEqEditor::timerCallback()
{
    display.tick();
    inMeter.setLevels (proc.inPeak[0].exchange (0.0f), proc.inPeak[1].exchange (0.0f));
    outMeter.setLevels (proc.outPeak[0].exchange (0.0f), proc.outPeak[1].exchange (0.0f));

    // gain and dynamics only apply to bell / shelf shapes
    const bool hasGain = typeHasGain ((int) proc.apvts.getRawParameterValue (ids::band (selected, "type"))->load());
    for (auto* k : { &gainKnob, &dynR, &dynT, &dynA, &dynL })
    {
        k->slider.setEnabled (hasGain);
        k->label.setAlpha (hasGain ? 1.0f : 0.4f);
    }
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    // clipper activity lamp (with a short hold)
    const bool wasOn = clipLed > 0.0f;
    if (proc.clipOver.exchange (0.0f) > 1.0f) clipLed = 1.0f;
    else clipLed = juce::jmax (0.0f, clipLed - 0.07f);
    if (wasOn != (clipLed > 0.0f)) repaint (juce::Rectangle<float> (clipLedPos.x - 12.0f, clipLedPos.y - 12.0f, 24.0f, 24.0f).toNearestInt());

    // dynamic-EQ offset read-out
    const int d10 = (int) std::round (proc.dynOffset[selected].load() * 10.0f);
    if (d10 != lastDyn10)
    {
        lastDyn10 = d10;
        repaint (dynLabelArea.toNearestInt());
    }
}

//==============================================================================
void NeonEqEditor::paint (juce::Graphics& g)
{
    g.drawImageAt (chassis, 0, 0);

    // title block
    theme::chromeText (g, "NEON//MASTER EQ", { 24.0f, 5.0f }, 32.0f);
    theme::lcdWell (g, { 26.0f, 43.0f, 340.0f, 16.0f }, 2.0f);
    g.setFont (theme::mono (10.0f, true));
    g.setColour (theme::amber);
    g.drawText ("8-BAND / M-S / DYN-EQ / SAT / 64-BIT", juce::Rectangle<float> (30.0f, 43.0f, 334.0f, 16.0f),
                juce::Justification::centredLeft);
    theme::hazardStripes (g, { 4.0f, 65.0f, (float) getWidth() - 8.0f, 5.0f });
    theme::hazardStripes (g, { 4.0f, (float) getHeight() - 9.0f, (float) getWidth() - 8.0f, 5.0f });

    const auto selCol = theme::bandColour (selected);
    theme::panelBox (g, bandPanelArea, "BAND " + juce::String (selected + 1) + " // PARAMETRIC", selCol);
    theme::panelBox (g, cutPanelArea, "FILTERS // CUT", theme::orange);
    theme::panelBox (g, fxPanelArea, "MASTER FX", theme::magenta);
    theme::panelBox (g, ioPanelArea, "I/O", theme::green);

    // dynamics divider + live offset
    {
        const auto plate = dynLabelArea.withWidth (100.0f);
        caption (g, plate, "DYNAMIC EQ", theme::yellow);
        const float dyn = proc.dynOffset[selected].load();
        const auto ro = dynLabelArea.withLeft (dynLabelArea.getRight() - 120.0f);
        caption (g, ro, std::abs (dyn) < 0.05f ? juce::String ("-- dB") : (dyn > 0 ? "+" : "") + juce::String (dyn, 1) + " dB",
                 std::abs (dyn) < 0.05f ? theme::dim : theme::amber);
        g.setColour (theme::bevelLo);
        g.fillRect (plate.getRight() + 6.0f, dynLabelArea.getCentreY() - 1.0f, ro.getX() - plate.getRight() - 12.0f, 2.0f);
        g.setColour (theme::bevelHi.withAlpha (0.35f));
        g.fillRect (plate.getRight() + 6.0f, dynLabelArea.getCentreY() + 1.0f, ro.getX() - plate.getRight() - 12.0f, 1.0f);
    }

    caption (g, widthCapArea, "STEREO WIDTH", theme::magenta);
    caption (g, satCapArea, "TANH / ADAA / TUBE BIAS", theme::dim);
    theme::led (g, clipLedPos, 3.4f, theme::red, clipLed > 0.0f);

    // section dividers in the FX panel
    g.setColour (theme::bevelLo);
    g.fillRect (fxPanelArea.getX() + 14.0f, fxPanelArea.getCentreY() + 14.0f, fxPanelArea.getWidth() - 28.0f, 2.0f);
    g.setColour (theme::bevelHi.withAlpha (0.35f));
    g.fillRect (fxPanelArea.getX() + 14.0f, fxPanelArea.getCentreY() + 16.0f, fxPanelArea.getWidth() - 28.0f, 1.0f);
    g.setColour (theme::bevelLo);
    g.fillRect (cutPanelArea.getX() + 14.0f, cutPanelArea.getCentreY() + 14.0f, cutPanelArea.getWidth() - 28.0f, 2.0f);
    g.setColour (theme::bevelHi.withAlpha (0.35f));
    g.fillRect (cutPanelArea.getX() + 14.0f, cutPanelArea.getCentreY() + 16.0f, cutPanelArea.getWidth() - 28.0f, 1.0f);

    g.setFont (theme::mono (10.0f, true));
    g.setColour (theme::dim);
    g.drawText ("IN", inMeter.getBounds().withY (inMeter.getBottom() + 3).withHeight (12).withWidth (inMeter.getWidth()), juce::Justification::centred);
    g.drawText ("OUT", outMeter.getBounds().withY (outMeter.getBottom() + 3).withHeight (12).withWidth (outMeter.getWidth()), juce::Justification::centred);
}

void NeonEqEditor::resized()
{
    const int W = getWidth(), H = getHeight();

    // brushed-metal chassis, rendered once
    chassis = juce::Image (juce::Image::RGB, juce::jmax (1, W), juce::jmax (1, H), false);
    {
        juce::Graphics cg (chassis);
        cg.setGradientFill (juce::ColourGradient (juce::Colour (0xff25234a), 0.0f, 0.0f, juce::Colour (0xff0b0a1a), 0.0f, (float) H, false));
        cg.fillAll();
        juce::Random rnd (1995);
        for (int y = 0; y < H; ++y)
        {
            cg.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (rnd.nextFloat() * 0.05f));
            cg.drawHorizontalLine (y, 0.0f, (float) W);
        }
        theme::bevelRect (cg, { 3.0f, 2.0f, (float) W - 6.0f, 61.0f }, 4.0f, true, theme::panel);
        theme::screw (cg, { 14.0f, 32.0f }, 0.4f);
        theme::screw (cg, { (float) W - 14.0f, 32.0f }, 1.9f);
    }

    auto head = juce::Rectangle<int> (0, 17, W, 30).reduced (26, 0);
    bypassBtn.setBounds (head.removeFromRight (92));   head.removeFromRight (8);
    copyBtn.setBounds (head.removeFromRight (52));     head.removeFromRight (4);
    abB.setBounds (head.removeFromRight (34));         head.removeFromRight (4);
    abA.setBounds (head.removeFromRight (34));         head.removeFromRight (16);
    rangeBox.setBounds (head.removeFromRight (128));   head.removeFromRight (8);
    analyzerBox.setBounds (head.removeFromRight (196)); head.removeFromRight (8);
    presetBox.setBounds (head.removeFromRight (262));

    auto area = getLocalBounds();
    area.removeFromTop (76);
    area.reduce (8, 0);
    display.setBounds (area.removeFromTop (322));
    area.removeFromTop (8);
    auto tabs = area.removeFromTop (28);
    const int tw = tabs.getWidth() / kNumBands;
    for (int b = 0; b < kNumBands; ++b) bandTab[b].setBounds (tabs.removeFromLeft (tw).reduced (3, 0));
    area.removeFromTop (8);
    area.removeFromBottom (14);

    const auto bandA = area.removeFromLeft (396);  area.removeFromLeft (8);
    const auto cutA = area.removeFromLeft (252);   area.removeFromLeft (8);
    const auto fxA = area.removeFromLeft (396);    area.removeFromLeft (8);
    const auto ioA = area;
    bandPanelArea = bandA.toFloat();
    cutPanelArea = cutA.toFloat();
    fxPanelArea = fxA.toFloat();
    ioPanelArea = ioA.toFloat();

    auto placeKnob = [] (Knob& k, juce::Rectangle<int> r)
    {
        k.label.setBounds (r.removeFromTop (14));
        k.slider.setBounds (r);
    };
    auto content = [] (juce::Rectangle<int> r) { return r.reduced (12, 0).withTrimmedTop (31).withTrimmedBottom (8); };

    // ---- band panel ----
    {
        auto r = content (bandA);
        auto combos = r.removeFromTop (26);
        typeBox.setBounds (combos.removeFromLeft (r.getWidth() / 2 - 4));
        combos.removeFromLeft (8);
        modeBox.setBounds (combos);
        r.removeFromTop (6);
        auto row1 = r.removeFromTop (124);
        const int kw = row1.getWidth() / 3;
        placeKnob (freqKnob, row1.removeFromLeft (kw));
        placeKnob (gainKnob, row1.removeFromLeft (kw));
        placeKnob (qKnob, row1);
        r.removeFromTop (4);
        dynLabelArea = r.removeFromTop (17).toFloat();
        auto row2 = r;
        const int dw = row2.getWidth() / 4;
        placeKnob (dynR, row2.removeFromLeft (dw));
        placeKnob (dynT, row2.removeFromLeft (dw));
        placeKnob (dynA, row2.removeFromLeft (dw));
        placeKnob (dynL, row2);
    }

    // ---- cut panel: two stacked rows (toggle + slope | knob) ----
    {
        auto r = content (cutA);
        const int rowH = (r.getHeight() - 8) / 2;
        auto layout = [&] (juce::ToggleButton& on, juce::ComboBox& slope, Knob& f, juce::Rectangle<int> row)
        {
            auto left = row.removeFromLeft (118);
            left = left.withSizeKeepingCentre (left.getWidth(), 54);
            on.setBounds (left.removeFromTop (26));
            left.removeFromTop (4);
            slope.setBounds (left.removeFromTop (24));
            placeKnob (f, row);
        };
        layout (hpOn, hpSlope, hpFreq, r.removeFromTop (rowH));
        r.removeFromTop (8);
        layout (lpOn, lpSlope, lpFreq, r);
    }

    // ---- master FX ----
    {
        auto r = content (fxA);
        const int rowH = (r.getHeight() - 8) / 2;
        auto row1 = r.removeFromTop (rowH);
        r.removeFromTop (8);
        auto row2 = r;
        const int cw = row1.getWidth() / 3;

        auto col = [&] (juce::Rectangle<int>& row) { return row.removeFromLeft (cw); };
        {
            auto c1 = col (row1), c2 = col (row1), c3 = row1;
            bmOnBtn.setBounds (c1.removeFromTop (24).reduced (2, 0));
            c1.removeFromTop (3);
            placeKnob (bmFreqK, c1);
            widthCapArea = c2.removeFromTop (24).reduced (2, 0).toFloat();
            c2.removeFromTop (3);
            placeKnob (widthK, c2);
            clipOnBtn.setBounds (c3.removeFromTop (24).reduced (2, 0));
            c3.removeFromTop (3);
            clipLedPos = { (float) c3.getRight() - 12.0f, (float) c3.getY() + 7.0f };
            placeKnob (clipCeilK, c3);
        }
        {
            auto c1 = col (row2), c2 = col (row2), c3 = row2;
            satOnBtn.setBounds (c1.removeFromTop (24).reduced (2, 0));
            c1.removeFromTop (3);
            satCapArea = juce::Rectangle<int> (c2.getX() + 2, c2.getY(), c2.getWidth() + c3.getWidth() - 4, 24).toFloat();
            c2.removeFromTop (27);
            c3.removeFromTop (27);
            placeKnob (satDriveK, c1);
            placeKnob (satWarmK, c2);
            placeKnob (satMixK, c3);
        }
    }

    // ---- I/O ----
    {
        auto r = content (ioA);
        auto meters = r.removeFromRight (50);
        r.removeFromRight (6);
        const int kh = r.getHeight() / 2;
        placeKnob (inGain, r.removeFromTop (kh));
        placeKnob (outGain, r);
        meters.removeFromBottom (16);
        inMeter.setBounds (meters.removeFromLeft (23));
        meters.removeFromLeft (4);
        outMeter.setBounds (meters);
    }
}
