// The MIDI offset can attenuate shifted audio voices without attenuating either kind of root.
#pragma once

namespace
{
constexpr int kOffsetFs = 48000, kOffsetBlock = 64;
constexpr double kOffsetPi = 3.14159265358979323846;

std::vector<float> offsetTone (double end)
{
    std::vector<float> in (2 * kOffsetFs);
    for (size_t i = 0; i < in.size(); ++i)
    {
        const double t = (double) i / kOffsetFs;
        const double env = std::clamp (std::min (t - 0.05, end - t) / 0.025, 0.0, 1.0);
        in[i] = (float) (0.075 * env * std::sin (2.0 * kOffsetPi * 440.0 * t));
    }
    return in;
}

struct OffsetRender
{
    std::vector<float> left, right;
    std::vector<TimedEvent> events;
};

vm::Settings offsetSettings (bool octaves, bool wet)
{
    vm::Settings s;
    s.audioHarmony = s.triad = true;
    s.dryKill = wet;
    s.doubleString = octaves;
    s.voicing = vm::scale::kFreeVoicing;
    s.freeVoicing = vm::scale::maskBit (0) | vm::scale::maskBit (-12);
    s.harmonyMode = vm::HarmonyMode::Chromatic;
    s.dropVoicing = false;
    s.ensemble = 0.0f;
    s.stereoSpread = 0.0f;
    s.piezoTame = s.lowPresenceDb = 0.0f;
    s.harmonyGainDb = -4.0f;
    s.harmonyTrimDb = -3.0f;
    s.harmonyLevelCurve = vm::curve::flat (2.0f);
    return s;
}

OffsetRender offsetRender (const std::vector<float>& in, vm::Settings s, bool freeze = false,
                           double linkAt = -1.0)
{
    vm::Engine e;
    e.prepare (kOffsetFs);
    OffsetRender rendered;
    rendered.left.resize (in.size());
    rendered.right.resize (in.size());
    vm::MidiEventList out;
    out.reserve (e.maxEventsFor (kOffsetBlock));
    for (size_t i = 0; i + kOffsetBlock <= in.size(); i += kOffsetBlock)
    {
        const double t = (double) i / kOffsetFs;
        if (freeze)
            s.freezeHarmony = t >= 0.65;
        if (linkAt >= 0.0)
            s.harmonyOffsetAudio = t >= linkAt;
        out.clear();
        // This is the same entry point (including the audio output) as AudioHost.
        e.process (in.data() + i, kOffsetBlock, s, out, rendered.left.data() + i, rendered.right.data() + i);
        for (const auto& event : out)
            rendered.events.push_back ({ (long long) i + event.sampleOffset, event });
    }
    return rendered;
}

bool sameOffsetMidi (const OffsetRender& a, const OffsetRender& b)
{
    return a.events.size() == b.events.size()
        && std::equal (a.events.begin(), a.events.end(), b.events.begin(), [] (const TimedEvent& x, const TimedEvent& y)
        {
            return x.sample == y.sample && x.event.size == y.event.size
                && std::equal (x.event.bytes, x.event.bytes + x.event.size, y.event.bytes);
        });
}

void audioOffsetRoutedGain()
{
    const auto in = offsetTone (1.3);
    for (bool octaves : { false, true })
        for (bool wet : { false, true })
        {
            auto s = offsetSettings (octaves, wet);
            const auto prior = offsetRender (in, s);
            s.harmonyOffset = -0.5f;
            const auto disconnected = offsetRender (in, s);
            check (prior.left == disconnected.left && prior.right == disconnected.right,
                   "MIDI-only offset changes saved audio (octaves %d, wet %d)", octaves, wet);
            check (! disconnected.events.empty() && ! sameOffsetMidi (prior, disconnected),
                   "the MIDI-only offset should be measured in the MIDI trace");
            s.harmonyOffsetAudio = true;
            const auto linked = offsetRender (in, s);
            check (sameOffsetMidi (linked, disconnected), "link must not change any MIDI bytes or timing");
            s.harmonyOffset = 0.0f;
            const auto unity = offsetRender (in, s);
            check (prior.left == unity.left && prior.right == unity.right, "linked 0%% is not bit-exact unity");

            s.freeVoicing = vm::scale::maskBit (0);
            const auto root = offsetRender (in, s);
            s.harmonyOffset = -0.5f;
            const auto linkedRoot = offsetRender (in, s);
            check (root.left == linkedRoot.left && root.right == linkedRoot.right,
                   "the offset changed the unshifted root (octaves %d, wet %d)", octaves, wet);
            const float rootGain = wet ? (float) std::pow (10.0, -5.0 / 20.0) : 1.0f; // −4 −3 +2 dB in wet only
            double largestRootError = 0.0, largestRatioError = 0.0, fullEnergy = 0.0, halfEnergy = 0.0;
            for (size_t i = kOffsetFs / 2; i < kOffsetFs; ++i)
            {
                largestRootError = std::max (largestRootError, (double) std::abs (root.left[i] - in[i] * rootGain));
                for (const auto& channels : { std::array<float, 3> { disconnected.left[i], linked.left[i], root.left[i] },
                                              std::array<float, 3> { disconnected.right[i], linked.right[i], root.right[i] } })
                {
                    const double full = channels[0] - channels[2], half = channels[1] - channels[2];
                    largestRatioError = std::max (largestRatioError, std::abs (half - 0.5 * full));
                    fullEnergy += full * full;
                    halfEnergy += half * half;
                }
            }
            const double ratio = std::sqrt (halfEnergy / (fullEnergy + 1.0e-20));
            info ("%s / %s: shifted ratio %.7f, root max error %.7g", octaves ? "octaves" : "ordinary",
                  wet ? "wet with root" : "dry + voices", ratio, largestRootError);
            check (largestRootError < 3.0e-5, "unexpected unshifted gain or duplicated root");
            check (fullEnergy > 1.0 && largestRatioError < 3.0e-6,
                   "expected the shifted signal at half amplitude, ratio %g, max sample error %g", ratio, largestRatioError);

            if (wet)
            {
                s.harmonyGainDb = -60.0f;
                s.freeVoicing = vm::scale::maskBit (0) | vm::scale::maskBit (-12);
                const auto muted = offsetRender (in, s);
                check (std::all_of (muted.left.begin(), muted.left.end(), [] (float x) { return x <= 0.0f && x >= 0.0f; })
                    && std::all_of (muted.right.begin(), muted.right.end(), [] (float x) { return x <= 0.0f && x >= 0.0f; }),
                       "the offset defeated the existing minus-infinity mute");
            }
        }
}

double offsetBin (const std::vector<float>& x, int lo, int hi, double hz)
{
    double re = 0.0, im = 0.0;
    for (int i = lo; i < hi; ++i)
    {
        const double w = 0.5 * (1.0 - std::cos (2.0 * kOffsetPi * (i - lo) / (hi - lo)));
        const double p = 2.0 * kOffsetPi * hz * i / kOffsetFs;
        re += w * x[(size_t) i] * std::cos (p);
        im += w * x[(size_t) i] * std::sin (p);
    }
    return 4.0 * std::hypot (re, im) / (hi - lo);
}

void audioOffsetFrozenGain()
{
    const auto in = offsetTone (1.0);
    for (bool octaves : { false, true })
    {
        auto s = offsetSettings (octaves, true);
        s.harmonyOffset = -0.5f;
        const auto prior = offsetRender (in, s, true);
        const auto linked = offsetRender (in, s, true, 1.25);
        check (sameOffsetMidi (linked, prior), "turning on the audio link during a hold changed MIDI");
        check (std::equal (prior.left.begin(), prior.left.begin() + 60000, linked.left.begin())
            && std::equal (prior.right.begin(), prior.right.begin() + 60000, linked.right.begin()),
               "link should not change the capture or the signal before being turned on");
        // A held PSOLA lower octave can have a harmonic at the root's frequency. Subtract the
        // synchronised shifted-voice-only render in this path so that harmonic cannot bias the root.
        s.rootInHarmony = false;
        const auto shifted = octaves ? OffsetRender() : offsetRender (in, s, true);
        constexpr int lo = 74400, hi = 93600;
        for (bool right : { false, true })
        {
            const auto& full = right ? prior.right : prior.left;
            const auto& half = right ? linked.right : linked.left;
            const double voice = offsetBin (full, lo, hi, 220.0);
            const double voiceRatio = offsetBin (half, lo, hi, 220.0) / voice;
            double rootRatio = 0.0, root = 0.0;
            if (octaves)
            {
                root = offsetBin (full, lo, hi, 440.0);
                rootRatio = offsetBin (half, lo, hi, 440.0) / root;
            }
            else
            {
                const auto& onlyShifted = right ? shifted.right : shifted.left;
                double beforeEnergy = 0.0, afterEnergy = 0.0, error = 0.0;
                for (int i = lo; i < hi; ++i)
                {
                    const double a = full[(size_t) i] - onlyShifted[(size_t) i];
                    const double b = half[(size_t) i] - 0.5 * onlyShifted[(size_t) i];
                    beforeEnergy += a * a;
                    afterEnergy += b * b;
                    error = std::max (error, std::abs (a - b));
                }
                check (error < 3.0e-6, "changing a held PSOLA shift also changed the root (max error %g)", error);
                root = std::sqrt (2.0 * beforeEnergy / (hi - lo));
                rootRatio = std::sqrt (afterEnergy / beforeEnergy);
            }
            info ("%s held (%s): root ratio %.6f (%g), shifted ratio %.6f (%g)",
                  octaves ? "octaves" : "ordinary", right ? "R" : "L", rootRatio, root, voiceRatio, voice);
            check (root > 0.015 && voice > 0.015 && std::abs (rootRatio - 1.0) < 0.01
                && std::abs (voiceRatio - 0.5) < 0.01, "offset moved the held root or did not halve the held voice");
        }
    }
}

void audioOffsetPreset()
{
    using namespace vm;
    Settings legacy;
    check (settingsfile::fromText ("harmonyOffset=-0.5\naudioHarmony=1\n", legacy)
        && legacy.harmonyOffset <= -0.5f && legacy.audioHarmony && ! legacy.harmonyOffsetAudio,
           "an old nonzero MIDI offset must not automatically affect audio");
    const auto* field = settingsfile::find ("harmonyOffsetAudio");
    check (field != nullptr && field->scope == settingsfile::Field::Scope::preset,
           "the link must be part of a sound preset, not instrument or wiring");
    legacy.harmonyOffsetAudio = true;
    Settings loaded;
    check (settingsfile::fromText (settingsfile::toText (legacy), loaded)
        && loaded.harmonyOffsetAudio && std::abs (audioHarmonyShiftGain (loaded) - 0.5f) < 1.0e-6f,
           "the link and nonzero offset must round-trip");
    check (! calib::neutralised (loaded).harmonyOffsetAudio, "sound calibration must measure unattenuated gain");
    loaded.harmonyOffset = std::numeric_limits<float>::quiet_NaN();
    check (audioHarmonyShiftGain (loaded) >= 1.0f, "a non-finite offset must not poison the audio");
}
} // namespace
