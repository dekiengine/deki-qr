// What a code's squares say: its format information, its codewords put right,
// and the text in them.

#include "DekiQr.h"
#include "QrLayout.h"
#include "ReedSolomon.h"

#include <algorithm>
#include <bit>

namespace DekiQr
{

namespace
{
using Layout::Mode;

class BitReader
{
public:
    explicit BitReader(std::span<const uint8_t> bytes)
        : m_Bytes(bytes)
    {
    }

    bool Has(size_t bits) const { return m_Bytes.size() * 8 - m_At >= bits; }
    uint32_t Take(int bits)
    {
        uint32_t value = 0;
        for (int i = 0; i < bits; ++i, ++m_At)
        {
            value = value << 1 | (m_Bytes[m_At / 8] >> (7 - m_At % 8) & 1);
        }
        return value;
    }

private:
    std::span<const uint8_t> m_Bytes;
    size_t m_At = 0;
};

// Digits or capitals, which come so many of them in so many bits
bool TakeGrouped(BitReader& bits, uint32_t count, Mode mode, std::string& text)
{
    const bool digits = mode == Mode::Numeric;
    const uint32_t base = digits ? 10 : 45;
    const uint32_t group = digits ? 3 : 2;
    while (count > 0)
    {
        const uint32_t size = std::min(count, group);
        const int width = static_cast<int>(digits ? size * 3 + 1 : size * 5 + 1);
        if (!bits.Has(width))
        {
            return false;
        }
        uint32_t value = bits.Take(width);
        std::array<char, 3> part{};
        for (uint32_t i = size; i-- > 0;)
        {
            part[i] = Layout::kAlphanumeric[value % base];
            value /= base;
        }
        if (value != 0)
        {
            return false;
        }
        text.append(part.data(), size);
        count -= size;
    }
    return true;
}

bool TakeText(BitReader& bits, Mode mode, int version, std::string& text)
{
    const int countBits = Layout::CountBits(mode, version);
    if (!bits.Has(countBits))
    {
        return false;
    }
    const uint32_t count = bits.Take(countBits);
    if (mode != Mode::Byte)
    {
        return TakeGrouped(bits, count, mode, text);
    }
    if (!bits.Has(static_cast<size_t>(count) * 8))
    {
        return false;
    }
    for (uint32_t i = 0; i < count; ++i)
    {
        text += static_cast<char>(bits.Take(8));
    }
    return true;
}

std::optional<std::string> TextOf(std::span<const uint8_t> data, int version)
{
    constexpr uint32_t kEnd = 0;
    // Two kinds that are not text: which of several codes this is, and which
    // characters the bytes are. The bytes are given as they are.
    constexpr uint32_t kOneOfSeveral = 3;
    constexpr uint32_t kCharacterSet = 7;
    BitReader bits(data);
    std::string text;
    while (bits.Has(4))
    {
        const uint32_t kind = bits.Take(4);
        if (kind == kEnd)
        {
            break;
        }
        if (kind == kOneOfSeveral && bits.Has(16))
        {
            bits.Take(16);
        }
        else if (kind == kCharacterSet && bits.Has(24))
        {
            // One, two or three bytes long, as its first bits say
            const uint32_t first = bits.Take(8);
            bits.Take(first < 0x80 ? 0 : first < 0xC0 ? 8 : 16);
        }
        else if (kind != 1 && kind != 2 && kind != 4)
        {
            return std::nullopt;
        }
        else if (!TakeText(bits, static_cast<Mode>(kind), version, text))
        {
            return std::nullopt;
        }
    }
    return text;
}

struct Format
{
    Correction level = Correction::Low;
    int mask = 0;
};

// The format information closest to either copy; none when both are too far
// from any there is
std::optional<Format> FormatOf(const Code& code)
{
    constexpr int kTooFar = 4;
    Format best;
    int fewest = kTooFar;
    for (int copy = 0; copy < 2; ++copy)
    {
        uint32_t bits = 0;
        Layout::ForEachFormatSquare(code.Size(), copy,
                                    [&](int x, int y, int bit) { bits |= (code.IsDark(x, y) ? 1u : 0u) << bit; });
        for (int level = 0; level < 4; ++level)
        {
            for (int mask = 0; mask < 8; ++mask)
            {
                const auto correction = static_cast<Correction>(level);
                const int wrong = std::popcount(bits ^ Layout::FormatBits(correction, mask));
                if (wrong < fewest)
                {
                    fewest = wrong;
                    best = { .level = correction, .mask = mask };
                }
            }
        }
    }
    return fewest < kTooFar ? std::optional(best) : std::nullopt;
}

std::vector<uint8_t> WordsOf(const Code& code, const Format& format, int count)
{
    std::vector<uint8_t> words(count);
    size_t at = 0;
    Layout::ForEachDataSquare(code.Version(),
                              [&](int x, int y)
                              {
                                  if (at / 8 < words.size() && code.IsDark(x, y) != Layout::IsMasked(format.mask, x, y))
                                  {
                                      words[at / 8] |= static_cast<uint8_t>(0x80 >> at % 8);
                                  }
                                  ++at;
                              });
    return words;
}
}  // namespace

std::optional<std::string> ReadCode(const Code& code)
{
    const int size = code.Size();
    if (size < 21 || size > 177 || size % 4 != 1)
    {
        return std::nullopt;
    }
    const std::optional<Format> format = FormatOf(code);
    if (!format)
    {
        return std::nullopt;
    }
    const Layout::Blocks layout = Layout::BlocksOf(code.Version(), format->level);
    const std::vector<uint8_t> words = WordsOf(code, *format, layout.total);

    // Each block back together from the codewords dealt out to all of them:
    // the long blocks' last ones come after the data of all the others
    const int shortBlocks = layout.ShortBlocks();
    const int shortData = layout.ShortData();
    const int lastOnes = shortData * layout.blocks;
    const int checks = lastOnes + layout.blocks - shortBlocks;
    std::vector<uint8_t> data;
    data.reserve(layout.Data());
    for (int b = 0; b < layout.blocks; ++b)
    {
        std::vector<uint8_t> block;
        block.reserve(shortData + 1 + layout.check);
        for (int i = 0; i < shortData; ++i)
        {
            block.push_back(words[i * layout.blocks + b]);
        }
        if (b >= shortBlocks)
        {
            block.push_back(words[lastOnes + b - shortBlocks]);
        }
        for (int i = 0; i < layout.check; ++i)
        {
            block.push_back(words[checks + i * layout.blocks + b]);
        }
        if (!ReedSolomon::Repair(block, layout.check))
        {
            return std::nullopt;
        }
        data.insert(data.end(), block.begin(), block.end() - layout.check);
    }
    return TextOf(data, code.Version());
}

}  // namespace DekiQr
