#pragma once

// What reading a QR code and making one have in common: how many codewords a
// version holds, and which squares are the code's own marks and not data.

#include "DekiQr.h"

#include <cstdint>
#include <vector>

namespace DekiQr::Layout
{

inline constexpr int kMaxVersion = 40;

/// A version's codewords at a level: blocks, each `total / blocks` long or
/// one longer, with `check` codewords of error correction at its end.
struct Blocks
{
    int total = 0;
    int blocks = 0;
    int check = 0;

    int Data() const { return total - blocks * check; }
    // The first of them are one codeword shorter than the rest
    int ShortBlocks() const { return blocks - total % blocks; }
    int ShortData() const { return total / blocks - check; }
};

Blocks BlocksOf(int version, Correction level);

/// A finder, its edge, an alignment or timing square, or the format or
/// version information.
bool IsMark(int version, int x, int y);

/// Where the alignment patterns' centres are, on both axes.
std::vector<int> AlignmentsOf(int version);

/// Whether mask `mask` turns the square at x, y over.
bool IsMasked(int mask, int x, int y);

/// The 15 bits that say the level and the mask, as they are drawn.
uint32_t FormatBits(Correction level, int mask);

/// The 18 bits that say the version, from version 7 on.
uint32_t VersionBits(int version);

/// How many bits count a segment's characters.
enum class Mode : uint8_t
{
    Numeric = 1,
    Alphanumeric = 2,
    Byte = 4,
};
int CountBits(Mode mode, int version);

inline constexpr char kAlphanumeric[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";

/// Calls `visit(x, y)` for each square that holds data, in the order the
/// codewords' bits go.
template <typename Visit>
void ForEachDataSquare(int version, Visit&& visit)
{
    const int size = version * 4 + 17;
    bool up = true;
    for (int right = size - 1; right >= 1; right -= 2)
    {
        // The column of timing squares is skipped
        if (right == 6)
        {
            right = 5;
        }
        for (int i = 0; i < size; ++i)
        {
            const int y = up ? size - 1 - i : i;
            for (int x = right; x > right - 2; --x)
            {
                if (!IsMark(version, x, y))
                {
                    visit(x, y);
                }
            }
        }
        up = !up;
    }
}

/// Calls `visit(x, y, bit)` for each square of both copies of the format
/// information: `bit` 0 to 14.
template <typename Visit>
void ForEachFormatSquare(int size, int copy, Visit&& visit)
{
    for (int bit = 0; bit < 15; ++bit)
    {
        if (copy == 0)
        {
            const int x = bit < 8 ? 8 : bit == 8 ? 7 : 14 - bit;
            const int y = bit < 6 ? bit : bit < 8 ? bit + 1 : 8;
            visit(x, y, bit);
        }
        else
        {
            const int x = bit < 8 ? size - 1 - bit : 8;
            const int y = bit < 8 ? 8 : size - 15 + bit;
            visit(x, y, bit);
        }
    }
}

}  // namespace DekiQr::Layout
