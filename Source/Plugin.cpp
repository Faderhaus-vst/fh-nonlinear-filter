#include "PbPlugin.h"
#include "NonlinearFilterDsp.h"
#include "PbDisplays.h"

using namespace juce;

/** FH Nonlinear Filter: Typ, Cutoff, Resonanz, Drive, Mix - ohne Latenz. */
class NonlinearFilterProcessor : public pb::Processor
{
public:
    NonlinearFilterProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::choiceParam ("type", "param.type", { "choice.type.lowpass", "Bandpass", "choice.type.highpass", "Notch" }, 0));
        layout.add (pb::hzParam ("cutoff", "param.cutoff", 20.0f, 20000.0f, 440.0f));
        layout.add (pb::percentParam ("resonance", "param.resonance", 0.0f));
        layout.add (pb::dbParam ("drive", "param.drive", 0.0f, 24.0f, 0.0f));
        layout.add (pb::percentParam ("mix", "param.mix", 1.0f));
        layout.add (pb::choiceParam ("mode", "param.mode", { "Clean", "Soft", "Hard", "choice.mode.asymmetric" }, 1));
        return layout;
    }

    StringArray getEditorParameters() const override { return { "type", "cutoff", "resonance", "drive", "mix", "mode" }; }

    // Handoff §5: Typ als Tastenfeld wie bei FH Filter (2 + 2 mit Kurvensymbolen, Reihenfolge = Optionen)
    pb::ControlStyle getControlStyle (const String& id) const override
    {
        pb::ControlStyle s;
        if (id == "type")
        {
            using C = ds::alu::Curve;
            s.widget = pb::Widget::keypad;
            s.keypadColumns = 2;
            s.keys = { { pb::tr ("key.lp"), C::lowPass }, { pb::tr ("key.bp"), C::bandPass },
                       { pb::tr ("key.hp"), C::highPass }, { pb::tr ("key.notch"), C::notch } };
        }
        return s;
    }
    Point<int> getEditorSize() const override { return { 700, 360 }; }

    // Werks-Presets: je Kategorie von sanft bis extrem. Nur Abweichungen vom Standard
    // (Lowpass, Cutoff 440 Hz, Resonanz 0 %, Drive 0, Mix 100 %, Soft).
    // Typ: 0 Lowpass, 1 Bandpass, 2 Highpass, 3 Notch; Mode: 0 Clean, 1 Soft, 2 Hard, 3 Asymmetric
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Warm", "Sanft angewärmt",              { { "cutoff", 8000 }, { "resonance", 10 }, { "drive", 4 } } },
            { "Warm", "Analog-Tiefpass",              { { "cutoff", 2000 }, { "resonance", 30 }, { "drive", 8 } } },
            { "Warm", "Röhrig",                   { { "cutoff", 3000 }, { "resonance", 20 }, { "drive", 12 }, { "mode", 3 } } },

            { "Bass", "Bass dick",                    { { "cutoff", 250 },  { "resonance", 35 }, { "drive", 10 } } },
            { "Bass", "Bass beißt",                   { { "cutoff", 600 },  { "resonance", 45 }, { "drive", 16 }, { "mode", 2 } } },

            { "Synth", "Bandpass singt",              { { "type", 1 }, { "cutoff", 1200 }, { "resonance", 60 }, { "drive", 8 } } },
            { "Synth", "Hochpass zischt",             { { "type", 2 }, { "cutoff", 900 },  { "resonance", 50 }, { "drive", 10 } } },
            { "Synth", "Kerbe wandert",               { { "type", 3 }, { "cutoff", 1500 }, { "resonance", 40 }, { "drive", 6 } } },

            { "Kreativ", "Kaputter Lautsprecher",     { { "type", 1 }, { "cutoff", 2500 }, { "resonance", 50 }, { "drive", 16 }, { "mode", 2 } } },
            { "Kreativ", "Pfeifen",                   { { "cutoff", 1000 }, { "resonance", 95 }, { "drive", 14 }, { "mix", 70 } } },
        };
    }

    std::unique_ptr<Component> createDisplay() override
    {
        return std::make_unique<pb::ResponseDisplay> (
            [this] { const auto s = settings(); return String (s.type) + "/" + String (s.cutoffHz) + "/" + String (s.resonance) + "/"
                                                       + String (s.driveDb) + "/" + String (s.mix) + "/" + String (displayRate()); },
            [this] (double hz) { return NonlinearFilterDsp::responseDb (settings(), hz, displayRate()); },
            -48.0f, 24.0f, 12.0f,
            [this] { return params.getParameter ("type")->getCurrentValueAsText() + String::fromUTF8 (" · ") + params.getParameter ("mode")->getCurrentValueAsText(); },   // Statuszeile (7a)
            [this] { return std::vector<double> { param ("cutoff") }; });   // Griff an der Grenzfrequenz
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override { dsp.process (buffer, settings()); }

private:
    NonlinearFilterDsp::Settings settings() const
    {
        NonlinearFilterDsp::Settings s;
        s.type = roundToInt (param ("type"));
        s.cutoffHz = param ("cutoff");
        s.resonance = param ("resonance");
        s.driveDb = param ("drive");
        s.mix = param ("mix");
        s.mode = roundToInt (param ("mode"));
        return s;
    }

    double displayRate() const { return jmax (44100.0, getProcessingSampleRate()); }

    NonlinearFilterDsp dsp;
};

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NonlinearFilterProcessor(); }
