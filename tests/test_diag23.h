// ViolinMIDI - 2.3: the diagnosis recording (core/DiagRing.h, core/DiagExport.h): the rings wrap
// in order, a snapshot is aligned on one timecode (audio, hop rows, MIDI), a snapshot taken while
// the writer runs is consistent, and an exported folder replays to the same MIDI notes.
//
// Included by test_main.cpp inside its anonymous namespace.
#pragma once

/** The input value that encodes sample index i exactly in 24 bits. */
inline float diagRamp (int64_t i)
{
    return (float) ((double) ((i % 8000000) - 4000000) / 8388608.0);
}

inline int64_t diagUnramp (vm::diag::Pcm24 p, int64_t near)
{
    const int64_t v = (int64_t) std::llround ((double) vm::diag::fromPcm24 (p) * 8388608.0) + 4000000;
    // the ramp repeats every 8000000 samples: the copy nearest to `near`
    return v + (near - v + 4000000) / 8000000 * 8000000;
}

void diagPcm()
{
    using namespace vm::diag;
    for (int v : { -8388608, -1234567, -1, 0, 1, 77, 8388607 })
    {
        const float x = (float) ((double) v / 8388608.0);
        check (std::llround (fromPcm24 (toPcm24 (x)) * 8388608.0) == v, "24-bit value %d comes back", v);
    }
    for (int v : { -32768, -5, 0, 3, 32767 })
    {
        const float x = (float) v / 32768.0f;
        check (std::llround (fromPcm24 (toPcm24 (x)) * 32768.0) == v, "a 16-bit sample is exact in 24 bits (%d)", v);
        check (toPcm16 (x) == v, "16-bit value %d comes back", v);
    }
    check (fromPcm24 (toPcm24 (3.0f)) > 0.9999f && fromPcm24 (toPcm24 (-3.0f)) <= -1.0f, "24 bit clips");
    check (toPcm16 (2.0f) == 32767 && toPcm16 (-2.0f) == -32768 && toPcm16 (std::nanf ("")) == 0, "16 bit clips, NaN is 0");
    check (sizeof (HopRow) == 72 && sizeof (Event) == 16, "row sizes %d %d", (int) sizeof (HopRow), (int) sizeof (Event));

    Recorder::Layout l;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        l.sampleRate = rate;
        l.hopSamples = rate > 50000.0 ? 128 : (int) std::lround (rate / 750.0);
        info ("memory at %.1f kHz: %.0f MB", rate / 1000.0, (double) Recorder::bytesFor (l) / 1.0e6);
    }
    l.sampleRate = 48000.0;
    l.hopSamples = 64;
    check (Recorder::bytesFor (l) < 200u * 1000u * 1000u, "48 kHz stays under 200 MB");
}

/** A small recorder (rate 1000, window 2 s): wraps many times; the snapshot is the newest
    window, in order, with hop rows and events on the same timecode. */
