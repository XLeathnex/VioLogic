#include "SelfTest.h"

#include "Brand.h"
#include "CalibrationReport.h"   // 2.3
#include "DiagExport.h"          // 2.3
#include "Engine.h"
#include "FxPresets.h"
#include "RackPanel.h"
#include "CurveEditor.h"
#include "LayoutCheck.h"
#include "MainComponent.h"
#include "PresetStore.h"
#include "CameraSettings.h"
#include "MidiRemote.h"
#include "Params.h"
#include "ProfileStore.h"
#include "SettingsFields.h"
#include "SettingsStore.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
    constexpr const char* kTestPortName = "ViolinMIDI Selftest";
    constexpr int kTickMs = 50;
    constexpr int kListTimeoutTicks = 100;  // 5 s for the port to appear in the system's list
    constexpr int kSendTimeoutTicks = 60;   // 3 s for the messages to arrive

    void say (const juce::String& text)
    {
        std::printf ("%s\n", text.toRawUTF8());
        std::fflush (stdout);
    }

    /** Exercise both dry paths using the real callback, without opening a device. */
    bool blackHoleCheck()
    {
        auto host = std::make_unique<AudioHost>();
        vm::Settings settings;
        settings.enabled = true;
        settings.triad = settings.rootInHarmony = settings.dryKill = false;
        host->diagnosis().setEnabled (false);
        host->audioDeviceAboutToStart (nullptr);
        float violin[128], left[128], right[128];
        const float* in[] = { violin };
        float* out[] = { left, right };
        double phase = 0.0;
        const auto render = [&] (int samples)
        {
            host->setSettings (settings);
            float peak = 0;
            for (int n = 0; n < 24000; n += samples)
            {
                for (int i = 0; i < samples; ++i)
                {
                    phase += 220.0 / 48000.0;
                    phase -= std::floor (phase);
                    violin[i] = (float) (0.2 * (2.0 * phase - 1.0));
                }
                host->audioDeviceIOCallbackWithContext (in, 1, out, 2, samples, {});
                for (int i = 0; i < samples; ++i)
                    peak = std::max (peak, std::max (std::abs (left[i]), std::abs (right[i])));
            }
            return peak;
        };
        host->vmpPort.dry.store (true);
        const bool direct = render (64) > 0.1f;
        host->setBlackHoleSelected (true);
        const bool locked = host->wetRequired() && ! host->vmpPort.dry.load();
        host->vmpPort.dry.store (true);  // simulate a stale setting arriving after the switch
        const bool silent = render (64) < 1.0e-7f;
        settings.audioHarmony = true;
        const bool wetOnly = render (128) < 1.0e-7f;
        settings.triad = true;
        const bool voices = render (64) > 1.0e-4f;
        settings.audioHarmony = settings.triad = false;
        settings.hallEnabled = settings.fxAudioSolo = true;
        const bool soloReturn = render (128) > 1.0e-4f;
        settings.fxAudioSolo = false;
        settings.fxMidiSolo = true;
        const bool midiOnly = render (128) < 1.0e-7f;
        host->setBlackHoleSelected (false);
        const bool released = ! host->wetRequired() && ! host->vmpPort.dry.load();
        host->audioDeviceStopped();
        const bool ok = direct && locked && silent && wetOnly && voices && soloReturn && midiOnly && released;
        say (ok ? "BlackHole: both dry paths blocked, voices and solo FX audible, MIDI-only silent" : "BlackHole: FAILED");
        return ok;
    }

    /** A bowed-string-like tone (sawtooth) must come out as the right note. */
    bool engineCheck()
    {
        const double fs = 48000.0;
        vm::Engine engine;
        engine.prepare (fs);
        vm::Settings settings;
        vm::MidiEventList events;
        events.reserve (4096);

        std::vector<float> block (64);
        double phase = 0.0;
        int noteOn = -1, noteOff = -1;

        for (int n = 0; n < 48000; n += 64)
        {
            const bool sounding = n > 4800 && n < 36000;
            for (auto& sample : block)
            {
                phase += 220.0 / fs;
                phase -= std::floor (phase);
                sample = sounding ? (float) (0.2 * (2.0 * phase - 1.0)) : 0.0f;
            }
            events.clear();
            engine.process (block.data(), 64, settings, events);
            for (const auto& e : events)
            {
                if ((e.bytes[0] & 0xF0) == 0x90 && noteOn < 0) noteOn = e.bytes[1];
                if ((e.bytes[0] & 0xF0) == 0x80) noteOff = e.bytes[1];
            }
        }

        say ("engine: 220 Hz tone -> note-on " + juce::String (noteOn) + ", note-off " + juce::String (noteOff));
        return noteOn == 57 && noteOff == 57;
    }
}

