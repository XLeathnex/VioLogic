// ViolinMIDI core - the Profimodus diagnosis folder (see CalibrationReport.h).
#include "CalibrationReport.h"

#include "CalibrationInternal.h"
#include "SettingsText.h"
#include "WavFile.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <map>
#include <sstream>
#include <thread>

namespace vm
{
namespace calib
{

namespace fs = std::filesystem;

namespace
{
    //==========================================================================
    // A small JSON writer: numbers in the C locale, NaN and infinity as null.

    std::string jsonNumber (double v, int precision = 6)
    {
        if (! std::isfinite (v))
            return "null";
        std::ostringstream out;
        out.imbue (std::locale::classic());
        out << std::setprecision (precision) << v;
        return out.str();
    }

    /** The metrics' "unknown" (-1) as null. */
    std::string jsonOptional (double v)
    {
        return std::abs (v + 1.0) < 1.0e-6 ? std::string ("null") : jsonNumber (v);
    }

    std::string jsonString (const std::string& s)
    {
        std::string out = "\"";
        for (char ch : s)
        {
            const unsigned char c = (unsigned char) ch;
            switch (c)
            {
                case '"':  out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20)
                        out += detail::format ("\\u%04x", (unsigned) c);
                    else
                        out += ch;   // UTF-8 as it is
            }
        }
        return out + "\"";
    }

    std::string jsonBool (bool b)   { return b ? "true" : "false"; }

    const char* limitName (Limit l)
    {
        switch (l)
        {
            case Limit::low:  return "\"low\"";
            case Limit::high: return "\"high\"";
            case Limit::none: return "null";
        }
        return "null";
    }

    std::string metricsJson (const Metrics& m)
    {
        return "{\"notes\":" + std::to_string (m.notes) + ",\"missed\":" + std::to_string (m.missed)
             + ",\"octaveErrors\":" + std::to_string (m.octaveErrors) + ",\"wrongNotes\":" + std::to_string (m.wrongNotes)
             + ",\"glissBlips\":" + std::to_string (m.glissBlips) + ",\"dropouts\":" + std::to_string (m.dropouts)
             + ",\"spurious\":" + std::to_string (m.spurious) + ",\"missedRetriggers\":" + std::to_string (m.missedRetriggers)
             + ",\"latencyMedianMs\":" + jsonOptional (m.latencyMedianMs) + ",\"latencyP90Ms\":" + jsonOptional (m.latencyP90Ms)
             + ",\"hangMedianMs\":" + jsonOptional (m.hangMedianMs) + ",\"hangP90Ms\":" + jsonOptional (m.hangP90Ms) + "}";
    }

    /** The engine settings as a JSON object from the core's table, when the app gave none. */
    std::string settingsJson (const Settings& s)
    {
        std::string out = "{";
        bool first = true;
        for (const auto& f : settingsfile::table())
        {
            out += (first ? "" : ",") + jsonString (f.key) + ":" + jsonNumber (f.get (s), 9);
            first = false;
        }
        out += ",\"freeVoicing\":" + jsonString (settingsfile::voicesText (s.freeVoicing));
        out += ",\"voicingVoices\":" + jsonString (settingsfile::voicesText (s.voicingVoices));
        for (const auto& c : settingsfile::curves())
            out += "," + jsonString (c.key) + ":" + jsonString (settingsfile::curveText (s.*(c.member)));
        return out + "}";
    }

    std::string stepName (Step s)   { return stepTitle (s); }

    /** 2.4: a tone fingerprint, null if not measured. */
    std::string toneJson (const tone::Print& p)
    {
        if (! p.measured())
            return "null";
        std::string h = "[";
        for (int k = 0; k < tone::kHarmonics - 1; ++k)
            h += (k > 0 ? "," : "") + jsonNumber (p.harmonicDb[k]);
        return "{\"f0Hz\":" + jsonNumber (p.f0Hz) + ",\"centroidHz\":" + jsonNumber (p.centroidHz) + ",\"hfRatioDb\":"
             + jsonNumber (p.hfRatioDb) + ",\"harmonicsDb\":" + h + "]}";
    }

    Settings afterSettings (const Inputs& in, const Result& r)
    {
        Settings s = in.before;
        r.detectionAfter.applyTo (s);
        r.soundAfter.applyTo (s);
        return s;
    }

    std::string escapeLine (const std::string& v)
    {
        std::string out;
        for (char c : v)
        {
            if (c == '\\')      out += "\\\\";
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else                out += c;
        }
        return out;
    }

    std::string unescapeLine (const std::string& v)
    {
        std::string out;
        for (size_t i = 0; i < v.size(); ++i)
        {
            if (v[i] == '\\' && i + 1 < v.size())
            {
                ++i;
                out += v[i] == 'n' ? '\n' : (v[i] == 'r' ? '\r' : v[i]);
            }
            else
                out += v[i];
        }
        return out;
    }