void diagRingWrap()
{
    using namespace vm::diag;
    Recorder::Layout l;
    l.sampleRate = 1000.0;
    l.hopSamples = 10;
    l.windowSec = 2.0;
    l.guardSec = 0.5;
    l.eventCapacity = 64;
    l.maxChunk = 64;
    Recorder rec;
    rec.allocate (l);

    vm::Engine::Meter m;
    std::vector<float> chunk (64), left (64), right (64);
    int64_t pos = 0;
    int hopPhase = 0;
    for (int c = 0; c < 200; ++c)
    {
        const int n = 37;
        for (int i = 0; i < n; ++i)
        {
            chunk[(size_t) i] = diagRamp (pos + i);
            left[(size_t) i] = right[(size_t) i] = (float) ((pos + i) % 1000) / 2000.0f;
        }
        rec.setSettingsVersion ((uint32_t) (pos / 1000 + 1));
        rec.beginChunk (chunk.data(), n);
        for (int i = 0; i < n; ++i)
            if (++hopPhase == 10)
            {
                hopPhase = 0;
                m.pitch = (float) (pos + i);   // the hop carries its own sample in the pitch
                m.audioHarmTargetRatio = (float) (pos + i) / 1024.0f;
                m.audioHarmJumpHoldActive = (pos + i) % 3 == 0;
                rec.hop (i, m);
            }
        vm::MidiEvent e;
        e.sampleOffset = 5;
        e.bytes[0] = 0x90;
        e.bytes[1] = (uint8_t) (c % 128);
        e.bytes[2] = 100;
        rec.sent (&e, 1);
        rec.endChunk (left.data(), right.data());
        pos += n;
    }
    check (rec.recorded() == pos, "recorded %lld of %lld", (long long) rec.recorded(), (long long) pos);

    const Snapshot s = rec.snapshot();
    bool aligned = s.controls.size() == s.hops.size();
    for (size_t i = 0; aligned && i < s.hops.size(); ++i)
        aligned = s.controls[i].ratio() == (float) s.hops[i].sample / 1024.0f
               && s.controls[i].held() == (s.hops[i].sample % 3 == 0);
    check (aligned, "audio ratio and jump hold stay aligned across wraps");
    check (s.end == pos && s.start == pos - 2000, "window [%lld, %lld) of %lld", (long long) s.start, (long long) s.end, (long long) pos);
    check (! s.trimmed, "nothing trimmed");
    bool inputOk = s.input.size() == (size_t) s.length(), harmonyOk = s.harmony.size() == (size_t) s.length();
    for (size_t k = 0; inputOk && k < s.input.size(); ++k)
        inputOk = diagUnramp (s.input[k], s.start + (int64_t) k) == s.start + (int64_t) k;
    for (size_t k = 0; harmonyOk && k < s.harmony.size(); ++k)
        harmonyOk = std::abs (s.harmony[k] - toPcm16 ((float) ((s.start + (int64_t) k) % 1000) / 2000.0f)) <= 0;
    check (inputOk, "every input sample is the one of its timecode");
    check (harmonyOk, "every harmony sample is the one of its timecode");

    check (s.hops.size() == 200, "200 hop rows in 2 s at 10 samples a hop (%d)", (int) s.hops.size());
    bool pitchOk = true;
    for (const HopRow& r : s.hops)
        pitchOk = pitchOk && (int64_t) r.pitch == r.sample;
    check (pitchOk, "every hop row is at the sample it was made");

    // 64 events in the ring of which 16 may be in flight: the newest 48 chunks
    check (s.events.size() == 48, "events kept: %d", (int) s.events.size());
    bool eventsOk = ! s.events.empty();
    for (size_t k = 0; eventsOk && k < s.events.size(); ++k)
        eventsOk = (s.events[k].sample - 5) % 37 == 0 && (k == 0 || s.events[k].sample == s.events[k - 1].sample + 37);
    check (eventsOk, "events in order, at their chunk's offset");
    check (s.eventsFrom > s.start && s.eventsFrom == s.events.front().sample, "the snapshot knows MIDI before %lld is missing", (long long) s.eventsFrom);

    // a shorter snapshot is the newest part
    const Snapshot shortOne = rec.snapshot (0.5);
    check (shortOne.end == pos && shortOne.length() == 500, "0.5 s snapshot: %lld samples", (long long) shortOne.length());
}

/** The writer runs on its own thread at full speed while snapshots are taken: each one is
    consistent (every sample and every row where its timecode says), whatever it had to trim. */
