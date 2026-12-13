// ViolinMIDI core - calibration: the German texts of the wizard and the report
// and the English notes for the developer (see Calibration.h).
#include "Calibration.h"

#include "CalibrationInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <iomanip>
#include <locale>
#include <sstream>

namespace vm
{
namespace calib
{

namespace
{
    const char* const kMinus = "\xe2\x88\x92";     // U+2212, the minus sign of the 2.0 texts

    std::string withComma (std::string s)
    {
        for (char& c : s)
            if (c == '.')
                c = ',';
        if (! s.empty() && s[0] == '-')
            s = kMinus + s.substr (1);
        return s;
    }

    int openOfTake (const TakeId& id, const Instrument& in) noexcept
    {
        if (id.step == Step::eHigh)
            return kOpenNotes[kMaxStrings - 1];
        if (id.step == Step::doubleStop)
            return doubleStopOf (id, in).low[0];
        return id.string >= 0 && id.string < in.strings ? in.open[id.string] : -1;
    }
}

namespace detail
{
    std::string number (double v, int decimals)
    {
        std::ostringstream out;
        out.imbue (std::locale::classic());
        out << std::fixed << std::setprecision (std::max (decimals, 0)) << v;
        std::string s = out.str();
        // "-0" and "-0,0" read as 0
        bool zero = true;
        for (char c : s)
            if (c >= '1' && c <= '9')
                zero = false;
        if (zero && ! s.empty() && s[0] == '-')
            s = s.substr (1);
        return withComma (s);
    }

    std::string signedNumber (double v, int decimals)
    {
        const std::string s = number (v, decimals);
        if (s.rfind (kMinus, 0) == 0)
            return s;
        bool zero = true;
        for (char c : s)
            if (c >= '1' && c <= '9')
                zero = false;
        return zero ? s : "+" + s;
    }

    std::string percent (double share)
    {
        return number (share * 100.0, 0) + " %";
    }

    std::string format (const char* fmt, ...)
    {
        char buffer[1024];
        va_list args;
        va_start (args, fmt);
        std::vsnprintf (buffer, sizeof (buffer), fmt, args);
        va_end (args);
        return buffer;
    }

    std::string changeLabel (const std::string& key)
    {
        for (int i = 0; i < kProfileFieldCount; ++i)
            if (key == kProfileFields[i].key)
                return kProfileFields[i].label;
        if (key == "harmonyGainDb")
            return "Harmonie-Pegel";
        const auto at = key.find ('@');
        if (at != std::string::npos && key.compare (0, at, "harmonyLevelCurve") == 0)
            return "Harmonie-Pegel " + stringName (std::atoi (key.c_str() + at + 1));   // 2.2
        if (at != std::string::npos)
        {
            const int anchor = std::atoi (key.c_str() + at + 1);
            const std::string what = key.compare (0, at, "formantCurve") == 0 ? "Formant" : "High-Cut";
            return what + " " + zoneName (anchor);
        }
        return key;
    }

    std::string zoneName (int anchor)
    {
        switch (anchor)
        {
            case 55: return "G tief";
            case 60: return "G hoch";
            case 62: return "D tief";
            case 67: return "D hoch";
            case 69: return "A tief";
            case 74: return "A hoch";
            case 76: return "E tief";
            case 81: return "E mittel";
            case 84: return "E 3. Lage";
            case 88: return "E oben";
            case 48: return "C-Saite";
            case 41: return "F-Saite";
            case 34: return "B-Saite";
            default: return noteText ((float) anchor, false);
        }
    }