    bool writeText (const fs::path& path, const std::string& text)
    {
        std::ofstream out (path, std::ios::binary | std::ios::trunc);
        if (! out)
            return false;
        out << text;
        return static_cast<bool> (out.flush());
    }

    bool readText (const fs::path& path, std::string& text)
    {
        std::ifstream in (path, std::ios::binary);
        if (! in)
            return false;
        std::ostringstream s;
        s << in.rdbuf();
        text = s.str();
        return true;
    }

    std::vector<std::string> split (const std::string& line, char sep)
    {
        std::vector<std::string> parts;
        std::string cur;
        for (char c : line)
        {
            if (c == sep)
            {
                parts.push_back (cur);
                cur.clear();
            }
            else if (c != '\r')
                cur += c;
        }
        parts.push_back (cur);
        return parts;
    }

    double toNumber (const std::string& s, double fallback = 0.0)
    {
        std::istringstream in (s);
        in.imbue (std::locale::classic());
        double v = fallback;
        in >> v;
        return in.fail() ? fallback : v;
    }

    long long toWhole (const std::string& s, long long fallback = 0)
    {
        std::istringstream in (s);
        in.imbue (std::locale::classic());
        long long v = fallback;
        in >> v;
        return in.fail() ? fallback : v;
    }

    std::string csvNumber (double v)
    {
        std::ostringstream out;
        out.imbue (std::locale::classic());
        out << std::setprecision (7) << v;
        return out.str();
    }

    /** The per-take data of the report: what was played and pass B before and after. */
    struct TakeData
    {
        std::vector<RefNote> refs;
        detail::DetectionRun probe, runBefore, runAfter;
        Metrics before, after;
    };

    std::vector<TakeData> takeData (const Inputs& in, const Result& r, std::atomic<float>* progress, float from, float to)
    {
        std::vector<TakeData> data (in.takes.size());
        Settings probe = in.before;
        probe.lowestNote = std::min (in.before.lowestNote, std::max (in.instrument.lowest() - 1, kAbsLowestNote));
        Settings probeS = detail::probeBase (probe, probe.lowestNote);
        probeS.inputGainDb = 0.0f;
        probeS.gateDb = -90.0f;
        probeS.gateOffDb = -96.0f;

        const auto candidate = [&in] (const DetectionValues& v)
        {
            Settings s = detail::probeBase (in.before, v.lowestNote);
            v.applyTo (s);
            return s;
        };
        const Settings sBefore = candidate (r.detectionBefore), sAfter = candidate (r.detectionAfter);
        std::atomic<int> done { 0 };
        const int threads = (int) std::min<unsigned> (4u, std::max (1u, std::thread::hardware_concurrency()));
        detail::parallelFor ((int) in.takes.size(), threads, [&] (int i)
        {
            const Take& t = in.takes[(size_t) i];
            TakeData& d = data[(size_t) i];
            if (! t.skipped && t.audio.size() > (size_t) t.preroll + 256)
            {
                const auto rows = detail::measure (t, probe, nullptr);
                d.refs = referenceNotes (rows, t, in.instrument, r.noiseFloorDb0);
                d.probe = detail::runDetection (t, probeS, nullptr);
                d.runBefore = detail::runDetection (t, sBefore, nullptr);
                d.runAfter = detail::runDetection (t, sAfter, nullptr);
                if (! t.interrupted && t.lostSamples == 0 && t.id.step != Step::doubleStop
                    && t.id.step != Step::thirdPosition)   // 2.2: no metrics yet; 2.4: the tone takes neither
                {
                    d.before = detail::evaluateDetail (t, d.refs, sBefore, nullptr).m;
                    d.after = detail::evaluateDetail (t, d.refs, sAfter, nullptr).m;
                }
            }
            const int n = ++done;
            if (progress != nullptr)
                progress->store (from + (to - from) * (float) n / (float) std::max<size_t> (in.takes.size(), 1));
        });
        return data;
    }

