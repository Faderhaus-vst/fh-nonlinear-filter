// FH Nonlinear Filter: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter und Auswahl (Bandpass, Notch, Clean, Soft, Hard in beiden Sprachen gleich)
        { "param.type",      "Type",      "Typ" },
        { "param.cutoff",    "Cutoff",    "Cutoff" },
        { "param.resonance", "Resonance", "Resonanz" },
        { "param.drive",     "Drive",     "Drive" },
        { "param.mix",       "Mix",       "Mix" },
        { "param.mode",      "Mode",      "Modus" },
        { "choice.type.lowpass",    "Lowpass",    "Tiefpass" },
        { "choice.type.highpass",   "Highpass",   "Hochpass" },
        { "choice.mode.asymmetric", "Asymmetric", "Asymmetrisch" },

        // Kürzel im Tastenfeld Typ
        { "key.lp",    "LP", "TP" },
        { "key.hp",    "HP", "HP" },
        { "key.bp",    "BP", "BP" },
        { "key.notch", "NT", "BS" },

        // Werks-Presets (Kategorie Kreativ aus dem Kit)
        { "Sanft angewärmt",       "Gently Warmed",     "Sanft angewärmt" },
        { "Analog-Tiefpass",       "Analog Low-Pass",   "Analog-Tiefpass" },
        { "Röhrig",                "Tube-Like",         "Röhrig" },
        { "Bass dick",             "Fat Bass",          "Bass dick" },
        { "Bass beißt",            "Biting Bass",       "Bass beißt" },
        { "Bandpass singt",        "Singing Bandpass",  "Bandpass singt" },
        { "Hochpass zischt",       "Hissing High-Pass", "Hochpass zischt" },
        { "Kerbe wandert",         "Wandering Notch",   "Kerbe wandert" },
        { "Kaputter Lautsprecher", "Broken Speaker",    "Kaputter Lautsprecher" },
        { "Pfeifen",               "Whistling",         "Pfeifen" },
    };
    return table;
}
