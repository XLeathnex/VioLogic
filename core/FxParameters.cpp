#include "EffectRack.h"
#include <algorithm>
#include <cmath>

namespace vm::fx
{
namespace
{
    // Units here are display units. Only FxSlot::mix uses a 0..1 fraction.
    struct Definition
    {
        const char* title;
        const char* midi;
        float mix;
        int count;
        FxParam controls[7];
    };
    constexpr Definition definitions[] {
        { "Leer", "Kein Effekt ausgewählt.", 1, 0, {} },
        { "Verzerrung", "Mix sendet CC 20. Am Zielgerät der Verzerrung zuweisen.", .55f, 4, {
            { "Drive", "dB", 0, 40, .5f, 14, "Wie stark der Bogen die Sättigung anregt." },
            { "Höhen", "Hz", 800, 14000, 50, 5200, "Die Höhen nach der Sättigung begrenzen. Tiefere Werte mildern scharfe E-Saiten." },
            { "Hochpass", "Hz", 25, 400, 5, 65, "Trittschall vor der Verzerrung ausblenden. Bei tiefen Saiten niedrig einstellen." },
            { "Ausgang", "dB", -36, 6, .5f, -10, "Den verzerrten Klang an den natürlichen Geigenpegel angleichen." }
        } },
        { "Fuzz", "Mix sendet CC 21. Am Zielgerät dem Fuzz zuweisen.", .45f, 4, {
            { "Drive", "dB", 0, 48, .5f, 24, "Mehr Verstärkung verdichtet den gestrichenen Ton bis zur harten Begrenzung." },
            { "Höhen", "Hz", 600, 12000, 50, 3700, "Sägende Obertöne des Fuzz abdunkeln." },
            { "Asymmetrie", "%", 0, 90, 1, 28, "Fügt dem Ton gerade Obertöne hinzu." },
            { "Ausgang", "dB", -36, 6, .5f, -15, "Lautstärke des Fuzz-Anteils." }
        } },
        { "Phaser", "Mix sendet CC 95 für die Phaser-Tiefe am Zielgerät.", .48f, 4, {
            { "Tempo", "Hz", .03f, 6, .01f, .32f, "Geschwindigkeit der wandernden Klangfärbung." },
            { "Tiefe", "%", 0, 100, 1, 62, "Bestimmt, wie weit die Kerben durch die Obertöne wandern." },
            { "Mitte", "Hz", 120, 4000, 10, 850, "Zentrum des Frequenzbereichs. Höher betont den Bogenstrich." },
            { "Resonanz", "%", 0, 85, 1, 28, "Betont die Bewegung durch Rückkopplung." }
        } },
        { "Flanger", "Mix sendet CC 22. Am Zielgerät dem Flanger zuweisen.", .36f, 4, {
            { "Tempo", "Hz", .03f, 5, .01f, .23f, "Geschwindigkeit des Kammfilters." },
            { "Tiefe", "ms", 0, 8, .05f, 2.4f, "Hub der Verzögerung. Kleine Werte lassen das Vibrato deutlicher." },
            { "Versatz", "ms", .1f, 8, .05f, .9f, "Kürzeste Verzögerung zwischen Geige und Kopie." },
            { "Feedback", "%", -85, 85, 1, 30, "Ein negativer Wert kehrt die Phase der Rückkopplung um." }
        } },
        { "Delay", "Mix sendet CC 23. Am Zielgerät dem Delay zuweisen.", .27f, 5, {
            { "Zeit", "ms", 15, 1600, 1, 375, "Abstand bis zur ersten Wiederholung." },
            { "Feedback", "%", 0, 93, 1, 35, "Wie lange die Wiederholungen nachklingen." },
            { "Höhen", "Hz", 700, 16000, 50, 5200, "Dunkelt jede Wiederholung weiter ab." },
            { "Ducking", "%", 0, 100, 1, 40, "Echos während des Bogenstrichs zurücknehmen." },
            { "Pingpong", "%", 0, 100, 1, 45, "Schickt Echos abwechselnd auf die linke und rechte Seite." }
        } },
        { "Auto-Wah", "Mix sendet CC 24. Am Zielgerät dem Auto-Wah zuweisen.", .58f, 6, {
            { "Empfindlichkeit", "dB", -12, 36, .5f, 14, "Wie stark der Bogen das Filter öffnet." },
            { "Start", "Hz", 80, 2000, 10, 280, "Filterfrequenz bei leisem Spiel." },
            { "Hub", "Okt.", -3, 5, .1f, 3.2f, "Bei negativem Hub schließt das Filter mit stärkerem Bogen." },
            { "Resonanz", "Q", .5f, 10, .1f, 2, "Betont die wandernde Klangfarbe." },
            { "Attack", "ms", 1, 150, 1, 12, "Schnelle Reaktion für Pizzicato oder sanftes Öffnen beim Streichen." },
            { "Release", "ms", 20, 1200, 5, 180, "Rückkehr zur Startfrequenz nach dem Bogenstrich." }
        } },
        { "EQ", "Mix sendet CC 26. Am Zielgerät dem EQ zuweisen.", 1, 5, {
            { "Bauch", "dB", -15, 15, .5f, 0, "Wärme und Körper unterhalb von 300 Hz." },
            { "Mitten", "dB", -15, 15, .5f, -2, "Gezielt eine Resonanz des Stegs absenken oder Präsenz anheben." },
            { "Frequenz", "Hz", 100, 9000, 10, 2650, "Mittenfrequenz des regelbaren Bandes." },
            { "Güte", "Q", .3f, 8, .1f, 1.4f, "Je höher die Güte, desto schmaler das Mittenband." },
            { "Luft", "dB", -15, 15, .5f, 0, "Glanz und Bogengeräusch oberhalb von 5500 Hz." }
        } },
        { "Kompressor", "Mix sendet CC 27. Am Zielgerät dem Kompressor zuweisen.", 1, 5, {
            { "Schwelle", "dB", -60, 0, .5f, -24, "Ab dieser Lautstärke werden Spitzen abgefangen." },
            { "Verhältnis", ":1", 1, 16, .1f, 2.5f, "Bei 2:1 wird ein Anstieg um 6 dB auf 3 dB reduziert." },
            { "Attack", "ms", .5f, 100, .5f, 15, "Längere Zeiten erhalten den Pizzicato-Anschlag." },
            { "Release", "ms", 15, 1500, 5, 160, "Bei hörbarem Pumpen zwischen Bogenwechseln verlängern." },
            { "Aufholpegel", "dB", -12, 18, .5f, 2, "Lautstärke nach der Kompression ausgleichen." }
        } },
        { "Gate", "Mix sendet CC 28. Am Zielgerät dem Gate zuweisen.", 1, 6, {
            { "Schwelle", "dB", -85, -10, .5f, -53, "Öffnet den Audioweg. Die Tonerkennung arbeitet unabhängig davon." },
            { "Hysterese", "dB", 0, 24, .5f, 7, "Schließt unterhalb der Öffnungsschwelle. Weniger Flattern bei leisen Tönen." },
            { "Attack", "ms", .1f, 50, .1f, 1, "Kurze Werte bewahren den angezupften Tonanfang." },
            { "Halten", "ms", 0, 500, 1, 65, "Überbrückt kleine Pausen beim Bogenwechsel." },
            { "Release", "ms", 5, 1500, 5, 180, "Gibt schwingenden Saiten Zeit zum Ausklingen." },
            { "Absenkung", "dB", 0, 90, 1, 42, "Wie stark das geschlossene Gate das Signal absenkt." }
        } },
        { "Notch", "Mix sendet CC 29. Am Zielgerät dem Kerbfilter zuweisen.", 1, 3, {
            { "Frequenz", "Hz", 40, 10000, 1, 480, "Frequenz einer störenden Rückkopplung oder Korpusresonanz." },
            { "Güte", "Q", 1, 50, .5f, 12, "Hohe Werte schonen benachbarte Geigentöne." },
            { "Absenkung", "dB", 0, 48, .5f, 15, "Nur so weit absenken, bis der störende Ton zurücktritt." }
        } },
        { "Chorus", "Mix sendet CC 93 für die Chorus-Tiefe am Zielgerät.", .31f, 4, {
            { "Tempo", "Hz", .03f, 5, .01f, .48f, "Bewegung der zugemischten zweiten Geige." },
            { "Tiefe", "ms", 0, 12, .05f, 3, "Kleine Werte erhalten das eigene Vibrato." },
            { "Versatz", "ms", 5, 40, .5f, 15, "Zeitlicher Abstand der zweiten Stimme." },
            { "Breite", "%", 0, 100, 1, 75, "Von synchroner Bewegung bis zu gegenläufiger Stereomodulation." }
        } },
        { "Hall", "Mix sendet CC 91 für den Hallanteil am Zielgerät.", .25f, 6, {
            { "Dauer", "s", .5f, 8, .1f, 2, "Zeit bis zum Abklingen um 60 dB." },
            { "Vorlauf", "ms", 0, 100, 1, 12, "Abstand zwischen dem Bogen und der ersten Raumantwort." },
            { "Höhen", "Hz", 1000, 16000, 1, 6500, "Begrenzt die Höhen in der Hallfahne." },
            { "Diffusion", "%", 0, 100, 1, 85, "Wie dicht die ersten Reflexionen verschmelzen." },
            { "Tiefen", "Hz", 100, 300, 1, 150, "Tiefe Frequenzen aus dem Hall nehmen." },
            { "Ducking", "%", 0, 100, 1, 0, "Während des Spielens den Hall absenken." }
        } },
        { "Crazy-Grains", "MIDI erzeugt kurze Partikelnoten. Gespielte Töne haben Vorrang.", .35f, 7, {
            { "Modus", "", 0, 4, 1, 0, "0 Microloop · 1 Grains · 2 Granular · 3 Multidelay · 4 Spiegel" },
            { "Zeit", "ms", 15, 500, 1, 120, "Länge der Partikel." },
            { "Repeat", "%", 0, 100, 1, 35, "Wiederholungen nach dem Strich." },
            { "Space", "%", 0, 100, 1, 0, "Bewegt die Partikel in einen diffusen Raum." },
            { "Aktivität", "%", 0, 100, 1, 25, "Dichte, Tonhöhe und Bewegung der Partikel." },
            { "Oktaven", "", 0, 1, 1, 0, "1 hält die Tonklasse, 0 erlaubt zusätzliche Quinten." },
            { "Ducking", "%", 0, 100, 1, 0, "Während des Spielens die Partikel zurücknehmen." }
        } },
        { "Korpus", "Mix sendet CC 30. Am Zielgerät dem Korpusfilter zuweisen.", .82f, 7, {
            { "Luftresonanz", "Hz", 85, 370, 1, 270, "Grundresonanz des Korpus. Als Ausgangspunkt 270 Hz für Geige oder 103 Hz für Gitarre wählen." },
            { "Luftpegel", "dB", -8, 8, .5f, 2, "Bestimmt die Fülle um die Luftresonanz." },
            { "Holz", "dB", -8, 8, .5f, 2, "Zwei breite Resonanzen oberhalb der Luftresonanz geben dem Stegsignal Körper." },
            { "Steg", "Hz", 1200, 4800, 10, 2400, "Mittenfrequenz des breiten Präsenzbandes." },
            { "Präsenz", "dB", -8, 8, .5f, 1, "Bei mattem Ton leicht anheben, bei scharfen Doppelgriffen absenken." },
            { "Piezo mildern", "dB", 0, 18, .5f, 5, "Hohe Bogengeräusche oberhalb von 5,3 kHz mildern." },
            { "Zupfkontur", "%", 0, 100, 1, 0, "Betont den Anschlag im Verhältnis zum gehaltenen Ton. Bei natürlichem Bogenklang auf null lassen." }
        } }
    };
    static_assert (std::size (definitions) == (int) FxType::Count, "Describe every effect");

