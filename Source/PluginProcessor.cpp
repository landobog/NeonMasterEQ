#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace neon;

namespace
{
juce::NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float s, float e, float v) { return s * std::pow (e / s, v); },
             [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); },
             [] (float s, float e, float v) { return juce::jlimit (s, e, v); } };
}

void raisePeak (std::atomic<float>& a, float v)
{
    float cur = a.load();
    while (v > cur && ! a.compare_exchange_weak (cur, v)) {}
}

struct BandPreset { int band, type; double freq, gain, q; int mode; };
struct Preset { const char* name; double hpFreq; int hpSlope; double lpFreq; std::vector<BandPreset> bands; int lpSlope = 2; std::vector<std::pair<const char*, double>> extra; };

const std::vector<Preset>& presets()
{
    static const std::vector<Preset> list = {
        { "Init (Flat)", 0, 0, 0, {} },

        // ---- Bass-heavy hip hop / trap / glitch master bus (small boosts, mind headroom) ----
        { "Trap Warm Master", 22, 2, 0,
          { { 0, LowShelf, 55, 1.0, 0.71, Stereo },   // sub weight
            { 1, Bell, 110, 0.8, 1.0, Stereo },       // 808 body
            { 2, Bell, 300, -1.6, 1.3, Stereo },      // low-mid mud
            { 3, Bell, 2800, -0.8, 1.5, Stereo },     // soften snare / hat edge
            { 4, Bell, 6500, -1.0, 2.0, Stereo },     // tame hat sizzle (dynamic below)
            { 7, HighShelf, 12000, 0.6, 0.6, Stereo } },
          2, { { "sat_on", 1 }, { "sat_drive", 3 }, { "sat_warm", 30 }, { "sat_mix", 40 },
               { "bm_on", 1 }, { "bm_freq", 120 }, { "b5_dynr", -3 }, { "b5_dynt", -30 } } },

        { "808 Sub Focus", 28, 3, 0,
          { { 0, Bell, 48, 1.5, 1.2, Mid },           // push the fundamental, centred
            { 1, Bell, 85, 0.0, 2.5, Mid },           // dynamic: ducks 808 resonance only when it blooms
            { 2, Bell, 220, -2.0, 1.4, Stereo },      // clear mud so the sub reads
            { 3, LowShelf, 150, -4.0, 0.71, Side },   // keep everything below mono
            { 7, HighShelf, 9000, 0.8, 0.6, Stereo } },
          2, { { "b2_dynr", -5 }, { "b2_dynt", -26 }, { "b2_dyna", 15 }, { "b2_dynl", 180 },
               { "bm_on", 1 }, { "bm_freq", 150 } } },

        { "Dark Smoke (Lo-Fi Warm)", 25, 2, 15000,
          { { 0, LowShelf, 70, 1.5, 0.71, Stereo },
            { 1, Bell, 250, 1.0, 0.8, Stereo },       // warm body
            { 2, Bell, 3500, -1.5, 1.0, Stereo },     // push the top back
            { 7, HighShelf, 9000, -2.0, 0.6, Stereo } },
          1, { { "sat_on", 1 }, { "sat_drive", 6 }, { "sat_warm", 50 }, { "sat_mix", 55 } } },

        { "Glitch Clarity", 20, 2, 0,
          { { 0, Bell, 60, 0.8, 1.2, Stereo },
            { 1, Bell, 400, -1.2, 1.5, Stereo },
            { 2, Bell, 3000, -1.2, 2.5, Stereo },     // digital harshness
            { 3, Bell, 5500, -1.5, 3.0, Stereo },     // aliasing / bitcrush fizz (dynamic below)
            { 4, HighShelf, 10000, 1.2, 0.6, Stereo } },
          2, { { "b4_dynr", -3 }, { "b4_dynt", -28 }, { "b4_dyna", 2 }, { "b4_dynl", 60 } } },

        { "Glitch Wide + Mono Sub", 22, 2, 0,
          { { 0, LowShelf, 130, -6.0, 0.71, Side },   // sub stays centred
            { 1, Bell, 3000, 1.0, 1.0, Side },
            { 2, HighShelf, 8000, 2.5, 0.7, Side },   // width in the top end
            { 3, Bell, 250, -1.0, 1.0, Mid },
            { 4, LowShelf, 60, 0.8, 0.71, Mid } },
          2, { { "bm_on", 1 }, { "bm_freq", 130 }, { "width", 125 } } },

        { "Vocal Pocket (Rap)", 22, 2, 0,
          { { 0, Bell, 350, -1.0, 1.2, Mid },
            { 1, Bell, 2800, 1.2, 1.0, Mid },         // presence over the 808
            { 2, Bell, 3000, -1.0, 1.2, Side },       // keep vocal centred
            { 3, LowShelf, 55, 0.8, 0.71, Stereo },
            { 4, HighShelf, 11000, 0.8, 0.6, Stereo } } },

        { "Heavy Low-End Glue (Loud)", 20, 2, 0,
          { { 0, LowShelf, 40, 1.8, 0.71, Stereo },
            { 1, Bell, 90, 1.0, 1.0, Stereo },
            { 2, Bell, 400, -1.5, 1.2, Stereo },
            { 3, Bell, 2500, -1.0, 1.0, Stereo },
            { 4, HighShelf, 9000, 1.0, 0.6, Stereo } },
          2, { { "sat_on", 1 }, { "sat_drive", 5 }, { "sat_warm", 40 }, { "sat_mix", 50 },
               { "clip_on", 1 }, { "clip_ceil", -0.5 }, { "bm_on", 1 }, { "bm_freq", 110 } } },

        { "Tape Warmth (Gentle)", 0, 0, 0,
          { { 0, LowShelf, 80, 1.0, 0.5, Stereo },
            { 1, Bell, 200, 0.6, 0.7, Stereo },
            { 2, Bell, 4000, -0.6, 0.9, Stereo },
            { 3, HighShelf, 12000, -1.2, 0.6, Stereo } },
          2, { { "sat_on", 1 }, { "sat_drive", 4 }, { "sat_warm", 60 }, { "sat_mix", 35 } } },
        // ---- General ----
        { "Mastering Air", 22, 2, 0,
          { { 0, LowShelf, 55, 0.8, 0.71, Stereo }, { 3, Bell, 320, -1.0, 1.0, Stereo },
            { 6, HighShelf, 10000, 1.8, 0.6, Stereo } } },
        { "Warm Low End", 0, 0, 0,
          { { 0, LowShelf, 90, 1.5, 0.71, Stereo }, { 2, Bell, 250, -1.2, 1.2, Stereo },
            { 7, HighShelf, 12000, -0.8, 0.71, Stereo } } },
        { "Mud Cleanup", 25, 2, 0,
          { { 2, Bell, 250, -2.0, 1.4, Stereo }, { 3, Bell, 500, -1.2, 1.8, Stereo } } },
        { "De-Harsh", 0, 0, 0,
          { { 4, Bell, 3200, -1.5, 2.0, Stereo }, { 5, Bell, 6500, -1.0, 2.5, Stereo } } },
        { "Mono Bass + Wide Air", 20, 2, 0,
          { { 0, LowShelf, 140, -3.0, 0.71, Side }, { 7, HighShelf, 10000, 2.5, 0.7, Side } } },
    };
    return list;
}
} // namespace

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout NeonEqProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto hzText = [] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz"
                                                           : String (v, v < 100.0f ? 1 : 0) + " Hz"; };
    auto hzParse = [] (const String& t)
    {
        auto s = t.trim().toLowerCase();
        float v = s.getFloatValue();
        return s.contains ("k") ? v * 1000.0f : v;
    };
    auto dbText = [] (float v, int) { return String (v, 2) + " dB"; };
    auto qText = [] (float v, int) { return String (v, 2); };
    auto msText = [] (float v, int) { return String (v, v < 100.0f ? 1 : 0) + " ms"; };
    auto pctText = [] (float v, int) { return String (v, 0) + " %"; };

    const StringArray types { "Bell", "Low Shelf", "High Shelf", "Notch", "Band Pass" };
    const StringArray modes { "Stereo", "Mid", "Side", "Left", "Right" };
    const StringArray slopes { "6 dB/oct", "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct" };

    static const float defFreq[kNumBands] = { 30, 80, 200, 500, 1500, 4000, 9000, 16000 };

    for (int b = 0; b < kNumBands; ++b)
    {
        const String n (b + 1);
        auto group = std::make_unique<AudioProcessorParameterGroup> ("band" + n, "Band " + n, "|");

        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { ids::band (b, "on"), 1 },
                                                               "Band " + n + " On", false));
        group->addChild (std::make_unique<AudioParameterChoice> (
            ParameterID { ids::band (b, "type"), 1 }, "Band " + n + " Type", types,
            b == 0 ? LowShelf : (b == kNumBands - 1 ? HighShelf : Bell)));
        group->addChild (std::make_unique<AudioParameterChoice> (
            ParameterID { ids::band (b, "mode"), 1 }, "Band " + n + " Stereo Mode", modes, Stereo));
        group->addChild (std::make_unique<AudioParameterFloat> (
            ParameterID { ids::band (b, "freq"), 1 }, "Band " + n + " Freq", logRange (20.0f, 20000.0f), defFreq[b],
            AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)
                                           .withValueFromStringFunction (hzParse)));
        group->addChild (std::make_unique<AudioParameterFloat> (
            ParameterID { ids::band (b, "gain"), 1 }, "Band " + n + " Gain",
            NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
            AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
        group->addChild (std::make_unique<AudioParameterFloat> (
            ParameterID { ids::band (b, "q"), 1 }, "Band " + n + " Q", logRange (0.1f, 18.0f),
            (b == 0 || b == kNumBands - 1) ? 0.71f : 1.0f,
            AudioParameterFloatAttributes().withStringFromValueFunction (qText)));
        group->addChild (std::make_unique<AudioParameterFloat> (
            ParameterID { ids::band (b, "dynr"), 1 }, "Band " + n + " Dyn Range",
            NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
            AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
        group->addChild (std::make_unique<AudioParameterFloat> (
            ParameterID { ids::band (b, "dynt"), 1 }, "Band " + n + " Dyn Threshold",
            NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -24.0f,
            AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
        group->addChild (std::make_unique<AudioParameterFloat> (
            ParameterID { ids::band (b, "dyna"), 1 }, "Band " + n + " Dyn Attack", logRange (1.0f, 200.0f), 10.0f,
            AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (msText)));
        group->addChild (std::make_unique<AudioParameterFloat> (
            ParameterID { ids::band (b, "dynl"), 1 }, "Band " + n + " Dyn Release", logRange (10.0f, 1000.0f), 120.0f,
            AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (msText)));
        layout.add (std::move (group));
    }

    auto cutGroup = [&] (const String& id, const String& name, const String& onId, const String& fId,
                         const String& sId, float defHz, float lo, float hi)
    {
        auto g = std::make_unique<AudioProcessorParameterGroup> (id, name, "|");
        g->addChild (std::make_unique<AudioParameterBool> (ParameterID { onId, 1 }, name + " On", false));
        g->addChild (std::make_unique<AudioParameterFloat> (
            ParameterID { fId, 1 }, name + " Freq", logRange (lo, hi), defHz,
            AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)
                                           .withValueFromStringFunction (hzParse)));
        g->addChild (std::make_unique<AudioParameterChoice> (ParameterID { sId, 1 }, name + " Slope", slopes, 2));
        layout.add (std::move (g));
    };
    cutGroup ("hp", "Low Cut", ids::hpOn, ids::hpFreq, ids::hpSlope, 20.0f, 10.0f, 2000.0f);
    cutGroup ("lp", "High Cut", ids::lpOn, ids::lpFreq, ids::lpSlope, 20000.0f, 1000.0f, 22000.0f);

    auto io = std::make_unique<AudioProcessorParameterGroup> ("io", "Output", "|");
    io->addChild (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::inGain, 1 }, "Input Gain", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
    io->addChild (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::outGain, 1 }, "Output Gain", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
    io->addChild (std::make_unique<AudioParameterBool> (ParameterID { ids::bypass, 1 }, "Bypass", false));
    layout.add (std::move (io));

    auto fx = std::make_unique<AudioProcessorParameterGroup> ("fx", "Master FX", "|");
    fx->addChild (std::make_unique<AudioParameterBool> (ParameterID { ids::bmOn, 1 }, "Bass Mono On", false));
    fx->addChild (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::bmFreq, 1 }, "Bass Mono Freq", logRange (40.0f, 300.0f), 120.0f,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)
                                       .withValueFromStringFunction (hzParse)));
    fx->addChild (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::width, 1 }, "Stereo Width", NormalisableRange<float> (0.0f, 200.0f, 0.1f), 100.0f,
        AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (pctText)));
    fx->addChild (std::make_unique<AudioParameterBool> (ParameterID { ids::satOn, 1 }, "Saturation On", false));
    fx->addChild (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::satDrive, 1 }, "Saturation Drive", NormalisableRange<float> (0.0f, 18.0f, 0.1f), 6.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
    fx->addChild (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::satWarm, 1 }, "Saturation Warmth", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 25.0f,
        AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (pctText)));
    fx->addChild (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::satMix, 1 }, "Saturation Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
        AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (pctText)));
    fx->addChild (std::make_unique<AudioParameterBool> (ParameterID { ids::clipOn, 1 }, "Clipper On", false));
    fx->addChild (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::clipCeil, 1 }, "Clipper Ceiling", NormalisableRange<float> (-12.0f, 0.0f, 0.1f), -1.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
    layout.add (std::move (fx));

    return layout;
}

