#pragma once
#include "Publisher.h"
#include "MidiTxMonitor.h"
#include "SpscRing.h"
#include <bitset>
#include <juce_audio_devices/juce_audio_devices.h>
#include <thread>
class VmpPort {
  vm::tx::Monitor& monitor;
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
  std::atomic<int> camera{0};
  std::atomic<bool> wanted{false}, quit{false}, test{false};
  std::thread worker;
  vm::MelodySnapshot snapshot;
  bool wasActive = false, recovering = false;
  double untilFrame = 0;
  int routing = -1;
  void lost() {
    recovering = true;
    ++drops;
    ++epoch;
  }
  void run() {
    std::unique_ptr<juce::MidiOutput> port;
    std::bitset<2048> held;
    std::bitset<16> sustain;
    vm::Publisher publisher;
    unsigned current = 0;
    bool live = false;
    int64_t nextAttempt = 0, last = 0, testOff = 0;
    // Route all non-SysEx sends through the same submission tap, including
    // worker-generated cleanup, retransmissions and the VMP test pulse.
    auto sendShort = [&](const juce::MidiMessage& message) {
      monitor.submitShort(vm::tx::Port::vmp, message.getRawData(),
                          message.getRawDataSize(),
                          [&] { port->sendMessageNow(message); });
    };
    auto wire = [&](vmp::Message m) {
      auto p = vmp::encode(vmp::configured(), m);
      if (p.size && port) {
        port->sendMessageNow(juce::MidiMessage(p.bytes, p.size));
        monitor.submittedContext();
        ++packets;
      }
    };
    auto endTest = [&] {
      if (testOff && port) {
        sendShort(juce::MidiMessage::noteOff(1, 69));
        ++packets;
      }
      testOff = 0;
    };
    auto stop = [&] {
      endTest();
      camera = 0;
      test = false;
      if (port) {
        for (int ch = 0; ch < 16; ++ch)
          if (sustain[size_t(ch)])
            sendShort(
                juce::MidiMessage::controllerEvent(ch + 1, 64, 0));
        for (int i = 0; i < 2048; ++i)
          if (held[size_t(i)])
            sendShort(
                juce::MidiMessage::noteOff(1 + i / 128, i % 128));
        if (live) {
          publisher.refresh = -1000;
          publisher.update({}, last + 1, wire);
        }
      }
      live = false;
      held.reset();
      sustain.reset();
      publisher = {};
      publisher.session = juce::Random::getSystemRandom().nextInt(16384);
    };
    while (!quit) {
      int64_t now = int64_t(juce::Time::getMillisecondCounterHiRes());
      if (current != epoch ||
          ((live || held.any() || sustain.any()) && last && now - last > 500)) {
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
        if (t == 176 && (b[1] == 64 || b[1] == 121))
          sustain.set(b[0] & 15, b[1] == 64 && b[2] >= 64);
        if (t == 128 || (t == 144 && !b[2])) {
          if (!held[k])
            continue;
          held.reset(k);
        } else if (t == 144) {
          if (k == 69)
            endTest();
          if (held[k]) {
            sendShort(
                juce::MidiMessage::noteOff(1 + (b[0] & 15), b[1]));
            ++packets;
          }
          held.set(k);
        }
        last = now;
        sendShort(juce::MidiMessage(b, e.midi.size));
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
      if (int event = camera.exchange(0); event && live && context) {
        auto m = vmp::make(vmp::Gesture, {event, vmp::U, vmp::U});
        m.seq = publisher.seq;
        publisher.seq = (publisher.seq + 1) & 16383;
        wire(m);
      }
      if (testOff && now >= testOff)
        endTest();
      if (port && test.exchange(false) && held.none() && !testOff) {
        sendShort(juce::MidiMessage::noteOn(1, 69, (juce::uint8)64));
        testOff = now + 140;
        ++packets;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(port ? 1 : 25));
    }
    stop();
  }

public:
  explicit VmpPort(vm::tx::Monitor& tx) noexcept : monitor(tx) {}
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
  void gesture(int type) {
    if (status == 1 && wanted && context)
      camera = type;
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
    snapshot = {};
    recovering = false;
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
    int mode = (s.midiMain ? 64 : 0) + (context ? 128 : 0) +
               (s.lowerZone() ? 8192 : s.midiChannel + (s.mpe ? 32 : 0) +
                                           (s.triad ? s.triadChannel * 256 : 0));
    if (mode != routing) {
      reset();
      routing = mode;
    }
    wasActive = true;
    if (status != 1)
      recovering = true;
    if (recovering && status == 1 && notes.freeSpace() >= 32) {
      recovering = false;
      snapshot.restore([&](vm::MidiEvent m) {
        Event e{epoch.load(), m};
        notes.push(&e, 1);
      });
    }
    for (auto &m : events)
      if (vm::melody(m, s, engine.meter().note, engine.meter().note2)) {
        snapshot.accept(m);
        Event e{epoch.load(), m};
        if (!recovering && !notes.push(&e, 1))
          lost();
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
