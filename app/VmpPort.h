#pragma once
#include "Publisher.h"
#include <bitset>
#include <juce_audio_utils/juce_audio_utils.h>
#include <thread>
class VmpPort {
  struct Frame {
    unsigned epoch;
    vm::Observation state;
  };
  struct Event {
    unsigned epoch;
    vm::MidiEvent midi;
  };
  vm::SpscRing<Frame> frames{128};
  vm::SpscRing<Event> notes{2048};
  std::atomic<unsigned> epoch{1};
  std::atomic<bool> wanted{false}, quit{false}, test{false};
  std::thread worker;
  bool wasActive = false;
  double untilFrame = 0;
  int routing = -1;
  void lost() {
    ++drops;
    ++epoch;
  }
  void run() {
    std::unique_ptr<juce::MidiOutput> port;
    std::bitset<2048> held;
    vm::Publisher publisher;
    unsigned current = 0;
    bool live = false;
    int64_t nextAttempt = 0, last = 0;
    auto wire = [&](vmp::Message m) {
      auto p = vmp::encode(vmp::configured(), m);
      if (p.size && port) {
        port->sendMessageNow(juce::MidiMessage(p.bytes, p.size));
        ++packets;
      }
    };
    auto stop = [&] {
      if (port) {
        for (int i = 0; i < 2048; ++i)
          if (held[size_t(i)])
            port->sendMessageNow(
                juce::MidiMessage::noteOff(1 + i / 128, i % 128));
        if (live) {
          publisher.refresh = -1000;
          publisher.update({}, last + 1, wire);
        }
      }
      live = false;
      held.reset();
      publisher = {};
      publisher.session = juce::Random::getSystemRandom().nextInt(16384);
    };
    while (!quit) {
      int64_t now = int64_t(juce::Time::getMillisecondCounterHiRes());
      if (current != epoch ||
          ((live || held.any()) && last && now - last > 500)) {
        stop();
        current = epoch.load();
      }
      if (!wanted)
        status = 0;
      if (!wanted && port) {
        stop();
        port.reset();
        status = 0;
      }
      if (wanted && !port && now >= nextAttempt) {
        port = juce::MidiOutput::createNewDevice("VioLogic VMP");
        status = port ? 1 : -1;
        nextAttempt = now + 2000;
      }
      Event e;
      for (int i = 0; i < 2048 && notes.pop(&e, 1); ++i) {
        if (e.epoch != current && e.epoch == epoch.load()) {
          stop();
          current = e.epoch;
        }
        if (!port || e.epoch != current)
          continue;
        auto &b = e.midi.bytes;
        auto k = size_t((b[0] & 15) * 128 + b[1]);
        int t = b[0] & 240;
        if (t == 128 || (t == 144 && !b[2])) {
          if (!held[k])
            continue;
          held.reset(k);
        } else if (t == 144)
          held.set(k);
        last = now;
        port->sendMessageNow(juce::MidiMessage(b, e.midi.size));
        ++packets;
      }
      Frame f;
      for (int i = 0; i < 128 && frames.pop(&f, 1); ++i) {
        if (!port || f.epoch != current)
          continue;
        last = now;
        if (f.state.context && vmp::configured().valid()) {
          publisher.update(f.state, now, wire);
          live = true;
        }
      }
      if (port && test.exchange(false) && held.none()) {
        port->sendMessageNow(juce::MidiMessage::noteOn(1, 69, (juce::uint8)64));
        port->sendMessageNow(juce::MidiMessage::noteOff(1, 69));
        packets += 2;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(port ? 1 : 25));
    }
    stop();
  }

public:
  std::atomic<int> status{0};
  std::atomic<unsigned> drops{0}, packets{0};
  std::atomic<bool> context{false}, dry{false};
  void enable(bool on, bool data, bool through) {
    dry = through;
    context = data;
    wanted = on;
    if (on && !worker.joinable())
      worker = std::thread([this] { run(); });
  }
  void signal() {
    if (status == 1)
      test = true;
  }
  ~VmpPort() {
    quit = true;
    if (worker.joinable())
      worker.join();
  }
  void reset() {
    ++epoch;
    wasActive = false;
    untilFrame = 0;
  }
  void capture(const vm::Engine &engine, const vm::Settings &s,
               const vm::MidiEventList &events, double dt) {
    if (!wanted || !s.enabled) {
      if (wasActive)
        reset();
      return;
    }
    int mode = s.midiChannel + (s.mpe ? 32 : 0) + (s.midiMain ? 64 : 0) +
               (context ? 128 : 0) + (s.triad ? s.triadChannel * 256 : 0);
    if (mode != routing) {
      reset();
      routing = mode;
    }
    wasActive = true;
    for (auto &m : events)
      if (vm::melody(m, s)) {
        Event e{epoch.load(), m};
        if (!notes.push(&e, 1)) {
          lost();
          break;
        }
      }
    untilFrame -= dt;
    if (untilFrame <= 0) {
      untilFrame += .01;
      Frame f{epoch.load(), vm::observe(engine, s)};
      f.state.context = context.load();
      if (!frames.push(&f, 1))
        lost();
    }
  }
};