juce::StringArray MainComponent::freezeSelfTest (const juce::File& folder)
{
    Options options;
    options.openAudio = false;
    options.settingsFolder = folder;
    MainComponent view (options);
    auto& e = view.settings.engine;
    e.enabled = e.triad = true;
    view.applySettingsToControls();

    juce::StringArray failures;
    const auto expect = [&] (bool ok, const char* message) {
        if (! ok)
            failures.add (juce::String ("freeze: ") + message);
    };
    auto* studio = view.findChildWithID ("studio");
    auto* midiOffset = dynamic_cast<juce::Slider*> (studio ? studio->findChildWithID ("midiOffset") : nullptr);
    auto* audioOffset = dynamic_cast<juce::Slider*> (studio ? studio->findChildWithID ("audioOffset") : nullptr);
    if (! midiOffset || ! audioOffset)
    {
        failures.add ("chord offsets missing");
        return failures;
    }
    const auto oldAudio = e.triad && e.audioHarmony && e.audioIncludesSolo();
    const float previousOffset = e.harmonyOffset;
    midiOffset->setValue (-50, juce::sendNotificationSync);
    expect (midiOffset->isEnabled() && juce::approximatelyEqual (e.harmonyOffset, -0.5f) && juce::approximatelyEqual (view.hostSettings().harmonyOffset, -0.5f),
            "the MIDI offset slider reaches the engine");
    expect (e.splitChordChannels && e.audioIncludesSolo() == oldAudio
            && juce::approximatelyEqual (e.audioChordsOffset, previousOffset), "MIDI leaves audio offset untouched");
    const int offset = params::indexOf ("harmonyOffset");
    view.remote.onParam (offset, false, 127);
    expect (juce::approximatelyEqual (midiOffset->getValue(), 0.0) && juce::approximatelyEqual (view.hostSettings().harmonyOffset, 0.0f), "offset CC reaches unity");
    view.remote.onParam (offset, false, 0);
    expect (juce::approximatelyEqual (midiOffset->getValue(), -50.0) && juce::approximatelyEqual (view.hostSettings().harmonyOffset, -0.5f), "offset CC reaches half amplitude");
    view.remote.onParam (params::indexOf ("freezeGraceMs"), false, 127);
    expect (juce::approximatelyEqual (view.hostSettings().freezeGraceMs, 300.0f), "Step window can be set by MIDI");

    const int pedal = params::indexOf ("freezeHarmony");
    const int button = params::indexOf ("freezeHarmonyButton");
    const int mode = params::indexOf ("freezeStep");
    const auto cc = [&] (int value) { view.remote.onParam (pedal, false, value); };
    view.remote.setBinding (pedal, { MidiRemote::Binding::Type::Controller, 1, 25 });
    cc (126);
    expect (! e.freezeHarmony && view.freezeMatrix.modes[1][0].getToggleState(), "CC25 waits for 127");
    cc (127);
    cc (127);
    cc (0);
    expect (e.freezeHarmony && e.freezeHarmonyStep == 0, "CC25 release does not cancel Hold");
    cc (127);
    cc (0);
    expect (! e.freezeHarmony, "second CC25 press releases Hold");
    view.freezeMatrix.modes[1][1].onClick();
    expect (e.freezeStepMode && view.freezeMatrix.modes[1][1].getToggleState(), "mode switch selects Step");
    cc (127);
    cc (1);
    cc (127);
    expect (e.freezeHarmony && e.freezeHarmonyStep == 1, "intermediate values never rearm Step");
    cc (0);
    cc (127);
    cc (0);
    expect (e.freezeHarmony && e.freezeHarmonyStep == 2, "each CC25 press advances once");
    view.remote.setBinding (pedal, { MidiRemote::Binding::Type::Controller, 1, 64 });
    cc (64);
    cc (127);
    cc (0);
    expect (e.freezeHarmony && e.freezeHarmonyStep == 3, "other controllers can advance Step");
    view.remote.onParam (mode, false, 0);
    cc (127);
    cc (0);
    expect (! e.freezeStepMode && ! e.freezeHarmony, "a legacy latching controller still switches Hold off");
    view.remote.setBinding (button, { MidiRemote::Binding::Type::Note, 1, 48 });
    view.remote.onParam (button, true, 12);
    view.remote.onParam (button, true, 0);
    expect (e.freezeHarmony, "a bound note still works as a momentary button");
    view.freezeMatrix.modes[0][1].onClick();
    expect (e.freezeSoloStepMode && ! e.freezeSolo && ! e.freezeStepMode, "solo mode selection is independent");
    view.freezeMatrix.modes[0][1].onClick();
    expect (e.freezeSolo && e.freezeSoloStep == 1 && e.freezeHarmony, "selected Step captures solo only");
    const int solo = params::indexOf ("freezeSolo");
    view.remote.setBinding (solo, { MidiRemote::Binding::Type::Controller, 1, 66 });
    view.remote.onParam (solo, false, 127);
    view.remote.onParam (solo, false, 127);
    view.remote.onParam (solo, false, 0);
    expect (e.freezeSoloStep == 2 && e.freezeHarmonyStep == 3, "independent solo and chord pedals");
    view.remote.onParam (params::indexOf ("freezeSoloGraceMs"), false, 0);
    expect (juce::approximatelyEqual (e.freezeSoloGraceMs, 0.0f) && juce::approximatelyEqual (e.freezeGraceMs, 300.0f), "separate grace periods reach both lanes");
    view.freezeMatrix.modes[0][0].onClick();
    view.freezeMatrix.modes[0][0].onClick();
    expect (! e.freezeSolo && e.freezeHarmony, "releasing solo does not release the chord");
    e.triad = e.midiHarmony = e.soloExplicit = e.audioSolo = e.dryKill = e.splitChordChannels = false;
    e.audioHarmony = true;
    view.applySettingsToControls();
    view.triadChannelBox.setSelectedId (12, juce::sendNotificationSync);
    expect (e.triad && e.midiHarmony && e.triadChannel == 12 && ! e.audioHarmony && e.soloEnabled(),
            "selecting a chord channel in Settings preserves the old implicit solo monitor");
    e.triad = false;
    e.audioHarmony = false;
    e.splitChordChannels = false;
    e.soloExplicit = false;
    e.audioSolo = false;
    e.dryKill = false;
    e.midiMain = false;
    e.midiHarmony = true;
    view.applySettingsToControls();
    expect (! view.midiOutputsOn() && ! view.freezeMatrix.lanes[3].getToggleState(), "inactive legacy chord assignment stays off");
    view.toggleLane (1);
    expect (e.audioHarmony && e.triad && ! e.soloEnabled() && ! e.midiHarmony, "AH does not enable another lane");
    view.toggleLane (0);
    view.toggleLane (3);
    view.toggleLane (1);
    expect (e.soloEnabled() && ! e.audioHarmony && e.midiHarmony, "independent lane switching");
    e.audioHarmony = e.audioChordsWithSolo = true;
    view.applySettingsToControls();
    view.toggleLane (0);
    expect (! e.soloEnabled() && ! view.freezeMatrix.lanes[0].isEnabled() && ! view.freezeMatrix.lanes[0].getToggleState(),
            "combined chords protect the solo output");
    e.audioHarmony = e.audioSolo = e.splitChordChannels = false;
    e.rootInHarmony = e.soloExplicit = true;
    view.applySettingsToControls();
    view.toggleLane (0);
    expect (e.soloEnabled() && ! e.audioHarmony && ! e.audioIncludesSolo(), "old sound with both lanes off can enable solo");
    const int audioSolo = params::indexOf ("audioSolo");
    view.remote.onParam (audioSolo, false, 0);
    e.splitChordChannels = false;
    view.remote.onParam (params::indexOf ("midiMain"), false, e.midiMain ? 0 : 127);
    view.remote.onParam (audioSolo, false, 127);
    expect (e.soloEnabled() && ! e.audioSoloBlocked(), "MIDI lane edits leave old solo monitor accessible");
    for (auto key : { "harmonyOffset", "rootInHarmony" })
    {
        e.audioHarmony = e.audioSolo = e.splitChordChannels = false;
        e.rootInHarmony = e.soloExplicit = true;
        view.remote.onParam (params::indexOf (key), false, 64);
        expect (e.splitChordChannels && ! e.audioSoloBlocked(), "a MIDI edit cannot lock a dormant old solo lane");
    }
    e.splitChordChannels = e.soloExplicit = e.audioSolo = false;
    e.audioHarmony = true;
    view.remote.onParam (params::indexOf ("midiHarmony"), false, e.midiHarmony ? 0 : 127);
    expect (e.soloEnabled() && e.audioHarmony && view.freezeMatrix.lanes[0].getToggleState(),
            "old implicit solo monitor survives MIDI chord switching");
    view.remote.onParam (params::indexOf ("audioChordsWithSolo"), false, 127);
    view.remote.onParam (audioSolo, false, 127);
    expect (! e.soloEnabled() && ! e.audioSolo && e.audioSoloBlocked(), "CC cannot bypass phase guard");
    const int audioOffsetId = params::indexOf ("audioChordsOffset");
    const float midiBefore = e.harmonyOffset;
    for (int controllerValue : { 0, 1, 63, 64, 126, 127 })
    {
        view.remote.onParam (audioOffsetId, false, controllerValue);
        const int percent = juce::roundToInt (50.0 * controllerValue / 127.0) - 50;
        expect (audioOffset->isEnabled()
                && juce::approximatelyEqual (audioOffset->getValue(), (double) percent)
                && juce::approximatelyEqual (view.hostSettings().audioChordsOffset, percent / 100.0f)
                && juce::approximatelyEqual (midiBefore, e.harmonyOffset), "audio offset CC and independent MIDI value");
    }
    view.remote.onParam (params::indexOf ("audioChordsWithSolo"), false, 0);
    view.remote.onParam (audioSolo, false, 127);
    expect (e.soloEnabled() && view.freezeMatrix.lanes[0].getToggleState(), "new Audio Solo assignment restores separate monitor");
    view.showPage (5);
    auto* studioPanel = view.findChildWithID ("studio");
    auto* rackPanel = studioPanel ? studioPanel->findChildWithID ("rack") : nullptr;
    expect (rackPanel && rackPanel->isVisible(), "rack inside effects tab");
    if (rackPanel)
    {
        for (int i = 0; i < 5; ++i)
        {
            auto* slider = dynamic_cast<juce::Slider*> (rackPanel->findChildWithID ("mix" + juce::String (i)));
            expect (slider && slider->isVisible() && slider->getTooltip().isNotEmpty(), "visible Dry/Wet with help");
            if (i == 0 && slider)
            {
                slider->setValue (37, juce::sendNotificationSync);
                expect (std::abs (e.slot1Mix - .37f) < 1e-5f, "harmonizer mix is bound to the engine");
            }
        }
        view.showPage (2);
        expect (! rackPanel->isVisible() && view.display.isVisible() && view.freezeMatrix.lanes[1].isVisible(), "persistent controls");
    }
    return failures;
}

