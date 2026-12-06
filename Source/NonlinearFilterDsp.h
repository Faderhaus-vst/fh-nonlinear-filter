#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

/** DSP von FH Nonlinear Filter: Zustandsvariablenfilter 12 dB/Okt (TPT, ohne Latenz) mit Sättigung im Filter.
    Zwei Sättigungsstufen: am Eingang (Drive) und im Resonanzpfad (Bandpass-Zustand) - laute Signale drücken die
    Resonanz weich zusammen, statt zu pfeifen; das Filter kann sich dadurch nie aufschaukeln.
    Bei kleinen Pegeln ist es ein exaktes lineares SVF (Anzeige zeigt diesen Frequenzgang).
    Mode wählt die Kennlinie: Clean (linear), Soft (tanh), Hard (fast harte Kante), Asymmetric (oben weich,
    unten früher - gerade Obertöne; Gleichanteil wird entfernt). Umschalten wird überblendet.
    Typwechsel: die Ausgangsmischung wird überblendet, der Filterkern bleibt derselbe - kein Knacksen. */
class NonlinearFilterDsp
{
public:
    enum Type { lowpass, bandpass, highpass, notch, numTypes };
    enum Mode { clean, soft, hard, asymmetric, numModes };   // Kennlinie beider Sättigungsstufen

    struct Settings
    {
        int type = lowpass;
        float cutoffHz = 440.0f;    // 20..20000
        float resonance = 0.0f;     // 0..1 (Q 0,71 .. 25)
        float driveDb = 0.0f;       // 0..24
        float mix = 1.0f;           // 0..1
        int mode = soft;
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    void process (juce::AudioBuffer<float>&, const Settings&);

    /** Exakter Kleinsignal-Frequenzgang in dB (inkl. Drive-Pegel und Mix) - für Anzeige und Test. */
    static double responseDb (const Settings&, double hz, double sampleRate);

    static double qFor (double resonance) { return 0.7071 * std::pow (35.0, juce::jlimit (0.0, 1.0, resonance)); }

    /** Ausgang * drive^-0,75: Kleinsignal +6 dB bei 24 dB Drive, laute Signale bleiben etwa gleich laut. */
    static constexpr double outputExponent = -0.75;

    /** Eingangssättigung: Grenze 2 - bei normalen Pegeln ohne Drive praktisch linear (-18 dBFS: Klirr unter -60 dB). */
    static constexpr double inputHeadroom = 2.0;

private:
    double sampleRate = 44100.0;
    double g = 0.1, k = 1.0, a1 = 1.0, a2 = 0.0, bpHeadroom = 1.0;
    double ic1[2] {}, ic2[2] {};
    bool fresh = true;

    void updateCoefficients();

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoff { 1000.0f }, drive { 2.0f };
    juce::SmoothedValue<float> resonance { 0.3f }, mix { 1.0f };
    juce::SmoothedValue<float> weights[numTypes];   // Anteil je Typ (überblendet beim Umschalten)
    juce::SmoothedValue<float> modeWeights[numModes];   // Anteil je Kennlinie (überblendet)
    double dcIn[2] {}, dcOut[2] {}, dcCoeff = 0.9997;   // Gleichanteil-Filter (2 Hz) für die asymmetrische Kennlinie

public:
    /** Kennlinie m mit Aussteuerungsgrenze h (alle verhalten sich bei kleinen Pegeln wie y = x). */
    static double shape (int m, double x, double h) noexcept;
};