void diagConcurrent()
{
    using namespace vm::diag;
    Recorder::Layout l;
    l.sampleRate = 48000.0;
    l.hopSamples = 64;
    l.windowSec = 3.0;
    l.guardSec = 0.05;   // a small guard: the reader has to trim at times
    l.maxChunk = 256;
    Recorder rec;
    rec.allocate (l);

    std::atomic<bool> stop { false };
    std::thread writer ([&]
    {
        std::vector<float> chunk (256), out (256, 0.0f);
        vm::Engine::Meter m;
        int64_t pos = 0;
        while (! stop.load())
        {
            for (int i = 0; i < 256; ++i)
                chunk[(size_t) i] = diagRamp (pos + i);
            rec.beginChunk (chunk.data(), 256);
            for (int h = 63; h < 256; h += 64)
            {
                m.pitch = (float) ((pos + h) % 1000000);
                rec.hop (h, m);
            }
            rec.endChunk (out.data(), out.data());
            pos += 256;
        }
    });

    int consistent = 0, trimmed = 0;
    for (int round = 0; round < 40; ++round)
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
        const Snapshot s = rec.snapshot();
        bool ok = s.input.size() == (size_t) s.length();
        for (size_t k = 0; ok && k < s.input.size(); ++k)
            ok = diagUnramp (s.input[k], s.start + (int64_t) k) == s.start + (int64_t) k;
        for (size_t k = 0; ok && k < s.hops.size(); ++k)
            ok = (int64_t) s.hops[k].pitch == s.hops[k].sample % 1000000 && s.hops[k].sample >= s.start && s.hops[k].sample < s.end
              && (k == 0 || s.hops[k].sample == s.hops[k - 1].sample + 64);
        consistent += ok ? 1 : 0;
        trimmed += s.trimmed ? 1 : 0;
    }
    stop.store (true);
    writer.join();
    check (consistent == 40, "%d of 40 snapshots consistent (%d trimmed)", consistent, trimmed);
    info ("%d of 40 snapshots had to trim (guard 50 ms)", trimmed);
}

/** What AudioHost does per block, offline: chunks of 256, the hop tap, the MIDI sent, the output. */
struct DiagRun
{
    std::vector<TimedEvent> events;   ///< what the engine sent, absolute samples
    int hopSamples = 0;
};

inline DiagRun diagFeed (vm::diag::Recorder& rec, vm::Engine& engine, const std::vector<float>& input, int block,
                         const std::function<vm::Settings (int64_t)>& settingsAt, const std::function<uint32_t (int64_t)>& versionAt,
                         int64_t& pos)
{
    DiagRun r;
    r.hopSamples = engine.hopSize() * engine.decimation();
    engine.setHopTap (&rec);
    vm::MidiEventList events;
    events.reserve (4096);
    std::vector<float> left (256), right (256);
    for (size_t at = 0; at < input.size(); at += (size_t) block)
    {
        const int blockLength = (int) std::min<size_t> ((size_t) block, input.size() - at);
        const vm::Settings settings = settingsAt (pos);
        rec.setSettingsVersion (versionAt (pos));
        for (int offset = 0; offset < blockLength; offset += 256)
        {
            const int n = std::min (256, blockLength - offset);
            rec.beginChunk (input.data() + at + (size_t) offset, n);
            events.clear();
            engine.process (input.data() + at + (size_t) offset, n, settings, events, left.data(), right.data());
            rec.sent (events.data(), events.size());
            for (const vm::MidiEvent& e : events)
                r.events.push_back ({ pos + e.sampleOffset, e });
            rec.endChunk (left.data(), right.data());
            pos += n;
        }
    }
    engine.setHopTap (nullptr);
    return r;
}

inline std::vector<std::string> diagNoteLines (const std::vector<TimedEvent>& events, int64_t from, int64_t shift)
{
    std::vector<std::string> out;
    for (const TimedEvent& e : events)
    {
        const int status = e.event.bytes[0] & 0xF0;
        if (e.sample < from || (status != 0x90 && status != 0x80))
            continue;
        out.push_back (std::to_string (e.sample - shift) + " " + std::to_string (status) + " " + std::to_string (e.event.bytes[1]));
    }
    return out;
}