//==============================================================================
NeonEqProcessor::NeonEqProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (int b = 0; b < kNumBands; ++b)
    {
        auto& s = bands[(size_t) b];
        s.pOn = apvts.getRawParameterValue (ids::band (b, "on"));
        s.pFreq = apvts.getRawParameterValue (ids::band (b, "freq"));
        s.pGain = apvts.getRawParameterValue (ids::band (b, "gain"));
        s.pQ = apvts.getRawParameterValue (ids::band (b, "q"));
        s.pType = apvts.getRawParameterValue (ids::band (b, "type"));
        s.pMode = apvts.getRawParameterValue (ids::band (b, "mode"));
        s.pDynR = apvts.getRawParameterValue (ids::band (b, "dynr"));
        s.pDynT = apvts.getRawParameterValue (ids::band (b, "dynt"));
        s.pDynA = apvts.getRawParameterValue (ids::band (b, "dyna"));
        s.pDynL = apvts.getRawParameterValue (ids::band (b, "dynl"));
    }
    hp.high = true;
    hp.pOn = apvts.getRawParameterValue (ids::hpOn);
    hp.pFreq = apvts.getRawParameterValue (ids::hpFreq);
    hp.pSlope = apvts.getRawParameterValue (ids::hpSlope);
    lp.high = false;
    lp.pOn = apvts.getRawParameterValue (ids::lpOn);
    lp.pFreq = apvts.getRawParameterValue (ids::lpFreq);
    lp.pSlope = apvts.getRawParameterValue (ids::lpSlope);
    pInGain = apvts.getRawParameterValue (ids::inGain);
    pOutGain = apvts.getRawParameterValue (ids::outGain);
    pBypass = apvts.getRawParameterValue (ids::bypass);
    pBmOn = apvts.getRawParameterValue (ids::bmOn);
    pBmFreq = apvts.getRawParameterValue (ids::bmFreq);
    pWidth = apvts.getRawParameterValue (ids::width);
    pSatOn = apvts.getRawParameterValue (ids::satOn);
    pSatDrive = apvts.getRawParameterValue (ids::satDrive);
    pSatWarm = apvts.getRawParameterValue (ids::satWarm);
    pSatMix = apvts.getRawParameterValue (ids::satMix);
    pClipOn = apvts.getRawParameterValue (ids::clipOn);
    pClipCeil = apvts.getRawParameterValue (ids::clipCeil);
}