    std::string notMeasured (int step)
    {
        if (step <= 0)
            return "nicht gemessen";
        return "nicht gemessen (Schritt " + std::to_string (step) + " \xc3\xbc" "bersprungen)";
    }
}

//==============================================================================
std::string stringName (int openNote)
{
    switch (openNote)
    {
        case 76: return "E-Saite";
        case 69: return "A-Saite";
        case 62: return "D-Saite";
        case 55: return "G-Saite";
        case 48: return "C-Saite";
        case 41: return "F-Saite";
        case 34: return "B-Saite";   // German B = B-flat
        default: return noteText ((float) openNote, false);
    }
}

std::string noteText (float pitch, bool withCents)
{
    if (! std::isfinite (pitch) || pitch < 0.0f)
        return "\xe2\x80\x93";   // en dash: nothing heard
    // B-flat as the README and the strings write it, H for B natural (German)
    static const char* const names[12] = { "C", "C\xe2\x99\xaf", "D", "E\xe2\x99\xad", "E", "F",
                                           "F\xe2\x99\xaf", "G", "G\xe2\x99\xaf", "A", "B\xe2\x99\xad", "H" };
    const int note = (int) std::lround (pitch);
    std::string text = std::string (names[((note % 12) + 12) % 12]) + std::to_string (note / 12 - 1);
    if (withCents)
    {
        const int cents = (int) std::lround ((pitch - (float) note) * 100.0f);
        text += " " + detail::signedNumber (cents, 0) + " ct";
    }
    return text;
}

std::string stepTitle (Step s)
{
    switch (s)
    {
        case Step::silence:      return "Ruhe-Messung";
        case Step::openLong:     return "Leersaiten lang";
        case Step::openShort:    return "Leersaiten kurz";
        case Step::openStaccato: return "Leersaiten staccato";
        case Step::runLegato:    return "Lauf auf jeder Saite, legato";
        case Step::runDetache:   return "Lauf auf jeder Saite, d\xc3\xa9tach\xc3\xa9";
        case Step::runStaccato:  return "Lauf auf jeder Saite, staccato";
        case Step::eHigh:        return "E-Saite, 3. Lage";
        case Step::doubleStop:   return "Doppelgriffe";
        case Step::thirdPosition: return "3. Lage auf jeder Saite";   // 2.4
    }
    return {};
}

std::string stepTarget (Step s)
{
    // the spec's "Messziel" column, word for word
    switch (s)
    {
        case Step::silence:      return "Grundrauschen (Ruhepegel)";
        case Step::openLong:     return "Grundpegel pro Saite, Einschwingen, Oktavschutz-Basis, Formant-Referenz";
        case Step::openShort:    return "In-/Out-Hysterese, Release, sauberes Ausklingen";
        case Step::openStaccato: return "Transienten, Knackser beim Bogenwechsel, minimale Attack-Latenz";
        case Step::runLegato:    return "\xc3\x9c" "berg\xc3\xa4nge ohne Glissando-Fehlausl\xc3\xb6ser, Phasenstabilit\xc3\xa4t des Harmonizers";
        case Step::runDetache:   return "Alltags-Spielgef\xc3\xbchl, Durchgangst\xc3\xb6ne im Hybrid-Modus, Saiten-Balance";
        case Step::runStaccato:  return "schnelle Notenfolgen, Oktavsprung-Sicherheit, Neuanschlag";
        case Step::eHigh:        return "High-Cut- und Formant-Kurve im oberen Register";
        case Step::doubleStop:   return "Aufnahmen f\xc3\xbcr die Doppelgriff-Erkennung (noch ohne Auswertung)";
        case Step::thirdPosition: return "Klang-Fingerabdruck der 3. Lage: Saite und Lage f\xc3\xbcr den Piezo-EQ erkennen";   // 2.4
    }
    return {};
}

std::string instruction (const TakeId& id, const Instrument& in)
{
    const std::string saite = stringName (openOfTake (id, in));
    switch (id.step)
    {
        case Step::silence:
            return "Ruhe-Messung: 3 Sekunden nicht spielen und die Saiten mit der linken Hand abd\xc3\xa4mpfen.";
        case Step::openLong:
            return "Streiche die leere " + saite + " kr\xc3\xa4" "ftig (forte) mit ganzem Bogen und halte den Ton etwa 4 Sekunden aus, "
                   "dann den Bogen abheben und die Saite frei ausklingen lassen. Nur die leere Saite, keine gegriffenen T\xc3\xb6ne.";   // 2.4: the decay
        case Step::openShort:
            return "Spiele auf der leeren " + saite + " 6 deutlich getrennte Striche, mittlere Lautst\xc3\xa4rke, mit kurzer Pause dazwischen. "
                   "Nur die leere Saite, keine gegriffenen T\xc3\xb6ne.";
        case Step::openStaccato:
            return "Spiele auf der leeren " + saite + " 8 kurze, knackige Staccato-Striche. Nur die leere Saite, keine gegriffenen T\xc3\xb6ne.";
        case Step::runLegato:
            return "Spiele auf der " + saite + " in der ersten Lage einen Lauf zweimal hinauf und hinunter, gebunden (mehrere T\xc3\xb6ne pro Bogen), leise.";
        case Step::runDetache:
            return "Derselbe Lauf auf der " + saite + " mit einem Bogenwechsel pro Ton, normale Lautst\xc3\xa4rke.";
        case Step::runStaccato:
            return "Derselbe Lauf auf der " + saite + " abgesto\xc3\x9f" "en, jeder Ton kurz.";
        case Step::thirdPosition:   // 2.4
        {
            const int o = openOfTake (id, in);
            return "Spiele auf der " + saite + " in der 3. Lage (" + noteText ((float) (o + 5), false) + " bis "
                   + noteText ((float) (o + 12), false) + ") einen Lauf einmal hinauf und hinunter, ein Bogenstrich pro Ton, "
                   "mittlere Lautst\xc3\xa4rke, jeden Ton kurz aushalten.";
        }
        case Step::eHigh:
        {
            static const char* const how[3] = { "legato", "normal (d\xc3\xa9tach\xc3\xa9)", "staccato" };
            return std::string ("Spiele auf der E-Saite in der 3. Lage (A5 bis E6) einen Lauf zweimal hinauf und hinunter \xe2\x80\x93 ")
                   + how[std::min (std::max (id.variant, 0), 2)] + ".";
        }
        case Step::doubleStop:
        {
            const DoubleStop ds = doubleStopOf (id, in);
            const auto pair = [&ds] (int k) { return noteText ((float) ds.low[k], false) + " + " + noteText ((float) ds.high[k], false); };
            if (id.variant <= 0)
                return "Streiche die leeren Saiten " + pair (0) + " zusammen (Quinte) und halte den Doppelgriff etwa 4 Sekunden aus.";
            if (id.variant == 1)
                return "Spiele die Oktave " + pair (0) + " als Doppelgriff und halte sie etwa 4 Sekunden aus.";
            return "Spiele die Terz " + pair (0) + ", danach die Sexte " + pair (1) + " als Doppelgriff, je etwa 2 Sekunden.";
        }
    }
    return {};
}

std::string hintText (const Progress& p, const TakeId& id, const Instrument& in)
{
    if (p.clipped)
        return "\xc3\x9c" "bersteuert \xe2\x80\x93 am Interface leiser stellen.";

    if (id.step == Step::silence)
        return p.playedInSilence && p.sustainSec < 0.5f ? "Bitte nicht spielen" : std::string();

    const Goal g = goalFor (id, in);
    const int open = openOfTake (id, in);
    // 2.2: the open-string steps want nothing but the open string (other notes made the gate rise)
    const bool openOnly = id.step == Step::openLong || id.step == Step::openShort || id.step == Step::openStaccato;
    if (openOnly && p.wrongNotes >= 1)
        return "Nur die leere " + stringName (open) + " spielen, keine gegriffenen T\xc3\xb6ne"
               + (p.heardPitch > 0.0f && std::abs (p.heardPitch - (float) open) >= 0.5f ? " \xe2\x80\x93 geh\xc3\xb6rt: " + noteText (p.heardPitch, false) : std::string())
               + (p.wrongNotes >= 3 ? ". Richtige Saite?" : ".");
    if (p.wrongNotes >= 3)
    {
        const bool openString = g.highNote - g.lowNote < 1.5f;
        const std::string range = openString ? noteText ((float) open, false)
                                             : noteText (std::ceil (g.lowNote), false) + " bis " + noteText (std::floor (g.highNote), false);
        return "Erwartet: " + stringName (open) + " (" + range + ") \xe2\x80\x93 geh\xc3\xb6rt: "
               + noteText (p.heardPitch, false) + ". Richtige Saite?";
    }
    if (p.tooQuiet)
        return "Sehr leise \xe2\x80\x93 kr\xc3\xa4" "ftiger streichen oder am Interface lauter stellen.";

    const bool openStep = id.step == Step::openLong || id.step == Step::openShort || id.step == Step::openStaccato;
    if (openStep && p.heardPitch > 0.0f && std::abs (p.heardPitch - (float) open) < 1.0f)
    {
        const int cents = (int) std::lround ((p.heardPitch - (float) open) * 100.0f);
        if (std::abs (cents) > 30)
            return stringName (open) + " ist " + std::to_string (std::abs (cents)) + " Cent zu "
                   + (cents > 0 ? "hoch" : "tief") + " \xe2\x80\x93 stimmen?";
    }
    if (p.seconds >= 60.0f && ! p.done)
        return "Zu wenig erkannt \xe2\x80\x93 \xe2\x80\x9eWiederholen\xe2\x80\x9c oder \xe2\x80\x9eSaite \xc3\xbc" "berspringen\xe2\x80\x9c";
    return {};
}

std::string verdictName (Verdict v)
{
    switch (v)
    {
        case Verdict::ok:        return "ok";
        case Verdict::values:    return "values";
        case Verdict::setup:     return "setup";
        case Verdict::parameter: return "parameter";
        case Verdict::program:   return "program";
    }
    return "ok";
}

} // namespace calib
} // namespace vm
