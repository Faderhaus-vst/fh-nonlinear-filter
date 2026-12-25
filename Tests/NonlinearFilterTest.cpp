// Messprogramm für FH Nonlinear Filter - läuft im Release-CI, Release nur wenn alles grün ist.
#include "NonlinearFilterDsp.h"
#include "PbTest.h"

using namespace pbtest;

namespace
{
    constexpr double sr = 48000.0;
    const char* names[] = { "Lowpass", "Bandpass", "Highpass", "Notch" };

    NonlinearFilterDsp::Settings make (int type, float hz, float res, float driveDb = 0.0f, float mix = 1.0f)
    {
        NonlinearFilterDsp::Settings s;
        s.type = type;
        s.cutoffHz = hz;
        s.resonance = res;
        s.driveDb = driveDb;
        s.mix = mix;
        return s;
    }

    NonlinearFilterDsp preparedWith (const NonlinearFilterDsp::Settings& s)
    {
        NonlinearFilterDsp dsp;
        dsp.prepare (sr, 512, 2);
        auto prime = silence (0.1, sr);
        dsp.process (prime, s);
        dsp.reset();
        return dsp;
    }

    /** Pegelverhältnis (dB) eines eingeschwungenen Sinus. hz ganzzahlig. */
    float measureDb (const NonlinearFilterDsp::Settings& s, double hz, float amplitude = 0.001f)
    {
        auto dsp = preparedWith (s);
        auto x = sine (hz, 1.5, sr, amplitude);
        dsp.process (x, s);
        return toDb (magnitudeAt (x, hz, sr, 0, 24000, 48000) / amplitude);
    }
}