bool NeonEqProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void NeonEqProcessor::prepareToPlay (double sampleRate, int)
{
    fs = sampleRate;
    currentSampleRate = sampleRate;

    for (auto& b : bands)
    {
        b.freq.reset (fs, 0.03);
        b.q.reset (fs, 0.03);
        b.gain.reset (fs, 0.03);
        b.mix.reset (fs, 0.012);
        b.f[0].reset();
        b.f[1].reset();
        b.dirty = true;
        b.wasProcessing = false;
        b.det.reset();
        b.env = b.dynOff = b.dynApplied = 0.0;
        b.detReady = false;
    }
    for (auto* c : { &hp, &lp })
    {
        c->freq.reset (fs, 0.03);
        c->mix.reset (fs, 0.012);
        for (auto& ch : c->f) for (auto& s : ch) s.reset();
        c->wasProcessing = false;
        c->order = -1;
    }
    inGainSm.reset (fs, 0.02);
    outGainSm.reset (fs, 0.02);
    wetSm.reset (fs, 0.02);

    bmFreq.reset (fs, 0.03);
    for (auto* sm : { &bmMix, &satMixSm, &clipMixSm }) sm->reset (fs, 0.012);
    for (auto* sm : { &widthSm, &satDriveSm, &satWarmSm, &clipCeilSm }) sm->reset (fs, 0.02);
    for (auto& f : bmF) f.reset();
    sat = {};
    clip = {};
    bmWas = false;
    dcR = std::exp (-2.0 * kPi * 3.0 / fs);   // 3 Hz DC blocker on the saturator's wet path
    refreshTargets (true);
}

