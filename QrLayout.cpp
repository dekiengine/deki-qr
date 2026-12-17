#include "QrLayout.h"

#include <array>
#include <cstdlib>

namespace DekiQr::Layout
{

namespace
{
// ISO/IEC 18004, table 9: for each level (low to high) and version (from 1),
// the codewords of error correction in a block, and the blocks.
constexpr std::array<std::array<uint8_t, kMaxVersion>, 4> kCheck{ {
    { 7,  10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22, 24, 28, 30, 28, 28,
      28, 28, 30, 30, 26, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30 },
    { 10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26,
      26, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28 },
    { 13, 22, 18, 26, 18, 24, 18, 22, 20, 24, 28, 26, 24, 20, 30, 24, 28, 28, 26, 30,
      28, 30, 30, 30, 30, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30 },
    { 17, 28, 22, 16, 22, 28, 26, 26, 24, 28, 24, 28, 22, 24, 24, 30, 28, 28, 26, 28,
      30, 24, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30 },
} };
constexpr std::array<std::array<uint8_t, kMaxVersion>, 4> kBlocks{ {
    { 1, 1, 1, 1,  1,  2,  2,  2,  2,  4,  4,  4,  4,  4,  6,  6,  6,  6,  7,  8,
      8, 9, 9, 10, 12, 12, 12, 13, 14, 15, 16, 17, 18, 19, 19, 20, 21, 22, 24, 25 },
    { 1,  1,  1,  2,  2,  4,  4,  4,  5,  5,  5,  8,  9,  9,  10, 10, 11, 13, 14, 16,
      17, 17, 18, 20, 21, 23, 25, 26, 28, 29, 31, 33, 35, 37, 38, 40, 43, 45, 47, 49 },
    { 1,  1,  2,  2,  4,  4,  6,  6,  8,  8,  8,  10, 12, 16, 12, 17, 16, 18, 21, 20,
      23, 23, 25, 27, 29, 34, 34, 35, 38, 40, 43, 45, 48, 51, 53, 56, 59, 62, 65, 68 },
    { 1,  1,  2,  4,  4,  4,  5,  6,  8,  8,  11, 11, 16, 16, 18, 16, 19, 21, 25, 25,
      25, 34, 30, 32, 35, 37, 40, 42, 45, 48, 51, 54, 57, 60, 63, 66, 70, 74, 77, 81 },
} };

// The squares left for codewords once the code's own marks are out, in bytes
int TotalCodewords(int version)
{
    int bits = (16 * version + 128) * version + 64;
    if (version >= 2)
    {
        const int alignments = version / 7 + 2;
        bits -= (25 * alignments - 10) * alignments - 55;
        if (version >= 7)
        {
            bits -= 36;
        }
    }
    return bits / 8;
}

// `value` followed by the remainder that makes it a multiple of `generator`
uint32_t WithCheckBits(uint32_t value, int checkBits, uint32_t generator)
{
    uint32_t rest = value;
    for (int i = 0; i < checkBits; ++i)
    {
        rest = (rest << 1) ^ ((rest >> (checkBits - 1)) * generator);
    }
    return value << checkBits | rest;
}
}  // namespace

Blocks BlocksOf(int version, Correction level)
{
    const auto row = static_cast<size_t>(level);
    return { .total = TotalCodewords(version), .blocks = kBlocks[row][version - 1], .check = kCheck[row][version - 1] };
}

std::vector<int> AlignmentsOf(int version)
{
    if (version < 2)
    {
        return {};
    }
    const int count = version / 7 + 2;
    const int size = version * 4 + 17;
    const int step = version == 32 ? 26 : (version * 4 + count * 2 + 1) / (count * 2 - 2) * 2;
    std::vector<int> centres(count);
    centres[0] = 6;
    for (int i = count - 1, at = size - 7; i > 0; --i, at -= step)
    {
        centres[i] = at;
    }
    return centres;
}

bool IsMark(int version, int x, int y)
{
    const int size = version * 4 + 17;
    // The finders, their white edges, and the format information beside them
    if ((x < 9 && y < 9) || (x >= size - 8 && y < 9) || (x < 9 && y >= size - 8))
    {
        return true;
    }
    if (x == 6 || y == 6)
    {
        return true;
    }
    if (version >= 7 && ((x >= size - 11 && y < 6) || (y >= size - 11 && x < 6)))
    {
        return true;
    }
    if (version < 2)
    {
        return false;
    }
    // As AlignmentsOf has them, without a list: this is asked for each square
    const int count = version / 7 + 2;
    const int step = version == 32 ? 26 : (version * 4 + count * 2 + 1) / (count * 2 - 2) * 2;
    const auto nearest = [&](int v)
    {
        if (v < 9)
        {
            return 6;
        }
        const int back = (size - 7 - v + step / 2) / step;
        const int at = size - 7 - back * step;
        return back >= count - 1 ? 6 : at;
    };
    const int cx = nearest(x);
    const int cy = nearest(y);
    // None where the finders are
    if ((cx == 6 && cy == 6) || (cx == 6 && cy == size - 7) || (cx == size - 7 && cy == 6))
    {
        return false;
    }
    return std::abs(x - cx) <= 2 && std::abs(y - cy) <= 2;
}

bool IsMasked(int mask, int x, int y)
{
    switch (mask)
    {
        case 0: return (x + y) % 2 == 0;
        case 1: return y % 2 == 0;
        case 2: return x % 3 == 0;
        case 3: return (x + y) % 3 == 0;
        case 4: return (x / 3 + y / 2) % 2 == 0;
        case 5: return x * y % 2 + x * y % 3 == 0;
        case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
        default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}

uint32_t FormatBits(Correction level, int mask)
{
    // The standard numbers the levels 1, 0, 3, 2
    const uint32_t number = static_cast<uint32_t>(level) ^ 1u;
    return WithCheckBits(number << 3 | static_cast<uint32_t>(mask), 10, 0x537) ^ 0x5412;
}

uint32_t VersionBits(int version)
{
    return WithCheckBits(static_cast<uint32_t>(version), 12, 0x1F25);
}

int CountBits(Mode mode, int version)
{
    const int size = version < 10 ? 0 : version < 27 ? 1 : 2;
    switch (mode)
    {
        case Mode::Numeric: return std::array{ 10, 12, 14 }[size];
        case Mode::Alphanumeric: return std::array{ 9, 11, 13 }[size];
        case Mode::Byte: return std::array{ 8, 16, 16 }[size];
    }
    return 0;
}

}  // namespace DekiQr::Layout
