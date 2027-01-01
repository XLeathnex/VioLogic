// Fixed 128-frame buffers, matching the stage rig. The MIDI cases run
// independently of the audio outputs and include the Lower Zone assignment.
#pragma once

inline void fx30Presets()
{
    using namespace vm;
    Settings s;
    s.hallEnabled = s.crazyGrains = true;
    s.hallDecaySec = 5.3f;
    s.hallMix = .48f;
    s.grainMix = .19f;
    s.grainMode = 3;
    s.fxAudioSolo = s.fxMidiHarmony = true;
    const auto old = settingsfile::toText (s);
    const auto cloud = fx::slot (s, 0), hall = fx::slot (s, 1);
    check (cloud.type == FxType::Grains && cloud.mix == .19f && cloud.params[0] == 3 && cloud.as && cloud.mh,
           "3.0: legacy granular settings and sends");
    check (hall.type == FxType::Hall && hall.params[0] == 5.3f && hall.mix == .48f && hall.as && hall.mh,
           "3.0: legacy room settings and sends");
    check (old == settingsfile::toText (s) && ! s.rackEnabled, "3.0: read-only rack view leaves old presets alone");
    fx::assign (s, 2, FxType::Chorus);
    check (s.rackEnabled && ! s.rack[2].ms && ! s.rack[2].mh, "3.0: an assignment cannot opt in to CCs");
    fx::assign (s, 3, FxType::Hall);
    auto h = fx::slot (s, 3);
    h.params[0] = 2.5f;
    h.mix = .75f;
    h.as = false;
    h.ms = true;
    fx::setSlot (s, 3, h);
    fx::move (s, 3, 0);
    check (s.hallDecaySec == 2.5f && s.hallMix == .75f && fx::slot (s, 2).params[0] == 5.3f,
           "3.0: moving a duplicate preserves each room and rebinds the old editor");
    s.hallDecaySec = 3;
    check (fx::slot (s, 0).params[0] == 3 && fx::slot (s, 2).params[0] == 5.3f,
           "3.0: old Hall controls address only the first copy");
    fx::move (s, 0, 3);
    check (fx::slot (s, 3).params[0] == 3 && fx::slot (s, 3).ms && ! fx::slot (s, 3).as,
           "3.0: all controls travel with the insert");
    Settings restored;
    const auto image = settingsfile::toText (s);
    check (settingsfile::fromText (image, restored) && settingsfile::toText (restored) == image,
           "3.0: all four slots survive save, load and diagnostics replay");
    fx::assign (restored, 3, FxType::Fuzz);
    check (! restored.rack[3].ms && ! restored.rack[3].mh, "3.0: replacing an insert requires new MIDI consent");
    fx::assign (restored, 0, FxType::Delay);
    auto d = fx::slot (restored, 0);
    d.params[0] = std::numeric_limits<float>::quiet_NaN();
    d.params[1] = 400;
    d.mix = -1;
    fx::setSlot (restored, 0, d);
    check (restored.rack[0].params[0] == 375 && restored.rack[0].params[1] == 93 && restored.rack[0].mix == 0,
           "3.0: effect-specific parameter limits");
    s.midiChannel = 12; s.keyRoot = 7; s.audioSolo = true; s.harmonizerB = true; s.slot1AH = false;
    for (int p = 0; p < 3; ++p)
    {
        fx::factory (s, p);
        check (s.rackEnabled && s.rack[0].type == FxType::Body && s.midiChannel == 12 && s.keyRoot == 7 &&
               s.audioSolo && s.harmonizerB && ! s.slot1AH && s.fxMidiHarmony, "3.0: factory %d preserves instrument and I/O", p);
        for (const auto& t : s.rack)
            check (t.enabled && t.as && t.ah && ! t.ms && ! t.mh, "3.0: factory %d is audio only", p);
        check (s.hallEnabled == (p < 2) && ! s.crazyGrains, "3.0: no hidden room or grain send in factory %d", p);
    }
}

