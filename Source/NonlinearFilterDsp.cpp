#include "NonlinearFilterDsp.h"
#include <complex>

namespace
{

    /** Ausgangsmischung je Typ aus (Eingang, Bandpass, Tiefpass) - wie beim linearen SVF. */
    void mixFor (int type, double k, double& m0, double& m1, double& m2)
    {
        m0 = m1 = m2 = 0.0;
        switch (type)
        {
            case NonlinearFilterDsp::bandpass: m1 = k; break;                          // Spitze 0 dB
            case NonlinearFilterDsp::highpass: m0 = 1.0; m1 = -k; m2 = -1.0; break;
            case NonlinearFilterDsp::notch:    m0 = 1.0; m1 = -k; break;
            default:                           m2 = 1.0; break;
        }
    }

    double gFor (double hz, double sr)
    {
        return std::tan (juce::MathConstants<double>::pi * juce::jlimit (20.0, 0.45 * sr, hz) / sr);
    }
}

double NonlinearFilterDsp::shape (int m, double x, double h) noexcept
{
    switch (m)
    {
        case clean: return x;
        case hard:  { const double v = x / h, v2 = v * v; return h * v / std::sqrt (std::sqrt (1.0 + v2 * v2)); }
        case asymmetric: { const double hh = x >= 0.0 ? h : 0.5 * h; return hh * std::tanh (x / hh); }
        default:    return h * std::tanh (x / h);
    }
}

void NonlinearFilterDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    cutoff.reset (sr, 0.02);
    drive.reset (sr, 0.02);
    resonance.reset (sr, 0.02);
    mix.reset (sr, 0.02);
    for (auto& w : weights)
        w.reset (sr, 0.03);
    weights[lowpass].setCurrentAndTargetValue (1.0f);
    for (auto& w : modeWeights)
        w.reset (sr, 0.03);
    modeWeights[soft].setCurrentAndTargetValue (1.0f);
    dcCoeff = std::exp (-juce::MathConstants<double>::twoPi * 2.0 / sr);
    reset();
}

void NonlinearFilterDsp::reset()
{
    cutoff.setCurrentAndTargetValue (cutoff.getTargetValue());
    drive.setCurrentAndTargetValue (drive.getTargetValue());
    resonance.setCurrentAndTargetValue (resonance.getTargetValue());
    mix.setCurrentAndTargetValue (mix.getTargetValue());
    for (auto& w : weights)
        w.setCurrentAndTargetValue (w.getTargetValue());
    for (auto& w : modeWeights)
        w.setCurrentAndTargetValue (w.getTargetValue());
    for (int ch = 0; ch < 2; ++ch)
        ic1[ch] = ic2[ch] = dcIn[ch] = dcOut[ch] = 0.0;
    updateCoefficients();
    fresh = true;
}

void NonlinearFilterDsp::updateCoefficients()
{
    const double q = qFor (resonance.getCurrentValue());
    g = gFor (cutoff.getCurrentValue(), sampleRate);
    k = 1.0 / q;
    a1 = 1.0 / (1.0 + g * (g + k));
    a2 = g * a1;
    // Resonanzpfad sättigt ab 2 sqrt(Q): hohe Resonanz wird bei lauten Signalen gezähmt, bleibt aber hörbar
    bpHeadroom = inputHeadroom * std::sqrt (juce::jmax (1.0, q));
}

void NonlinearFilterDsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    cutoff.setTargetValue (juce::jlimit (20.0f, 20000.0f, s.cutoffHz));
    resonance.setTargetValue (juce::jlimit (0.0f, 1.0f, s.resonance));
    drive.setTargetValue (juce::Decibels::decibelsToGain (juce::jlimit (0.0f, 24.0f, s.driveDb)));
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, s.mix));
    const int type = juce::jlimit (0, numTypes - 1, s.type);
    for (int t = 0; t < numTypes; ++t)
        weights[t].setTargetValue (t == type ? 1.0f : 0.0f);
    const int mode = juce::jlimit (0, numModes - 1, s.mode);
    for (int m = 0; m < numModes; ++m)
        modeWeights[m].setTargetValue (m == mode ? 1.0f : 0.0f);

    if (fresh)   // nach prepare/reset: erste Einstellungen direkt übernehmen, nicht hingleiten
    {
        fresh = false;
        cutoff.setCurrentAndTargetValue (cutoff.getTargetValue());
        drive.setCurrentAndTargetValue (drive.getTargetValue());
        resonance.setCurrentAndTargetValue (resonance.getTargetValue());
        mix.setCurrentAndTargetValue (mix.getTargetValue());
        for (auto& w : weights)
            w.setCurrentAndTargetValue (w.getTargetValue());
        for (auto& w : modeWeights)
            w.setCurrentAndTargetValue (w.getTargetValue());
        updateCoefficients();
    }

    const int n = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());

    for (int i = 0; i < n; ++i)
    {
        if (cutoff.isSmoothing() || resonance.isSmoothing())
        {
            cutoff.getNextValue();
            resonance.getNextValue();
            updateCoefficients();
        }

        const double dg = drive.getNextValue();
        const double outGain = std::pow (dg, outputExponent);
        const float wet = mix.getNextValue();

        double m0 = 0.0, m1 = 0.0, m2 = 0.0;
        for (int t = 0; t < numTypes; ++t)
        {
            const double w = weights[t].getNextValue();
            if (w <= 0.0)
                continue;
            double t0, t1, t2;
            mixFor (t, k, t0, t1, t2);
            m0 += w * t0;
            m1 += w * t1;
            m2 += w * t2;
        }

        double mw[numModes];
        for (int m = 0; m < numModes; ++m)
            mw[m] = modeWeights[m].getNextValue();
        const auto sat = [&mw] (double v, double h)
        {
            double y = 0.0;
            for (int m = 0; m < numModes; ++m)
                if (mw[m] > 0.0)
                    y += mw[m] * shape (m, v, h);
            return y;
        };

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* x = buffer.getWritePointer (ch);
            const float dry = x[i];

            const double u = sat (dg * dry, inputHeadroom);
            const double v3 = u - ic2[ch];
            const double v1 = sat (a1 * ic1[ch] + a2 * v3, bpHeadroom);
            const double v2 = ic2[ch] + g * v1;
            ic1[ch] = 2.0 * v1 - ic1[ch];
            ic2[ch] = 2.0 * v2 - ic2[ch];
            if (std::abs (ic1[ch]) < 1.0e-25) ic1[ch] = 0.0;
            if (std::abs (ic2[ch]) < 1.0e-25) ic2[ch] = 0.0;

            double y = (m0 * u + m1 * v1 + m2 * v2) * outGain;

            // Gleichanteil-Filter läuft immer mit, wirkt aber nur im Anteil der asymmetrischen Kennlinie
            const double blocked = y - dcIn[ch] + dcCoeff * dcOut[ch];
            dcIn[ch] = y;
            dcOut[ch] = std::abs (blocked) < 1.0e-25 ? 0.0 : blocked;
            y += mw[asymmetric] * (blocked - y);

            x[i] = dry + wet * ((float) y - dry);
        }
    }
}

double NonlinearFilterDsp::responseDb (const Settings& s, double hz, double sr)
{
    const double gg = gFor (juce::jlimit (20.0f, 20000.0f, s.cutoffHz), sr);
    const double kk = 1.0 / qFor (s.resonance);
    double m0, m1, m2;
    mixFor (juce::jlimit (0, numTypes - 1, s.type), kk, m0, m1, m2);

    const std::complex<double> sv (0.0, std::tan (juce::MathConstants<double>::pi * juce::jmin (hz, 0.4999 * sr) / sr) / gg);
    const auto d = sv * sv + kk * sv + 1.0;
    const double dg = juce::Decibels::decibelsToGain ((double) juce::jlimit (0.0f, 24.0f, s.driveDb));
    const auto filter = (m0 + m1 * (sv / d) + m2 * (1.0 / d)) * dg * std::pow (dg, outputExponent);
    const double wet = juce::jlimit (0.0, 1.0, (double) s.mix);
    const auto h = (1.0 - wet) + wet * filter;
    return 20.0 * std::log10 (std::max (1.0e-9, std::abs (h)));
}
