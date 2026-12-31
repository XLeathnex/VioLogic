#pragma once
#include "Engine.h"
#include "Vmp.h"
namespace vm {
struct Observation {
  int root = -1, mask = 0, source = 0, confidence = 127, chord = -1, tones = 0,
      bass = -1;
  float pitch = 0, level = -120;
  int active = 0;
  bool glide = false, context = false;
};
inline Observation observe(const Engine &engine, const Settings &s) {
  const auto &m = engine.meter();
  const auto &c = engine.chordTracker().context();
  Observation a;
  if (s.harmonySource == HarmonySource::FixedKey) {
    a.root = s.keyRoot;
    a.mask = int(scale::mask(a.root, s.scaleMode, s.pentatonic));
    a.source = 1;
    a.confidence = 100;
  } else if (s.harmonySource == HarmonySource::AutoScale && m.autoRoot >= 0 &&
             m.autoConfidence > 0) {
    a.root = m.autoRoot;
    a.mask = int(scale::mask(m.autoRoot, m.autoMode, false));
    a.source = 3;
    a.confidence = int(m.autoConfidence * 100 + 0.5f);
  } else if (s.harmonySource == HarmonySource::ExternalChords && c.hasChord) {
    a.root = c.scaleRoot;
    a.mask = c.scaleMask;
    a.source = 2;
  }
  if (c.hasChord && c.active) {
    a.chord = c.chord.root;
    a.tones = c.chordMask;
    a.bass = c.chord.bass;
  }
  a.active = m.active ? (m.held || s.freezeSolo ? 2 : 1) : 0;
  a.glide = m.glissHeld;
  a.level = m.levelDb;
  a.pitch = m.voiced ? m.pitch : 0;
  return a;
}
inline bool melody(const MidiEvent &e, const Settings &s, int primary = -1,
                   int secondary = -1) {
  // R12: role belongs to this event. A member can carry melody, then
  // harmony, even within a single audio block. Keep all setup RPNs.
  if (e.harmony || e.particle)
    return false;
  if (s.lowerZone())
    return s.midiMain;
  const int ch = (e.bytes[0] & 15) + 1;
  if (s.triad && ch == s.triadChannel)
    return false;
  // Zero means that the second string shares the main channel. Its
  // attack must not replace the primary note in the recovery snapshot.
  const int secondChannel = s.doubleChannel ? s.doubleChannel : s.midiChannel;
  if (s.doubleString && ch == secondChannel && (e.bytes[0] & 240) == 144 &&
      e.bytes[2] && e.bytes[1] == secondary && secondary != primary)
    return false;
  return s.midiMain && (s.mpe || ch == s.midiChannel);
}
// One confirmed melody voice per MIDI/MPE channel. Keep the actual On and
// pitch so an overrun can recover without guessing a key or velocity.
struct MelodySnapshot {
  MidiEvent note[16]{}, pitch[16]{};
  void accept(const MidiEvent &e) noexcept {
    const auto channel = e.bytes[0] & 15;
    auto &held = note[channel];
    switch (e.bytes[0] >> 4) {
    case 14:
      pitch[channel] = e;
      break;
    case 9:
      if (e.bytes[2]) {
        held = e;
        break;
      }
      [[fallthrough]];
    case 8:
      if (held.bytes[1] == e.bytes[1])
        held = {};
      break;
    case 11:
      if (e.bytes[1] == 120 || e.bytes[1] == 123)
        held = {};
      if (e.bytes[1] == 121)
        pitch[channel] = {};
      break;
    }
  }
  template <class Sink> void restore(Sink send) const {
    for (int i = 0; i < 16; ++i)
      if (note[i].bytes[0]) {
        if (pitch[i].bytes[0])
          send(pitch[i]);
        send(note[i]);
      }
  }
};
struct Publisher {
  int seq = 0, session = 0;
  int64_t heartbeat = -1000, refresh = -1000, performance = -1000, quiet = -1;
  bool phrase = false, paused = false, glide = false;
  float centre = 0, depth = 0, activity = 0, previous = 0;
  int sign = 0, cycles = 0;
  int64_t crossing = -1;
  vmp::Message key{}, chord{}, perf{};
  template <class Sink> void update(Observation a, int64_t now, Sink send) {
    using namespace vmp;
    auto emit = [&](Message m) {
      m.seq = seq;
      seq = (seq + 1) & 16383;
      send(m);
    };
    if (now - heartbeat >= 500) {
      emit(make(Hello, {47, 0, session % 128, session / 128}));
      heartbeat = now;
    }
    bool force = now - refresh >= 1000;
    if (force)
      refresh = now;
    auto change = [&](Message &last, Message next) {
      if (force || last.data != next.data) {
        last = next;
        emit(next);
      }
    };
    change(key, make(Key, {a.root < 0 ? U : a.root, a.mask % 128, a.mask / 128,
                           a.confidence, a.source}));
    change(chord,
           make(Chord, {a.chord < 0 ? U : a.chord, a.tones % 128, a.tones / 128,
                        a.bass < 0 ? U : a.bass, U, a.chord < 0 ? 0 : 2}));
    if (a.active) {
      if (!phrase || paused)
        emit(make(Phrase, {paused ? 4 : 1, U}));
      phrase = true;
      paused = false;
      quiet = -1;
    } else if (phrase) {
      if (quiet < 0)
        quiet = now;
      if (!paused && now - quiet >= 300) {
        emit(make(Phrase, {3, U}));
        paused = true;
      }
      if (now - quiet >= 950) {
        emit(make(Phrase, {2, U}));
        paused = phrase = false;
      }
    }
    if (a.glide && !glide && previous > 0 && a.pitch > 0 &&
        std::abs(a.pitch - centre) > .2f)
      emit(make(Gesture, {a.pitch > centre ? 1 : 2, U, U}));
    glide = a.glide;
    if (a.pitch <= 0 || previous <= 0 || a.glide ||
        std::abs(a.pitch - centre) > 1) {
      centre = a.pitch;
      cycles = sign = 0;
      depth = 0;
      crossing = -1;
    } else {
      centre += .04f * (a.pitch - centre);
      float delta = a.pitch - centre;
      depth = std::max(std::abs(delta), depth * .98f);
      if (std::abs(delta) > .045f && (delta > 0 ? 1 : -1) != sign) {
        sign = delta > 0 ? 1 : -1;
        cycles = crossing >= 0 && now - crossing >= 45 && now - crossing <= 160
                     ? cycles + 1
                     : 0;
        crossing = now;
      }
      if (now - crossing > 180)
        cycles = 0;
    }
    previous = a.pitch;
    activity += .03f * ((a.active ? 100.f : 0.f) - activity);
    if (force || now - performance >= 50) {
      int dyn = std::clamp(int((a.level + 60) * 1.8f), 0, 100);
      change(perf, make(Performance,
                        {a.active, dyn, int(activity),
                         cycles >= 4 ? std::min(100, int(depth * 200)) : U,
                         (dyn + int(activity)) / 2, U, U}));
      performance = now;
    }
  }
};
} // namespace vm