inline void fx30Buses()
{
    using namespace vm;
    FxRack rack;
    constexpr int n = 128;
    float l[n], r[n], hl[n], hr[n], reference[n];
    for (int rate : { 44100, 48000, 96000 })
    {
        rack.prepare (rate);
        for (int id = 1; id < (int) FxType::Count; ++id)
        {
            const auto type = (FxType) id;
            Settings s;
            s.audioSolo = s.audioHarmony = true;
            fx::assign (s, 0, type);
            auto t = fx::slot (s, 0);
            t.ah = false;
            fx::setSlot (s, 0, t);
            const int count = fx::paramCount (type);
            check (count > 0 && count <= 7 && *fx::name (type) && *fx::midiHint (type), "3.0: effect %d is described", id);
            for (int j = 0; j < count; ++j)
            {
                const auto& d = fx::param (type, j);
                check (*d.name && *d.tip && d.min <= t.params[j] && t.params[j] <= d.max && d.step > 0,
                       "3.0: %s knob %d constrained", fx::name (type), j);
            }
            rack.reset();
            bool safe = true, clean = true;
            double change = 0;
            for (int block = 0; block < 130; ++block)
            {
                for (int i = 0; i < n; ++i)
                {
                    const double time = (double) (block * n + i) / rate;
                    l[i] = r[i] = reference[i] = hl[i] = hr[i] =
                        (float) (.27 * std::sin (3015.93 * time) + .1 * std::sin (16336.28 * time));
                }
                rack.process (l, r, hl, hr, n, s);
                for (int i = 0; i < n; ++i)
                {
                    change += std::abs (l[i] - reference[i]);
                    clean &= hl[i] == reference[i] && hr[i] == reference[i];
                    safe &= std::isfinite (l[i]) && std::isfinite (r[i]);
                }
            }
            check (change > .001 && safe && clean, "3.0: %s changes only AS at %d Hz, diff %.5f", fx::name (type), rate, change);
            t.mix = 0;
            t.as = t.ah = true;
            fx::setSlot (s, 0, t);
            rack.reset();
            std::copy_n (reference, n, l);
            std::copy_n (reference, n, r);
            rack.process (l, r, hl, hr, n, s);
            check (std::equal (l, l+n, reference) && std::equal (hr, hr+n, reference), "3.0: %s 0%% is dry", fx::name (type));
            t.mix = 1; t.as = false;
            for (int j = 0; j < count; ++j) t.params[j] = fx::param (type, j).max;
            fx::setSlot (s, 0, t);
            rack.reset();
            rack.process (l, r, hl, hr, n, s);
            check (std::equal (l, l+n, reference) && std::equal (r, r+n, reference), "3.0: AH cannot alter AS");
            check (std::all_of (hl, hl+n, [] (float a) { return std::isfinite (a); }), "3.0: %s extreme parameters", fx::name (type));
        }
    }
}

inline void fx30Order()
{
    using namespace vm;
    constexpr int n = 128;
    float l[n] {}, r[n] {};
    FxRack rack;
    rack.prepare (44100);
    Settings s;
    s.fxAudioSolo = s.hallEnabled = s.dryKill = true;
    l[0] = r[0] = 1;
    rack.process (l, r, nullptr, nullptr, n, s);
    check (l[0] == 0 && r[0] == 0, "3.0: legacy send never leaks direct solo");
    s = {};
    s.audioSolo = true;
    fx::assign (s, 0, FxType::Delay);
    auto t = fx::slot (s, 0);
    t.mix = 1;
    t.params[0] = 20;
    t.params[1] = t.params[3] = t.params[4] = 0;
    fx::setSlot (s, 0, t);
    rack.reset();
    int first = -1;
    for (int b = 0; b < 10; ++b)
    {
        std::fill_n (l, n, 0);
        std::fill_n (r, n, 0);
        if (! b) l[0] = r[0] = .5f;
        if (b == 3) fx::move (s, 0, 3);
        rack.process (l, r, nullptr, nullptr, n, s);
        for (int i = 0; i < n; ++i)
            if (first < 0 && std::abs (l[i]) > 1e-4f) first = i + b*n;
    }
    check (std::abs (first - 882) <= 1, "3.0: dragging preserves the 20 ms delay, onset %d", first);
    fx::assign (s, 0, FxType::Fuzz);
    fx::assign (s, 1, FxType::Body);
    fx::assign (s, 2, FxType::Phaser);
    float previous = 0;
    bool continuous = true;
    for (int b = 0; b < 100; ++b)
    {
        fx::move (s, 0, 3);
        for (int i = 0; i < n; ++i) l[i] = r[i] = .19f * std::sin ((b*n + i) * .067f);
        rack.process (l, r, nullptr, nullptr, n, s);
        if (b > 0) continuous &= std::abs (l[0] - previous) < .00001f;
        previous = l[n-1];
    }
    check (continuous && std::isfinite (previous), "3.0: switching topology is dezippered");
}

