// ViolinMIDI core - 2.3: writes a diagnosis snapshot (DiagRing.h) to a folder. Header only.
//
//   input.wav             raw input, 24-bit mono at the device rate (the engine's input, before the gain)
//   harmony.wav           the audio harmonizer's output, 16-bit mono ((L + R) / 2)
//   tracking.csv          one row per analysis hop: the timecode and every meter field
//   midi.csv, midi.mid    the MIDI messages sent
//   settings.txt          the settings in force at the first sample ("violinmidi_wav input.wav --settings settings.txt")
//   settings-changes.csv  every setting that changed inside the window, with its timecode
//   info.json             rate, devices, the window on the timecode, device starts, dropouts
//
// Timecode: `sample` columns count input samples since the recording began; `wav_sample` is the
// same moment as an index into the two WAV files; `time_s` = wav_sample / sample rate.
#pragma once

#include "DiagRing.h"

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace vm
{
namespace diag
{

struct ExportInfo
{
    std::string appVersion;
    std::string created;        ///< local date and time, e.g. "2026-12-12 21-04-33"
    std::string inputDevice, outputDevice;
    int bufferSize = 0;
    std::string midiPort;       ///< the virtual MIDI port the messages went to ("" = none was open)
};

namespace detail
{
    /** A number in the C locale (a decimal point whatever the process' locale). */
    inline std::string num (double v, int decimals)
    {
        char buffer[64];
        std::snprintf (buffer, sizeof (buffer), "%.*f", decimals, v);
        for (char* c = buffer; *c != 0; ++c)
            if (*c == ',')
                *c = '.';
        return buffer;
    }

    inline std::string jsonString (const std::string& s)
    {
        std::string out = "\"";
        for (const char c : s)
        {
            if (c == '"' || c == '\\')       { out += '\\'; out += c; }
            else if (c == '\n')              out += "\\n";
            else if ((unsigned char) c < 0x20) { char b[8]; std::snprintf (b, sizeof (b), "\\u%04x", (unsigned) c); out += b; }
            else                             out += c;
        }
        return out + "\"";
    }

    inline void putU32 (std::string& out, uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
            out += (char) ((v >> (8 * i)) & 0xFF);
    }
    inline void putU16 (std::string& out, uint16_t v)
    {
        out += (char) (v & 0xFF);
        out += (char) ((v >> 8) & 0xFF);
    }

    /** Mono PCM; the samples are already little-endian bytes. */
    inline bool writeWav (const std::string& path, const void* data, size_t bytes, int bits, double rate)
    {
        const uint32_t sr = (uint32_t) std::lround (rate > 0.0 ? rate : 48000.0);
        const uint32_t block = (uint32_t) bits / 8u;
        std::string head = "RIFF";
        putU32 (head, (uint32_t) (36 + bytes + (bytes & 1u)));
        head += "WAVEfmt ";
        putU32 (head, 16);
        putU16 (head, 1);   // PCM
        putU16 (head, 1);   // mono
        putU32 (head, sr);
        putU32 (head, sr * block);
        putU16 (head, (uint16_t) block);
        putU16 (head, (uint16_t) bits);
        head += "data";
        putU32 (head, (uint32_t) bytes);

        std::ofstream file (path, std::ios::binary | std::ios::trunc);
        if (! file)
            return false;
        file.write (head.data(), (std::streamsize) head.size());
        file.write (static_cast<const char*> (data), (std::streamsize) bytes);
        if (bytes & 1u)
            file.put (0);
        return static_cast<bool> (file.flush());
    }

    inline const char* silentName (int why)
    {
        static const char* names[] = { "", "no_pitch", "jump_guard", "octave_guard", "key_filter", "uncertain", "bleed", "other" };
        return why >= 0 && why < 8 ? names[why] : "?";
    }

    inline std::string noteName (int note)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        if (note < 0 || note > 127)
            return "";
        return std::string (names[note % 12]) + std::to_string (note / 12 - 1);
    }

    /** "note_on", "cc" ... and a readable text of one MIDI message. */
    inline void describe (const Event& e, std::string& type, std::string& text)
    {
        const int status = e.byte (0) & 0xF0, d1 = e.byte (1), d2 = e.byte (2);
        switch (status)
        {
            case 0x90: type = d2 > 0 ? "note_on" : "note_off"; text = noteName (d1) + " vel " + std::to_string (d2); break;
            case 0x80: type = "note_off";      text = noteName (d1); break;
            case 0xB0: type = "cc";            text = "cc" + std::to_string (d1) + " = " + std::to_string (d2); break;
            case 0xE0: type = "pitch_bend";    text = std::to_string ((d1 | (d2 << 7)) - 8192); break;
            case 0xD0: type = "pressure";      text = std::to_string (d1); break;
            case 0xA0: type = "poly_pressure"; text = noteName (d1) + " " + std::to_string (d2); break;
            case 0xC0: type = "program";       text = std::to_string (d1); break;
            default:   type = "other";         text.clear(); break;
        }
    }

    inline void varLen (std::string& out, uint32_t v)
    {
        char bytes[5];
        int n = 0;
        bytes[n++] = (char) (v & 0x7F);
        while ((v >>= 7) != 0)
            bytes[n++] = (char) ((v & 0x7F) | 0x80);
        while (n > 0)
            out += bytes[--n];
    }

    /** Standard MIDI file, format 0, 960 ticks per quarter at 120 bpm (1920 ticks per second). */
    inline std::string midiFile (const Snapshot& s)
    {
        std::string track;
        // tempo: 500000 us per quarter
        track += '\0';
        track += "\xFF\x51\x03";
        track += (char) 0x07; track += (char) 0xA1; track += (char) 0x20;
        uint32_t lastTick = 0;
        for (const Event& e : s.events)
        {
            if (e.kind != Event::midi || e.size() < 1 || (e.byte (0) & 0x80) == 0 || e.byte (0) >= 0xF0)
                continue;
            const double sec = (double) (e.sample - s.start) / s.sampleRate;
            const uint32_t tick = std::max (lastTick, (uint32_t) std::lround (sec * 1920.0));
            varLen (track, tick - lastTick);
            lastTick = tick;
            for (int i = 0; i < e.size(); ++i)
                track += (char) e.byte (i);
        }
        track += '\0';
        track += "\xFF\x2F";
        track += '\0';

        std::string out = "MThd";
        out += std::string ("\0\0\0\x06\0\0\0\x01", 8);
        out += (char) (960 >> 8);
        out += (char) (960 & 0xFF);
        out += "MTrk";
        const uint32_t n = (uint32_t) track.size();
        out += (char) ((n >> 24) & 0xFF); out += (char) ((n >> 16) & 0xFF); out += (char) ((n >> 8) & 0xFF); out += (char) (n & 0xFF);
        return out + track;
    }

    inline bool writeText (const std::string& path, const std::string& text)
    {
        std::ofstream file (path, std::ios::binary | std::ios::trunc);
        if (! file)
            return false;
        file.write (text.data(), (std::streamsize) text.size());
        return static_cast<bool> (file.flush());
    }

    /** The settings of a version, or of the nearest kept one before it (true if exact). */
    inline bool settingsOf (const SettingsLog& log, uint32_t version, Settings& s)
    {
        if (log.find (version, &s, nullptr))
            return true;
        for (uint32_t v = version; v > 0; --v)
            if (log.find (v - 1, &s, nullptr))
                return false;
        s = Settings();
        return false;
    }
}

/** Writes the folder (created if needed). `progress` 0..1 if given. False with `error` on failure. */
inline bool writeFolder (const std::string& folder, const Snapshot& s, const SettingsLog& log, const ExportInfo& info,
                         std::string& error, std::atomic<float>* progress = nullptr)
{
    namespace fs = std::filesystem;
    using namespace detail;
    const auto step = [progress] (float v) { if (progress != nullptr) progress->store (v); };
    const auto path = [&folder] (const char* name) { return (fs::path (folder) / name).string(); };
    const auto fail = [&error] (const std::string& why) { error = why; return false; };

    std::error_code ec;
    fs::create_directories (fs::path (folder), ec);
    if (ec)
        return fail ("cannot create the folder: " + ec.message());
    step (0.02f);

    if (! writeWav (path ("input.wav"), s.input.data(), s.input.size() * sizeof (Pcm24), 24, s.sampleRate))
        return fail ("cannot write input.wav");
    step (0.40f);
    if (! writeWav (path ("harmony.wav"), s.harmony.data(), s.harmony.size() * sizeof (int16_t), 16, s.sampleRate))
        return fail ("cannot write harmony.wav");
    step (0.60f);

    // the settings of every version in the window: in force at the start, then each change
    const uint32_t startVersion = ! s.hops.empty() ? s.hops.front().settings : log.current();
    std::map<uint32_t, Settings> versions;
    bool allKept = true;
    {
        Settings first;
        allKept = settingsOf (log, startVersion, first) && allKept;
        versions[startVersion] = first;
        for (const HopRow& r : s.hops)
            if (versions.find (r.settings) == versions.end())
            {
                Settings v;
                allKept = settingsOf (log, r.settings, v) && allKept;
                versions[r.settings] = v;
            }
    }

    {
        // written in pieces: 10 minutes are about 450000 rows (50 MB)
        std::ofstream file (path ("tracking.csv"), std::ios::binary | std::ios::trunc);
        std::string csv = "sample,wav_sample,time_s,settings,detection,level_db,clarity,voiced,pitch,note,active,held,output_pitch,"
                          "note2,pitch2,frozen_note,jump_blocked,gliss_held,midi_out,audio_out,silent,harmony_clip,triad,audio_voices,chord_root,"
                          "open_string_decay_active,detected_fopen_hz,detected_fsum_hz,calculated_ftarget_hz,ftarget_confirmed,"
                          "AudioHarmTargetRatio,AudioHarmJumpHoldActive\n";
        csv.reserve (1u << 20);
        std::map<uint32_t, bool> detection;
        for (const auto& [version, settings] : versions)
            detection[version] = settings.enabled;
        size_t done = 0;
        const auto flag = [] (bool b) { return b ? ",1" : ",0"; };
        for (const HopRow& r : s.hops)
        {
            const int64_t w = r.sample - s.start;
            csv += std::to_string (r.sample) + ',' + std::to_string (w) + ',' + num ((double) w / s.sampleRate, 6);
            csv += ',' + std::to_string (r.settings);
            csv += flag (detection[r.settings]);
            csv += ',' + num (r.levelDb, 2) + ',' + num (r.clarity, 4);
            csv += flag (r.has (HopRow::voiced));
            csv += ',' + num (r.pitch, 3) + ',' + std::to_string (r.note);
            csv += flag (r.has (HopRow::active));
            csv += flag (r.has (HopRow::held));
            csv += ',' + num (r.outputPitch, 3) + ',' + std::to_string (r.note2) + ',' + num (r.pitch2 / 100.0, 2);
            csv += ',' + std::to_string (r.frozenNote);
            csv += flag (r.has (HopRow::jumpBlocked));
            csv += flag (r.has (HopRow::glissHeld));
            csv += flag (r.has (HopRow::midiOut));
            csv += flag (r.has (HopRow::audioOut));
            csv += ',' + std::string (silentName (r.silentWhy));
            csv += flag (r.has (HopRow::harmonyClip));
            csv += ',';
            for (int i = 0; i < r.triadCount; ++i)
                csv += (i > 0 ? " " : "") + std::to_string (r.triad[i]);
            csv += ',';
            for (int i = 0; i < r.audioVoiceCount; ++i)
                csv += (i > 0 ? " " : "") + num (r.audioVoice[i] / 100.0, 2);
            csv += ',' + std::to_string (r.chordRoot);
            // 2.4: OpenStringDecayActive, DetectedFOpen, DetectedFSum, CalculatedFTarget (Hz, empty = none)
            {
                const double open = hzOfCenti (r.bleedOpen), sum = hzOfCenti (r.bleedSum);
                csv += flag (r.bleedOpen != 0);
                csv += ',' + (open > 0.0 ? num (open, 2) : std::string());
                csv += ',' + (sum > 0.0 ? num (sum, 2) : std::string());
                csv += ',' + (sum > 0.0 && open > 0.0 ? num (sum - open, 2) : std::string());
                csv += flag (r.bleedSum > 0);
            }
            const auto pitch = done < s.controls.size() ? s.controls[done] : PitchControl {};
            csv += ',' + num (pitch.ratio(), 7);
            csv += flag (pitch.held());
            csv += '\n';
            if (csv.size() > (1u << 20) - 1024)
            {
                file.write (csv.data(), (std::streamsize) csv.size());
                csv.clear();
                step (0.60f + 0.25f * (float) done / (float) s.hops.size());
            }
            ++done;
        }
        file.write (csv.data(), (std::streamsize) csv.size());
        if (! file.flush())
            return fail ("cannot write tracking.csv");
    }
    step (0.85f);

    int midiCount = 0;
    std::vector<std::string> starts, dropouts;
    {
        std::string csv = "sample,wav_sample,time_s,status,data1,data2,type,channel,text\n";
        for (const Event& e : s.events)
        {
            const int64_t w = e.sample - s.start;
            const std::string at = std::to_string (e.sample) + ',' + std::to_string (w) + ',' + num ((double) w / s.sampleRate, 6);
            if (e.kind == Event::deviceStart)
                starts.push_back ("{\"sample\": " + std::to_string (e.sample) + ", \"bufferSize\": " + std::to_string (e.data) + "}");
            if (e.kind == Event::dropout)
                dropouts.push_back ("{\"sample\": " + std::to_string (e.sample) + ", \"kind\": "
                                    + jsonString (e.data == 1 ? "late" : "overrun") + "}");
            if (e.kind != Event::midi)
                continue;
            ++midiCount;
            std::string type, text;
            describe (e, type, text);
            csv += at + ',' + std::to_string (e.byte (0)) + ',' + std::to_string (e.size() > 1 ? e.byte (1) : 0) + ','
                 + std::to_string (e.size() > 2 ? e.byte (2) : 0) + ',' + type + ',' + std::to_string ((e.byte (0) & 0x0F) + 1)
                 + ',' + text + '\n';
        }
        if (! writeText (path ("midi.csv"), csv) || ! writeText (path ("midi.mid"), midiFile (s)))
            return fail ("cannot write midi.csv / midi.mid");
    }

    int changeCount = 0;
    {
        std::string head = "# VioLogic Diagnose: settings in force at the first sample of input.wav (version "
                         + std::to_string (startVersion) + (allKept ? "" : ", nearest kept") + ")\n";
        head += "# replay: violinmidi_wav input.wav --settings settings.txt\n";
        if (! writeText (path ("settings.txt"), head + SettingsLog::text (versions[startVersion])))
            return fail ("cannot write settings.txt");

        std::string csv = "sample,wav_sample,time_s,version,key,old,new\n";
        uint32_t current = startVersion;
        for (const HopRow& r : s.hops)
        {
            if (r.settings == current)
                continue;
            const auto before = SettingsLog::pairs (SettingsLog::text (versions[current]));
            const auto after = SettingsLog::pairs (SettingsLog::text (versions[r.settings]));
            std::map<std::string, std::string> old (before.begin(), before.end());
            const int64_t w = r.sample - s.start;
            for (const auto& [key, value] : after)
            {
                const auto it = old.find (key);
                if (it != old.end() && it->second == value)
                    continue;
                csv += std::to_string (r.sample) + ',' + std::to_string (w) + ',' + num ((double) w / s.sampleRate, 6) + ','
                     + std::to_string (r.settings) + ',' + key + ',' + (it != old.end() ? it->second : "") + ',' + value + '\n';
                ++changeCount;
            }
            current = r.settings;
        }
        if (! writeText (path ("settings-changes.csv"), csv))
            return fail ("cannot write settings-changes.csv");
    }

    {
        const auto join = [] (const std::vector<std::string>& items)
        {
            std::string out;
            for (size_t i = 0; i < items.size(); ++i)
                out += (i > 0 ? ", " : "") + items[i];
            return "[" + out + "]";
        };
        std::string j = "{\n";
        j += "  \"app\": \"VioLogic\",\n";
        j += "  \"version\": " + jsonString (info.appVersion) + ",\n";
        j += "  \"created\": " + jsonString (info.created) + ",\n";
        j += "  \"sampleRate\": " + num (s.sampleRate, 0) + ",\n";
        j += "  \"bufferSize\": " + std::to_string (info.bufferSize) + ",\n";
        j += "  \"inputDevice\": " + jsonString (info.inputDevice) + ",\n";
        j += "  \"outputDevice\": " + jsonString (info.outputDevice) + ",\n";
        j += "  \"midiPort\": " + jsonString (info.midiPort) + ",\n";
        j += "  \"timecode\": " + jsonString ("sample = input samples since the recording began (at the audio device's start; "
                                              "it goes on across device restarts at the same rate, see deviceStarts). "
                                              "wav_sample = sample - startSample is the index into input.wav and harmony.wav; "
                                              "time_s = wav_sample / sampleRate. A hop row's sample is the last input sample "
                                              "of that analysis hop; a MIDI message's sample is where the engine produced it.") + ",\n";
        j += "  \"startSample\": " + std::to_string (s.start) + ",\n";
        j += "  \"endSample\": " + std::to_string (s.end) + ",\n";
        j += "  \"lengthSamples\": " + std::to_string (s.length()) + ",\n";
        j += "  \"lengthSec\": " + num (s.seconds(), 3) + ",\n";
        j += "  \"trimmed\": " + std::string (s.trimmed ? "true" : "false") + ",\n";
        j += "  \"input\": \"input.wav: 24-bit PCM mono, the first active input channel before the input gain, as the engine gets it\",\n";
        j += "  \"harmony\": \"harmony.wav: 16-bit PCM mono, (left + right) / 2 of the audio harmonizer's output; silence while it is off\",\n";
        j += "  \"hops\": " + std::to_string (s.hops.size()) + ",\n";
        j += "  \"midiMessages\": " + std::to_string (midiCount) + ",\n";
        j += "  \"midiComplete\": " + std::string (s.eventsFrom <= s.start ? "true" : "false") + ",\n";
        j += "  \"midiFromSample\": " + std::to_string (std::max (s.start, s.eventsFrom)) + ",\n";
        j += "  \"settingsVersionAtStart\": " + std::to_string (startVersion) + ",\n";
        j += "  \"settingsChanges\": " + std::to_string (changeCount) + ",\n";
        j += "  \"settingsAllKept\": " + std::string (allKept ? "true" : "false") + ",\n";
        j += "  \"deviceStarts\": " + join (starts) + ",\n";
        j += "  \"dropouts\": " + join (dropouts) + ",\n";
        j += "  \"replay\": [\"violinmidi_wav input.wav --settings settings.txt\", "
             "\"violinmidi_harmonize input.wav out.wav --settings settings.txt --engine\"],\n";
        j += "  \"replayNote\": \"The engine of the app had been running before the first sample: the replay can differ "
             "until the first pause, and from every settings change or device start on (settings-changes.csv, deviceStarts).\"\n";
        j += "}\n";
        if (! writeText (path ("info.json"), j))
            return fail ("cannot write info.json");
    }
    step (1.0f);
    return true;
}

} // namespace diag
} // namespace vm