int main()
{
    Report r ("FH Nonlinear Filter");

    // Kleinsignal = lineares SVF: Grenzfrequenz, Steilheit, Bandpass-Spitze, Kerbe
    {
        const auto lp = measureDb (make (NonlinearFilterDsp::lowpass, 1000.0f, 0.0f), 1000.0);
        const auto lpPass = measureDb (make (NonlinearFilterDsp::lowpass, 1000.0f, 0.0f), 50.0);
        const auto lpStop = measureDb (make (NonlinearFilterDsp::lowpass, 1000.0f, 0.0f), 8000.0);
        r.check (near (lp, -3.01f, 0.1f) && near (lpPass, 0.0f, 0.05f) && near (lpStop, -37.8f, 0.5f),   // Butterworth, bilinear verzerrt: (tan(pi 8k/48k) / tan(pi 1k/48k))^4
                 "Lowpass 1 kHz, Resonanz 0: -3 dB bei 1 kHz (" + fmt (lp) + "), 50 Hz " + fmt (lpPass) + " dB, 8 kHz " + fmt (lpStop, 1) + " dB (12 dB/Okt)");
        const auto hp = measureDb (make (NonlinearFilterDsp::highpass, 1000.0f, 0.0f), 1000.0);
        const auto hpPass = measureDb (make (NonlinearFilterDsp::highpass, 1000.0f, 0.0f), 16000.0);
        r.check (near (hp, -3.01f, 0.1f) && near (hpPass, 0.0f, 0.1f), "Highpass 1 kHz: " + fmt (hp) + " dB bei 1 kHz, 16 kHz " + fmt (hpPass) + " dB");
        const auto bp = measureDb (make (NonlinearFilterDsp::bandpass, 2000.0f, 0.5f), 2000.0);
        r.check (near (bp, 0.0f, 0.05f), "Bandpass: Mitte " + fmt (bp) + " dB (soll 0)");
        const auto nt = measureDb (make (NonlinearFilterDsp::notch, 2000.0f, 0.5f), 2000.0);
        r.check (nt < -50.0f, "Notch: Mitte " + fmt (nt, 1) + " dB (soll < -50)");
        const auto res = measureDb (make (NonlinearFilterDsp::lowpass, 1000.0f, 1.0f), 1000.0);
        const float q = (float) NonlinearFilterDsp::qFor (1.0);
        r.check (near (res, toDb (q), 0.3f), "Resonanz 100 %, kleiner Pegel: +" + fmt (res, 1) + " dB bei Cutoff (Q " + fmt (q, 1) + ")");
    }

    // Anzeige = Messung (Kleinsignal, mit Drive-Pegel und Mix)
    {
        float worst = 0.0f;
        for (int type = 0; type < NonlinearFilterDsp::numTypes; ++type)
            for (auto s : { make (type, 400.0f, 0.3f, 0.0f), make (type, 2500.0f, 0.7f, 12.0f, 0.6f) })
                for (double hz : { 80.0, 400.0, 1000.0, 2500.0, 7000.0 })
                {
                    const auto m = measureDb (s, hz);
                    if (m > -60.0f)
                        worst = juce::jmax (worst, std::abs (m - (float) NonlinearFilterDsp::responseDb (s, hz, sr)));
                }
        r.check (worst < 0.1f, "Anzeige zeigt den echten Kleinsignal-Frequenzgang (größte Abweichung " + fmt (worst, 3) + " dB)");
    }

    // Standardwerte wie die Referenz (Lowpass 440 Hz, Q 0,71, Drive 0 dB): 1 kHz bei -18 dBFS etwa -14 dB, sauber
    {
        const NonlinearFilterDsp::Settings s;
        const float level = juce::Decibels::decibelsToGain (-18.0f);
        const auto tone = measureDb (s, 1000.0, level);
        auto dsp = preparedWith (s);
        auto x = sine (200.0, 1.0, sr, level);
        dsp.process (x, s);
        const auto h3 = toDb (magnitudeAt (x, 600.0, sr, 0, 24000, 24000) / magnitudeAt (x, 200.0, sr, 0, 24000, 24000));
        r.check (near (tone, -14.3f, 1.0f) && h3 < -60.0f, "Standardwerte, -18 dBFS: 1 kHz " + fmt (tone, 1) + " dB (Referenz -14,4), Klirr 3. Oberton bei 200 Hz " + fmt (h3, 1) + " dB");
    }

    // Mode: bei kleinen Pegeln alle gleich; laut: Clean bleibt sauber, Hard kantiger als Soft, Asymmetric gerade Obertöne
    {
        float worst = 0.0f;
        for (int m = 0; m < NonlinearFilterDsp::numModes; ++m)
        {
            auto s = make (NonlinearFilterDsp::lowpass, 1000.0f, 0.5f);
            s.mode = m;
            for (double hz : { 300.0, 1000.0, 3000.0 })
                worst = juce::jmax (worst, std::abs (measureDb (s, hz) - (float) NonlinearFilterDsp::responseDb (s, hz, sr)));
        }
        r.check (worst < 0.1f, "Mode: alle vier Kennlinien bei kleinem Pegel = Anzeige (größte Abweichung " + fmt (worst, 3) + " dB)");

        float h2[NonlinearFilterDsp::numModes], h3[NonlinearFilterDsp::numModes];
        for (int m = 0; m < NonlinearFilterDsp::numModes; ++m)
        {
            auto s = make (NonlinearFilterDsp::lowpass, 18000.0f, 0.0f, 18.0f);
            s.mode = m;
            auto dsp = preparedWith (s);
            auto x = sine (200.0, 1.0, sr, 0.5f);
            dsp.process (x, s);
            const auto f = magnitudeAt (x, 200.0, sr, 0, 24000, 24000);
            h2[m] = toDb (magnitudeAt (x, 400.0, sr, 0, 24000, 24000) / f);
            h3[m] = toDb (magnitudeAt (x, 600.0, sr, 0, 24000, 24000) / f);
        }
        using M = NonlinearFilterDsp;
        r.check (h3[M::clean] < -90.0f && h3[M::soft] > -30.0f && h3[M::hard] > h3[M::soft] && h2[M::asymmetric] > -30.0f && h2[M::soft] < -80.0f,
                 "Drive 18 dB, 3. Oberton: Clean " + fmt (h3[M::clean], 1) + " / Soft " + fmt (h3[M::soft], 1) + " / Hard " + fmt (h3[M::hard], 1)
                     + " dB; 2. Oberton: Soft " + fmt (h2[M::soft], 1) + " / Asymmetric " + fmt (h2[M::asymmetric], 1) + " dB");

        // Asymmetric: kein Gleichanteil im Ausgang
        auto s = make (NonlinearFilterDsp::lowpass, 2000.0f, 0.3f, 24.0f);
        s.mode = M::asymmetric;
        auto dsp = preparedWith (s);
        auto x = sine (100.0, 3.0, sr, 0.5f);
        dsp.process (x, s);
        double dc = 0.0;
        for (int i = 96000; i < 144000; ++i)
            dc += x.getSample (0, i);
        dc /= 48000.0;
        r.check (std::abs (dc) < 0.002, "Asymmetric, Drive 24 dB: Gleichanteil " + fmt ((float) dc, 4) + " (entfernt)");
    }

    // Nichtlinear: laute Signale drücken die Resonanz zusammen
    {
        const auto s = make (NonlinearFilterDsp::lowpass, 1000.0f, 0.9f, 12.0f);
        const auto quiet = measureDb (s, 1000.0, 0.001f), loud = measureDb (s, 1000.0, 0.5f);
        r.check (loud < quiet - 12.0f, "Resonanz 90 %, Drive 12 dB: Überhöhung leise " + fmt (quiet, 1) + " dB, laut " + fmt (loud, 1) + " dB (gezähmt)");

        auto dsp = preparedWith (s);
        auto x = sine (200.0, 1.0, sr, 0.5f);
        dsp.process (x, s);
        const auto h3 = toDb (magnitudeAt (x, 600.0, sr, 0, 24000, 24000) / magnitudeAt (x, 200.0, sr, 0, 24000, 24000));
        auto clean = sine (200.0, 1.0, sr, 0.001f);
        auto dsp2 = preparedWith (make (NonlinearFilterDsp::lowpass, 1000.0f, 0.9f, 0.0f));
        dsp2.process (clean, make (NonlinearFilterDsp::lowpass, 1000.0f, 0.9f, 0.0f));
        const auto h3Clean = toDb (magnitudeAt (clean, 600.0, sr, 0, 24000, 24000) / magnitudeAt (clean, 200.0, sr, 0, 24000, 24000));
        r.check (h3 > -30.0f && h3Clean < -80.0f, "3. Oberton: Drive 12 dB laut " + fmt (h3, 1) + " dB, ohne Drive leise " + fmt (h3Clean, 1) + " dB");
    }

    // Stabil: alle Typen, Resonanz 100 %, Drive 24 dB, Cutoff tief und hoch, lautes Rauschen und +20-dB-Sinus
    for (int type = 0; type < NonlinearFilterDsp::numTypes; ++type)
    {
        float worst = 0.0f;
        bool finite = true;
        for (int mode : { 1, 2, 3 }) for (float fc : { 20.0f, 1000.0f, 20000.0f })
        {
            auto s = make (type, fc, 1.0f, 24.0f);
            s.mode = mode;
            auto dsp = preparedWith (s);
            auto x = noise (1.0, sr, 1.0f);
            dsp.process (x, s);
            auto y = sine (fc < 100.0f ? 20.0 : (fc > 10000.0f ? 18000.0 : 1000.0), 1.0, sr, 10.0f);
            dsp.process (y, s);
            finite = finite && allFinite (x) && allFinite (y);
            worst = juce::jmax (worst, peak (x), peak (y));
        }
        r.check (finite && worst < 4.0f, juce::String (names[type]) + ": Soft/Hard/Asymmetric, Resonanz 100 %, Drive 24 dB, Rauschen / +20-dB-Sinus - Spitze " + fmt (worst, 2) + " (begrenzt)");
    }

    // Impuls bei Resonanz 100 % klingt aus
    {
        const auto s = make (NonlinearFilterDsp::lowpass, 1000.0f, 1.0f);
        auto dsp = preparedWith (s);
        auto x = impulse ((int) (2.0 * sr), 0);
        dsp.process (x, s);
        r.check (peakDb (x, (int) (1.5 * sr)) < -100.0f, "Resonanz 100 %: Impuls nach 1,5 s bei " + fmt (peakDb (x, (int) (1.5 * sr)), 1) + " dB");
    }

    // Mix 0 = unverändert, Latenz 0
    {
        const auto s = make (NonlinearFilterDsp::bandpass, 700.0f, 0.8f, 24.0f, 0.0f);
        auto dsp = preparedWith (s);
        auto x = noise (0.5, sr, 0.5f);
        auto ref = x;
        dsp.process (x, s);
        float diff = 0.0f;
        for (int i = 0; i < x.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (x.getSample (0, i) - ref.getSample (0, i)));
        r.check (diff < 1.0e-6f, "Mix 0 %: Signal unverändert");

        const auto s2 = make (NonlinearFilterDsp::lowpass, 15000.0f, 0.0f);
        auto dsp2 = preparedWith (s2);
        auto imp = impulse (2048, 200);
        dsp2.process (imp, s2);
        r.check (peak (imp, 0, 200) == 0.0f && std::abs (imp.getSample (0, 200)) > 0.05f, "Latenz 0: Antwort beginnt im Impuls-Sample");
    }

    // Typ, Cutoff, Resonanz, Drive, Mix umschalten: kein Sprung
    {
        NonlinearFilterDsp dsp;
        dsp.prepare (sr, 512, 2);
        auto x = sine (110.0, 4.0, sr, 0.25f);
        for (int start = 0, block = 0; start < x.getNumSamples(); start += 256, ++block)
        {
            NonlinearFilterDsp::Settings s;
            s.type = (block / 11) % NonlinearFilterDsp::numTypes;
            s.cutoffHz = (block / 10) % 2 == 0 ? 200.0f : 2000.0f;
            s.resonance = (block / 13) % 2 == 0 ? 0.1f : 0.7f;
            s.driveDb = (block / 7) % 2 == 0 ? 0.0f : 18.0f;
            s.mix = (block / 9) % 2 == 0 ? 1.0f : 0.4f;
            s.mode = (block / 6) % NonlinearFilterDsp::numModes;
            juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), 2, start, juce::jmin (256, x.getNumSamples() - start));
            dsp.process (view, s);
        }
        r.check (maxStep (x) < 0.08f && allFinite (x), "Typ/Cutoff/Resonanz/Drive/Mix umschalten ohne Sprung (größter Schritt " + fmt (maxStep (x), 4) + ")");
    }

    // Mono, 96 kHz, Stille
    {
        NonlinearFilterDsp mono;
        mono.prepare (96000.0, 512, 1);
        auto m = sine (100.0, 1.0, 96000.0, 0.001f, 1);
        mono.process (m, make (NonlinearFilterDsp::lowpass, 2000.0f, 0.3f));
        const auto db = toDb (magnitudeAt (m, 100.0, 96000.0, 0, 48000, 48000) / 0.001f);
        r.check (near (db, 0.0f, 0.1f), "Mono, 96 kHz: Durchlass 100 Hz " + fmt (db) + " dB");

        const auto s = make (NonlinearFilterDsp::lowpass, 1000.0f, 1.0f, 24.0f);
        auto dsp = preparedWith (s);
        auto quiet = silence (0.5, sr);
        dsp.process (quiet, s);
        r.check (peak (quiet) == 0.0f, "Stille bleibt still");
    }

    return r.finish();
}