inline void fx30Midi()
{
    using namespace vm;
    MidiEffects fxBus;
    MidiEventList output;
    output.reserve (MidiEffects::extraEvents + 8);
    Settings s;
    s.triad = true;
    s.triadChannel = 2;
    const auto solo = noteOn (1, 62, 95);
    auto other = noteOn (2, 69, 84);
    other.harmony = true;
    fx::factory (s, 1);
    fxBus.hop ({ solo, other }, s, 750, true, 0, output);
    check (output.size() == 2 && output[0].bytes[1] == 62 && output[1].bytes[1] == 69, "R13: no MIDI effects unless selected");
    auto chorus = fx::slot (s, 2);
    chorus.mh = true;
    chorus.mix = .5f;
    fx::setSlot (s, 2, chorus);
    output.clear();
    fxBus.hop ({}, s, 750, true, 0, output);
    check (output.size() == 1 && output[0].bytes[0] == 0xb1 && output[0].bytes[1] == 93 && output[0].bytes[2] == 64,
           "R13: CC93 on the held harmony only");
    output.clear();
    fx::move (s, 2, 0);
    fxBus.hop ({}, s, 750, true, 0, output);
    check (output.empty(), "R13: no controller bursts on drag");
    chorus.enabled = false;
    fx::setSlot (s, 0, chorus);
    fxBus.hop ({}, s, 750, true, 0, output);
    check (output.size() == 1 && output[0].bytes[1] == 93 && output[0].bytes[2] == 0, "R13: bypass resets only the active CC");
    chorus.enabled = true;
    fx::setSlot (s, 0, chorus);
    s.triadChannel = s.midiChannel;
    output.clear();
    fxBus.hop ({ solo }, s, 750, true, 0, output);
    check (output.size() == 1 && stIsOn (output[0]), "R13: single-target CC suppressed on shared channels");
    for (int i = 1; i < (int) FxType::Count; ++i)
    {
        const auto type = (FxType) i;
        if (type == FxType::Grains) continue;
        s = {};
        fxBus.reset();
        fx::assign (s, 0, type);
        auto t = fx::slot (s, 0);
        t.as = t.ah = false; t.ms = true;
        t.mix = .5f;
        fx::setSlot (s, 0, t);
        output.clear();
        fxBus.hop ({}, s, 750, false, 0, output);
        check (output.empty(), "R13: no unsolicited CC at rest");
        fxBus.hop ({ solo }, s, 750, true, 0, output);
        fxBus.stop (0, output);
        check (output.size() == 3 && output[0].bytes[1] == fx::cc[i] && output[0].bytes[2] == 64
               && output[2].bytes[1] == fx::cc[i] && output[2].bytes[2] == 0, "R13: controller lifecycle for %s", fx::name (type));
    }
    s = {};
    s.mpe = s.mpeLower = true;
    fx::assign (s, 0, FxType::Phaser);
    auto t = fx::slot (s, 0);
    t.ms = true;
    fx::setSlot (s, 0, t);
    output.clear();
    fxBus.hop ({noteOn (2, 65, 92)}, s, 750, true, 0, output);
    MpeOutput mpe;
    OutputStage stage;
    MidiEventList physical;
    float samples[64] {};
    mpe.prepare (48000);
    mpe.start (physical);
    physical.clear();
    mpe.hop (output, s, stage, samples, 64, -18, 0, physical);
    int sent = -1, ch = -1;
    for (const auto& e : physical)
    {
        if ((e.bytes[0] >> 4) == 11 && e.bytes[1] == 95 && e.bytes[2]) sent = e.bytes[0] & 15;
        if (stIsOn (e)) ch = e.bytes[0] & 15;
    }
    check (sent > 0 && sent == ch, "R13: Phaser goes to the physical member only");
    physical.clear();
    mpe.stop (physical);
    check (std::any_of (physical.begin(), physical.end(), [ch] (const MidiEvent& e) {
        return e.bytes[0] == 0xb0 + ch && e.bytes[1] == 95 && ! e.bytes[2];
    }), "R13: MPE stop resets Phaser");
}
