// One vocabulary for both timeline lanes and tracking.csv. Codes are stable
// across releases. Plain UTF-8 literals, no allocation on the audio thread.
#pragma once

#include "Types.h"

namespace vm
{
struct SilentReason
{
    const char* code;
    const char* label;
    const char* detail;
};

inline constexpr SilentReason silentReason (Silent why) noexcept
{
    switch (why)
    {
        case Silent::none:          return { "", "", "" };
        case Silent::noPitch:       return { "no_pitch", "Kein Ton", "Keine regelmäßige Schwingung erkannt." };
        case Silent::jumpGuard:     return { "jump_guard", "Sprung", "Der Sprungschutz prüft einen großen Tonsprung." };
        case Silent::octaveGuard:   return { "octave_guard", "Oktave", "Der Oktavschutz prüft einen möglichen Oberton." };
        case Silent::keyFilter:     return { "key_filter", "Tonart", "Der Ton liegt außerhalb der gewählten Skala." };
        case Silent::uncertain:     return { "uncertain", "Unsicher", "Die Tonhöhe ist für „Ganz sicher“ noch zu unsicher." };
        case Silent::bleed:         return { "bleed", "Leersaite", "Die Dämpfung unterdrückt das Nachklingen einer Leersaite." };
        case Silent::other:         return { "other", "Gesperrt", "Die frühere Version hat keinen genaueren Grund aufgezeichnet." };
        case Silent::outsideRange:  return { "out_of_range", "Tonumfang", "Die Tonhöhe liegt außerhalb des eingestellten Tonumfangs." };
        case Silent::weakPitch:     return { "weak_pitch", "Klarheit", "Die Tonhöhe ist für die gewählte Ansprache zu undeutlich." };
        case Silent::onsetGate:     return { "onset_gate", "Ansatz", "Der Pegel reicht nach der letzten Note noch nicht für einen neuen Ansatz." };
        case Silent::repeatGuard:   return { "repeat_guard", "Nachklang", "Ein neuer Anschlag hebt sich noch nicht genug vom Nachklang ab." };
        case Silent::confirming:    return { "confirming", "Tonprüfung", "Die Tonhöhe muss noch über mehrere Messungen stabil bleiben." };
        case Silent::betweenNotes:  return { "between_notes", "Halbton", "Die Tonhöhe liegt noch zwischen zwei Halbtönen." };
        case Silent::release:       return { "release", "Pegelabfall", "Die Note endet nach einem starken Pegelabfall." };
        case Silent::bridgeEnded:   return { "bridge_ended", "Ton verloren", "Die Tonhöhe ging länger als die Überbrückungszeit verloren." };
        case Silent::freezePending: return { "freeze_pending", "Freeze", "Step wartet auf den ersten spielbaren Ton." };
        case Silent::noVoices:      return { "no_voices", "Keine Stimme", "Auf den eingeschalteten Signalwegen ist keine Stimme aktiv." };
        case Silent::noPeriod:      return { "no_period", "Periode", "Dem Harmonizer fehlt eine gültige Schwingungsdauer." };
        case Silent::audioMuted:    return { "audio_muted", "Slot 1", "Die Audioteilnahme der Harmonien in Slot 1 ist aus oder der Mix steht auf null." };
        case Silent::noAudio:       return { "no_audio_output", "Ausgang", "Für die Audioausgabe steht kein Ausgang bereit." };
    }
    return { "unknown", "Unbekannt", "Der aufgezeichnete Diagnosecode ist unbekannt." };
}
} // namespace vm