    std::string reportText (const Inputs& in, const Result& r, const ExportInfo& info, const char* decision,
                            const std::vector<TakeData>& data)
    {
        const Instrument& inst = in.instrument;
        std::string j = "{\n";
        j += "  \"schema\": \"viologic-calibration/1\",\n";
        j += "  \"decision\": " + jsonString (decision != nullptr ? decision : "pending") + ",\n";
        j += "  \"createdAt\": " + jsonString (info.createdAt) + ",\n";
        j += "  \"mode\": " + jsonString (in.professional ? "pro" : "normal") + ",\n";
        j += "  \"app\": {\"version\":" + jsonString (info.appVersion) + ",\"os\":" + jsonString (info.os)
           + ",\"cpu\":" + jsonString (info.cpu) + "},\n";
        const double rate = in.takes.empty() ? 0.0 : in.takes.front().sampleRate;
        j += "  \"audio\": {\"device\":" + jsonString (info.device) + ",\"inputChannel\":" + std::to_string (info.inputChannel)
           + ",\"sampleRate\":" + jsonNumber (rate) + ",\"bufferSize\":" + std::to_string (info.bufferSize)
           + ",\"outputDevice\":" + jsonString (info.outputDevice) + "},\n";
        std::string opens = "[";
        for (int s = 0; s < inst.strings; ++s)
            opens += (s > 0 ? "," : "") + std::to_string (inst.open[s]);
        opens += "]";
        j += "  \"instrument\": {\"strings\":" + std::to_string (inst.strings) + ",\"openNotes\":" + opens
           + ",\"lowestNoteSetting\":" + std::to_string (in.before.lowestNote) + ",\"profile\":" + jsonString (info.profile) + "},\n";
        j += "  \"preset\": {\"slot\":" + std::to_string (info.presetSlot) + ",\"name\":" + jsonString (info.presetName)
           + ",\"harmony\":" + jsonBool (info.presetHarmony) + ",\"voicing\":" + std::to_string (in.before.voicing)
           + ",\"measuredWith\":" + jsonString (r.soundVoicing < 0 ? "preset" : "reference") + "},\n";
        j += "  \"camera\": {\"running\":" + jsonBool (in.cameraRan) + ",\"samples\":" + std::to_string (in.camera.size()) + "},\n";
        j += "  \"files\": {\"session\":\"session.txt\",\"takes\":\"takes.tsv\",\"settingsBefore\":\"settings-before.txt\","
             "\"settingsAfter\":\"settings-after.txt\",\"camera\":\"camera.csv\"},\n";
        j += "  \"settingsBefore\": " + (info.settingsBeforeJson.empty() ? settingsJson (in.before) : info.settingsBeforeJson) + ",\n";
        j += "  \"settingsAfter\": " + (info.settingsAfterJson.empty() ? settingsJson (afterSettings (in, r)) : info.settingsAfterJson) + ",\n";

        // takes
        j += "  \"takes\": [\n";
        for (size_t i = 0; i < in.takes.size(); ++i)
        {
            const Take& t = in.takes[i];
            const std::string id = takeName (t.id, inst);
            const int open = t.id.step == Step::eHigh ? kOpenNotes[kMaxStrings - 1]
                           : (t.id.string >= 0 && t.id.string < inst.strings ? inst.open[t.id.string] : -1);
            std::string refsJ = "[";
            const TakeData* d = i < data.size() ? &data[i] : nullptr;
            if (d != nullptr)
                for (size_t k = 0; k < d->refs.size(); ++k)
                {
                    const RefNote& n = d->refs[k];
                    refsJ += (k > 0 ? "," : "") + std::string ("{\"note\":") + std::to_string (n.note) + ",\"on\":" + jsonNumber (n.tOn)
                           + ",\"off\":" + jsonNumber (n.tOff) + ",\"sustainDb0\":" + jsonNumber (n.sustainDb0)
                           + ",\"separated\":" + jsonBool (n.separated) + ",\"folded\":" + jsonBool (n.folded) + "}";
                }
            refsJ += "]";
            const bool hasAudio = ! t.skipped && ! t.audio.empty();
            j += "    {\"id\":" + jsonString (id) + ",\"step\":" + std::to_string ((int) t.id.step)
               + ",\"stepName\":" + jsonString (stepName (t.id.step))
               + ",\"string\":" + (open > 0 ? jsonString (noteText ((float) open, false)) : std::string ("null"))
               + ",\"openNote\":" + (open > 0 ? std::to_string (open) : std::string ("null"))
               + ",\"variant\":" + (t.id.step == Step::eHigh || t.id.step == Step::doubleStop ? std::to_string (t.id.variant) : std::string ("null"))
               + ",\"file\":" + (hasAudio ? jsonString ("audio/" + id + ".wav") : std::string ("null"))
               + ",\"telemetry\":" + (hasAudio ? jsonString ("telemetry/" + id + ".csv") : std::string ("null"))
               + ",\"live\":" + (! t.liveHops.empty() ? jsonString ("telemetry/" + id + "-live.csv") : std::string ("null"))
               + ",\"seconds\":" + jsonNumber (t.sampleRate > 0.0 ? (double) t.audio.size() / t.sampleRate : 0.0)
               + ",\"prerollSeconds\":" + jsonNumber (detail::prerollSec (t))
               + ",\"lostSamples\":" + std::to_string (t.lostSamples) + ",\"interrupted\":" + jsonBool (t.interrupted)
               + ",\"skipped\":" + jsonBool (t.skipped) + ",\"refNotes\":" + refsJ
               + ",\"metricsBefore\":" + metricsJson (d != nullptr ? d->before : Metrics())
               + ",\"metricsAfter\":" + metricsJson (d != nullptr ? d->after : Metrics()) + "}"
               + (i + 1 < in.takes.size() ? ",\n" : "\n");
        }
        j += "  ],\n";

        // measurements
        j += "  \"measurements\": {\n    \"noiseFloorDb0\": " + jsonNumber (r.noiseFloorDb0) + ",\n    \"strings\": [";
        for (size_t s = 0; s < r.strings.size(); ++s)
        {
            const StringReport& sr = r.strings[s];
            j += std::string (s > 0 ? "," : "") + "\n      {\"open\":" + std::to_string (sr.open)
               + ",\"name\":" + jsonString (noteText ((float) sr.open, false)) + ",\"played\":" + jsonBool (sr.played)
               + ",\"loudDb0\":" + jsonNumber (sr.loudDb0) + ",\"softDb0\":" + jsonNumber (sr.softDb0)
               + ",\"tuningCents\":" + jsonNumber (sr.tuningCents) + ",\"settleMs\":" + jsonOptional (sr.settleMs)
               + ",\"octaveSqueakMs\":" + jsonNumber (sr.octaveSqueakMs) + ",\"releaseMs\":" + jsonOptional (sr.releaseMs)
               + ",\"bridgeGapP95Ms\":" + jsonNumber (sr.bridgeGapP95Ms) + ",\"wetMinusDryDb\":" + jsonNumber (sr.wetMinusDryDb)
               + ",\"harmonyLevelDb\":" + jsonNumber (sr.harmonyLevelDb)
               + ",\"openHz\":" + jsonOptional (sr.openHz > 0.0f ? sr.openHz : -1.0f)            // 2.4
               + ",\"decayMs\":" + jsonOptional (sr.decayMs > 0.0f ? sr.decayMs : -1.0f)
               + ",\"decayExtrapolated\":" + jsonBool (sr.decayExtrapolated)
               + ",\"tone1st\":" + toneJson (sr.tone[0]) + ",\"tone3rd\":" + toneJson (sr.tone[1])
               + ",\"metricsBefore\":" + metricsJson (sr.before) + ",\"metricsAfter\":" + metricsJson (sr.after) + "}";
        }
        j += "\n    ],\n    \"zones\": [";
        for (size_t z = 0; z < r.zones.size(); ++z)
        {
            const SoundZone& sz = r.zones[z];
            std::string notes = "[" + jsonNumber (sz.lo) + "," + jsonNumber (sz.hi) + "]";
            j += std::string (z > 0 ? "," : "") + "\n      {\"anchor\":" + std::to_string (sz.anchor) + ",\"notes\":" + notes
               + ",\"measured\":" + jsonBool (sz.measured) + ",\"changed\":" + jsonBool (sz.changed)
               + ",\"coverage\":" + jsonNumber (sz.coverage)
               + ",\"kBefore\":" + jsonNumber (sz.kBefore) + ",\"kAfter\":" + jsonNumber (sz.kAfter)
               + ",\"cutBefore\":" + jsonNumber (sz.cutBefore) + ",\"cutAfter\":" + jsonNumber (sz.cutAfter)
               + ",\"kLimit\":" + limitName (sz.kLimit) + ",\"cutLimit\":" + limitName (sz.cutLimit)
               + ",\"before\":{\"shrillDb\":" + jsonNumber (sz.shrillBefore) + ",\"thinDb\":" + jsonNumber (sz.thinBefore)
               + ",\"muddyDb\":" + jsonNumber (sz.muddyBefore) + "}"
               + ",\"after\":{\"shrillDb\":" + jsonNumber (sz.shrillDb) + ",\"thinDb\":" + jsonNumber (sz.thinDb)
               + ",\"muddyDb\":" + jsonNumber (sz.muddyDb) + ",\"dullDb\":" + jsonNumber (sz.dullDb)
               + ",\"dullHiCutDb\":" + jsonNumber (sz.dullCutDb) + "}"
               + ",\"clickShare\":" + jsonOptional (sz.clickShare) + ",\"clickP90\":" + jsonOptional (sz.clickP90)
               + ",\"voicePitchP90Cents\":" + jsonOptional (sz.voicePitchP90Cents)
               + ",\"voiceLatencyMs\":" + jsonOptional (sz.voiceLatencyMs) + "}";
        }
        j += "\n    ],\n";
        j += "    \"camera\": {\"samples\":" + std::to_string (r.camera.samples) + ",\"zero\":[" + jsonNumber (r.camera.zeroX)
           + "," + jsonNumber (r.camera.zeroY) + "],\"p50\":" + jsonNumber (r.camera.p50) + ",\"p95\":" + jsonNumber (r.camera.p95) + "},\n";
        std::string share = "null";
        for (const Finding& f : r.findings)
            if (f.id == "passing-notes")
            {
                const auto at = f.evidenceJson.find ("\"shareAboveHybridSnap\":");
                if (at != std::string::npos)
                    share = jsonNumber (toNumber (f.evidenceJson.substr (at + 23)));
            }
        j += "    \"detache\": {\"medianMs\":" + jsonOptional (r.detacheMedianMs) + ",\"p90Ms\":" + jsonOptional (r.detacheP90Ms)
           + ",\"shareAboveHybridSnap\":" + share + ",\"hybridLockMs\":" + jsonNumber (in.before.hybridLockMs) + "}\n  },\n";

        // changes
        j += "  \"changes\": [";
        for (size_t c = 0; c < r.changes.size(); ++c)
        {
            const Change& ch = r.changes[c];
            // 2.2: the level per string (harmonyLevelCurve@...) is kept in the Geigen-Preset (scope profile)
            const bool preset = ch.key.rfind ("formantCurve", 0) == 0 || ch.key.rfind ("hiCutCurve", 0) == 0 || ch.key == "harmonyGainDb";
            j += std::string (c > 0 ? "," : "") + "\n    {\"key\":" + jsonString (ch.key) + ",\"label\":" + jsonString (ch.label)
               + ",\"scope\":" + jsonString (preset ? "preset" : "profile") + ",\"unit\":" + jsonString (ch.unit)
               + ",\"before\":" + jsonNumber (ch.before) + ",\"after\":" + jsonNumber (ch.after) + ",\"wanted\":" + jsonNumber (ch.wanted)
               + ",\"limit\":" + limitName (ch.limit) + ",\"measured\":" + jsonBool (ch.measured) + ",\"changed\":" + jsonBool (ch.changed)
               + ",\"reason\":" + jsonString (ch.reason) + "}";
        }
        j += "\n  ],\n";

        // metrics overall and per step
        j += "  \"metrics\": {\"before\":" + metricsJson (r.before) + ",\"after\":" + metricsJson (r.after) + ",\"perStep\":[";
        int last = kSteps;   // 2.2: step 8, the double stops, in Profimodus; 2.4: 9, the 3rd position
        for (const Take& t : in.takes)
            last = std::max (last, (int) t.id.step);
        for (int step = 0; step <= last; ++step)
        {
            Metrics b, a;
            for (size_t i = 0; i < in.takes.size() && i < data.size(); ++i)
                if ((int) in.takes[i].id.step == step)
                {
                    detail::add (b, data[i].before);
                    detail::add (a, data[i].after);
                }
            j += std::string (step > 0 ? "," : "") + "{\"step\":" + std::to_string (step) + ",\"before\":" + metricsJson (b)
               + ",\"after\":" + metricsJson (a) + "}";
        }
        j += "]},\n";

        // findings
        j += "  \"findings\": [";
        for (size_t f = 0; f < r.findings.size(); ++f)
        {
            const Finding& fd = r.findings[f];
            j += std::string (f > 0 ? "," : "") + "\n    {\"id\":" + jsonString (fd.id) + ",\"area\":" + jsonString (fd.area)
               + ",\"verdict\":" + jsonString (verdictName (fd.verdict)) + ",\"severity\":" + std::to_string (fd.severity)
               + ",\"text\":" + jsonString (fd.text) + ",\"dev\":" + jsonString (fd.dev)
               + ",\"evidence\":" + (fd.evidenceJson.empty() ? std::string ("{}") : fd.evidenceJson) + "}";
        }
        j += "\n  ],\n";

        // how to replay it
        std::string firstRun;
        for (const Take& t : in.takes)
            if (t.id.step == Step::runDetache && ! t.skipped)
            {
                firstRun = takeName (t.id, inst);
                break;
            }
        if (firstRun.empty() && ! in.takes.empty())
            firstRun = takeName (in.takes.back().id, inst);
        j += "  \"replay\": [" + jsonString ("violinmidi_wav audio/" + firstRun + ".wav --settings settings-after.txt --trace out.csv")
           + "," + jsonString ("violinmidi_harmonize audio/" + firstRun + ".wav out.wav --settings settings-after.txt --engine --report")
           + "," + jsonString ("violinmidi_calibrate .") + "]\n";
        j += "}\n";
        return j;
    }
}

namespace detail
{
    std::string uniqueFolder (const std::string& parent, const std::string& name)
    {
        const fs::path base (parent);
        std::error_code ec;
        fs::path p = base / name;
        for (int n = 2; fs::exists (p, ec) && n < 1000; ++n)
            p = base / (name + " (" + std::to_string (n) + ")");
        return p.string();
    }