void NeonEqProcessor::refreshTargets (bool snap)
{
    auto setSm = [snap] (auto& sm, double v)
    {
        if (snap) sm.setCurrentAndTargetValue (v); else sm.setTargetValue (v);
    };

    for (auto& b : bands)
    {
        const int newType = (int) b.pType->load();
        const int newMode = (int) b.pMode->load();
        if (newType != b.type) b.dirty = true;
        if (newMode != b.mode) { b.f[0].reset(); b.f[1].reset(); }
        b.type = newType;
        b.mode = newMode;
        setSm (b.freq, (double) b.pFreq->load());
        setSm (b.q, (double) b.pQ->load());
        setSm (b.gain, typeHasGain (b.type) ? (double) b.pGain->load() : 0.0);
        setSm (b.mix, b.pOn->load() > 0.5f ? 1.0 : 0.0);
    }
    for (auto* c : { &hp, &lp })
    {
        setSm (c->freq, (double) c->pFreq->load());
        setSm (c->mix, c->pOn->load() > 0.5f ? 1.0 : 0.0);
    }
    setSm (inGainSm, (double) juce::Decibels::decibelsToGain (pInGain->load()));
    setSm (outGainSm, (double) juce::Decibels::decibelsToGain (pOutGain->load()));
    setSm (wetSm, pBypass->load() > 0.5f ? 0.0 : 1.0);

    setSm (bmFreq, (double) pBmFreq->load());
    setSm (bmMix, pBmOn->load() > 0.5f ? 1.0 : 0.0);
    setSm (widthSm, (double) pWidth->load() * 0.01);
    setSm (satDriveSm, (double) juce::Decibels::decibelsToGain (pSatDrive->load()));
    setSm (satWarmSm, (double) pSatWarm->load() * 0.01);
    setSm (satMixSm, pSatOn->load() > 0.5f ? (double) pSatMix->load() * 0.01 : 0.0);
    setSm (clipCeilSm, (double) juce::Decibels::decibelsToGain (pClipCeil->load()));
    setSm (clipMixSm, pClipOn->load() > 0.5f ? 1.0 : 0.0);
}

