// Offline tool: runs the calibration's analysis again on a Profimodus diagnosis
// folder and prints the changes and findings.
//
//   violinmidi_calibrate <folder> [--threads N] [--json out.json] [--professional]
//
// For checking a changed analysis against the violinist's real recordings:
// the folder holds the raw takes, the settings before and the session, so the
// analysis runs exactly as it did in the app. --json writes a new report.json
// (decision "pending") to compare with the folder's own. --professional runs
// the Profimodus extras even if the session was recorded in the Normalmodus.

#include "../core/Calibration.h"
#include "../core/CalibrationReport.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>

namespace
{

const char* limitText (vm::calib::Limit l)
{
    switch (l)
    {
        case vm::calib::Limit::low:  return "  (limit low)";
        case vm::calib::Limit::high: return "  (limit high)";
        case vm::calib::Limit::none: return "";
    }
    return "";
}

} // namespace

int main (int argc, char** argv)
{
    if (argc < 2 || std::strcmp (argv[1], "--help") == 0)
    {
        std::printf ("usage: violinmidi_calibrate <folder> [--threads N] [--json out.json] [--professional]\n");
        return argc < 2 ? 2 : 0;
    }

    int threads = (int) std::max (1u, std::min (6u, std::thread::hardware_concurrency()));
    std::string jsonPath;
    bool professional = false;
    for (int i = 2; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--threads" && i + 1 < argc)    threads = std::max (1, std::min (6, std::atoi (argv[++i])));
        else if (a == "--json" && i + 1 < argc)  jsonPath = argv[++i];
        else if (a == "--professional")          professional = true;
        else
        {
            std::fprintf (stderr, "unknown option %s\n", a.c_str());
            return 2;
        }
    }

    vm::calib::Inputs inputs;
    vm::calib::ExportInfo info;
    std::string error;
    if (! vm::calib::readDiagnosis (argv[1], inputs, info, error))
    {
        std::fprintf (stderr, "%s: %s\n", argv[1], error.c_str());
        return 1;
    }
    inputs.professional = inputs.professional || professional;

    double audio = 0.0;
    int used = 0;
    for (const auto& t : inputs.takes)
        if (! t.skipped && t.sampleRate > 0.0)
        {
            audio += (double) t.audio.size() / t.sampleRate;
            ++used;
        }
    std::printf ("# %s: %d strings, %d of %zu takes, %.1f s of audio, %s, %d thread(s)\n", argv[1], inputs.instrument.strings,
                 used, inputs.takes.size(), audio, inputs.professional ? "Profimodus" : "Normalmodus", threads);

    vm::calib::Analyzer::Control control;
    const auto start = std::chrono::steady_clock::now();
    const auto result = vm::calib::Analyzer::run (inputs, control, threads);
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    if (! result.ok)
    {
        std::fprintf (stderr, "analysis: %s\n", result.error.c_str());
        return 1;
    }
    std::printf ("# analysis %.1f s, noise floor %.1f dB (gain 0)\n", seconds, (double) result.noiseFloorDb0);

    std::printf ("# changes (key: before -> after, wanted)\n");
    for (const auto& c : result.changes)
    {
        if (! c.measured)
        {
            std::printf ("  %-22s %10.2f   not measured: %s\n", c.key.c_str(), c.before, c.reason.c_str());
            continue;
        }
        std::printf ("  %-22s %10.2f -> %10.2f %-3s (wanted %.2f)%s%s  %s\n", c.key.c_str(), c.before, c.after, c.unit.c_str(),
                     c.wanted, c.changed ? "  *" : "", limitText (c.limit), c.reason.c_str());
    }

    const auto metrics = [] (const char* what, const vm::calib::Metrics& m)
    {
        std::printf ("  %-7s notes %d, missed %d, octave %d, wrong %d, dropouts %d, ghost %d, re-bows %d, gliss %d, "
                     "latency %.1f / %.1f ms, hang %.1f / %.1f ms\n", what, m.notes, m.missed, m.octaveErrors, m.wrongNotes,
                     m.dropouts, m.spurious, m.missedRetriggers, m.glissBlips, (double) m.latencyMedianMs, (double) m.latencyP90Ms,
                     (double) m.hangMedianMs, (double) m.hangP90Ms);
    };
    std::printf ("# metrics (median / P90)\n");
    metrics ("before", result.before);
    metrics ("after", result.after);

    if (! result.zones.empty())
    {
        std::printf ("# harmonizer zones (shrill / thin / muddy dB, before -> after)\n");
        for (const auto& z : result.zones)
            if (z.measured)
                std::printf ("  %2d  k %.2f -> %.2f  cut %5.0f -> %5.0f Hz  %4.1f/%4.1f/%4.1f -> %4.1f/%4.1f/%4.1f  coverage %.2f%s\n",
                             z.anchor, (double) z.kBefore, (double) z.kAfter, (double) z.cutBefore, (double) z.cutAfter,
                             (double) z.shrillBefore, (double) z.thinBefore, (double) z.muddyBefore, (double) z.shrillDb,
                             (double) z.thinDb, (double) z.muddyDb, (double) z.coverage, z.changed ? "  *" : "");
        std::printf ("  level %.1f -> %.1f dB, %d voice(s)\n", (double) result.soundBefore.harmonyGainDb,
                     (double) result.soundAfter.harmonyGainDb, result.soundVoices);
    }

    std::printf ("# findings\n");
    for (const auto& f : result.findings)
        std::printf ("  [%s %d] %s: %s\n        %s\n", vm::calib::verdictName (f.verdict).c_str(), f.severity, f.id.c_str(),
                     f.text.c_str(), f.dev.c_str());

    if (! jsonPath.empty())
    {
        std::ofstream out (jsonPath, std::ios::binary | std::ios::trunc);
        out << vm::calib::detail::reportJsonText (inputs, result, info, "pending");
        if (! out.flush())
        {
            std::fprintf (stderr, "%s: not written\n", jsonPath.c_str());
            return 1;
        }
        std::printf ("# report written to %s\n", jsonPath.c_str());
    }
    return 0;
}