/** The engine's hops land on the input sample they ended on, and the MIDI where it was made. */
void diagEngineTimecode()
{
    using namespace vm::diag;
    const double fs = 44100.0;
    Synth synth (fs, 23);
    const Signal sig = synth.render ({ rest (0.3), tone (57, 0.8), rest (0.3), tone (64, 0.6), tone (69, 0.6), rest (0.5) }, Timbre());

    vm::Engine engine;
    engine.prepare (fs);
    Recorder::Layout l;
    l.sampleRate = fs;
    l.hopSamples = engine.hopSize() * engine.decimation();
    Recorder rec;
    rec.allocate (l);

    vm::Settings settings = baseSettings();
    settings.triad = true;
    settings.audioHarmony = true;
    int64_t pos = 0;
    const DiagRun run = diagFeed (rec, engine, sig.samples, 64, [&] (int64_t) { return settings; }, [] (int64_t) { return 1u; }, pos);
    const Snapshot s = rec.snapshot();
    check (s.start == 0 && s.end == (int64_t) sig.samples.size(), "the whole run is in the window");

    // hop k (from 0) ends on input sample (k + 1) * hopSamples - 1
    bool grid = ! s.hops.empty();
    for (size_t k = 0; grid && k < s.hops.size(); ++k)
        grid = s.hops[k].sample == (int64_t) (k + 1) * run.hopSamples - 1;
    check (grid, "%d hop rows on the hop grid of %d samples", (int) s.hops.size(), run.hopSamples);

    // the MIDI in the recording is what was sent, at the same samples
    std::vector<TimedEvent> recorded;
    for (const Event& e : s.events)
    {
        vm::MidiEvent m;
        m.size = (uint8_t) e.size();
        for (int i = 0; i < 3; ++i)
            m.bytes[i] = e.byte (i);
        recorded.push_back ({ e.sample, m });
    }
    check (recorded.size() == run.events.size(), "events recorded %d, sent %d", (int) recorded.size(), (int) run.events.size());
    check (diagNoteLines (recorded, 0, 0) == diagNoteLines (run.events, 0, 0), "note events at the same samples");

    // at a note-on, the hop row there shows that note sounding (the meter of the same moment)
    int matched = 0, notes = 0;
    for (const TimedEvent& e : run.events)
        if ((e.event.bytes[0] & 0xF0) == 0x90 && e.event.bytes[0] == 0x90)
        {
            ++notes;
            for (const HopRow& r : s.hops)
                if (r.sample >= e.sample)
                {
                    matched += r.note == e.event.bytes[1] && r.has (HopRow::midiOut) ? 1 : 0;
                    break;
                }
        }
    check (notes == 3 && matched == notes, "%d of %d note-ons have their hop row showing the note", matched, notes);

    // the harmonizer's output is in the harmony ring where the notes are (not silent)
    double energy = 0.0;
    for (int16_t v : s.harmony)
        energy += (double) v * v;
    check (energy > 0.0, "the harmony track has the harmonizer's sound");
}

/** Export, read back and replay as violinmidi_wav does (fresh engine, 64-sample blocks, settings.txt). */
inline std::vector<TimedEvent> diagReplay (const std::string& folder, double& rate, vm::Settings& settings)
{
    std::vector<float> samples;
    std::string error;
    check (vm::wav::read (folder + "/input.wav", samples, rate, &error), "input.wav reads back: %s", error.c_str());
    std::ifstream file (folder + "/settings.txt", std::ios::binary);
    const std::string text ((std::istreambuf_iterator<char> (file)), std::istreambuf_iterator<char>());
    std::vector<std::string> unknown;
    check (vm::settingsfile::fromText (text, settings, &unknown), "settings.txt reads back");
    check (unknown.empty(), "settings.txt has only known keys (%d unknown)", (int) unknown.size());

    vm::Engine engine;
    engine.prepare (rate);
    vm::MidiEventList out;
    out.reserve (4096);
    std::vector<TimedEvent> events;
    for (size_t pos = 0; pos < samples.size(); pos += 64)
    {
        const int n = (int) std::min<size_t> (64, samples.size() - pos);
        out.clear();
        engine.process (samples.data() + pos, n, settings, out);
        for (const vm::MidiEvent& e : out)
            events.push_back ({ (long long) pos + e.sampleOffset, e });
    }
    return events;
}