namespace
{
    /** Presets and the settings file: what is written must come back unchanged. */
    bool storageCheck()
    {
        vm::Settings wanted;
        wanted.bendMode = vm::BendMode::Smoothed;
        wanted.bendRangeSemis = 12.0f;
        wanted.gateDb = -40.5f;
        wanted.gateOffDb = -57.0f;
        wanted.keyFilter = true;
        wanted.keyRoot = 9;
        wanted.scaleMode = 12;
        wanted.pentaSustain = true;
        wanted.triad = true;
        wanted.triadChannel = 5;
        wanted.voicing = vm::scale::kFreeVoicing;
        wanted.harmonyMode = vm::HarmonyMode::Chromatic;
        wanted.freeVoicing = (1ull << 0) | (1ull << 24) | (1ull << 31) | (1ull << 48);
        wanted.mpe = true;
        wanted.octaveAttackGuard = false;
        wanted.octaveSustainMs = 80.0f;
        wanted.articulation = vm::Articulation::Strong;
        wanted.dynamicsTarget = vm::DynamicsTarget::ModAndExpression;
        wanted.dynamicsSmoothingMs = 120.0f;
        // 2.0: the voices of a preset voicing as edited, the two curves, drop voicing, ensemble
        wanted.voicingEdited = true;
        wanted.voicingVoices = vm::scale::maskBit (-12) | vm::scale::maskBit (0) | vm::scale::maskBit (7);
        wanted.formantCurve = vm::curve::make ({ { 55.0f, 0.1f }, { 70.5f, 0.35f }, { 88.0f, 0.9f } });
        wanted.hiCutCurve = vm::curve::make ({ { 55.0f, 9000.0f }, { 80.0f, 2800.0f } });
        wanted.dropVoicing = false;
        wanted.ensemble = 0.4f;
        wanted.stereoSpread = 0.7f;
        wanted.hallEnabled = wanted.crazyGrains = true;
        wanted.hallDecaySec = 4.5f;
        wanted.grainMode = 4;
        wanted.grainActivity = 0.82f;
        wanted.grainSpace = 0.47f;
        wanted.grainDucking = 0.65f;
        wanted.freezeGraceMs = 153;
        wanted.fxAudioSolo = wanted.fxMidiSolo = wanted.fxMidiHarmony = true;
        wanted.fxAudioHarmony = false;
        wanted.harmonyOffset = -0.33f;
        wanted.artifactGate = wanted.artifactRumble = true;
        wanted.smartVoicing = wanted.smartDynamics = wanted.smartDrop2 = true;
        wanted.smartRole = vm::SmartRole::Automatic;
        wanted.smartSus4 = wanted.smartAdd9 = wanted.smartSeventh = wanted.smartBass = true;
        wanted.smartLow = 43;
        wanted.smartHigh = 86;
        wanted.smartColour = 75;
        wanted.smartLeading = false;
        wanted.smartThresholdDb = -17.0f;
        wanted.freezeStepMode = true;
        const auto image = [] (const vm::Settings& s) { return juce::JSON::toString (fields::toVar (s), true); };

        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("ViolinMIDI-selftest-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt()));
        bool ok = true;
        const auto expect = [&ok] (bool condition, const char* what)
        {
            if (! condition)
            {
                say (juce::String ("storage: FAILED - ") + what);
                ok = false;
            }
        };

        {
            vm::Settings s;
            RackPanel rack (s, folder, [] {}, [] {});
            rack.setSize (976, 340);
            rack.select (0);
            auto* sound = dynamic_cast<AudioPanel*> (rack.findChildWithID ("harmonizerSound"));
            expect (sound && sound->isVisible(), "slot 1 exposes sound controls");
            if (sound)
            {
                const bool vm::Settings::* enabled[] = { &vm::Settings::formantEnabled, &vm::Settings::hiCutEnabled,
                                                        &vm::Settings::levelCurveEnabled };
                const vm::Curve vm::Settings::* curves[] = { &vm::Settings::formantCurve, &vm::Settings::hiCutCurve,
                                                           &vm::Settings::harmonyLevelCurve };
                for (int i = 0; i < 3; ++i)
                {
                    auto* toggle = dynamic_cast<juce::TextButton*> (sound->findChildWithID ("curveEnabled" + juce::String (i)));
                    const auto previous = s.*curves[i];
                    expect (toggle && toggle->onClick && toggle->getToggleState(), "old sounds start with all three curves enabled");
                    if (! toggle || ! toggle->onClick) continue;
                    toggle->onClick();
                    expect (! (s.*enabled[i]) && s.*curves[i] == previous, "curve bypass preserves the points");
                    auto editor = sound->makeEditor (i);
                    bool edited = false;
                    for (auto* child : editor->getChildren())
                        if (auto* graph = dynamic_cast<CurveEditor*> (child))
                        {
                            auto c = graph->getCurve();
                            c.y[0] = i == 0 ? 0.37f : i == 1 ? 4200.0f : -4.0f;
                            graph->onChange (c);
                            edited = s.*curves[i] == c && ! (s.*enabled[i]);
                        }
                    expect (edited, "editing a bypassed curve keeps it bypassed");
                    toggle->onClick();
                }
            }
            for (auto type : { vm::FxType::Hall, vm::FxType::Grains })
            {
                vm::fx::assign (s, 0, type);
                for (bool audio : { false, true })
                {
                    auto slot = vm::fx::slot (s, 0);
                    slot.ms = true;
                    slot.as = audio;
                    slot.ah = false;
                    vm::fx::setSlot (s, 0, slot);
                    rack.select (1);
                    int dimmed = 0;
                    for (auto* child : rack.getChildren())
                        if (auto* slider = dynamic_cast<juce::Slider*> (child); slider && slider->isVisible()
                            && ! slider->isEnabled() && ! slider->getComponentID().startsWith ("mix"))
                        {
                            ++dimmed;
                            expect (slider->getTooltip().containsIgnoreCase ("audio"), "inactive FX controls explain the audio route");
                        }
                    expect (dimmed == (audio ? 0 : type == vm::FxType::Hall ? 6 : 1), "audio-only controls follow the selected targets");
                }
            }
        }
        {
            SmartVoicingPanel panel (wanted);
            vm::Settings shown;
            panel.writeTo (shown);
            expect (shown.smartRole == wanted.smartRole && shown.smartDynamics && shown.smartDrop2 && ! shown.smartLeading
                    && shown.smartSus4 && shown.smartAdd9 && shown.smartSeventh && ! shown.smartSus2 && ! shown.smartNinth
                    && shown.smartBass && shown.smartLow == 43 && shown.smartHigh == 86 && shown.smartColour == 75
                    && shown.smartChord == wanted.smartChord && std::abs (shown.smartThresholdDb + 17.0f) < 0.01f,
                    "the Smart Voicing panel shows the saved choices");
            auto power = wanted;
            power.smartChord = vm::SmartChord::Power;
            panel.setValues (power);
            panel.writeTo (shown);
            expect (shown.smartChord == vm::SmartChord::Power && shown.smartSeventh && shown.smartSus4,
                    "the power chord preserves the triad's permissions");
            panel.setValues (vm::Settings());
            panel.writeTo (shown);
            expect (shown.smartRole == vm::SmartRole::Root && ! shown.smartDynamics && ! shown.smartDrop2 && shown.smartLeading
                    && ! shown.smartSus4 && ! shown.smartAdd9 && ! shown.smartSeventh && ! shown.smartBass
                    && shown.smartLow == 0 && shown.smartHigh == 127 && shown.smartColour == 66
                    && shown.smartChord == vm::SmartChord::Triad, "the Smart Voicing panel follows a preset change");

            AppSettings remoteSound;
            const auto smartCC = [&] (const char* id, int value) {
                const int index = params::indexOf (id);
                return index >= 0 && params::applyMidi (params::all()[(size_t) index], remoteSound, false, value);
            };
            expect (smartCC ("smartSus2", 127) && smartCC ("smartSeventh", 127) && smartCC ("smartChord", 25)
                    && remoteSound.engine.smartSus2 && ! remoteSound.engine.smartSeventh,
                    "the 2.6 MIDI selector allows just one extension");
            expect (smartCC ("smartPower", 127) && smartCC ("smartRole", 64) && smartCC ("smartColour", 127)
                    && remoteSound.engine.smartRole == vm::SmartRole::Automatic && remoteSound.engine.smartColour == 100
                    && remoteSound.engine.smartChord == vm::SmartChord::Power, "the Smart Voicing MIDI controls reach the engine");

            expect (FxPresets::selfTest (folder), "effect presets preserve instrument, routing, harmonizer and calibration");

            PresetStore store (folder.getChildFile ("Presets"));
            expect (store.entries().empty() && store.firstFreeSlot() == 1, "an empty folder has no presets");
            expect (store.save (3, "Irish Dorisch Pad", wanted), "save");
            expect (store.save (7, "Zwei", vm::Settings()), "save a second preset");

            vm::Settings loaded;
            loaded.enabled = false;   // not part of a preset: must survive loading
            loaded.freezeSolo = true;
            expect (store.load (3, loaded), "load");
            expect (loaded.freezeStepMode && ! loaded.freezeHarmony && loaded.freezeHarmonyStep == 0,
                    "the sound preset recalls Step without triggering a freeze");
            expect (image (loaded) == image (wanted), "a loaded preset equals the saved one");
            expect (! loaded.enabled && loaded.freezeSolo, "master switch and freeze are left alone");

            // A saved effect can never leak into a pre-2.6 sound.
            if (const auto* old = store.find (7))
            {
                auto doc = juce::JSON::parse (old->file);
                if (auto* stored = doc["settings"].getDynamicObject())
                {
                    for (const char* key : { "hallEnabled", "crazyGrains", "artifactGate", "fxAudioSolo", "fxAudioHarmony",
                                             "fxMidiSolo", "fxMidiHarmony", "grainDucking", "freezeGraceMs" })
                        stored->removeProperty (key);
                    stored->setProperty ("grainSpace", 1.0);
                    stored->setProperty ("overlapMs", 150);
                    stored->setProperty ("releaseMs", 750);
                }
                old->file.replaceWithText (juce::JSON::toString (doc));
                vm::Settings legacy = loaded;
                expect (store.load (7, legacy) && ! legacy.hallEnabled && ! legacy.crazyGrains && ! legacy.artifactGate,
                        "older Sound-Presets leave the diffuse hall, grain effect and artifact filter off");
                expect (legacy.fxAudioHarmony && ! legacy.fxAudioSolo && ! legacy.fxMidiSolo && ! legacy.fxMidiHarmony
                        && juce::approximatelyEqual (legacy.grainDucking, 0.0f) && juce::approximatelyEqual (legacy.freezeGraceMs, 100.0f) && std::abs (legacy.grainSpace - 0.30f) < 1e-6f,
                        "old sounds cannot inherit MIDI particles and the old Space maximum maps to 30 percent");
                const auto file = old->file;
                expect (store.save (7, "Zwei", legacy, true) && ! file.loadFileAsString().contains ("releaseMs")
                        && ! file.loadFileAsString().contains ("overlapMs"), "saving drops retired controls");
                expect (store.load (7, legacy) && std::abs (legacy.grainSpace - 0.30f) < 1e-6f, "Space migrates only once");
            }

            expect (store.rename (3, "Neuer Name"), "rename");
            PresetStore again (folder.getChildFile ("Presets"));
            again.refresh();
            expect (again.entries().size() == 2 && again.find (3) != nullptr && again.find (3)->name == "Neuer Name", "the renamed preset is found again");
            expect (again.next (3) == 7 && again.next (7) == 3 && again.previous (3) == 7, "next and previous wrap");
            expect (again.remove (7) && again.find (7) == nullptr && again.entries().size() == 1, "remove");
            vm::Settings untouched;
            expect (! again.load (7, untouched), "a removed preset does not load");

            // A 1.5 preset saved again in 2.0 keeps 1.5's own keys (its harmonizer values)
            // when it goes back into its own slot; a different preset written over it does not.
            expect (again.save (9, "Aus 1.5", wanted), "save a preset to turn into a 1.5 one");
            again.refresh();
            if (const auto* entry = again.find (9))
            {
                auto doc = juce::JSON::parse (entry->file);
                if (auto* stored = doc["settings"].getDynamicObject())
                    stored->setProperty ("bodyKeep", 0.42);
                entry->file.replaceWithText (juce::JSON::toString (doc));
                const auto file = entry->file;
                expect (again.save (9, "Aus 1.5", wanted, true) && file.loadFileAsString().contains ("bodyKeep"),
                        "saved back into its own slot: the keys of other versions stay");
                expect (again.save (9, "Aus 1.5", wanted, false) && file.existsAsFile() && ! file.loadFileAsString().contains ("bodyKeep"),
                        "another preset written over it: they go");
            }
            else
            {
                expect (false, "the preset in slot 9 is found");
            }

            // 2.1: patch() replaces only the given keys; every other one stays, also those of other versions.
            expect (again.save (11, "Zum Patchen", wanted), "save a preset to patch");
            if (const auto* entry = again.find (11))
            {
                auto doc = juce::JSON::parse (entry->file);
                if (auto* stored = doc["settings"].getDynamicObject())
                    stored->setProperty ("future", 7);
                entry->file.replaceWithText (juce::JSON::toString (doc));
            }
            auto louder = wanted;
            louder.harmonyGainDb = -3.0f;
            juce::NamedValueSet before;
            expect (again.patch (11, fields::subset (louder, { "harmonyGainDb", "noSuchKey" }), &before), "patch");
            vm::Settings patched;
            expect (again.load (11, patched) && std::abs (patched.harmonyGainDb + 3.0f) < 1.0e-6f, "patch: the new value is in the preset");
            patched.harmonyGainDb = wanted.harmonyGainDb;
            expect (image (patched) == image (wanted), "patch: every other setting stays");
            expect (again.find (11) != nullptr && again.find (11)->file.loadFileAsString().contains ("future"), "patch: keys of other versions stay");
            expect (before.size() == 1 && std::abs ((double) before["harmonyGainDb"] - (double) wanted.harmonyGainDb) < 1.0e-6,
                    "patch: the old value is handed back for undo");
            vm::Settings undone;
            expect (again.patch (11, before) && again.load (11, undone) && image (undone) == image (wanted), "patch: undo restores the preset");
            expect (! again.patch (12, before), "patch: no such preset");

            // 2.2: the camera assignments in a Sound-Preset, and none in a 2.1 preset
            {
                CameraSettings song;
                song.xTarget = 11;
                song.yTarget = CameraSettings::targetHarmonyMix;
                song.pad.responseY = cam::PadTracker::fast;
                song.pad.speed = 1.5f;
                song.nodAction = CameraSettings::actionFreezeSolo;
                song.shakeAction = CameraSettings::actionHarmony;
                song.shakeOn = false;
                song.pad.flick = true;
                const auto cameraImage = [] (const CameraSettings& c) { return juce::JSON::toString (c.assignmentsToVar()); };

                CameraSettings live;   // what the camera has before a preset is loaded
                live.deviceName = "Seitenkamera";
                live.pad.deadZone = 0.2f;
                live.gestures.sensitivity = 0.8f;
                live.bowOn = true;

                expect (again.save (13, "Mit Kamera", wanted, false, song.assignmentsToVar()) && again.save (14, "Aus 2.1", wanted),
                        "save presets with and without camera assignments");
                vm::Settings withCamera, without;
                juce::var camera, none = juce::var (1);
                expect (again.load (13, withCamera, &camera) && camera.isObject() && image (withCamera) == image (wanted),
                        "camera: a preset with camera assignments hands them back");
                expect (again.load (14, without, &none) && none.isVoid(), "camera: a 2.1 preset has none");

                auto applied = live;
                applied.applyAssignments (camera);
                expect (cameraImage (applied) == cameraImage (song), "camera: the assignments come back as saved");
                expect (applied.deviceName == live.deviceName && std::abs (applied.pad.deadZone - live.pad.deadZone) < 1.0e-6f
                            && std::abs (applied.gestures.sensitivity - live.gestures.sensitivity) < 1.0e-6f && applied.bowOn,
                        "camera: the set-up (device, dead zone, sensitivity, bow hand) is not part of a preset");
                auto kept = live;
                kept.applyAssignments (none);
                expect (cameraImage (kept) == cameraImage (live), "camera: a 2.1 preset leaves the live assignments");

                auto broken = juce::JSON::parse ("{\"xTarget\":500,\"nodAction\":-3,\"padSpeed\":\"fast\",\"nodOn\":false}");
                auto clamped = live;
                clamped.applyAssignments (broken);
                expect (clamped.xTarget == 127 && clamped.nodAction == 0 && std::abs (clamped.pad.speed - live.pad.speed) < 1.0e-6f
                            && ! clamped.nodOn && clamped.shakeOn == live.shakeOn,
                        "camera: broken values are skipped or clamped, missing ones stay");

                // carried over: rename, patch, and a save back into its own slot without camera (as by an older version)
                juce::var after;
                vm::Settings scratch;
                expect (again.rename (13, "Umbenannt") && again.patch (13, fields::subset (louder, { "harmonyGainDb" }))
                            && again.save (13, "Umbenannt", wanted, true)
                            && again.load (13, scratch, &after) && juce::JSON::toString (after) == juce::JSON::toString (camera),
                        "camera: rename, patch and a save without camera keep the assignments");
                expect (again.save (13, "Umbenannt", wanted, false) && again.load (13, scratch, &after) && after.isVoid(),
                        "camera: another preset without assignments written over it: they go");
            }

            // 2.1: the preset image leaves out the instrument profile and the wiring.
            const auto presetPart = fields::toVar (wanted, fields::Part::presetImage);
            expect (fields::toVar (wanted).hasProperty ("gainDb") && ! presetPart.hasProperty ("gainDb") && ! presetPart.hasProperty ("dryKill")
                        && presetPart.hasProperty ("harmonyGainDb") && fields::profileKeys().size() == 17,   // 2.3: + bleedSuppression; 2.4: + its three options
                    "the preset image has no profile or wiring keys");

            // 2.1: a profile's values as JSON and back (the 13 keys plus the camera dead zone).
            auto profile = vm::ProfileValues::of (wanted, 0.22f);
            profile.inputGainDb = 6.5f;
            profile.lowestNote = 48;
            const auto back = fields::profileFromVar (fields::profileToVar (profile));
            expect (vm::sameProfileValues (back, profile) && fields::profileToVar (profile).hasProperty ("padDeadZone"),
                    "a profile's values come back from JSON");
            auto outside = profile;
            outside.gateOffDb = 0.0f;
            outside.deadZone = 0.4f;
            const auto tidied = fields::profileFromVar (fields::profileToVar (outside));
            expect (tidied.gateOffDb <= tidied.gateDb && tidied.deadZone <= vm::ProfileValues::kMaxDeadZone,
                    "profile values from JSON are clamped (Out <= In, dead zone <= 25 %)");
        }

        {
            juce::PropertiesFile::Options options;
            options.millisecondsBeforeSaving = -1;
            const auto file = folder.getChildFile ("test.settings");
            {
                juce::PropertiesFile props (file, options);
                fields::save (props, wanted);
                props.save();
            }
            juce::PropertiesFile props (file, options);
            vm::Settings loaded;
            fields::load (props, loaded);
            expect (image (loaded) == image (wanted), "the settings file gives back what was stored");

            // a file from version 1.3: one threshold, the pentatonic as a switch
            juce::PropertiesFile old (folder.getChildFile ("old.settings"), options);
            old.setValue ("gateDb", -38.0);
            old.setValue ("scaleMode", 5);
            old.setValue ("pentatonic", true);
            old.setValue ("keyFilter", true);
            vm::Settings migrated;
            fields::load (old, migrated);
            expect (std::abs (migrated.gateOffDb + 44.0f) < 1.0e-4f, "an older file ends notes 6 dB below its threshold");
            expect (migrated.scaleMode == 11 && ! migrated.pentatonic, "the pentatonic switch becomes the pentatonic scale");
            expect (! migrated.voicingEdited && vm::voicingMask (migrated) == vm::scale::presetMask (migrated.voicing),
                    "a file from before 2.0 plays the voicing's own voices");
            expect (migrated.formantCurve == vm::curve::defaultFormant() && migrated.hiCutCurve == vm::curve::defaultHiCut(),
                    "a file from before 2.0 starts with the standard curves");
        }

        {
            // A settings file of 1.5 (schema 2): the port is renamed, an untouched spread moves to the new default.
            juce::PropertiesFile::Options options;
            options.millisecondsBeforeSaving = -1;
            juce::PropertiesFile old15 (folder.getChildFile ("v15.settings"), options);
            old15.setValue ("settingsSchema", 2);
            old15.setValue ("midiPortName", "Archet");
            old15.setValue ("stereoSpread", 0.5);
            const SettingsStore store15 (old15);
            expect (old15.getValue ("midiPortName") == brand::kName && old15.getIntValue ("settingsSchema") == SettingsStore::kSchema,
                    "1.5 -> 2.0: the MIDI port is called VioLogic");
            expect (std::abs (old15.getDoubleValue ("stereoSpread") - 0.35) < 1.0e-6, "1.5 -> 2.0: the untouched spread of 50 % becomes 35 %");

            juce::PropertiesFile chosen (folder.getChildFile ("chosen.settings"), options);
            chosen.setValue ("settingsSchema", 2);
            chosen.setValue ("midiPortName", "ViolinMIDI");
            chosen.setValue ("stereoSpread", 0.8);
            const SettingsStore storeChosen (chosen);
            expect (chosen.getValue ("midiPortName") == brand::kName && std::abs (chosen.getDoubleValue ("stereoSpread") - 0.8) < 1.0e-6,
                    "1.5 -> 2.0: a spread the player chose stays");

            juce::PropertiesFile fresh (folder.getChildFile ("fresh.settings"), options);
            SettingsStore storeFresh (fresh);
            expect (fresh.getValue ("midiPortName") == brand::kName && ! fresh.containsKey ("stereoSpread"), "a new installation: VioLogic");

            auto global = storeFresh.load();
            expect (global.classicPure && ! global.english && ! global.buses.enabled, "3.0 defaults");
            global.classicPure = false;
            global.english = true;
            global.buses.enabled = true;
            global.buses.channels = { 1, 16, 8, 14, 3, 10, 4, 6 };
            storeFresh.save (global);
            auto copy = storeFresh.load();
            expect (copy.english && ! copy.classicPure && copy.buses.pack() == global.buses.pack(), "language, style and all bus channels persist");

            // 2.0 -> 1.5 -> 2.0: 1.5 writes schema 2 again but leaves "ensemble": a 50 % chosen in 2.0 stays.
            juce::PropertiesFile visited (folder.getChildFile ("visited.settings"), options);
            visited.setValue ("settingsSchema", 2);
            visited.setValue ("ensemble", 1.0);
            visited.setValue ("stereoSpread", 0.5);
            const SettingsStore storeVisited (visited);
            expect (std::abs (visited.getDoubleValue ("stereoSpread") - 0.5) < 1.0e-6, "after a visit to 1.5 a spread chosen in 2.0 stays");
        }

        {
            // Voices edited in 2.0 for "Enger Dreiklang"; 1.5 then chose the seventh chord (it only knows "voicing").
            juce::PropertiesFile::Options options;
            options.millisecondsBeforeSaving = -1;
            juce::PropertiesFile props (folder.getChildFile ("voicing.settings"), options);
            vm::Settings edited;
            edited.voicing = 0;
            edited.voicingEdited = true;
            edited.voicingVoices = vm::scale::presetMask (0) | vm::scale::maskBit (12);
            fields::save (props, edited);
            vm::Settings same;
            fields::load (props, same);
            expect (same.voicingEdited && vm::voicingMask (same) == edited.voicingVoices, "edited voices come back with their voicing");
            props.setValue ("voicing", 1);
            vm::Settings changed;
            fields::load (props, changed);
            expect (! changed.voicingEdited && vm::voicingMask (changed) == vm::scale::presetMask (1),
                    "voices edited for another voicing are not played on this one");
        }

        {
            // MIDI bindings of parameters another version has (1.5's "bodyKeep") are written back unchanged.
            MidiRemote remote;
            remote.fromJson ("[{\"id\":\"bodyKeep\",\"type\":\"cc\",\"channel\":0,\"number\":20},"
                             "{\"id\":\"triad\",\"type\":\"note\",\"channel\":3,\"number\":60}]");
            const auto json = remote.toJson();
            expect (json.contains ("bodyKeep") && json.contains ("\"triad\""), "MIDI bindings of other versions are kept");

            // The camera settings of 1.5 stay in the file for 1.5.
            auto camera = CameraSettings::fromJson ("{\"heightTarget\":2,\"low\":-0.3,\"high\":0.7}");
            expect (camera.yTarget == 11, "1.5's camera height on CC 11 becomes the Y axis on CC 11");
            camera.xTarget = 74;
            const auto cameraJson = camera.toJson();
            expect (cameraJson.contains ("heightTarget") && cameraJson.contains ("\"high\"") && cameraJson.contains ("xTarget"),
                    "1.5's camera keys are kept next to 2.0's");
        }

        for (const auto& line : MainComponent::freezeSelfTest (folder.getChildFile ("pedal")))
            expect (false, line.toRawUTF8());
        folder.deleteRecursively();

        // 2.1: the instrument profiles in the settings file (first start, round trip, a visit to 2.0 ...);
        // they write only into a temporary folder of their own.
        for (const auto& line : ProfileStore::selfTest())
            expect (false, line.toRawUTF8());

        // 2.1: the calibration's host - a draft never on disk, "Speichern" writes the after values
        for (const auto& line : MainComponent::calibrationSelfTest())
            expect (false, line.toRawUTF8());

        // 2.2: the camera assignments in the Sound-Presets, on a main view
        for (const auto& line : MainComponent::presetCameraSelfTest())
            expect (false, line.toRawUTF8());

        say (ok ? "storage: presets, settings file, instrument profiles and the calibration's saving read back what was written" : "storage: FAILED");
        return ok;
    }
}

namespace
{
    /** 2.1: the main window in every configuration that matters (window, fullscreen on the common
        screens, with the camera docked, paged). Everything outside its parent, every overlap and
        every cut text fails; a text JUCE squeezes a little (to no less than 70 % of its width) is
        reported only, since the system font decides it. */
    bool layoutCheck()
    {
        int failures = 0, squeezed = 0;
        for (const auto& p : layoutcheck::run())
        {
            const bool soft = p.problem.contains (" is squeezed");
            say ((soft ? "layout: note - " : "layout: FAILED - ") + p.configuration + ": " + p.problem);
            (soft ? squeezed : failures)++;
        }
        say (failures == 0 ? "layout: every configuration fits" + (squeezed > 0 ? " (" + juce::String (squeezed) + " squeezed texts)" : juce::String())
                           : "layout: FAILED (" + juce::String (failures) + " problems)");
        return failures == 0;
    }
}

namespace
{
    /** 2.3: the diagnosis recording in the app binary: a tone through the engine as the audio
        thread records it, exported to a temporary folder; every file is there and the MIDI in
        midi.csv is what was sent. */
    bool diagnosisCheck()
    {
        const double fs = 48000.0;
        vm::Engine engine;
        engine.prepare (fs);
        vm::diag::Recorder::Layout layout;
        layout.sampleRate = fs;
        layout.hopSamples = engine.hopSize() * engine.decimation();
        layout.windowSec = 2.0;
        vm::diag::Recorder recorder;
        recorder.allocate (layout);
        vm::diag::SettingsLog log;
        vm::Settings settings;
        recorder.setSettingsVersion (log.note (settings, 0));
        engine.setHopTap (&recorder);

        vm::MidiEventList events;
        events.reserve (4096);
        std::vector<float> block (256);
        double phase = 0.0;
        int sent = 0, fed = 0;
        for (int n = 0; n < 72000; n += 256, fed += 256)
        {
            for (size_t i = 0; i < block.size(); ++i)
            {
                phase += 220.0 / fs;
                phase -= std::floor (phase);
                block[i] = n + (int) i > 4800 && n + (int) i < 54000 ? (float) (0.2 * (2.0 * phase - 1.0)) : 0.0f;
            }
            recorder.beginChunk (block.data(), 256);
            events.clear();
            engine.process (block.data(), 256, settings, events);
            recorder.sent (events.data(), events.size());
            recorder.endChunk (nullptr, nullptr);
            for (const auto& e : events)
                sent += (e.bytes[0] & 0xF0) == 0x90 || (e.bytes[0] & 0xF0) == 0x80 ? 1 : 0;
        }
        engine.setHopTap (nullptr);

        const vm::diag::Snapshot snapshot = recorder.snapshot();
        const std::string folder = vm::calib::detail::temporaryFolder ("ViolinMIDI-selftest-diagnosis");
        vm::diag::ExportInfo info;
        info.appVersion = JUCE_APPLICATION_VERSION_STRING;
        std::string error;
        bool ok = vm::diag::writeFolder (folder, snapshot, log, info, error);
        for (const char* name : { "input.wav", "harmony.wav", "tracking.csv", "midi.csv", "midi.mid", "settings.txt", "settings-changes.csv", "info.json" })
            ok = ok && vm::calib::detail::exists (folder + "/" + name);
        const juce::StringArray midi = juce::StringArray::fromLines (juce::File (juce::String::fromUTF8 ((folder + "/midi.csv").c_str())).loadFileAsString());
        int notes = 0;
        for (const auto& line : midi)
            notes += line.contains (",note_on,") || line.contains (",note_off,") ? 1 : 0;
        ok = ok && snapshot.start == 0 && snapshot.length() == fed && notes == sent && sent == 2 && ! snapshot.hops.empty();
        vm::calib::detail::removeFolder (folder);
        say ("diagnosis: " + juce::String (snapshot.seconds(), 1) + " s window, " + juce::String ((int) snapshot.hops.size()) + " hops, "
             + juce::String (notes) + " of " + juce::String (sent) + " note events exported" + (ok ? "" : " - FAILED " + juce::String (error)));
        return ok;
    }
}

/** Listens to the port from the outside, the way MainStage would. */
struct SelfTest::Collector final : public juce::MidiInputCallback
{
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message) override
    {
        if (message.isNoteOn() && message.getNoteNumber() == 69 && message.getVelocity() == 100) gotNoteOn = true;
        if (message.isNoteOff() && message.getNoteNumber() == 69) gotNoteOff = true;
        if (message.isPitchWheel() && message.getPitchWheelValue() == 9000) gotBend = true;
        if (message.isController() && message.getControllerNumber() == 11 && message.getControllerValue() == 77) gotController = true;
    }