    const Definition& info (FxType type) noexcept
    {
        return definitions[type < FxType::Count ? (int) type : 0];
    }
    float finiteOr (float v, float lo, float hi, float fallback) noexcept
    {
        return std::isfinite (v) ? std::clamp (v, lo, hi) : fallback;
    }
    FxSlot safe (FxSlot t) noexcept
    {
        if (t.type >= FxType::Count || t.type == FxType::Empty)
        {
            t.type = FxType::Empty;
            t.enabled = false;
        }
        const auto& d = info (t.type);
        t.mix = finiteOr (t.mix, 0, 1, d.mix);
        for (int j = 0; j < d.count; ++j)
        {
            const auto& p = d.controls[j];
            t.params[j] = finiteOr (t.params[j], p.min, p.max, p.initial);
        }
        if (t.type == FxType::Grains)
            for (int j : { 0, 5 })
                t.params[j] = std::round (t.params[j]);
        return t;
    }

    // Existing Hall and Crazy-Grains editors, presets and MIDI bindings keep
    // controlling the first instance. Additional copies have their own knobs.
    void readLegacy (const Settings& s, FxSlot& t) noexcept
    {
        auto& p = t.params;
        if (t.type == FxType::Hall)
        {
            t.enabled = s.hallEnabled;
            t.mix = s.hallMix;
            p[0] = s.hallDecaySec; p[1] = s.hallPreDelayMs; p[2] = s.hallHighCutHz;
            p[3] = 100 * s.hallDiffusion; p[4] = s.hallLowCutHz; p[5] = 100 * s.hallDucking;
        }
        if (t.type == FxType::Grains)
        {
            t.enabled = s.crazyGrains;
            t.mix = s.grainMix;
            p[0] = (float) s.grainMode; p[1] = s.grainTimeMs; p[2] = 100 * s.grainRepeat;
            p[3] = 100 * s.grainSpace; p[4] = 100 * s.grainActivity;
            p[5] = s.grainOctaves ? 1 : 0; p[6] = 100 * s.grainDucking;
        }
    }

