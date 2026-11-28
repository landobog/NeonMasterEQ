#pragma once

#include <juce_dsp/juce_dsp.h>
#include <vector>
#include "PluginProcessor.h"

// UI-thread FFT analyzer fed from a SampleFifo. Output is in dB relative to a
// full-scale sine (0 dB), smoothed with separate attack / release.
class SpectrumAnalyzer
{
public:
    static constexpr int order = 13;
    static constexpr int fftSize = 1 << order;
    static constexpr int numBins = fftSize / 2;

    SpectrumAnalyzer()
        : fft (order),
          window ((size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false),
          ring ((size_t) fftSize, 0.0f),
          fftData ((size_t) fftSize * 2, 0.0f),
          db ((size_t) numBins, -120.0f)
    {
    }

    void pull (SampleFifo& fifo)
    {
        float tmp[2048];
        int n;
        while ((n = fifo.pull (tmp, 2048)) > 0)
        {
            std::memmove (ring.data(), ring.data() + n, (size_t) (fftSize - n) * sizeof (float));
            std::memcpy (ring.data() + (fftSize - n), tmp, (size_t) n * sizeof (float));
        }
    }

    void compute (float attack = 0.6f, float release = 0.12f)
    {
        std::copy (ring.begin(), ring.end(), fftData.begin());
        std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
        window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data());

        const float norm = 4.0f / (float) fftSize;
        for (int i = 0; i < numBins; ++i)
        {
            const float d = juce::Decibels::gainToDecibels (fftData[(size_t) i] * norm, -120.0f);
            auto& v = db[(size_t) i];
            v += (d - v) * (d > v ? attack : release);
        }
    }

    // Peak dB across the frequency interval [f0, f1] (what one screen pixel covers)
    float dbInRange (double f0, double f1, double sampleRate) const
    {
        const double binHz = sampleRate / (double) fftSize;
        const double b0 = f0 / binHz, b1 = f1 / binHz;
        const int maxBin = numBins - 2;

        if (b1 - b0 < 1.0)
        {
            const double b = juce::jlimit (1.0, (double) maxBin, 0.5 * (b0 + b1));
            const int i = (int) b;
            const float frac = (float) (b - i);
            return db[(size_t) i] + (db[(size_t) i + 1] - db[(size_t) i]) * frac;
        }

        const int lo = juce::jlimit (1, maxBin, (int) std::ceil (b0));
        const int hi = juce::jlimit (lo, maxBin, (int) std::floor (b1));
        float m = -120.0f;
        for (int i = lo; i <= hi; ++i) m = std::max (m, db[(size_t) i]);
        return m;
    }

    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        std::fill (db.begin(), db.end(), -120.0f);
    }

private:
    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    std::vector<float> ring, fftData, db;
};
