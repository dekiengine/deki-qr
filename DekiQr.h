#pragma once

#include "DekiQrPackage.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/// QR codes (ISO/IEC 18004), made from text and read from a picture.
///
/// Versions 1 to 40, all four error correction levels, and text as digits,
/// capitals or bytes. No driver and no component: a camera's picture goes
/// into Read, and what Make returns is drawn by the game as it likes.
namespace DekiQr
{

/// How much of a code can be dirty or hidden and still be read.
enum class Correction : uint8_t
{
    // about 7 %
    Low,
    // about 15 %
    Medium,
    // about 25 %
    Quartile,
    // about 30 %
    High,
};

/// A QR code's squares, without the quiet white edge of four around it that
/// readers need.
class Code
{
public:
    Code() = default;
    explicit Code(int size)
        : m_Size(size),
          m_Dark(static_cast<size_t>(size) * size)
    {
    }

    /// Squares on a side: 21 for version 1, four more for each after it.
    int Size() const { return m_Size; }
    int Version() const { return (m_Size - 17) / 4; }
    bool IsDark(int x, int y) const { return m_Dark[static_cast<size_t>(y) * m_Size + x] != 0; }
    void Set(int x, int y, bool dark) { m_Dark[static_cast<size_t>(y) * m_Size + x] = dark ? 1 : 0; }

private:
    int m_Size = 0;
    std::vector<uint8_t> m_Dark;
};

/// The smallest code that holds `text` at this level. None when it is longer
/// than any code holds (2,953 bytes at Low, fewer above it).
DEKI_QR_API std::optional<Code> Make(std::string_view text, Correction level = Correction::Medium);

/// What a code's squares say, for a code already cut out of its picture.
/// None when too much of it is wrong, or it is in kanji mode.
DEKI_QR_API std::optional<std::string> ReadCode(const Code& code);

struct Point
{
    float x = 0.0f;
    float y = 0.0f;
};

/// A code read from a picture.
struct Found
{
    std::string text;
    /// The centres of its corner squares in the picture: top left, top right
    /// and bottom left, then where the fourth one would be.
    std::array<Point, 4> corners{};
};

/// Looks for a QR code in a grey picture, one byte a pixel, rows one after
/// another, and reads it. The code can be turned, tilted or mirrored, as a
/// front camera shows it.
///
/// `grey` is worked on in place and is black and white (0 and 1) after it, so
/// that a board needs no second picture. Each of the code's squares has to
/// be about 2 pixels wide or more.
DEKI_QR_API std::optional<Found> Read(std::span<uint8_t> grey, int width, int height);

/// A Wi-Fi network as phones share it: "WIFI:T:WPA;S:name;P:password;;".
struct WifiNetwork
{
    std::string ssid;
    /// Empty for a network without one
    std::string password;
    bool hidden = false;

    bool operator==(const WifiNetwork&) const = default;
};

/// The network in a code's text; none when the text is something else.
DEKI_QR_API std::optional<WifiNetwork> ParseWifi(std::string_view text);

}  // namespace DekiQr