void NeonEqProcessor::updateBand (BandState& b, int len, int index)
{
    const bool moving = b.freq.isSmoothing() || b.q.isSmoothing() || b.gain.isSmoothing();
    b.freq.skip (len);
    b.q.skip (len);
    b.gain.skip (len);

    b.processing = b.mix.getTargetValue() > 0.5 || b.mix.isSmoothing();
    const double dynRange = (double) b.pDynR->load();
    b.dynActive = b.processing && typeHasGain (b.type) && std::abs (dynRange) > 0.05;

    if (! b.processing)
    {
        b.f[0].reset();
        b.f[1].reset();
        b.det.reset();
        b.env = b.dynOff = 0.0;
        b.detReady = false;
        b.wasProcessing = false;
        dynOffset[(size_t) index].store (0.0f);
        return;
    }
    if (! b.wasProcessing) b.dirty = true;
    b.wasProcessing = true;

    // Dynamic EQ: the band's gain is moved by up to `range` dB as the band-limited level rises
    // above the threshold (full effect 12 dB above it). Negative range = dynamic cut.
    bool dynMoved = false;
    if (b.dynActive)
    {
        const double envDb = 20.0 * std::log10 (b.env + 1.0e-9);
        const double amount = std::clamp ((envDb - (double) b.pDynT->load()) / 12.0, 0.0, 1.0);
        b.dynOff += (dynRange * amount - b.dynOff) * 0.4;

        const double att = std::max (0.5, (double) b.pDynA->load());
        const double rel = std::max (1.0, (double) b.pDynL->load());
        b.attC = 1.0 - std::exp (-1.0 / (att * 0.001 * fs));
        b.relC = 1.0 - std::exp (-1.0 / (rel * 0.001 * fs));
        dynMoved = std::abs (b.dynOff - b.dynApplied) > 0.004;
    }
    else
    {
        dynMoved = b.dynOff != 0.0;
        b.dynOff = 0.0;
        b.env = 0.0;
        b.detReady = false;
    }
    dynOffset[(size_t) index].store ((float) b.dynOff);

    if (moving || b.dirty || dynMoved)
    {
        const double g = std::clamp (b.gain.getCurrentValue() + b.dynOff, -36.0, 36.0);
        const auto c = makeBand (b.type, fs, b.freq.getCurrentValue(), b.q.getCurrentValue(), g);
        b.f[0].c = c;
        b.f[1].c = c;
        b.dynApplied = b.dynOff;
    }
    if (b.dynActive && (moving || b.dirty || ! b.detReady))
    {
        b.det.c = makeBand (BandPass, fs, b.freq.getCurrentValue(), 1.4, 0.0);
        b.detReady = true;
    }
    b.dirty = false;
}

