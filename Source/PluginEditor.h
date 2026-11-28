#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include "PluginProcessor.h"
#include "EqDisplay.h"
#include "NeonLookAndFeel.h"

// Segmented LED ladder (2 dB per segment, -60..0 dB) with peak-hold and clip lamps
class LedMeter : public juce::Component
{
public:
    void setLevels (float l, float r)
    {
        for (int i = 0; i < 2; ++i)
        {
            const float target = juce::Decibels::gainToDecibels (i == 0 ? l : r, -80.0f);
            level[i] = juce::jmax (target, level[i] - 1.5f, -80.0f);
            if (target >= hold[i]) { hold[i] = target; holdTime[i] = 40; }
            else if (--holdTime[i] < 0) hold[i] = juce::jmax (-80.0f, hold[i] - 0.9f);
            if (target > -0.1f) clip[i] = true;
        }
        repaint();
    }

    void mouseDown (const juce::MouseEvent&) override { clip[0] = clip[1] = false; }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        theme::lcdWell (g, r, 3.0f);
        const auto in = r.reduced (4.0f);
        const float barW = (in.getWidth() - 3.0f) * 0.5f;
        constexpr int nSeg = 30;

        for (int ch = 0; ch < 2; ++ch)
        {
            const juce::Rectangle<float> bar (in.getX() + (float) ch * (barW + 3.0f), in.getY() + 11.0f,
                                              barW, in.getHeight() - 11.0f);
            theme::led (g, { bar.getCentreX(), in.getY() + 4.5f }, 2.6f, theme::red, clip[ch]);

            const float segH = bar.getHeight() / (float) nSeg;
            const int holdSeg = juce::jlimit (0, nSeg - 1, (int) ((hold[ch] + 60.0f) / 2.0f));
            for (int i = 0; i < nSeg; ++i)
            {
                const float db = -60.0f + 2.0f * (float) i;
                const auto col = db >= -4.0f ? theme::red : (db >= -14.0f ? theme::yellow : theme::green);
                const bool lit = level[ch] >= db + 1.0f || (i == holdSeg && hold[ch] > -60.0f);
                const float y = bar.getBottom() - (float) (i + 1) * segH;
                g.setColour (lit ? col : col.withAlpha (0.10f));
                g.fillRect (bar.getX(), y + 0.8f, barW, segH - 1.6f);
            }
        }
    }

private:
    float level[2] { -80.0f, -80.0f }, hold[2] { -80.0f, -80.0f };
    int holdTime[2] { 0, 0 };
    bool clip[2] { false, false };
};

class NeonEqEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NeonEqEditor (NeonEqProcessor&);
    ~NeonEqEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectBand (int b);
    void recallAB (int slot);

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::SliderParameterAttachment> attach;
    };

    void setupKnob (Knob& k, const juce::String& name, juce::Colour c);
    void attachKnob (Knob& k, const juce::String& paramID);
    void setupToggle (juce::ToggleButton& b, std::unique_ptr<juce::ButtonParameterAttachment>& a,
                      const juce::String& paramID, juce::Colour c);

    NeonEqProcessor& proc;
    NeonLookAndFeel laf;
    EqDisplay display;
    int selected = 0;
    juce::Image chassis;

    // header
    juce::ComboBox presetBox, analyzerBox, rangeBox;
    juce::ToggleButton bypassBtn { "BYPASS" }, abA { "A" }, abB { "B" }, copyBtn { "A>B" };
    std::unique_ptr<juce::ButtonParameterAttachment> bypassAttach;
    juce::ValueTree abState[2];
    int abActive = 0;

    // band tabs
    juce::ToggleButton bandTab[neon::kNumBands];
    std::unique_ptr<juce::ButtonParameterAttachment> tabAttach[neon::kNumBands];

    // selected-band panel
    juce::ComboBox typeBox, modeBox;
    std::unique_ptr<juce::ComboBoxParameterAttachment> typeAttach, modeAttach;
    Knob freqKnob, gainKnob, qKnob, dynR, dynT, dynA, dynL;

    // cut filters
    juce::ToggleButton hpOn { "LOW CUT" }, lpOn { "HIGH CUT" };
    std::unique_ptr<juce::ButtonParameterAttachment> hpOnA, lpOnA;
    juce::ComboBox hpSlope, lpSlope;
    std::unique_ptr<juce::ComboBoxParameterAttachment> hpSlopeA, lpSlopeA;
    Knob hpFreq, lpFreq;

    // master FX
    juce::ToggleButton bmOnBtn { "BASS MONO" }, satOnBtn { "SATURATE" }, clipOnBtn { "CLIPPER" };
    std::unique_ptr<juce::ButtonParameterAttachment> bmOnA, satOnA, clipOnA;
    Knob bmFreqK, widthK, clipCeilK, satDriveK, satWarmK, satMixK;

    // gain staging
    Knob inGain, outGain;
    LedMeter inMeter, outMeter;

    juce::Rectangle<float> bandPanelArea, cutPanelArea, fxPanelArea, ioPanelArea;
    juce::Rectangle<float> dynLabelArea, widthCapArea, satCapArea;
    juce::Point<float> clipLedPos;
    float clipLed = 0.0f;
    int lastDyn10 = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NeonEqEditor)
};
