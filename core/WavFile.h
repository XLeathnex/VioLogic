// ViolinMIDI core - WAV files for the calibration report (2.1): mono float32
// out; 16, 24 and 32-bit PCM and float32 in (the first channel). Header only,
// plain C++.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace vm
{
namespace wav
{

namespace detail
{
    inline void putU32 (std::vector<unsigned char>& out, uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
            out.push_back (static_cast<unsigned char> ((v >> (8 * i)) & 0xFFu));
    }

    inline void putU16 (std::vector<unsigned char>& out, uint16_t v)
    {
        out.push_back (static_cast<unsigned char> (v & 0xFFu));
        out.push_back (static_cast<unsigned char> ((v >> 8) & 0xFFu));
    }

    inline uint32_t getU32 (const unsigned char* p) noexcept
    {
        return static_cast<uint32_t> (p[0]) | (static_cast<uint32_t> (p[1]) << 8)
             | (static_cast<uint32_t> (p[2]) << 16) | (static_cast<uint32_t> (p[3]) << 24);
    }

    inline uint16_t getU16 (const unsigned char* p) noexcept
    {
        return static_cast<uint16_t> (static_cast<unsigned> (p[0]) | (static_cast<unsigned> (p[1]) << 8));
    }
}

/** Mono, 32-bit float, at the device rate. False if the file could not be written. */
inline bool writeFloat32 (const std::string& path, const float* samples, size_t count, double sampleRate)
{
    const uint32_t rate = static_cast<uint32_t> (std::lround (sampleRate > 0.0 ? sampleRate : 48000.0));
    const uint32_t dataBytes = static_cast<uint32_t> (count * 4u);

    std::vector<unsigned char> head;
    head.reserve (44);
    head.insert (head.end(), { 'R', 'I', 'F', 'F' });
    detail::putU32 (head, 36u + dataBytes);
    head.insert (head.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
    detail::putU32 (head, 16u);
    detail::putU16 (head, 3u);          // IEEE float
    detail::putU16 (head, 1u);          // mono
    detail::putU32 (head, rate);
    detail::putU32 (head, rate * 4u);
    detail::putU16 (head, 4u);
    detail::putU16 (head, 32u);
    head.insert (head.end(), { 'd', 'a', 't', 'a' });
    detail::putU32 (head, dataBytes);

    std::ofstream file (path, std::ios::binary | std::ios::trunc);
    if (! file)
        return false;
    file.write (reinterpret_cast<const char*> (head.data()), static_cast<std::streamsize> (head.size()));

    // little-endian on every machine this runs on; written in pieces of 64 k samples
    std::vector<unsigned char> chunk;
    for (size_t pos = 0; pos < count; pos += 65536)
    {
        const size_t n = std::min<size_t> (65536, count - pos);
        chunk.resize (n * 4);
        for (size_t i = 0; i < n; ++i)
        {
            uint32_t bits = 0;
            std::memcpy (&bits, samples + pos + i, 4);
            for (size_t b = 0; b < 4; ++b)
                chunk[i * 4 + b] = static_cast<unsigned char> ((bits >> (8 * b)) & 0xFFu);
        }
        file.write (reinterpret_cast<const char*> (chunk.data()), static_cast<std::streamsize> (chunk.size()));
    }
    return static_cast<bool> (file.flush());
}

/** The first channel as float, and the file's rate. False (and `error`) if unreadable. */
inline bool read (const std::string& path, std::vector<float>& samples, double& sampleRate, std::string* error = nullptr)
{
    samples.clear();
    sampleRate = 0.0;
    const auto fail = [error] (const char* why)
    {
        if (error != nullptr)
            *error = why;
        return false;
    };

    std::ifstream file (path, std::ios::binary);
    if (! file)
        return fail ("cannot open file");
    const std::vector<unsigned char> data ((std::istreambuf_iterator<char> (file)), std::istreambuf_iterator<char>());
    if (data.size() < 12 || std::memcmp (data.data(), "RIFF", 4) != 0 || std::memcmp (data.data() + 8, "WAVE", 4) != 0)
        return fail ("not a RIFF/WAVE file");

    int format = 0, channels = 0, bits = 0;
    size_t pos = 12;
    const unsigned char* audio = nullptr;
    size_t audioBytes = 0;
    while (pos + 8 <= data.size())
    {
        const unsigned char* chunk = data.data() + pos;
        const size_t size = detail::getU32 (chunk + 4);
        const size_t body = pos + 8;
        if (std::memcmp (chunk, "fmt ", 4) == 0 && size >= 16 && body + 16 <= data.size())
        {
            format = detail::getU16 (data.data() + body);
            channels = detail::getU16 (data.data() + body + 2);
            sampleRate = static_cast<double> (detail::getU32 (data.data() + body + 4));
            bits = detail::getU16 (data.data() + body + 14);
            if (format == 0xFFFE && size >= 26 && body + 26 <= data.size())   // WAVE_FORMAT_EXTENSIBLE
                format = detail::getU16 (data.data() + body + 24);
        }
        else if (std::memcmp (chunk, "data", 4) == 0)
        {
            audio = data.data() + body;
            audioBytes = std::min (size, data.size() - std::min (body, data.size()));
            break;
        }
        pos = body + size + (size & 1u);
    }

    if (audio == nullptr || channels < 1 || sampleRate <= 0.0)
        return fail ("missing fmt or data chunk");
    if (! ((format == 1 && (bits == 16 || bits == 24 || bits == 32)) || (format == 3 && bits == 32)))
        return fail ("unsupported sample format (need 16/24/32-bit PCM or 32-bit float)");

    const size_t bytesPerSample = static_cast<size_t> (bits) / 8u;
    const size_t frame = bytesPerSample * static_cast<size_t> (channels);
    const size_t frames = audioBytes / frame;
    samples.resize (frames);
    for (size_t f = 0; f < frames; ++f)
    {
        const unsigned char* p = audio + f * frame;   // the first channel
        float v = 0.0f;
        if (format == 3)
        {
            const uint32_t u = detail::getU32 (p);
            std::memcpy (&v, &u, 4);
        }
        else if (bits == 16)
            v = static_cast<float> (static_cast<int16_t> (detail::getU16 (p))) / 32768.0f;
        else if (bits == 24)
        {
            uint32_t u = static_cast<uint32_t> (p[0]) | (static_cast<uint32_t> (p[1]) << 8) | (static_cast<uint32_t> (p[2]) << 16);
            if ((u & 0x800000u) != 0)
                u |= 0xFF000000u;
            int32_t s = 0;
            std::memcpy (&s, &u, 4);
            v = static_cast<float> (s) / 8388608.0f;
        }
        else
        {
            const uint32_t u = detail::getU32 (p);
            int32_t s = 0;
            std::memcpy (&s, &u, 4);
            v = static_cast<float> (static_cast<double> (s) / 2147483648.0);
        }
        samples[f] = v;
    }
    return true;
}

} // namespace wav
} // namespace vm
