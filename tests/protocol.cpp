#include "Vmp.h"
#include <cstdlib>
#include <fstream>
#include <random>
#include <sstream>
using namespace vmp;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      std::abort();                                                            \
  } while (false)
int main(int argc, char **argv) {
  CHECK(argc == 2);
  std::ifstream in(argv[1]);
  std::string line;
  Decoder d({125, 0, 0});
  Message m;
  int count = 0;
  while (std::getline(in, line)) {
    std::istringstream s(line);
    int v, n = 0;
    Byte bytes[78]{};
    while (s >> std::hex >> v) {
      CHECK(n < 78);
      bytes[n++] = Byte(v);
      CHECK(!d.feed(248, m));
      CHECK(d.feed(Byte(v), m) == (v == 247));
    }
    auto p = encode(d.id, m);
    CHECK(p.size == n && std::equal(bytes, bytes + n, p.bytes));
    ++count;
    for (int i = 0; i < n; ++i)
      CHECK(!d.feed(bytes[i], m));
    for (int i : {1, 5, 7, 10, 11}) {
      auto copy = d;
      copy.reset();
      for (int j = 0; j < n; ++j)
        CHECK(!copy.feed(j == i ? (i == 11 ? 128 : 126) : bytes[j], m));
      CHECK(copy.errors > d.errors);
    }
  }
  CHECK(count == 8 && d.duplicates == 8 && !d.gaps);
  CHECK(!make(Key, {12, 0, 0, 0, 1}).valid());
  CHECK(!make(Chord, {0, 0, 32, 0, 90, 1}).valid());
  Decoder x({0, 1, 2});
  auto a = make(Hello, {1, 0, 1, 0});
  a.minor = 1;
  a.length = 64;
  auto send = [&](int seq) {
    a.seq = seq;
    auto p = encode(x.id, a);
    bool ok = false;
    for (int i = 0; i < p.size; ++i)
      ok |= x.feed(p.bytes[i], m);
    CHECK(ok);
  };
  send(16383);
  send(0);
  CHECK(!x.gaps);
  send(3);
  CHECK(x.gaps == 1);
  Context c;
  c.accept(m, 0);
  c.accept(make(Key, {0, 53, 21, 80, 3}), 0);
  CHECK(c.fresh(Key, 1999) && !c.fresh(Key, 2000));
  c.accept(m, 1900);
  CHECK(!c.fresh(Key, 2500));
  a.data[2] = 2;
  send(3);
  c.accept(m, 2200);
  CHECK(!c.fresh(Key, 2200));
  std::mt19937 rng(31);
  for (int i = 0; i < 500000; ++i)
    if (x.feed(Byte(rng()), m))
      CHECK(m.valid());
}
