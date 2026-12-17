#include "ReedSolomon.h"

#include <algorithm>
#include <array>

namespace DekiQr::ReedSolomon
{

namespace
{
struct Field
{
    // Twice as long, so that adding two logarithms needs no remainder
    std::array<uint8_t, 510> power{};
    std::array<uint8_t, 256> log{};
};

constexpr Field MakeField()
{
    Field field;
    uint32_t value = 1;
    for (int i = 0; i < 255; ++i)
    {
        field.power[i] = static_cast<uint8_t>(value);
        field.power[i + 255] = static_cast<uint8_t>(value);
        field.log[value] = static_cast<uint8_t>(i);
        value <<= 1;
        if (value & 0x100)
        {
            value ^= 0x11D;
        }
    }
    return field;
}

constexpr Field kField = MakeField();

uint8_t Multiply(uint8_t a, uint8_t b)
{
    return a == 0 || b == 0 ? 0 : kField.power[kField.log[a] + kField.log[b]];
}

uint8_t Inverse(uint8_t a)
{
    return kField.power[255 - kField.log[a]];
}

// The polynomial's value at `x`, its constant term first
uint8_t ValueAt(std::span<const uint8_t> polynomial, uint8_t x)
{
    uint8_t value = 0;
    for (size_t i = polynomial.size(); i-- > 0;)
    {
        value = Multiply(value, x) ^ polynomial[i];
    }
    return value;
}
}  // namespace

std::vector<uint8_t> Check(std::span<const uint8_t> data, int count)
{
    // The generator, its highest term (always 1) left out, highest first
    std::vector<uint8_t> generator(count);
    generator.back() = 1;
    uint8_t root = 1;
    for (int i = 0; i < count; ++i)
    {
        for (int j = 0; j < count; ++j)
        {
            generator[j] = Multiply(generator[j], root);
            if (j + 1 < count)
            {
                generator[j] ^= generator[j + 1];
            }
        }
        root = Multiply(root, 2);
    }
    std::vector<uint8_t> rest(count);
    for (const uint8_t byte : data)
    {
        const uint8_t factor = byte ^ rest.front();
        std::ranges::rotate(rest, rest.begin() + 1);
        rest.back() = 0;
        for (int i = 0; i < count; ++i)
        {
            rest[i] ^= Multiply(generator[i], factor);
        }
    }
    return rest;
}

bool Repair(std::span<uint8_t> block, int check)
{
    // All zero for a block with nothing wrong
    const auto syndromesOf = [&]
    {
        std::vector<uint8_t> syndromes(check);
        for (int i = 0; i < check; ++i)
        {
            uint8_t value = 0;
            for (const uint8_t byte : block)
            {
                value = Multiply(value, kField.power[i]) ^ byte;
            }
            syndromes[i] = value;
        }
        return syndromes;
    };
    const auto isZero = [](uint8_t v) { return v == 0; };
    const std::vector<uint8_t> syndromes = syndromesOf();
    if (std::ranges::all_of(syndromes, isZero))
    {
        return true;
    }

    // Berlekamp-Massey: the polynomial whose roots say where the errors are,
    // its constant term first
    std::vector<uint8_t> locator(check + 1);
    std::vector<uint8_t> before(check + 1);
    locator[0] = 1;
    before[0] = 1;
    int errors = 0;
    int since = 1;
    uint8_t lastGap = 1;
    for (int n = 0; n < check; ++n)
    {
        uint8_t gap = syndromes[n];
        for (int i = 1; i <= errors; ++i)
        {
            gap ^= Multiply(locator[i], syndromes[n - i]);
        }
        if (gap == 0)
        {
            ++since;
            continue;
        }
        const std::vector<uint8_t> kept = locator;
        const uint8_t factor = Multiply(gap, Inverse(lastGap));
        for (int i = since; i <= check; ++i)
        {
            locator[i] ^= Multiply(factor, before[i - since]);
        }
        if (2 * errors <= n)
        {
            errors = n + 1 - errors;
            before = kept;
            lastGap = gap;
            since = 1;
        }
        else
        {
            ++since;
        }
    }
    if (errors * 2 > check)
    {
        return false;
    }
    locator.resize(errors + 1);

    // How far off each is (Forney)
    std::vector<uint8_t> evaluator(check);
    for (int i = 0; i < check; ++i)
    {
        for (int j = 0; j <= std::min(i, errors); ++j)
        {
            evaluator[i] ^= Multiply(locator[j], syndromes[i - j]);
        }
    }
    int repaired = 0;
    for (size_t i = 0; i < block.size(); ++i)
    {
        const int power = static_cast<int>(block.size() - 1 - i);
        const uint8_t inverse = kField.power[(255 - power % 255) % 255];
        if (ValueAt(locator, inverse) != 0)
        {
            continue;
        }
        // The locator's derivative: its odd terms
        uint8_t slope = 0;
        for (int j = 1; j <= errors; j += 2)
        {
            slope ^= Multiply(locator[j], kField.power[kField.log[inverse] * (j - 1) % 255]);
        }
        if (slope == 0)
        {
            return false;
        }
        const uint8_t wrong = Multiply(ValueAt(evaluator, inverse), Inverse(slope));
        block[i] ^= Multiply(wrong, kField.power[power % 255]);
        ++repaired;
    }
    return repaired == errors && std::ranges::all_of(syndromesOf(), isZero);
}

}  // namespace DekiQr::ReedSolomon