void NeonEqProcessor::updateCut (CutState& c, int len)
{
    const bool moving = c.freq.isSmoothing();
    c.freq.skip (len);

    c.processing = c.mix.getTargetValue() > 0.5 || c.mix.isSmoothing();
    if (! c.processing)
    {
        for (auto& ch : c.f) for (auto& s : ch) s.reset();
        c.wasProcessing = false;
        return;
    }

    const int order = cutOrderForSlopeIndex ((int) c.pSlope->load());
    const bool orderChanged = order != c.order;
    if (! c.wasProcessing || moving || orderChanged)
    {
        if (orderChanged) for (auto& ch : c.f) for (auto& s : ch) s.reset();
        c.order = order;
        const auto cc = makeCut (c.high, fs, c.freq.getCurrentValue(), order);
        c.stages = cc.stages;
        for (int ch = 0; ch < 2; ++ch)
            for (int k = 0; k < cc.stages; ++k)
                c.f[(size_t) ch][(size_t) k].c = cc.c[(size_t) k];
    }
    c.wasProcessing = true;
}

void NeonEqProcessor::runCut (CutState& c, double& l, double& r)
{
    if (! c.processing) return;
    const double mix = c.mix.getNextValue();
    double yl = l, yr = r;
    for (int k = 0; k < c.stages; ++k)
    {
        yl = c.f[0][(size_t) k].process (yl);
        yr = c.f[1][(size_t) k].process (yr);
    }
    l += (yl - l) * mix;
    r += (yr - r) * mix;
}

void NeonEqProcessor::runBandLR (BandState& b, double& l, double& r)
{
    const double mix = b.mix.getNextValue();
    if (b.mode == Stereo)
    {
        l += (b.f[0].process (l) - l) * mix;
        r += (b.f[1].process (r) - r) * mix;
    }
    else if (b.mode == Left)
        l += (b.f[0].process (l) - l) * mix;
    else
        r += (b.f[1].process (r) - r) * mix;
}

void NeonEqProcessor::runBandMS (BandState& b, double& m, double& s)
{
    const double mix = b.mix.getNextValue();
    if (b.mode == Mid)
        m += (b.f[0].process (m) - m) * mix;
    else
        s += (b.f[1].process (s) - s) * mix;
}

void NeonEqProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
    if (buffer.getNumChannels() < 2 || numSamples == 0) return;

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    refreshTargets (false);

    float inPk[2] = { 0.0f, 0.0f }, outPk[2] = { 0.0f, 0.0f };
    constexpr int chunk = 32;
    float preMono[chunk], postMono[chunk];
    float clipOverPk = 0.0f;

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int len = std::min (chunk, numSamples - start);

        updateCut (hp, len);
        updateCut (lp, len);
        updateFx (len);

        int lrList[kNumBands], msList[kNumBands], dynList[kNumBands], nLR = 0, nMS = 0, nDyn = 0;
        for (int b = 0; b < kNumBands; ++b)
        {
            auto& band = bands[(size_t) b];
            updateBand (band, len, b);
            if (! band.processing) continue;
            if (band.mode == Mid || band.mode == Side) msList[nMS++] = b;
            else lrList[nLR++] = b;
            if (band.dynActive) dynList[nDyn++] = b;
        }

        for (int i = 0; i < len; ++i)
        {
            const double dryL = (double) L[start + i];
            const double dryR = (double) R[start + i];
            inPk[0] = std::max (inPk[0], (float) std::abs (dryL));
            inPk[1] = std::max (inPk[1], (float) std::abs (dryR));
            preMono[i] = (float) (0.5 * (dryL + dryR));

            const double g = inGainSm.getNextValue();
            double l = dryL * g, r = dryR * g;

            runCut (hp, l, r);
            runCut (lp, l, r);

            // dynamic-EQ detectors listen to the signal entering the band section
            for (int k = 0; k < nDyn; ++k)
            {
                auto& bd = bands[(size_t) dynList[k]];
                const double x = bd.mode == Left ? l : bd.mode == Right ? r
                               : bd.mode == Side ? 0.5 * (l - r) : 0.5 * (l + r);
                const double a = std::abs (bd.det.process (x));
                bd.env += (a > bd.env ? bd.attC : bd.relC) * (a - bd.env);
            }

            for (int k = 0; k < nLR; ++k) runBandLR (bands[(size_t) lrList[k]], l, r);

            if (nMS > 0)
            {
                double m = 0.5 * (l + r), s = 0.5 * (l - r);
                for (int k = 0; k < nMS; ++k) runBandMS (bands[(size_t) msList[k]], m, s);
                l = m + s;
                r = m - s;
            }

            // stereo tools: bass mono (side high-passed) then width
            if (bmProcessing || widthSm.isSmoothing() || std::abs (widthSm.getTargetValue() - 1.0) > 1.0e-4)
            {
                const double w = widthSm.getNextValue();
                const double m = 0.5 * (l + r);
                double s = 0.5 * (l - r);
                if (bmProcessing)
                {
                    const double mix = bmMix.getNextValue();
                    double hs = s;
                    for (int k = 0; k < bmStages; ++k) hs = bmF[(size_t) k].process (hs);
                    s += (hs - s) * mix;
                }
                s *= w;
                l = m + s;
                r = m - s;
            }

            if (satProcessing)
            {
                const double mix = satMixSm.getNextValue();
                const double drive = satDriveSm.getNextValue();
                const double warm = satWarmSm.getNextValue();
                l += (satWet (sat[0], l, drive, warm) - l) * mix;
                r += (satWet (sat[1], r, drive, warm) - r) * mix;
            }

            const double og = outGainSm.getNextValue();
            l *= og;
            r *= og;

            if (clipProcessing)
            {
                const double ceiling = clipCeilSm.getNextValue();
                const double cm = clipMixSm.getNextValue();
                const float over = (float) (std::max (std::abs (l), std::abs (r)) / ceiling);
                if (cm > 0.5) clipOverPk = std::max (clipOverPk, over);
                l += cm * clipResidual (clip[0], l, ceiling);
                r += cm * clipResidual (clip[1], r, ceiling);
            }

            const double wet = wetSm.getNextValue();
            l = dryL + (l - dryL) * wet;
            r = dryR + (r - dryR) * wet;

            L[start + i] = (float) l;
            R[start + i] = (float) r;
            outPk[0] = std::max (outPk[0], (float) std::abs (l));
            outPk[1] = std::max (outPk[1], (float) std::abs (r));
            postMono[i] = (float) (0.5 * (l + r));
        }

        preFifo.push (preMono, len);
        postFifo.push (postMono, len);
    }

    if (clipOverPk > 1.0f) raisePeak (clipOver, clipOverPk);

    for (int ch = 0; ch < 2; ++ch)
    {
        raisePeak (inPeak[ch], inPk[ch]);
        raisePeak (outPeak[ch], outPk[ch]);
    }
}

//==============================================================================
void NeonEqProcessor::updateFx (int len)
{
    // bass mono: Linkwitz-Riley high-pass on the side channel, so everything below the corner is mono
    const bool bmMoving = bmFreq.isSmoothing();
    bmFreq.skip (len);
    bmProcessing = bmMix.getTargetValue() > 0.5 || bmMix.isSmoothing();
    if (! bmProcessing)
    {
        for (auto& f : bmF) f.reset();
        bmWas = false;
    }
    else if (! bmWas || bmMoving)
    {
        const auto cc = makeCut (true, fs, bmFreq.getCurrentValue(), 2);   // 2nd-order Butterworth HP x2 = LR4 (24 dB/oct)
        bmStages = 2;
        bmF[0].c = bmF[1].c = cc.c[0];
        bmWas = true;
    }

    satProcessing = satMixSm.getTargetValue() > 0.0 || satMixSm.isSmoothing();
    if (! satProcessing)
    {
        sat = {};
        satDriveSm.setCurrentAndTargetValue (satDriveSm.getTargetValue());
        satWarmSm.setCurrentAndTargetValue (satWarmSm.getTargetValue());
    }

    clipProcessing = clipMixSm.getTargetValue() > 0.5 || clipMixSm.isSmoothing();
    if (! clipProcessing)
    {
        clip = {};
        clipCeilSm.setCurrentAndTargetValue (clipCeilSm.getTargetValue());
    }
}

