#include "Publisher.h"
#include <cstdlib>
#include <iostream>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed\n";                                    \
      std::abort();                                                            \
    }                                                                          \
  } while (false)
int main(int argc, char **) {
  vm::Publisher p;
  vm::Observation a;
  vmp::Context c;
  vmp::Decoder d({125, 0, 0});
  int n = 0, h = 0, f = 0, v = 0, g = 0;
  int expected[] = {1, 3, 4, 3, 2};
  for (int t = 0; t < 3100; t += 10) {
    a.active = t < 720 || (t >= 820 && t < 940) || (t >= 1400 && t < 1800);
    a.pitch = a.active ? 69 + .23 * std::sin(t * .038) : 0;
    a.level = -30 + 10 * std::sin(t * .004);
    a.glide = t == 600;
    if (a.glide)
      a.pitch = 70;
    p.update(a, t, [&](vmp::Message m) {
      auto bytes = vmp::encode(d.id, m);
      CHECK(bytes.size);
      vmp::Message r;
      for (int i = 0; i < bytes.size; ++i) {
        if (argc > 1)
          std::cout.put(char(bytes.bytes[i]));
        CHECK(d.feed(bytes.bytes[i], r) == (i == bytes.size - 1));
      }
      c.accept(r, t);
      if (r.type == vmp::Phrase) {
        CHECK(n < 5 && r.data[0] == expected[n]);
        ++n;
      }
      if (r.type == vmp::Hello)
        ++h;
      if (r.type == vmp::Gesture)
        ++g;
      if (r.type == vmp::Performance) {
        ++f;
        v += r.data[3] != 127;
      }
    });
  }
  CHECK(n == 5 && h == 7 && g == 1 && f <= 62 && v > 0 && !d.gaps &&
        c.fresh(vmp::Performance, 3099));
  vm::Settings s;
  vm::MidiEvent e;
  e.bytes[0] = 0x90;
  CHECK(vm::melody(e, s));
  s.triad = true;
  e.bytes[0] = 0x91;
  CHECK(!vm::melody(e, s));
  s.mpe = true;
  CHECK(!vm::melody(e, s));
  e.bytes[0] = 0xef;
  CHECK(vm::melody(e, s));
  {
    auto zone = s;
    zone.mpeLower = true;
    auto member = e;
    member.bytes[0] = 0x91;  // the old fixed harmony channel is now free
    CHECK(vm::melody(member, zone));
    member.harmony = true;
    CHECK(!vm::melody(member, zone));
    member.bytes[0] = 0x8f; // a member may change role within the block
    CHECK(!vm::melody(member, zone));
    member.harmony = false;
    CHECK(vm::melody(member, zone));
    member.particle = true;
    CHECK(!vm::melody(member, zone)); // generated notes never replace the real melody snapshot
  }
  {
    vm::Settings strings;
    strings.doubleString = true;
    vm::MidiEvent second;
    second.bytes[0] = 0x90;
    second.bytes[1] = 64;
    second.bytes[2] = 91;
    CHECK(!vm::melody(second, strings, 57, 64));
    CHECK(vm::melody(second, strings, 64, 64));
    CHECK(vm::melody(second, strings, 64, 57));
    strings.doubleChannel = 3;
    strings.mpe = true;
    second.bytes[0] = 0x92;
    CHECK(!vm::melody(second, strings, 57, 64));
    second.bytes[2] = 0;
    CHECK(vm::melody(second, strings, 57, 64));
  }
  vm::MelodySnapshot snap;
  e.bytes[1] = 4;
  e.bytes[2] = 68;
  snap.accept(e);
  e.bytes[0] = 0x9f;
  e.bytes[1] = 57;
  snap.accept(e);
  int restored = 0;
  snap.restore([&](vm::MidiEvent m) {
    CHECK(m.bytes[0] == (restored ? 0x9f : 0xef));
    CHECK(m.bytes[2] == 68);
    ++restored;
  });
  CHECK(restored == 2);
  e.bytes[2] = 0;
  snap.accept(e);
  snap.restore([](vm::MidiEvent) { CHECK(false); });
  vm::Engine engine;
  engine.prepare(48000);
  CHECK(vm::observe(engine, s).chord == -1);
  CHECK(vm::observe(engine, s).mask == 0xab5);
  s.harmonySource = vm::HarmonySource::AutoScale;
  CHECK(vm::observe(engine, s).source == 0);

  // Exercise the real tracker and pass a second session to a consumer.
  s = {};
  s.keyRoot = 5;
  p = {};
  p.session = 134;
  vm::MidiEventList events;
  events.reserve(engine.maxEventsFor(480));
  bool playing = false, ended = false, on = false, off = false;
  float block[480];
  for (int t = 0; t < 260; ++t) {
    for (int i = 0; i < 480; ++i)
      block[i] =
          t < 100 ? .28f * std::sin((t * 480 + i) * 220 * 6.28318530718 / 48000)
                  : 0.f;
    events.clear();
    engine.process(block, 480, s, events);
    for (auto &m : events)
      if (vm::melody(m, s) && m.bytes[1] == 57) {
        on |= (m.bytes[0] & 240) == 144 && m.bytes[2] > 0;
        off |= (m.bytes[0] & 240) == 128 ||
               ((m.bytes[0] & 240) == 144 && !m.bytes[2]);
      }
    p.update(vm::observe(engine, s), t * 10, [&](vmp::Message m) {
      playing |= m.type == vmp::Performance && m.data[0] == 1;
      ended |= m.type == vmp::Phrase && m.data[0] == 2;
      auto frame = vmp::encode(d.id, m);
      CHECK(frame.size);
      if (argc > 1)
        std::cout.write(reinterpret_cast<const char *>(frame.bytes),
                        frame.size);
    });
  }
  CHECK(on && off && playing && ended);
}
