#include "SettingsStore.h"

#include "Brand.h"
#include "SettingsFields.h"

#include <cmath>

namespace key
{
    // The engine settings and their keys are in core/SettingsText.cpp.
    constexpr const char* audioState    = "audioState";
    // added in 1.2
    constexpr const char* schema        = "settingsSchema";
    constexpr const char* lastVersion   = "lastVersion";
    constexpr const char* midiPortName  = "midiPortName";
    constexpr const char* windowX       = "windowX";
    constexpr const char* windowY       = "windowY";
    // added in 1.3
    constexpr const char* midiInput     = "midiInput";
    constexpr const char* midiMap       = "midiMap";
    // added in 1.4
    constexpr const char* midiProgramChannel = "midiProgramChannel";
    constexpr const char* presetSlot    = "presetSlot";
    // added in 1.5
    constexpr const char* camera        = "camera";
    constexpr const char* bufferChosen  = "bufferChosen";
    // an engine setting (core/SettingsText.cpp) whose default changed in 2.0
    constexpr const char* stereoSpread  = "stereoSpread";
    // added in 2.1
    constexpr const char* chordInput    = "chordInput";
    constexpr const char* chordSplit    = "chordSplit";
    constexpr const char* chordWholeKeyboard = "chordWholeKeyboard";
    constexpr const char* chordLatch    = "chordLatch";
    constexpr const char* profiles      = "instrumentProfiles";
    constexpr const char* profilesUnreadable = "instrumentProfilesUnreadable";
    constexpr const char* calibrationMode = "calibrationMode";
    constexpr const char* lastCalibration = "lastCalibration";
    constexpr const char* fullscreen    = "fullscreen";
    constexpr const char* displayZoomX  = "displayZoomX";
    constexpr const char* displayZoomY  = "displayZoomY";
    constexpr const char* harmonizerOutputDevice = "harmonizerOutputDevice";
    constexpr const char* harmonizerOutputPair   = "harmonizerOutputPair";
    // added in 2.2
    constexpr const char* midiFeedbackOutput  = "midiFeedbackOutput";
    constexpr const char* midiFeedbackProgram = "midiFeedbackProgram";
    // added in 2.3
    constexpr const char* ownVoicings = "ownVoicings";
    constexpr const char* diagnosisRecording = "diagnosisRecording";
    constexpr const char* ownVoicingChosen = "ownVoicingChosen";
    constexpr const char* midiMainBefore = "midiMainBeforeOff";
    constexpr const char* midiHarmonyBefore = "midiHarmonyBeforeOff";
    // added in 2.4
    constexpr const char* intonationShow = "intonationShow";
    constexpr const char* intonationReference = "intonationReference";
}

SettingsStore::SettingsStore (juce::PropertiesFile& file) : props (file)
{
    migrate();
}

int SettingsStore::bendRangeIndex (float semitones)
{
    int best = 0;
    for (int i = 1; i < kNumBendRanges; ++i)
        if (std::abs (kBendRanges[i] - semitones) < std::abs (kBendRanges[best] - semitones))
            best = i;
    return best;
}

void SettingsStore::migrate()
{
    const int schema = props.getIntValue (key::schema, 0);
    if (schema >= kSchema)
        return;

    // 2.0: the app is called VioLogic, and so is its MIDI port - for every
    // installation, also those set up for "Archet" or "ViolinMIDI" (MainStage
    // needs the port chosen once more). Until 1.5 the port of an installation
    // from 1.0 or 1.1 kept the name "ViolinMIDI".
    props.setValue (key::midiPortName, brand::kName);

    // 2.0: the voices of the audio harmonizer are spread +-35 % by default
    // instead of +-50 %. A spread still at the old default moves with it - once:
    // 1.5 writes schema 2 again after a visit, but it leaves "ensemble", which
    // only 2.0 writes, so a 50 % chosen in 2.0 is never taken for the old default.
    if (schema >= 1 && ! props.containsKey ("ensemble") && props.containsKey (key::stereoSpread)
        && std::abs (props.getDoubleValue (key::stereoSpread) - 0.5) < 1.0e-6)
        props.setValue (key::stereoSpread, (double) vm::Settings().stereoSpread);

    props.setValue (key::schema, kSchema);
}

