// SPDX-License-Identifier: 0BSD
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
namespace vmp {
using Byte = std::uint8_t;
constexpr Byte U = 127;
enum Type : Byte {
  Hello = 1,
  Key,
  Chord,
  Performance,
  Phrase,
  Meter,
  Gesture,
  Status
};
struct Id {
  Byte a = 0, b = 0, c = 0;
  int size() const { return a ? 1 : 3; }
  bool valid() const {
    return a ? (a < 126 && !b && !c) : (b < 128 && c < 128 && (b || c));
  }
};
inline Id configured() {
#ifdef VMP_MANUFACTURER
  return {VMP_MANUFACTURER};
#else
  return {};
#endif
}
struct Message {
  Byte type = 0, minor = 0, length = 0;
  int seq = 0;
  std::array<Byte, 64> data{};
  int value(size_t i) const { return data[i] + 128 * data[i + 1]; }
  bool valid() const {
    constexpr int sizes[] = {0, 4, 5, 6, 7, 2, 6, 3, 4};
    if (!type || type > 8 || minor > 127 || length > 64 ||
        length < sizes[type] || (!minor && length != sizes[type]) || seq < 0 ||
        seq >= 16384)
      return false;
    for (size_t i = 0; i < length; ++i)
      if (data[i] > 127)
        return false;
    auto ok = [&](size_t i, int hi = 100) {
      return data[i] <= hi || data[i] == U;
    };
    switch (type) {
    case Hello:
      return true;
    case Key:
      return ok(0, 11) && value(1) < 4096 && ok(3) && data[4] <= 3;
    case Chord:
      return ok(0, 11) && value(1) < 4096 && ok(3, 11) && ok(4) && data[5] <= 3;
    case Performance:
      return ok(0, 2) && ok(1) && ok(2) && ok(3) && ok(4) && ok(5, 3) && ok(6);
    case Phrase:
      return data[0] >= 1 && data[0] <= 4 && ok(1);
    case Meter:
      return data[2] && ok(2, 32) && ok(3, 4) && ok(4) && data[5] <= 3;
    case Gesture:
      return data[0] >= 1 && data[0] <= 5 && ok(1) && ok(2);
    case Status:
      return data[0] <= 3 && ok(1, 125);
    default:
      return false;
    }
  }
};
inline Message make(Type type, std::initializer_list<int> data) {
  Message m;
  m.type = type;
  for (auto v : data) {
    if (v < 0 || v > 127 || m.length == 64)
      return {};
    m.data[m.length++] = Byte(v);
  }
  return m;
}
struct Packet {
  Byte bytes[78]{};
  int size = 0;
};
inline Packet encode(Id id, const Message &m) {
  Packet p;
  if (!id.valid() || !m.valid())
    return p;
  auto add = [&](int x) { p.bytes[p.size++] = Byte(x); };
  add(240);
  add(id.a);
  if (!id.a) {
    add(id.b);
    add(id.c);
  }
  add(86);
  add(77);
  add(80);
  add(1);
  add(m.minor);
  add(m.type);
  add(m.seq % 128);
  add(m.seq / 128);
  add(m.length);
  for (size_t i = 0; i < m.length; ++i)
    add(m.data[i]);
  add(247);
  return p;
}
struct Decoder {
  Id id;
  explicit Decoder(Id i = configured()) : id(i) {}
  int used = -1;
  Byte raw[76]{};
  unsigned errors = 0, gaps = 0, duplicates = 0;
  int last = -1, session = -1;
  void reset() { used = last = session = -1; }
  bool feed(Byte b, Message &out) {
    if (b >= 248)
      return false;
    if (b == 240) {
      if (used >= 0)
        ++errors;
      used = 0;
      return false;
    }
    if (used < 0)
      return false;
    if (b < 128 && used < 76) {
      raw[used++] = b;
      return false;
    }
    int n = used;
    used = -1;
    auto bad = [&]() {
      ++errors;
      return false;
    };
    int k = id.size();
    if (b != 247 || !id.valid() || n < k + 9 || raw[0] != id.a ||
        (k == 3 && (raw[1] != id.b || raw[2] != id.c)))
      return bad();
    auto h = raw + k;
    if (h[0] != 86 || h[1] != 77 || h[2] != 80 || h[3] != 1 || h[8] > 64 ||
        n != k + 9 + h[8])
      return bad();
    Message m{h[5], h[4], h[8], h[6] + 128 * h[7], {}};
    std::copy_n(h + 9, m.length, m.data.begin());
    if (!m.valid())
      return bad();
    if (m.type == Hello && m.value(2) != session) {
      session = m.value(2);
      last = -1;
    }
    if (last == m.seq) {
      ++duplicates;
      return false;
    }
    if (last >= 0 && m.seq != ((last + 1) & 16383)) {
      ++gaps;
      if (((m.seq - last + 16384) & 16383) > 8192 && m.type != Hello)
        return false;
    }
    last = m.seq;
    out = m;
    return true;
  }
};
struct Context {
  Message fields[9]{};
  int64_t stamp[9]{};
  int session = -1;
  void accept(const Message &m, int64_t now) {
    if (!m.valid())
      return;
    if (m.type == Hello && m.value(2) != session) {
      *this = {};
      session = m.value(2);
    }
    fields[m.type] = m;
    stamp[m.type] = now;
  }
  bool fresh(Type t, int64_t now) const {
    return fields[Hello].type && now - stamp[Hello] < 2000 && fields[t].type &&
           now - stamp[t] < 2500;
  }
};
} // namespace vmp