inline std::vector<std::string> diagCsvNoteLines (const std::string& path, int64_t from)
{
    std::vector<std::string> out;
    std::ifstream file (path);
    std::string line;
    std::getline (file, line);   // header
    while (std::getline (file, line))
    {
        std::stringstream row (line);
        std::string cell[6];
        for (auto& c : cell)
            std::getline (row, c, ',');
        const int status = std::atoi (cell[3].c_str()) & 0xF0;
        const long long wavSample = std::atoll (cell[1].c_str());
        if (wavSample < from || (status != 0x90 && status != 0x80))
            continue;
        out.push_back (std::to_string (wavSample) + " " + std::to_string (status) + " " + cell[4]);
    }
    return out;
}

void diagExportReplay()
{
    using namespace vm::diag;
    const double fs = 44100.0;
    Synth synth (fs, 7);
    const Signal sig = synth.render ({ rest (0.4), tone (55, 0.7), tone (62, 0.5), rest (0.6), tone (67, 0.9, -24.0),
                                       tone (71, 0.4), rest (0.7), tone (60, 1.0), rest (0.5) }, Timbre());

    vm::Engine engine;
    engine.prepare (fs);
    Recorder::Layout l;
    l.sampleRate = fs;
    l.hopSamples = engine.hopSize() * engine.decimation();
    l.windowSec = 4.0;   // shorter than the run: the export starts in the middle
    Recorder rec;
    rec.allocate (l);
    SettingsLog log;

    // the settings change once in the middle (a gate move)
    vm::Settings a = baseSettings();
    a.triad = true;
    a.audioHarmony = true;
    vm::Settings b = a;
    b.gateDb = -47.0f;
    const uint32_t va = log.note (a, 0);
    check (log.note (a, 10) == va, "the same settings keep their version");
    const int64_t change = (int64_t) (4.6 * fs);   // during the last note
    int64_t pos = 0;
    uint32_t vb = 0;
    const DiagRun run = diagFeed (rec, engine, sig.samples, 128,
                                  [&] (int64_t p) { return p < change ? a : b; },
                                  [&] (int64_t p) { if (p >= change && vb == 0) vb = log.note (b, p); return p < change ? va : vb; },
                                  pos);
    check (vb == va + 1 && log.size() == 2, "a change is a new version (%u, %u, %d kept)", va, vb, (int) log.size());
    log.prune (0);
    check (log.size() == 2, "pruning before both keeps both");

    // 1. the whole run (5 s window, the run is 5.6 s: the export starts at about 1.6 s)
    const Snapshot s = rec.snapshot();
    check (s.start > 0 && std::abs (s.seconds() - 4.0) < 0.01, "a 4 s window from %lld", (long long) s.start);
    const std::string folder = vm::calib::detail::temporaryFolder ("viologic-diag-test");
    ExportInfo meta;
    meta.appVersion = "test";
    meta.created = "2026-12-12 12-00-00";
    meta.bufferSize = 128;
    std::string error;
    std::atomic<float> progress { 0.0f };
    check (writeFolder (folder, s, log, meta, error, &progress), "export: %s", error.c_str());
    check (progress.load() >= 1.0f, "progress reaches 100 %%");
    for (const char* name : { "input.wav", "harmony.wav", "tracking.csv", "midi.csv", "midi.mid", "settings.txt",
                              "settings-changes.csv", "info.json" })
        check (vm::calib::detail::exists (folder + "/" + name), "%s written", name);

    // tracking.csv: one row per hop, the header and the timecode columns
    {
        std::ifstream file (folder + "/tracking.csv");
        std::string line;
        int rows = -1;
        std::string firstRow;
        while (std::getline (file, line))
        {
            if (rows == -1)
                check (line.find ("AudioHarmTargetRatio,AudioHarmJumpHoldActive") != std::string::npos, "audio controls exported");
            if (rows == 0)
                firstRow = line;
            ++rows;
        }
        check (rows == (int) s.hops.size(), "tracking.csv: %d rows for %d hops", rows, (int) s.hops.size());
        check (firstRow.rfind (std::to_string (s.hops.front().sample) + "," + std::to_string (s.hops.front().sample - s.start) + ",", 0) == 0,
               "tracking.csv starts at the first hop's timecode: %s", firstRow.substr (0, 40).c_str());
    }

    // settings.txt is the version in force at the start; the change is listed with its timecode
    {
        std::ifstream file (folder + "/settings-changes.csv");
        std::string header, row;
        std::getline (file, header);
        std::getline (file, row);
        check (row.find (",gateDb,-45,-47") != std::string::npos, "the gate change is listed: %s", row.c_str());
        const long long at = std::atoll (row.c_str());
        check (at >= change && at < change + 128 + l.hopSamples, "at the hop after the change (%lld, change at %lld)", at, (long long) change);
    }

    // 2. replay as violinmidi_wav does: the export starts in a pause, on the live hop grid, so every
    //    note up to the settings change comes back at the same sample
    double rate = 0.0;
    vm::Settings replaySettings;
    const std::vector<TimedEvent> replay = diagReplay (folder, rate, replaySettings);
    check (rate == fs, "the rate comes back");
    check (std::abs (replaySettings.gateDb - a.gateDb) < 1.0e-4f && replaySettings.triad, "settings.txt holds the settings at the start");
    check (s.hops.front().sample == s.start + l.hopSamples - 1, "the window starts right after a hop (first row at %lld, start %lld)",
           (long long) s.hops.front().sample, (long long) s.start);
    std::vector<std::string> want = diagCsvNoteLines (folder + "/midi.csv", 0), got = diagNoteLines (replay, 0, 0);
    const auto beforeChange = [&] (const std::string& x) { return std::atoll (x.c_str()) >= change - s.start; };
    want.erase (std::remove_if (want.begin(), want.end(), beforeChange), want.end());
    got.erase (std::remove_if (got.begin(), got.end(), beforeChange), got.end());
    check (want.size() >= 4 && want == got, "replay from %.2f s: %d recorded and %d replayed note events before the change",
           (double) s.start / fs, (int) want.size(), (int) got.size());
    if (gVerbose || want != got)
        for (size_t k = 0; k < std::max (want.size(), got.size()); ++k)
            info ("%s | %s", k < want.size() ? want[k].c_str() : "-", k < got.size() ? got[k].c_str() : "-");

    // 3. a run without a change, window over all of it: the replay is exact from the first sample
    {
        vm::Engine e2;
        e2.prepare (fs);
        Recorder::Layout l2 = l;
        l2.windowSec = 10.0;
        Recorder r2;
        r2.allocate (l2);
        SettingsLog log2;
        const uint32_t v2 = log2.note (a, 0);
        int64_t p2 = 0;
        // as an audio interface delivers it: 24-bit values (CoreAudio's floats are exact 24-bit numbers then)
        std::vector<float> input24 (sig.samples.size());
        for (size_t k = 0; k < input24.size(); ++k)
            input24[k] = fromPcm24 (toPcm24 (sig.samples[k]));
        const DiagRun run2 = diagFeed (r2, e2, input24, 256, [&] (int64_t) { return a; }, [&] (int64_t) { return v2; }, p2);
        const Snapshot s2 = r2.snapshot();
        const std::string folder2 = vm::calib::detail::temporaryFolder ("viologic-diag-test-full");
        check (writeFolder (folder2, s2, log2, meta, error), "export 2: %s", error.c_str());
        double rate2 = 0.0;
        vm::Settings settings2;
        const std::vector<TimedEvent> replay2 = diagReplay (folder2, rate2, settings2);
        const auto recordedNotes = diagCsvNoteLines (folder2 + "/midi.csv", 0);
        const auto replayedNotes = diagNoteLines (replay2, 0, 0);
        check (! recordedNotes.empty() && recordedNotes == replayedNotes, "replay of the full window: %d recorded, %d replayed note events",
               (int) recordedNotes.size(), (int) replayedNotes.size());
        check (recordedNotes == diagNoteLines (run2.events, 0, 0), "midi.csv is what was sent");
        // every message, not only the notes: the replay sends the same bytes at the same samples
        std::ifstream file (folder2 + "/midi.csv");
        std::string line;
        std::getline (file, line);
        std::multiset<std::string> recordedAll, replayedAll;
        while (std::getline (file, line))
        {
            std::stringstream row (line);
            std::string cell[6];
            for (auto& c : cell)
                std::getline (row, c, ',');
            recordedAll.insert (cell[1] + " " + cell[3] + " " + cell[4] + " " + cell[5]);
        }
        for (const TimedEvent& e : replay2)
            replayedAll.insert (std::to_string (e.sample) + " " + std::to_string (e.event.bytes[0]) + " "
                                + std::to_string (e.event.bytes[1]) + " " + std::to_string (e.event.bytes[2]));
        std::vector<std::string> onlyRecorded, onlyReplayed;
        std::set_difference (recordedAll.begin(), recordedAll.end(), replayedAll.begin(), replayedAll.end(), std::back_inserter (onlyRecorded));
        std::set_difference (replayedAll.begin(), replayedAll.end(), recordedAll.begin(), recordedAll.end(), std::back_inserter (onlyReplayed));
        check (onlyRecorded.empty() && onlyReplayed.empty(), "all %d messages replay identically (%d only recorded, %d only replayed)",
               (int) recordedAll.size(), (int) onlyRecorded.size(), (int) onlyReplayed.size());
        for (size_t k = 0; k < std::min<size_t> (6, std::max (onlyRecorded.size(), onlyReplayed.size())); ++k)
            info ("%s | %s", k < onlyRecorded.size() ? onlyRecorded[k].c_str() : "-", k < onlyReplayed.size() ? onlyReplayed[k].c_str() : "-");
        vm::calib::detail::removeFolder (folder2);
    }

    // 4. the midi file is a valid SMF with one track
    {
        std::ifstream file (folder + "/midi.mid", std::ios::binary);
        const std::string mid ((std::istreambuf_iterator<char> (file)), std::istreambuf_iterator<char>());
        check (mid.size() > 22 && mid.compare (0, 4, "MThd") == 0 && mid.compare (14, 4, "MTrk") == 0, "midi.mid is a MIDI file");
        const uint32_t length = ((uint32_t) (uint8_t) mid[18] << 24) | ((uint32_t) (uint8_t) mid[19] << 16)
                              | ((uint32_t) (uint8_t) mid[20] << 8) | (uint32_t) (uint8_t) mid[21];
        check (mid.size() == 22 + length && mid.compare (mid.size() - 3, 3, std::string ("\xFF\x2F\x00", 3)) == 0, "its track is complete");
    }
    vm::calib::detail::removeFolder (folder);
    (void) run;
}

