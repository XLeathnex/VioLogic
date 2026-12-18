#pragma once

void midiTxSession()
{
    using namespace vm::tx;
    Monitor monitor;
    Row row;
    constexpr uint8_t on[] { 0x94, 64, 87 };
    int sent = 0;
    auto submit = [&] { monitor.submitShort (Port::standard, on, 3, [&] { ++sent; }); };

    monitor.clear();
    submit();
    check (! monitor.active() && ! monitor.pop (Port::standard, row) && sent == 1,
           "the default and Clear while off do not retain messages or change sending");
    monitor.start();
    submit();
    check (monitor.pop (Port::standard, row) && row.port == Port::standard
             && row.kind == Kind::noteOn && row.channel == 5 && row.index == 64 && row.value == 87,
           "the window sees the original standard MIDI channel, note and velocity");

    // A send started before Clear can finish afterwards. It stays sent, but is no longer visible.
    monitor.submitShort (Port::standard, on, 3, [&] { ++sent; monitor.clear(); });
    check (! monitor.pop (Port::standard, row), "Clear drops an in-flight row from its earlier session");
    submit();
    monitor.stop();
    monitor.start();
    check (! monitor.pop (Port::standard, row) && monitor.dropped() == 0 && sent == 4,
           "a new session never sees messages retained by a previous one");
}

void midiTxClassifiesOutput()
{
    using namespace vm::tx;
    Monitor monitor;
    Row row;
    monitor.start();
    const uint8_t off[] { 0x9f, 60, 0 };
    const uint8_t bend[] { 0xe2, 0x7f, 0x3f };
    const uint8_t cc[] { 0xb0, 11, 93 };
    const uint8_t pressure[] { 0xd5, 57 };
    const uint8_t malformed[] { 0x96, 129, 2 };
    const uint8_t sysEx[] { 0xf0, 125, 86, 77, 80, 1, 0, 7, 0xf7 };
    int count = 0;

    monitor.submitShort (Port::vmp, off, 3, [&] { ++count; });
    monitor.submitShort (Port::vmp, bend, 3, [&] { ++count; });
    monitor.submitShort (Port::standard, cc, 3, [&] { ++count; });
    monitor.submitShort (Port::standard, pressure, 2, [&] { ++count; });
    monitor.submitShort (Port::vmp, malformed, 3, [&] { ++count; });
    monitor.submitShort (Port::vmp, sysEx, (int) sizeof sysEx, [&] { ++count; });
    monitor.submittedContext();
    check (count == 6, "tapping never rejects or modifies the real send");
    check (monitor.pop (Port::vmp, row) && row.kind == Kind::noteOff && row.channel == 16 && row.index == 60,
           "a note-on with zero velocity is shown as note-off");
    const auto firstOrder = row.order;
    check (monitor.pop (Port::vmp, row) && row.kind == Kind::bend && row.value == 8191 && row.channel == 3,
           "pitch bend decodes to the 14-bit value on its actual channel");
    check (monitor.pop (Port::standard, row) && row.kind == Kind::controller && row.index == 11 && row.value == 93
             && row.order > firstOrder, "separate queues can be ordered across outputs");
    check (monitor.pop (Port::standard, row) && row.kind == Kind::pressure && row.value == 57 && row.channel == 6,
           "two-byte channel pressure is decoded");
    check (monitor.pop (Port::vmp, row) && row.kind == Kind::context && row.channel == 0 && row.index == 0 && row.value == 0
             && ! monitor.pop (Port::vmp, row), "VMP context is a marker, never raw SysEx or invalid bytes");
}

void midiTxBounded()
{
    using namespace vm::tx;
    Monitor monitor;
    Row row;
    monitor.start();
    const uint8_t cc[] { 0xb1, 64, 0 };
    unsigned sent = 0;
    for (unsigned i = 0; i < Monitor::capacity + 19; ++i)
        monitor.submitShort (Port::standard, cc, 3, [&] { ++sent; });
    monitor.submitShort (Port::vmp, cc, 3, [&] { ++sent; });
    check (sent == Monitor::capacity + 20 && monitor.dropped() == 19,
           "diagnostic overflow does not drop real MIDI traffic");
    check (monitor.pop (Port::vmp, row) && row.port == Port::vmp,
           "a full standard queue does not starve the VMP monitor");
    unsigned rows = 0;
    while (monitor.pop (Port::standard, row))
        ++rows;
    check (rows == Monitor::capacity, "the monitor retains only its fixed capacity");
    monitor.clear();
    check (monitor.dropped() == 0 && monitor.active(), "Clear resets the count without stopping");
    monitor.submitShort (Port::standard, cc, 3, [] {});
    check (monitor.pop (Port::standard, row), "capture resumes immediately in the cleared window");
}