    bool complete() const { return gotNoteOn && gotNoteOff && gotBend && gotController; }

    std::atomic<bool> gotNoteOn { false }, gotNoteOff { false }, gotBend { false }, gotController { false };
};

SelfTest::SelfTest (std::function<void (int)> onFinished)
    : finished (std::move (onFinished)), collector (std::make_unique<Collector>())
{
}

SelfTest::~SelfTest()
{
    stopTimer();
    if (input != nullptr)
        input->stop();
}

void SelfTest::start()
{
    say (juce::String ("VioLogic (ViolinMIDI) self-test, version ") + JUCE_APPLICATION_VERSION_STRING);
    say ("fonts: " + brand::fontDescription());
    engineOk = layoutCheck();
    engineOk = engineCheck() && engineOk;
    engineOk = blackHoleCheck() && engineOk;
    engineOk = storageCheck() && engineOk;
    engineOk = diagnosisCheck() && engineOk;   // 2.3

    // The virtual port, created exactly as the app creates it.
    output = juce::MidiOutput::createNewDevice (kTestPortName);

    if (output == nullptr)
    {
       #if JUCE_MAC
        say ("midi: FAILED to create the virtual port");
        finish (false);
       #else
        say ("midi: virtual ports are not available on this system - skipped");
        finish (true);
       #endif
        return;
    }

    say ("midi: virtual port created");
    state = State::waitingForPort;
    ticks = 0;
    startTimer (kTickMs);
}