    void materialise (Settings& s) noexcept
    {
        FxSlot copy[4];
        bool seen[4] {};
        for (int i = 0; i < 4; ++i)
        {
            auto& t = copy[i];
            t = slot (s, i);
            if (t.id > 3 || seen[t.id])
            {
                t.id = 0;
                while (seen[t.id]) ++t.id;
            }
            seen[t.id] = true;
        }
        std::copy_n (copy, 4, s.rack);
        s.rackEnabled = true;
    }

    void publish (Settings& s) noexcept
    {
        bool hall = false, grains = false;
        for (const auto& t : s.rack)
        {
            if ((t.type == FxType::Hall && ! hall) || (t.type == FxType::Grains && ! grains))
            {
                fx::applyAmbient (s, t);
                hall |= t.type == FxType::Hall;
                grains |= t.type == FxType::Grains;
            }
        }
        if (! hall) s.hallEnabled = false;
        if (! grains) s.crazyGrains = false;
    }
}

void applyAmbient (Settings& s, const FxSlot& t) noexcept
{
    const auto& p = t.params;
    if (t.type == FxType::Hall)
    {
        s.hallEnabled = t.enabled;
        s.hallMix = t.mix;
        s.hallDecaySec = p[0]; s.hallPreDelayMs = p[1]; s.hallHighCutHz = p[2];
        s.hallDiffusion = p[3] / 100; s.hallLowCutHz = p[4]; s.hallDucking = p[5] / 100;
    }
    if (t.type == FxType::Grains)
    {
        s.crazyGrains = t.enabled;
        s.grainMix = t.mix;
        s.grainMode = (int) p[0]; s.grainTimeMs = p[1]; s.grainRepeat = p[2] / 100;
        s.grainSpace = p[3] / 100; s.grainActivity = p[4] / 100;
        s.grainOctaves = p[5] > 0; s.grainDucking = p[6] / 100;
    }
}

const char* name (FxType type) noexcept { return info (type).title; }
const char* midiHint (FxType type) noexcept { return info (type).midi; }
int paramCount (FxType type) noexcept { return info (type).count; }
const FxParam& param (FxType type, int p) noexcept
{
    static constexpr FxParam empty { "", "", 0, 1, 1, 0, "" };
    return p >= 0 && p < info (type).count ? info (type).controls[p] : empty;
}

FxSlot slot (const Settings& s, int i) noexcept
{
    if (i < 0 || i > 3)
        return {};
    FxSlot t;
    if (! s.rackEnabled)
    {
        // Read-only view until the first edit. The original shared room,
        // its solo send and grain diffusion stay bit-identical until then.
        t.id = (uint8_t) i;
        if (i == 0 && s.crazyGrains)
            t.type = FxType::Grains;
        else if (i == (s.crazyGrains ? 1 : 0) && s.hallEnabled)
            t.type = FxType::Hall;
        else
            return t;
        t.as = s.fxAudioSolo; t.ah = s.fxAudioHarmony;
        t.ms = s.fxMidiSolo; t.mh = s.fxMidiHarmony;
    }
    else
    {
        t = s.rack[i];
        if (t.type != FxType::Hall && t.type != FxType::Grains)
            return safe (t);
        for (int j = 0; j < i; ++j)
            if (s.rack[j].type == t.type)
                return safe (t);
    }
    readLegacy (s, t);
    return safe (t);
}

void setSlot (Settings& s, int i, FxSlot t) noexcept
{
    if (i < 0 || i > 3)
        return;
    materialise (s);
    t.id = s.rack[i].id;
    s.rack[i] = safe (t);
    publish (s);
}

void assign (Settings& s, int i, FxType type) noexcept
{
    if (i < 0 || i > 3 || type >= FxType::Count)
        return;
    const auto before = slot (s, i);
    if (before.type == type)
        return;
    FxSlot t;
    t.type = type;
    t.mix = info (type).mix;
    for (int p = 0; p < paramCount (type); ++p)
        t.params[p] = param (type, p).initial;
    if (type == FxType::Hall || type == FxType::Grains)
        readLegacy (s, t);
    t.enabled = type != FxType::Empty;
    // A replacement may send an entirely different CC. Require the player
    // to choose its MIDI destinations explicitly.
    if (before.type != FxType::Empty && t.enabled)
    {
        t.as = before.as; t.ah = before.ah;
    }
    setSlot (s, i, t);
}

void move (Settings& s, int from, int to) noexcept
{
    if (from < 0 || from > 3 || to < 0 || to > 3 || from == to)
        return;
    materialise (s);
    auto* a = s.rack;
    if (to < from)
        std::rotate (a + to, a + from, a + from + 1);
    else
        std::rotate (a + from, a + from + 1, a + to + 1);
    publish (s);
}
void factory (Settings& s, int index) noexcept
{
    if (index < 0 || index > 2) return;
    // Replace the insert chain only. No changes to the instrument, voicing,
    // monitor, MIDI destinations, slot 1 or global output routing.
    s.rackEnabled = true;
    for (int i = 0; i < 4; ++i)
    {
        s.rack[i] = {};
        s.rack[i].id = (uint8_t) i;
    }
    const auto put = [&s] (int i, FxType type, float mix, std::initializer_list<float> values)
    {
        FxSlot& t = s.rack[i];
        t.type = type;
        t.enabled = true;
        t.mix = mix;
        std::copy_n (values.begin(), std::min (values.size(), size_t (7)), t.params);
        t = safe (t);
    };
    if (index == 0)
    {
        put (0, FxType::Body, .8f, { 270, 2, 1.5f, 2400, .5f, 5, 0 });
        put (1, FxType::EQ, 1, { 0, -1.5f, 3450, 1.5f, 0 });
        put (2, FxType::Compressor, .6f, { -17, 1.7f, 24, 230, .5f });
        put (3, FxType::Hall, .09f, { 1.3f, 17, 6200, 82, 155, 32 });
    }
    else if (index == 1)
    {
        put (0, FxType::Body, 1, { 103, 3, 3, 2900, 1, 7, 62 });
        put (1, FxType::Compressor, .72f, { -23, 2, 30, 150, 6 });
        put (2, FxType::Chorus, .16f, { .46f, 1.45f, 15, 75 });
        put (3, FxType::Hall, .11f, { 1.7f, 22, 5600, 80, 135, 47 });
    }
    else
    {
        put (0, FxType::Body, 1, { 110, 1, 1.5f, 1750, 1.5f, 4, 38 });
        put (1, FxType::Distortion, .88f, { 24, 4700, 85, -14.5f });
        put (2, FxType::EQ, 1, { -1, 1.5f, 1150, .8f, -7 });
        put (3, FxType::Delay, .14f, { 285, 23, 3700, 58, 24 });
    }
    publish (s);
}
} // namespace vm::fx