// tanh saturator with 1st-order ADAA. `warm` adds an input bias (even harmonics, tube-like);
// the DC it creates is removed by a 3 Hz blocker. Output is calibrated so a -9 dBFS-peak signal
// keeps roughly the same level whatever the drive, so Drive adds density rather than just volume.
double NeonEqProcessor::satWet (SatCh& st, double x, double drive, double warm) const
{
    constexpr double K = 0.35;
    const double comp = K / std::tanh (K * drive);
    const double bias = 0.5 * warm;
    const double tb = std::tanh (bias);
    const double slope = 1.0 - tb * tb;

    const double u = drive * x + bias;
    const double du = u - st.u1;
    const double y = std::abs (du) < 1.0e-5 ? std::tanh (0.5 * (u + st.u1))
                                            : (logCosh (u) - logCosh (st.u1)) / du;
    const double lin = slope * (0.5 * (u + st.u1) - bias);       // delayed linear part, replaced below
    const double residual = y - tb - lin;
    st.u1 = u;

    const double raw = comp * (slope * drive * x + residual);      // un-delayed linear + nonlinear residual
    const double out = raw - st.dcx + dcR * st.dcy;                // DC blocker
    st.dcx = raw;
    st.dcy = out;
    return out;
}

double NeonEqProcessor::clipResidual (neon::AdaaClip& st, double x, double ceiling)
{
    const double xn = x / ceiling;
    const double avg = 0.5 * (xn + st.x1);
    const double y = st.process (xn);
    // ADAA residual on top of the un-delayed signal (transparent below the ceiling). The clamp
    // guarantees the ceiling on fast transitions, where the half-sample offset would overshoot.
    const double out = std::clamp (xn + (y - avg), -1.0, 1.0);
    return ceiling * (out - xn);
}

void NeonEqProcessor::setPlain (const juce::String& id, double value)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
}

void NeonEqProcessor::applyPreset (int index)
{
    const auto& list = presets();
    if (index < 0 || index >= (int) list.size()) return;

    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->getParameterID() != ids::bypass)
                rp->setValueNotifyingHost (rp->getDefaultValue());

    const auto& pr = list[(size_t) index];
    if (pr.hpFreq > 0.0)
    {
        setPlain (ids::hpOn, 1.0);
        setPlain (ids::hpFreq, pr.hpFreq);
        setPlain (ids::hpSlope, pr.hpSlope);
    }
    if (pr.lpFreq > 0.0)
    {
        setPlain (ids::lpOn, 1.0);
        setPlain (ids::lpFreq, pr.lpFreq);
        setPlain (ids::lpSlope, pr.lpSlope);
    }
    for (const auto& b : pr.bands)
    {
        setPlain (ids::band (b.band, "on"), 1.0);
        setPlain (ids::band (b.band, "type"), b.type);
        setPlain (ids::band (b.band, "mode"), b.mode);
        setPlain (ids::band (b.band, "freq"), b.freq);
        setPlain (ids::band (b.band, "gain"), b.gain);
        setPlain (ids::band (b.band, "q"), b.q);
    }
    for (const auto& e : pr.extra) setPlain (e.first, e.second);
}

int NeonEqProcessor::getNumPrograms() { return (int) presets().size(); }

void NeonEqProcessor::setCurrentProgram (int index)
{
    currentProgram = juce::jlimit (0, getNumPrograms() - 1, index);
    applyPreset (currentProgram);
}

const juce::String NeonEqProcessor::getProgramName (int index)
{
    const auto& list = presets();
    return (index >= 0 && index < (int) list.size()) ? juce::String (list[(size_t) index].name) : juce::String();
}

void NeonEqProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void NeonEqProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* NeonEqProcessor::createEditor() { return new NeonEqEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NeonEqProcessor(); }