AppSettings SettingsStore::load()
{
    AppSettings s;
    fields::load (props, s.engine);

    s.midiInputName = props.getValue (key::midiInput);
    s.midiMapJson   = props.getValue (key::midiMap);
    s.midiProgramChannel = juce::jlimit (-1, 16, props.getIntValue (key::midiProgramChannel, 0));
    s.presetSlot    = juce::jlimit (0, 128, props.getIntValue (key::presetSlot, 0));
    s.cameraJson    = props.getValue (key::camera);
    s.bufferChosen  = props.getBoolValue (key::bufferChosen, false);

    s.midiPortName = props.getValue (key::midiPortName, brand::kName).trim();
    if (s.midiPortName.isEmpty())
        s.midiPortName = brand::kName;

    s.hasWindowPosition = props.containsKey (key::windowX) && props.containsKey (key::windowY);
    s.windowX = props.getIntValue (key::windowX);
    s.windowY = props.getIntValue (key::windowY);

    s.chordInputName = props.getValue (key::chordInput);
    s.chordSplit = juce::jlimit (24, 96, props.getIntValue (key::chordSplit, 60));
    s.chordWholeKeyboard = props.getBoolValue (key::chordWholeKeyboard, false);
    s.chordLatch = props.getBoolValue (key::chordLatch, true);

    s.profilesJson = props.getValue (key::profiles);
    s.profilesUnreadable = props.getValue (key::profilesUnreadable);
    s.lastVersion = props.getValue (key::lastVersion);   // save() overwrites it with this version

    s.calibrationMode = juce::jlimit (0, 1, props.getIntValue (key::calibrationMode, 0));
    s.lastCalibration = props.getValue (key::lastCalibration);

    s.english = props.getBoolValue ("english", false);
    s.classicPure = props.getBoolValue ("classicPure", true);
    if (props.containsKey ("audioBuses30"))
        s.buses = routing::Matrix::unpack ((uint64_t) props.getValue ("audioBuses30").getLargeIntValue());
    s.fullscreen = props.getBoolValue (key::fullscreen, false);
    s.displayZoomX = juce::jlimit (0, 4, props.getIntValue (key::displayZoomX, 2));
    s.displayZoomY = juce::jlimit (0, 4, props.getIntValue (key::displayZoomY, 2));
    s.harmonizerOutputStored = props.containsKey (key::harmonizerOutputDevice);
    s.harmonizerOutputDevice = props.getValue (key::harmonizerOutputDevice);
    s.harmonizerOutputPair = juce::jlimit (0, 31, props.getIntValue (key::harmonizerOutputPair, 0));

    // 2.2: missing in older files: off, as before
    s.midiFeedbackOutput = props.getValue (key::midiFeedbackOutput);
    s.midiFeedbackProgram = props.getBoolValue (key::midiFeedbackProgram, false);
    s.ownVoicingsJson = props.getValue (key::ownVoicings);   // 2.3: missing = none
    s.ownVoicingChosen = props.getValue (key::ownVoicingChosen);
    s.diagnosisRecording = props.getBoolValue (key::diagnosisRecording, true);   // 2.3: on unless switched off
    s.vmp = props.getBoolValue ("vmp", false);
    s.vmpContext = props.getBoolValue ("vmpContext", false);
    s.midiMainBefore = props.getBoolValue (key::midiMainBefore, true);           // 2.3: "MIDI an" after a restart
    s.midiHarmonyBefore = props.getBoolValue (key::midiHarmonyBefore, true);
    s.intonationShow = props.getBoolValue (key::intonationShow, true);   // 2.4
    s.intonationReference = juce::jlimit (0, 1, props.getIntValue (key::intonationReference, 0));
    return s;
}

