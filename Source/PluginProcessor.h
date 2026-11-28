#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <vector>
#include "Dsp.h"

namespace ids
{
inline const juce::String hpOn = "hp_on", hpFreq = "hp_freq", hpSlope = "hp_slope";
inline const juce::String lpOn = "lp_on", lpFreq = "lp_freq", lpSlope = "lp_slope";
inline const juce::String inGain = "in_gain", outGain = "out_gain", bypass = "bypass";

// master-bus tools
inline const juce::String bmOn = "bm_on", bmFreq = "bm_freq", width = "width";
inline const juce::String satOn = "sat_on", satDrive = "sat_drive", satWarm = "sat_warm", satMix = "sat_mix";
inline const juce::String clipOn = "clip_on", clipCeil = "clip_ceil";

inline juce::String band (int b, const char* name)
{
    return "b" + juce::String (b + 1) + "_" + name;
}
} // namespace ids

// Lock-free single-producer / single-consumer sample queue (audio thread -> UI thread)
class SampleFifo
{
public:
    static constexpr int capacity = 32768;

    SampleFifo() : buffer ((size_t) capacity, 0.0f) {}

    void push (const float* src, int n) noexcept
    {
        const auto w = fifo.write (n);
        if (w.blockSize1 > 0) std::copy (src, src + w.blockSize1, buffer.data() + w.startIndex1);
        if (w.blockSize2 > 0) std::copy (src + w.blockSize1, src + w.blockSize1 + w.blockSize2,
                                         buffer.data() + w.startIndex2);
    }

    int pull (float* dst, int maxN) noexcept
    {
        const auto r = fifo.read (juce::jmin (maxN, fifo.getNumReady()));
        if (r.blockSize1 > 0) std::copy (buffer.data() + r.startIndex1,
                                         buffer.data() + r.startIndex1 + r.blockSize1, dst);
        if (r.blockSize2 > 0) std::copy (buffer.data() + r.startIndex2,
                                         buffer.data() + r.startIndex2 + r.blockSize2, dst + r.blockSize1);
        return r.blockSize1 + r.blockSize2;
    }

private:
    juce::AbstractFifo fifo { capacity };
    std::vector<float> buffer;
};

class NeonEqProcessor : public juce::AudioProcessor
{
public:
    NeonEqProcessor();
    ~NeonEqProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Neon Master EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Shared with the editor
    juce::AudioProcessorValueTreeState apvts;
    SampleFifo preFifo, postFifo;
    std::atomic<float> inPeak[2] { { 0.0f }, { 0.0f } };
    std::atomic<float> outPeak[2] { { 0.0f }, { 0.0f } };
    std::atomic<double> currentSampleRate { 44100.0 };
    std::atomic<float> dynOffset[neon::kNumBands] {};   // live dynamic-EQ gain offset per band (dB), for the UI
    std::atomic<float> clipOver { 0.0f };               // peak overshoot ratio seen by the clipper since last read

private:
    using Smooth = juce::SmoothedValue<double>;
    using SmoothMul = juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative>;

    struct BandState
    {
        std::atomic<float> *pOn = nullptr, *pFreq = nullptr, *pGain = nullptr,
                           *pQ = nullptr, *pType = nullptr, *pMode = nullptr,
                           *pDynR = nullptr, *pDynT = nullptr, *pDynA = nullptr, *pDynL = nullptr;
        std::array<neon::Biquad, 2> f {};
        neon::Biquad det;                                   // dynamic-EQ detector (band-pass at band freq)
        double env = 0.0, dynOff = 0.0, dynApplied = 0.0, attC = 0.0, relC = 0.0;
        bool dynActive = false, detReady = false;
        SmoothMul freq, q;
        Smooth gain, mix;
        int type = 0, mode = 0;
        bool dirty = true, processing = false, wasProcessing = false;
    };

    struct CutState
    {
        bool high = false;
        std::atomic<float> *pOn = nullptr, *pFreq = nullptr, *pSlope = nullptr;
        std::array<std::array<neon::Biquad, neon::kMaxCutStages>, 2> f {};
        SmoothMul freq;
        Smooth mix;
        int stages = 0, order = 2;
        bool processing = false, wasProcessing = false;
    };

    // master-bus tools: bass mono, width, saturation, clipper
    struct SatCh { double u1 = 0.0, dcx = 0.0, dcy = 0.0; };
    std::atomic<float> *pBmOn = nullptr, *pBmFreq = nullptr, *pWidth = nullptr, *pSatOn = nullptr,
                       *pSatDrive = nullptr, *pSatWarm = nullptr, *pSatMix = nullptr,
                       *pClipOn = nullptr, *pClipCeil = nullptr;
    std::array<neon::Biquad, 2> bmF {};
    std::array<SatCh, 2> sat {};
    std::array<neon::AdaaClip, 2> clip {};
    SmoothMul bmFreq;
    Smooth bmMix, widthSm, satDriveSm, satWarmSm, satMixSm, clipCeilSm, clipMixSm;
    int bmStages = 0;
    bool bmProcessing = false, bmWas = false, satProcessing = false, clipProcessing = false;
    double dcR = 0.9996;

    void updateFx (int len);
    double satWet (SatCh&, double x, double drive, double warm) const;
    static double clipResidual (neon::AdaaClip&, double x, double ceiling);

    void refreshTargets (bool snap);
    void updateBand (BandState&, int len, int index);
    void updateCut (CutState&, int len);
    static void runCut (CutState&, double& l, double& r);
    static void runBandLR (BandState&, double& l, double& r);
    static void runBandMS (BandState&, double& m, double& s);
    void applyPreset (int index);
    void setPlain (const juce::String& id, double value);

    std::array<BandState, neon::kNumBands> bands;
    CutState hp, lp;
    juce::SmoothedValue<double> inGainSm, outGainSm, wetSm;
    std::atomic<float> *pInGain = nullptr, *pOutGain = nullptr, *pBypass = nullptr;
    double fs = 44100.0;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NeonEqProcessor)
};
