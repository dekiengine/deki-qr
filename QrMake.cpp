#include "DekiQr.h"
#include "QrLayout.h"
#include "ReedSolomon.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

namespace DekiQr
{

namespace
{
using Layout::Mode;

// Bits put one after another into bytes, the highest first
class BitWriter
{
public:
    void Put(uint32_t value, int bits)
    {
        for (int i = bits - 1; i >= 0; --i)
        {
            if (m_Bits % 8 == 0)
            {
                m_Bytes.push_back(0);
            }
            m_Bytes.back() |= static_cast<uint8_t>((value >> i & 1) << (7 - m_Bits % 8));
            ++m_Bits;
        }
    }
    int Bits() const { return m_Bits; }
    std::vector<uint8_t>& Bytes() { return m_Bytes; }

private:
    std::vector<uint8_t> m_Bytes;
    int m_Bits = 0;
};

int AlphanumericValue(char c)
{
    const std::string_view all = Layout::kAlphanumeric;
    const size_t at = all.find(c);
    return at == std::string_view::npos ? -1 : static_cast<int>(at);
}

Mode ModeFor(std::string_view text)
{
    if (!text.empty() && std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; }))
    {
        return Mode::Numeric;
    }
    if (!text.empty() && std::ranges::all_of(text, [](char c) { return AlphanumericValue(c) >= 0; }))
    {
        return Mode::Alphanumeric;
    }
    return Mode::Byte;
}

size_t TextBits(std::string_view text, Mode mode)
{
    const size_t n = text.size();
    switch (mode)
    {
        case Mode::Numeric: return n / 3 * 10 + (n % 3 == 0 ? 0 : n % 3 * 3 + 1);
        case Mode::Alphanumeric: return n / 2 * 11 + n % 2 * 6;
        case Mode::Byte: return n * 8;
    }
    return 0;
}

void PutText(BitWriter& bits, std::string_view text, Mode mode)
{
    if (mode == Mode::Byte)
    {
        for (const char c : text)
        {
            bits.Put(static_cast<uint8_t>(c), 8);
        }
        return;
    }
    const bool digits = mode == Mode::Numeric;
    const size_t group = digits ? 3 : 2;
    for (size_t i = 0; i < text.size(); i += group)
    {
        const std::string_view part = text.substr(i, group);
        uint32_t value = 0;
        for (const char c : part)
        {
            value = value * (digits ? 10 : 45) + static_cast<uint32_t>(AlphanumericValue(c));
        }
        const int size = static_cast<int>(part.size());
        bits.Put(value, digits ? size * 3 + 1 : size * 5 + 1);
    }
}

// The codewords as they go into the code: each block with its error
// correction, then all blocks' first bytes, their second, and so on
std::vector<uint8_t> Interleaved(std::span<const uint8_t> data, const Layout::Blocks& layout)
{
    std::vector<std::span<const uint8_t>> blocks;
    std::vector<std::vector<uint8_t>> checks;
    size_t at = 0;
    for (int b = 0; b < layout.blocks; ++b)
    {
        const size_t length = layout.ShortData() + (b < layout.ShortBlocks() ? 0 : 1);
        blocks.push_back(data.subspan(at, length));
        checks.push_back(ReedSolomon::Check(blocks.back(), layout.check));
        at += length;
    }
    std::vector<uint8_t> out;
    out.reserve(layout.total);
    for (int i = 0; i <= layout.ShortData(); ++i)
    {
        for (const auto& block : blocks)
        {
            if (static_cast<size_t>(i) < block.size())
            {
                out.push_back(block[i]);
            }
        }
    }
    for (int i = 0; i < layout.check; ++i)
    {
        for (const auto& check : checks)
        {
            out.push_back(check[i]);
        }
    }
    return out;
}

void DrawFinder(Code& code, int cx, int cy)
{
    for (int dy = -4; dy <= 4; ++dy)
    {
        for (int dx = -4; dx <= 4; ++dx)
        {
            const int x = cx + dx;
            const int y = cy + dy;
            if (x >= 0 && y >= 0 && x < code.Size() && y < code.Size())
            {
                const int ring = std::max(std::abs(dx), std::abs(dy));
                code.Set(x, y, ring != 2 && ring != 4);
            }
        }
    }
}

