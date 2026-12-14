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
  vm::Engine engine;
  engine.prepare(48000);
  CHECK(vm::observe(engine, s).chord == -1);
  CHECK(vm::observe(engine, s).mask == 0xab5);
  s.harmonySource = vm::HarmonySource::AutoScale;
  CHECK(vm::observe(engine, s).source == 0);
}