void diagSettingsLog()
{
    using namespace vm::diag;
    SettingsLog log;
    vm::Settings s;
    const uint32_t v1 = log.note (s, 0);
    check (v1 == 1 && log.note (s, 100) == 1, "versions start at 1, the same settings keep theirs");
    s.enabled = false;
    const uint32_t v2 = log.note (s, 200);
    check (v2 == 2, "the master switch is a change (it is not in toText)");
    s.freezeHarmony = true;
    check (log.note (s, 300) == 3, "a freeze is a change");
    s.keyRoot = 7;
    check (log.note (s, 400) == 4 && log.size() == 4, "four versions");
    log.prune (350);
    check (log.size() == 2 && log.find (3, nullptr, nullptr) && ! log.find (2, nullptr, nullptr), "pruning keeps the one in force at 350");
    vm::Settings back;
    std::string text;
    check (log.find (4, &back, &text) && back.keyRoot == 7 && ! back.enabled, "a version gives its settings back");
    const auto pairs = SettingsLog::pairs (text);
    bool hasEnabled = false, hasKey = false;
    for (const auto& [key, value] : pairs)
    {
        hasEnabled = hasEnabled || (key == "enabled" && value == "0");
        hasKey = hasKey || (key == "keyRoot" && value == "7");
    }
    check (hasEnabled && hasKey, "the text lists engine and app keys");
    vm::Settings parsed;
    std::vector<std::string> unknown;
    check (vm::settingsfile::fromText (text, parsed, &unknown) && unknown.empty() && parsed.keyRoot == 7 && parsed.enabled,
           "the tools read the text; the app-only lines are comments to them");
    log.restart();
    check (log.size() == 1 && log.current() == 4, "a new recording keeps the version in force");
}