void SettingsStore::save (const AppSettings& s)
{
    fields::save (props, s.engine);
    props.setValue (key::midiInput, s.midiInputName);
    props.setValue (key::midiMap, s.midiMapJson);
    props.setValue (key::midiProgramChannel, s.midiProgramChannel);
    props.setValue (key::presetSlot, s.presetSlot);
    props.setValue (key::camera, s.cameraJson);
    props.setValue (key::bufferChosen, s.bufferChosen);
    props.setValue (key::midiPortName, s.midiPortName);
    props.setValue (key::schema, kSchema);
    props.setValue (key::lastVersion, JUCE_APPLICATION_VERSION_STRING);

    if (s.hasWindowPosition)
    {
        props.setValue (key::windowX, s.windowX);
        props.setValue (key::windowY, s.windowY);
    }

    props.setValue (key::chordInput, s.chordInputName);
    props.setValue (key::chordSplit, juce::jlimit (24, 96, s.chordSplit));
    props.setValue (key::chordWholeKeyboard, s.chordWholeKeyboard);
    props.setValue (key::chordLatch, s.chordLatch);

    props.setValue (key::profiles, s.profilesJson);
    if (s.profilesUnreadable.isNotEmpty())
        props.setValue (key::profilesUnreadable, s.profilesUnreadable);

    props.setValue (key::calibrationMode, juce::jlimit (0, 1, s.calibrationMode));
    props.setValue (key::lastCalibration, s.lastCalibration);

    props.setValue ("english", s.english);
    props.setValue ("classicPure", s.classicPure);
    props.setValue ("audioBuses30", juce::String ((juce::int64) s.buses.pack()));
    props.setValue (key::fullscreen, s.fullscreen);
    props.setValue (key::displayZoomX, juce::jlimit (0, 4, s.displayZoomX));
    props.setValue (key::displayZoomY, juce::jlimit (0, 4, s.displayZoomY));
    if (s.harmonizerOutputStored)
    {
        props.setValue (key::harmonizerOutputDevice, s.harmonizerOutputDevice);
        props.setValue (key::harmonizerOutputPair, juce::jlimit (0, 31, s.harmonizerOutputPair));
    }

    // 2.2
    props.setValue (key::midiFeedbackOutput, s.midiFeedbackOutput);
    props.setValue (key::midiFeedbackProgram, s.midiFeedbackProgram);
    if (s.ownVoicingsJson.isNotEmpty() || props.containsKey (key::ownVoicings))   // 2.3
        props.setValue (key::ownVoicings, s.ownVoicingsJson);
    if (s.ownVoicingChosen.isNotEmpty() || props.containsKey (key::ownVoicingChosen))
        props.setValue (key::ownVoicingChosen, s.ownVoicingChosen);
    props.setValue (key::diagnosisRecording, s.diagnosisRecording);   // 2.3
    props.setValue ("vmp", s.vmp);
    props.setValue ("vmpContext", s.vmpContext);
    props.setValue (key::midiMainBefore, s.midiMainBefore);
    props.setValue (key::midiHarmonyBefore, s.midiHarmonyBefore);
    props.setValue (key::intonationShow, s.intonationShow);   // 2.4
    props.setValue (key::intonationReference, s.intonationReference);
}

std::unique_ptr<juce::XmlElement> SettingsStore::audioState() const
{
    auto state = props.getXmlValue (key::audioState);
    if (state != nullptr)
        state->removeAttribute ("audioDeviceRate"); // never change the rate other programs are using
    return state;
}

void SettingsStore::saveAudioState (const juce::XmlElement& state)
{
    juce::XmlElement copy (state);
    copy.removeAttribute ("audioDeviceRate");
    props.setValue (key::audioState, &copy);
}

void SettingsStore::flush()
{
    props.saveIfNeeded();
}