void DrawAlignments(Code& code)
{
    const int size = code.Size();
    const std::vector<int> centres = Layout::AlignmentsOf(code.Version());
    for (const int cy : centres)
    {
        for (const int cx : centres)
        {
            // None where the finders are
            if ((cx == 6 && cy == 6) || (cx == 6 && cy == size - 7) || (cx == size - 7 && cy == 6))
            {
                continue;
            }
            for (int dy = -2; dy <= 2; ++dy)
            {
                for (int dx = -2; dx <= 2; ++dx)
                {
                    code.Set(cx + dx, cy + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
                }
            }
        }
    }
}

void DrawMarks(Code& code)
{
    const int size = code.Size();
    for (int i = 0; i < size; ++i)
    {
        code.Set(6, i, i % 2 == 0);
        code.Set(i, 6, i % 2 == 0);
    }
    DrawFinder(code, 3, 3);
    DrawFinder(code, size - 4, 3);
    DrawFinder(code, 3, size - 4);
    DrawAlignments(code);
    if (code.Version() >= 7)
    {
        const uint32_t bits = Layout::VersionBits(code.Version());
        for (int i = 0; i < 18; ++i)
        {
            const int far = size - 11 + i % 3;
            const bool dark = (bits >> i & 1) != 0;
            code.Set(far, i / 3, dark);
            code.Set(i / 3, far, dark);
        }
    }
    // Always dark
    code.Set(8, size - 8, true);
}

void DrawFormat(Code& code, Correction level, int mask)
{
    const uint32_t bits = Layout::FormatBits(level, mask);
    for (int copy = 0; copy < 2; ++copy)
    {
        Layout::ForEachFormatSquare(code.Size(), copy,
                                    [&](int x, int y, int bit) { code.Set(x, y, (bits >> bit & 1) != 0); });
    }
}

// How hard a code is to read, by the standard's four rules: long runs of one
// colour, blocks of one colour, what looks like a finder, and too much of
// either colour.
int Penalty(const Code& code)
{
    const int size = code.Size();
    int penalty = 0;
    int dark = 0;
    for (const bool across : { true, false })
    {
        for (int line = 0; line < size; ++line)
        {
            int run = 0;
            bool last = false;
            uint32_t recent = 0;
            for (int i = 0; i < size; ++i)
            {
                const bool is = across ? code.IsDark(i, line) : code.IsDark(line, i);
                dark += across && is ? 1 : 0;
                run = i > 0 && is == last ? run + 1 : 1;
                last = is;
                penalty += run == 5 ? 3 : run > 5 ? 1 : 0;
                recent = (recent << 1 | (is ? 1u : 0u)) & 0x7FF;
                if (i >= 10 && (recent == 0x05D || recent == 0x5D0))
                {
                    penalty += 40;
                }
            }
        }
    }
    for (int y = 0; y + 1 < size; ++y)
    {
        for (int x = 0; x + 1 < size; ++x)
        {
            const bool is = code.IsDark(x, y);
            if (is == code.IsDark(x + 1, y) && is == code.IsDark(x, y + 1) && is == code.IsDark(x + 1, y + 1))
            {
                penalty += 3;
            }
        }
    }
    return penalty + std::abs(dark * 20 / (size * size) - 10) * 10;
}
}  // namespace

std::optional<Code> Make(std::string_view text, Correction level)
{
    const Mode mode = ModeFor(text);
    int version = 1;
    for (;; ++version)
    {
        if (version > Layout::kMaxVersion)
        {
            return std::nullopt;
        }
        const size_t room = static_cast<size_t>(Layout::BlocksOf(version, level).Data()) * 8;
        const int countBits = Layout::CountBits(mode, version);
        if (text.size() >> countBits == 0 && 4 + countBits + TextBits(text, mode) <= room)
        {
            break;
        }
    }
    const Layout::Blocks layout = Layout::BlocksOf(version, level);
    const int room = layout.Data() * 8;
    BitWriter bits;
    bits.Put(static_cast<uint32_t>(mode), 4);
    bits.Put(static_cast<uint32_t>(text.size()), Layout::CountBits(mode, version));
    PutText(bits, text, mode);
    bits.Put(0, std::min(4, room - bits.Bits()));
    for (bool first = true; static_cast<int>(bits.Bytes().size()) < layout.Data(); first = !first)
    {
        bits.Bytes().push_back(first ? 0xEC : 0x11);
    }

    Code code(version * 4 + 17);
    DrawMarks(code);
    const std::vector<uint8_t> words = Interleaved(bits.Bytes(), layout);
    size_t at = 0;
    Layout::ForEachDataSquare(version,
                              [&](int x, int y)
                              {
                                  // The few squares left over stay light
                                  code.Set(x, y, at / 8 < words.size() && (words[at / 8] >> (7 - at % 8) & 1) != 0);
                                  ++at;
                              });

    const auto mask = [&](int number)
    {
        Layout::ForEachDataSquare(version, [&](int x, int y)
                                  { code.Set(x, y, code.IsDark(x, y) != Layout::IsMasked(number, x, y)); });
    };
    int best = 0;
    int least = std::numeric_limits<int>::max();
    for (int number = 0; number < 8; ++number)
    {
        mask(number);
        DrawFormat(code, level, number);
        const int penalty = Penalty(code);
        if (penalty < least)
        {
            least = penalty;
            best = number;
        }
        // The same mask again takes it off
        mask(number);
    }
    mask(best);
    DrawFormat(code, level, best);
    return code;
}

}  // namespace DekiQr