    bool exists (const std::string& path)
    {
        std::error_code ec;
        return fs::exists (fs::path (path), ec);
    }

    bool removeFolder (const std::string& path)
    {
        std::error_code ec;
        fs::remove_all (fs::path (path), ec);
        return ! ec;
    }

    std::string temporaryFolder (const std::string& prefix)
    {
        std::error_code ec;
        const fs::path base = fs::temp_directory_path (ec);
        const std::string p = uniqueFolder (base.string(), prefix);
        fs::create_directories (fs::path (p), ec);
        return p;
    }

    /** report.json of these inputs and this result as text (violinmidi_calibrate --json). */
    std::string reportJsonText (const Inputs& in, const Result& r, const ExportInfo& info, const char* decision)
    {
        return reportText (in, r, info, decision, takeData (in, r, nullptr, 0.0f, 1.0f));
    }
}

//==============================================================================
bool writeDiagnosis (const std::string& folder, const Inputs& in, const Result& r, const ExportInfo& info, std::string& error,
                     std::atomic<float>* progress)
{
    std::error_code ec;
    const fs::path root (folder);
    fs::create_directories (root / "audio", ec);
    if (! ec)
        fs::create_directories (root / "telemetry", ec);
    if (ec)
    {
        error = "Ordner nicht angelegt: " + ec.message();
        return false;
    }
    const auto fail = [&error] (const std::string& what)
    {
        error = what + " nicht geschrieben";
        return false;
    };
    const Instrument& inst = in.instrument;
    if (progress != nullptr)
        progress->store (0.0f);

    // README.txt
    if (! writeText (root / "README.txt",
                     "VioLogic \xe2\x80\x93 Diagnose-Ordner des Einmessens (Profimodus)\n\n"
                     "Hier liegen die Aufnahmen (audio/), die Messdaten (telemetry/, camera.csv), die Einstellungen vor und\n"
                     "nach dem Einmessen (settings-before.txt, settings-after.txt) und der Bericht (report.json).\n\n"
                     "Zum Weitergeben: Ordner komprimieren (Rechtsklick \xe2\x86\x92 Komprimieren) und an Claude schicken.\n"
                     "Mit violinmidi_calibrate l\xc3\xa4sst sich die Auswertung genau wiederholen.\n"))
        return fail ("README.txt");

    // session.txt
    {
        std::string s = "# VioLogic calibration session\n";
        const auto put = [&s] (const char* key, const std::string& value) { s += std::string (key) + "=" + escapeLine (value) + "\n"; };
        std::string opens;
        for (int i = 0; i < inst.strings; ++i)
            opens += (i > 0 ? " " : "") + std::to_string (inst.open[i]);
        put ("schema", "viologic-calibration/1");
        put ("mode", in.professional ? "pro" : "normal");
        put ("strings", std::to_string (inst.strings));
        put ("openNotes", opens);
        put ("sampleRate", csvNumber (in.takes.empty() ? 48000.0 : in.takes.front().sampleRate));
        put ("cameraRan", in.cameraRan ? "1" : "0");
        put ("deadZoneBefore", csvNumber (in.deadZoneBefore));
        put ("soundVoicing", std::to_string (r.soundVoicing));
        put ("professional", in.professional ? "1" : "0");
        put ("measureSound", in.measureSound ? "1" : "0");
        put ("appVersion", info.appVersion);
        put ("createdAt", info.createdAt);
        put ("profile", info.profile);
        put ("presetSlot", std::to_string (info.presetSlot));
        put ("presetName", info.presetName);
        put ("presetHarmony", info.presetHarmony ? "1" : "0");
        put ("device", info.device);
        put ("outputDevice", info.outputDevice);
        put ("inputChannel", std::to_string (info.inputChannel));
        put ("bufferSize", std::to_string (info.bufferSize));
        put ("os", info.os);
        put ("cpu", info.cpu);
        if (! writeText (root / "session.txt", s))
            return fail ("session.txt");
    }

    // takes.tsv
    {
        std::string s = "id\tstep\tstring\topen\tvariant\tfile\tsamples\tpreroll\tlost\tinterrupted\tskipped\tfirstSample\n";
        for (const Take& t : in.takes)
        {
            const std::string id = takeName (t.id, inst);
            const int open = t.id.step == Step::eHigh ? kOpenNotes[kMaxStrings - 1]
                           : (t.id.string >= 0 && t.id.string < inst.strings ? inst.open[t.id.string] : -1);
            const bool hasAudio = ! t.skipped && ! t.audio.empty();
            s += id + "\t" + std::to_string ((int) t.id.step) + "\t" + std::to_string (t.id.string) + "\t" + std::to_string (open)
               + "\t" + std::to_string (t.id.variant) + "\t" + (hasAudio ? "audio/" + id + ".wav" : std::string ("-"))
               + "\t" + std::to_string (t.audio.size()) + "\t" + std::to_string (t.preroll) + "\t" + std::to_string (t.lostSamples)
               + "\t" + (t.interrupted ? "1" : "0") + "\t" + (t.skipped ? "1" : "0") + "\t" + std::to_string (t.firstSample) + "\n";
        }
        if (! writeText (root / "takes.tsv", s))
            return fail ("takes.tsv");
    }

    if (! writeText (root / "settings-before.txt", settingsfile::toText (in.before))
        || ! writeText (root / "settings-after.txt", settingsfile::toText (afterSettings (in, r))))
        return fail ("settings-*.txt");

    // audio
    for (size_t i = 0; i < in.takes.size(); ++i)
    {
        const Take& t = in.takes[i];
        if (t.skipped || t.audio.empty())
            continue;
        if (! wav::writeFloat32 ((root / "audio" / (takeName (t.id, inst) + ".wav")).string(), t.audio.data(), t.audio.size(), t.sampleRate))
            return fail ("audio/" + takeName (t.id, inst) + ".wav");
        if (progress != nullptr)
            progress->store (0.3f * (float) (i + 1) / (float) in.takes.size());
    }

    // the offline passes, then telemetry and report
    const std::vector<TakeData> data = takeData (in, r, progress, 0.3f, 0.85f);
    for (size_t i = 0; i < in.takes.size(); ++i)
    {
        const Take& t = in.takes[i];
        const std::string id = takeName (t.id, inst);
        const TakeData& d = data[i];
        if (! d.probe.trace.empty())
        {
            std::string s = "time_s,level_db0,voiced,pitch,clarity,hint_clarity,octave_doubt,note_before,note_after\n";
            s.reserve (d.probe.trace.size() * 48);
            for (size_t k = 0; k < d.probe.trace.size(); ++k)
            {
                const auto& p = d.probe.trace[k];
                const int nb = k < d.runBefore.trace.size() && d.runBefore.trace[k].active ? d.runBefore.trace[k].note : -1;
                const int na = k < d.runAfter.trace.size() && d.runAfter.trace[k].active ? d.runAfter.trace[k].note : -1;
                s += csvNumber (p.timeSec) + "," + csvNumber (p.levelDb) + "," + (p.voiced ? "1" : "0") + "," + csvNumber (p.pitch)
                   + "," + csvNumber (p.clarity) + "," + csvNumber (p.hintClarity) + "," + (p.octaveDoubt ? "1" : "0")
                   + "," + std::to_string (nb) + "," + std::to_string (na) + "\n";
            }
            if (! writeText (root / "telemetry" / (id + ".csv"), s))
                return fail ("telemetry/" + id + ".csv");
        }
        if (! t.liveHops.empty())
        {
            std::string s = "hop,time_s,level_db,voiced,pitch,clarity,active,note,stage_note\n";
            for (const auto& h : t.liveHops)
                s += std::to_string (h.hop) + "," + csvNumber (h.timeSec) + "," + csvNumber (h.levelDb) + "," + (h.voiced ? "1" : "0")
                   + "," + csvNumber (h.pitch) + "," + csvNumber (h.clarity) + "," + (h.active ? "1" : "0")
                   + "," + std::to_string (h.note) + "," + std::to_string (h.stageNote) + "\n";
            if (! writeText (root / "telemetry" / (id + "-live.csv"), s))
                return fail ("telemetry/" + id + "-live.csv");
        }
    }
    {
        std::string s = "take,first_sample,frames,hops_after,host_time_ns\n";
        for (const Take& t : in.takes)
            for (const BlockStamp& b : t.blocks)
                s += takeName (t.id, inst) + "," + std::to_string (b.firstSample) + "," + std::to_string (b.frames) + ","
                   + std::to_string (b.hopsAfter) + "," + std::to_string (b.hostTimeNs) + "\n";
        if (! writeText (root / "telemetry" / "blocks.csv", s))
            return fail ("telemetry/blocks.csv");
    }
    {
        std::string s = "time_s,take,valid,dx,dy,flick\n";
        for (const CameraSample& c : in.camera)
            s += csvNumber (c.timeSec) + "," + std::to_string (c.take) + "," + (c.valid ? "1" : "0") + "," + csvNumber (c.dx)
               + "," + csvNumber (c.dy) + "," + (c.flick ? "1" : "0") + "\n";
        if (! writeText (root / "camera.csv", s))
            return fail ("camera.csv");
    }

    if (! writeText (root / "report.json", reportText (in, r, info, "pending", data)))
        return fail ("report.json");
    if (progress != nullptr)
        progress->store (1.0f);
    return true;
}

bool writeReportJson (const std::string& folder, const Inputs& in, const Result& r, const ExportInfo& info, const char* decision)
{
    const fs::path path = fs::path (folder) / "report.json";
    std::string text;

    // A report written for this session: everything but the decision depends only on the inputs
    // and the result, so only the decision changes (no new passes over the takes).
    if (readText (path, text))
    {
        const std::string key = "\"decision\": ";
        const auto at = text.find (key);
        if (at != std::string::npos)
        {
            const auto start = at + key.size();
            const auto end = text.find (',', start);
            if (end != std::string::npos)
            {
                text = text.substr (0, start) + jsonString (decision != nullptr ? decision : "pending") + text.substr (end);
                return writeText (path, text);
            }
        }
    }
    std::error_code ec;
    fs::create_directories (fs::path (folder), ec);
    return writeText (path, reportText (in, r, info, decision, takeData (in, r, nullptr, 0.0f, 1.0f)));
}

bool readDiagnosis (const std::string& folder, Inputs& into, ExportInfo& info, std::string& error)
{
    const fs::path root (folder);
    std::string text;
    if (! readText (root / "session.txt", text))
    {
        error = "session.txt fehlt";
        return false;
    }
    std::map<std::string, std::string> session;
    for (const std::string& line : split (text, '\n'))
    {
        if (line.empty() || line[0] == '#')
            continue;
        const auto eq = line.find ('=');
        if (eq != std::string::npos)
            session[line.substr (0, eq)] = unescapeLine (line.substr (eq + 1));
    }
    const auto get = [&session] (const char* key) { const auto it = session.find (key); return it != session.end() ? it->second : std::string(); };
    if (get ("schema") != "viologic-calibration/1")
    {
        error = "kein Diagnose-Ordner von VioLogic (schema)";
        return false;
    }

    into = Inputs();
    into.instrument = Instrument::withStrings ((int) toWhole (get ("strings"), 4));
    into.cameraRan = get ("cameraRan") == "1";
    into.deadZoneBefore = (float) toNumber (get ("deadZoneBefore"), 0.06);
    into.professional = get ("professional") == "1";
    into.measureSound = get ("measureSound") != "0";
    const double rate = toNumber (get ("sampleRate"), 48000.0);

    info = ExportInfo();
    info.appVersion = get ("appVersion");
    info.createdAt = get ("createdAt");
    info.profile = get ("profile");
    info.presetSlot = (int) toWhole (get ("presetSlot"));
    info.presetName = get ("presetName");
    info.presetHarmony = get ("presetHarmony") == "1";
    info.device = get ("device");
    info.outputDevice = get ("outputDevice");
    info.inputChannel = (int) toWhole (get ("inputChannel"), 1);
    info.bufferSize = (int) toWhole (get ("bufferSize"));
    info.os = get ("os");
    info.cpu = get ("cpu");

    if (! readText (root / "settings-before.txt", text) || ! settingsfile::fromText (text, into.before))
    {
        error = "settings-before.txt fehlt oder ist unlesbar";
        return false;
    }

    if (! readText (root / "takes.tsv", text))
    {
        error = "takes.tsv fehlt";
        return false;
    }
    std::map<std::string, size_t> byName;
    const auto lines = split (text, '\n');
    for (size_t l = 1; l < lines.size(); ++l)
    {
        const auto f = split (lines[l], '\t');
        if (f.size() < 11)
            continue;
        Take t;
        t.id.step = static_cast<Step> (std::min<long long> (std::max<long long> (toWhole (f[1]), 0), kStepMax));   // 2.4
        t.id.string = (int) toWhole (f[2], -1);
        t.id.variant = (int) toWhole (f[4]);
        t.sampleRate = rate;
        t.preroll = (int) toWhole (f[7]);
        t.lostSamples = toWhole (f[8]);
        t.interrupted = f[9] == "1";
        t.skipped = f[10] == "1";
        t.firstSample = f.size() > 11 ? toWhole (f[11]) : 0;
        if (f[5] != "-")
        {
            double fileRate = 0.0;
            std::string why;
            if (! wav::read ((root / f[5]).string(), t.audio, fileRate, &why))
            {
                error = f[5] + ": " + why;
                return false;
            }
            t.sampleRate = fileRate;
        }
        byName[f[0]] = into.takes.size();
        into.takes.push_back (std::move (t));
    }

    // camera, blocks and the live hops (optional)
    if (readText (root / "camera.csv", text))
    {
        const auto rows = split (text, '\n');
        for (size_t l = 1; l < rows.size(); ++l)
        {
            const auto f = split (rows[l], ',');
            if (f.size() < 6)
                continue;
            CameraSample c;
            c.timeSec = toNumber (f[0]);
            c.take = (int) toWhole (f[1], -1);
            c.valid = f[2] == "1";
            c.dx = (float) toNumber (f[3]);
            c.dy = (float) toNumber (f[4]);
            c.flick = f[5] == "1";
            into.camera.push_back (c);
        }
    }
    if (readText (root / "telemetry" / "blocks.csv", text))
    {
        const auto rows = split (text, '\n');
        for (size_t l = 1; l < rows.size(); ++l)
        {
            const auto f = split (rows[l], ',');
            const auto it = f.size() >= 5 ? byName.find (f[0]) : byName.end();
            if (it == byName.end())
                continue;
            BlockStamp b;
            b.firstSample = toWhole (f[1]);
            b.frames = (int) toWhole (f[2]);
            b.hopsAfter = toWhole (f[3]);
            b.hostTimeNs = (uint64_t) std::max<long long> (toWhole (f[4]), 0);
            into.takes[it->second].blocks.push_back (b);
        }
    }
    for (auto& [name, index] : byName)
    {
        if (! readText (root / "telemetry" / (name + "-live.csv"), text))
            continue;
        const auto rows = split (text, '\n');
        for (size_t l = 1; l < rows.size(); ++l)
        {
            const auto f = split (rows[l], ',');
            if (f.size() < 9)
                continue;
            Engine::TraceRow h;
            h.hop = toWhole (f[0]);
            h.timeSec = toNumber (f[1]);
            h.levelDb = (float) toNumber (f[2]);
            h.voiced = f[3] == "1";
            h.pitch = (float) toNumber (f[4]);
            h.clarity = (float) toNumber (f[5]);
            h.active = f[6] == "1";
            h.note = (int) toWhole (f[7], -1);
            h.stageNote = (int) toWhole (f[8], -1);
            into.takes[index].liveHops.push_back (h);
        }
    }
    return true;
}

} // namespace calib
} // namespace vm