void SelfTest::timerCallback()
{
    ++ticks;

    if (state == State::waitingForPort)
    {
        // Other programs find the port in the system's list of MIDI sources.
        juce::String identifier;
        for (const auto& device : juce::MidiInput::getAvailableDevices())
            if (device.name == kTestPortName)
                identifier = device.identifier;

        if (identifier.isEmpty())
        {
            if (ticks > kListTimeoutTicks)
            {
                say ("midi: FAILED - the port does not show up in the list of MIDI sources");
                finish (false);
            }
            return;
        }

        say ("midi: port is listed for other programs");
        input = juce::MidiInput::openDevice (identifier, collector.get());
        if (input == nullptr)
        {
            say ("midi: FAILED to open the port as another program would");
            finish (false);
            return;
        }

        input->start();
        state = State::sending;
        ticks = 0;
        return;
    }

    if (state == State::sending)
    {
        if (collector->complete() || ticks > kSendTimeoutTicks)
        {
            say ("midi: received note-on " + juce::String ((int) collector->gotNoteOn.load())
                 + ", note-off " + juce::String ((int) collector->gotNoteOff.load())
                 + ", pitch bend " + juce::String ((int) collector->gotBend.load())
                 + ", expression " + juce::String ((int) collector->gotController.load()));
            finish (collector->complete());
            return;
        }

        output->sendMessageNow (juce::MidiMessage::pitchWheel (1, 9000));
        output->sendMessageNow (juce::MidiMessage::controllerEvent (1, 11, 77));
        output->sendMessageNow (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 100));
        output->sendMessageNow (juce::MidiMessage::noteOff (1, 69));
    }
}

void SelfTest::finish (bool midiOk)
{
    stopTimer();
    state = State::done;
    if (input != nullptr)
        input->stop();
    input.reset();
    output.reset();

    const int code = (engineOk ? 0 : 1) + (midiOk ? 0 : 2);
    say (code == 0 ? "SELFTEST OK" : "SELFTEST FAILED (code " + juce::String (code) + ")");

    // Reported from a fresh message, so the app can quit cleanly whether this
    // was reached from the timer or straight from start().
    if (finished != nullptr)
    {
        auto callback = finished;
        juce::MessageManager::callAsync ([callback, code] { callback (code); });
    }
}
