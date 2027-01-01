// Migration and independent audio filtering in 3.1.
#pragma once

namespace update31
{
inline void presets()
{
    using namespace vm::settingsfile;
    vm::Settings s;
    const std::string legacy = "doubleString=1\ndoubleChannel=7\nartifactRumble=1\nartifactGate=0\n"
                               "harmonyOffset=-0.3\ngainDb=7\ntriadChannel=12\nglissLock=1\n";
    check (fromText (legacy, s) && ! s.artifactRumble && ! s.artifactGate
           && s.triadChannel == 12 && std::abs (s.inputGainDb - 7) < 1e-5 && s.glissLock
           && std::abs (s.harmonyOffset + .3f) < 1e-5 && ! s.splitChordChannels,
           "3.0 preset keeps the monitor, offset, channel and gain, and bypasses a dormant rumble filter");
    check (! find ("doubleString") && ! find ("doubleChannel") && toText (s).find ("doubleString=") == std::string::npos,
           "retired second note cannot be reactivated or saved");
    s.artifactRumble = true;
    vm::Settings saved;
    check (fromText (toText (s), saved) && saved.artifactRumble && ! saved.artifactGate,
           "3.1 preset keeps a standalone rumble filter");
    saved = {};
    check (fromText (legacy + "artifactGate=1\n", saved) && saved.artifactGate && saved.artifactRumble,
           "old active rumble and scratch filters are retained");
}

inline void filters()
{
    for (int rate : { 44100, 48000, 96000 })
    {
        vm::ArtifactGate gate;
        gate.prepare (rate);
        vm::Settings s;
        s.artifactGate = false;
        for (bool on : { false, true })
        {
            s.artifactRumble = on;
            for (float freq : { 30.f, 880.f })
            {
                double input = 0, output = 0;
                for (int hop = 0; hop < 400; ++hop)
                {
                    float x[64], y[64];
                    for (int i = 0; i < 64; ++i)
                        x[i] = (float) (.1 * std::sin (6.28318530718 * freq * (hop * 64 + i) / rate));
                    gate.process (x, y, 64, s, 196);
                    if (hop > 200)
                        for (int i = 0; i < 64; ++i) { input += x[i] * x[i]; output += y[i] * y[i]; }
                }
                const double gain = std::sqrt (output / input);
                check ((on && freq < 50 ? gain < .04 : std::abs (gain - 1) < .005) && gate.activity() < 1e-6,
                       "independent rumble filter, %d Hz, %g Hz tone, enabled %d, gain %.5f", rate, freq, on, gain);
            }
        }
    }
}
} // namespace update31
