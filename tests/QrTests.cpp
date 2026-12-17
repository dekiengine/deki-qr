// Codes made and read back, from their squares and from pictures of them.
//
// Reading back what was made says nothing about whether other readers agree:
// a mistake both ways cancels out. So the parts are held to the numbers the
// standard itself prints first.

#include <gtest/gtest.h>

#include <DekiQr.h>
#include <QrLayout.h>
#include <ReedSolomon.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using namespace DekiQr;

namespace
{

constexpr std::array kLevels{ Correction::Low, Correction::Medium, Correction::Quartile, Correction::High };

std::string TextOfLength(size_t length, unsigned seed)
{
    std::mt19937 random(seed);
    std::string text(length, ' ');
    std::ranges::generate(text, [&] { return static_cast<char>(random() % 256); });
    return text;
}

// ---------------------------------------------- what the standard prints

TEST(QrStandard, ErrorCorrectionOfTheWorkedExample)
{
    // ISO/IEC 18004 annex I: "01234567" as version 1-M
    const std::vector<uint8_t> data{ 0x10, 0x20, 0x0C, 0x56, 0x61, 0x80, 0xEC, 0x11,
                                     0xEC, 0x11, 0xEC, 0x11, 0xEC, 0x11, 0xEC, 0x11 };
    const std::vector<uint8_t> check{ 0xA5, 0x24, 0xD4, 0xC1, 0xED, 0x36, 0xC7, 0x87, 0x2C, 0x55 };
    EXPECT_EQ(ReedSolomon::Check(data, 10), check);
}

TEST(QrStandard, CodewordsOfTheWorkedExample)
{
    const std::vector<uint8_t> expected{ 0x10, 0x20, 0x0C, 0x56, 0x61, 0x80, 0xEC, 0x11, 0xEC, 0x11, 0xEC, 0x11, 0xEC,
                                         0x11, 0xEC, 0x11, 0xA5, 0x24, 0xD4, 0xC1, 0xED, 0x36, 0xC7, 0x87, 0x2C, 0x55 };
    const std::optional<Code> code = Make("01234567", Correction::Medium);
    ASSERT_TRUE(code);
    ASSERT_EQ(code->Version(), 1);
    // Which mask was chosen is in the format information
    uint32_t format = 0;
    Layout::ForEachFormatSquare(21, 0, [&](int x, int y, int bit) { format |= (code->IsDark(x, y) ? 1u : 0u) << bit; });
    int mask = 0;
    while (mask < 8 && Layout::FormatBits(Correction::Medium, mask) != format)
    {
        ++mask;
    }
    ASSERT_LT(mask, 8);
    std::vector<uint8_t> words(26);
    size_t at = 0;
    Layout::ForEachDataSquare(1,
                              [&](int x, int y)
                              {
                                  if (code->IsDark(x, y) != Layout::IsMasked(mask, x, y))
                                  {
                                      words.at(at / 8) |= static_cast<uint8_t>(0x80 >> at % 8);
                                  }
                                  ++at;
                              });
    EXPECT_EQ(at, 26u * 8u);
    EXPECT_EQ(words, expected);
}

TEST(QrStandard, FormatAndVersionInformation)
{
    EXPECT_EQ(Layout::FormatBits(Correction::Medium, 5), 0x40CEu);
    EXPECT_EQ(Layout::FormatBits(Correction::Low, 0), 0x77C4u);
    EXPECT_EQ(Layout::FormatBits(Correction::High, 7), 0x083Bu);
    EXPECT_EQ(Layout::VersionBits(7), 0x07C94u);
    EXPECT_EQ(Layout::VersionBits(40), 0x28C69u);
}

TEST(QrStandard, AlignmentPatterns)
{
    EXPECT_EQ(Layout::AlignmentsOf(1), std::vector<int>());
    EXPECT_EQ(Layout::AlignmentsOf(2), (std::vector{ 6, 18 }));
    EXPECT_EQ(Layout::AlignmentsOf(7), (std::vector{ 6, 22, 38 }));
    EXPECT_EQ(Layout::AlignmentsOf(14), (std::vector{ 6, 26, 46, 66 }));
    EXPECT_EQ(Layout::AlignmentsOf(32), (std::vector{ 6, 34, 60, 86, 112, 138 }));
    EXPECT_EQ(Layout::AlignmentsOf(36), (std::vector{ 6, 24, 50, 76, 102, 128, 154 }));
    EXPECT_EQ(Layout::AlignmentsOf(40), (std::vector{ 6, 30, 58, 86, 114, 142, 170 }));
}

TEST(QrStandard, HowMuchFits)
{
    // Bytes, digits and capitals in the smallest and the largest
    const auto version = [](std::string_view text, Correction level)
    {
        const std::optional<Code> code = Make(text, level);
        return code ? code->Version() : 0;
    };
    EXPECT_EQ(version(std::string(17, 'a'), Correction::Low), 1);
    EXPECT_EQ(version(std::string(18, 'a'), Correction::Low), 2);
    EXPECT_EQ(version(std::string(7, 'a'), Correction::High), 1);
    EXPECT_EQ(version(std::string(8, 'a'), Correction::High), 2);
    EXPECT_EQ(version(std::string(41, '1'), Correction::Low), 1);
    EXPECT_EQ(version(std::string(42, '1'), Correction::Low), 2);
    EXPECT_EQ(version(std::string(25, 'A'), Correction::Low), 1);
    EXPECT_EQ(version(std::string(26, 'A'), Correction::Low), 2);
    EXPECT_EQ(version(std::string(2953, 'a'), Correction::Low), 40);
    EXPECT_EQ(version(std::string(2954, 'a'), Correction::Low), 0);
    EXPECT_EQ(version(std::string(2331, 'a'), Correction::Medium), 40);
    EXPECT_EQ(version(std::string(2332, 'a'), Correction::Medium), 0);
    EXPECT_EQ(version(std::string(1663, 'a'), Correction::Quartile), 40);
    EXPECT_EQ(version(std::string(1664, 'a'), Correction::Quartile), 0);
    EXPECT_EQ(version(std::string(1273, 'a'), Correction::High), 40);
    EXPECT_EQ(version(std::string(1274, 'a'), Correction::High), 0);
    EXPECT_EQ(version(std::string(7089, '1'), Correction::Low), 40);
    EXPECT_EQ(version(std::string(7090, '1'), Correction::Low), 0);
    EXPECT_EQ(version(std::string(4296, 'A'), Correction::Low), 40);
    EXPECT_EQ(version(std::string(4297, 'A'), Correction::Low), 0);
}

// ------------------------------------------------------- error correction

TEST(QrRepair, PutsRightHalfAsManyAsItsCheck)
{
    std::mt19937 random(1);
    for (const int check : { 7, 10, 13, 17, 18, 22, 30 })
    {
        for (int wrong = 0; wrong <= check / 2; ++wrong)
        {
            std::vector<uint8_t> block(40);
            std::ranges::generate(block, [&] { return static_cast<uint8_t>(random()); });
            block.append_range(ReedSolomon::Check(block, check));
            const std::vector<uint8_t> right = block;
            std::vector<size_t> places(block.size());
            std::ranges::iota(places, size_t{ 0 });
            std::ranges::shuffle(places, random);
            for (int i = 0; i < wrong; ++i)
            {
                block[places[i]] ^= static_cast<uint8_t>(1 + random() % 255);
            }
            EXPECT_TRUE(ReedSolomon::Repair(block, check)) << check << " " << wrong;
            EXPECT_EQ(block, right) << check << " " << wrong;
        }
    }
}

TEST(QrRepair, SaysWhenItIsTooMuch)
{
    std::mt19937 random(2);
    int taken = 0;
    for (int i = 0; i < 200; ++i)
    {
        std::vector<uint8_t> block(60);
        std::ranges::generate(block, [&] { return static_cast<uint8_t>(random()); });
        taken += ReedSolomon::Repair(block, 20) ? 1 : 0;
    }
    EXPECT_EQ(taken, 0);
}

// ------------------------------------------------------------ the squares

TEST(QrCode, EveryVersionAndLevelReadsBack)
{
    for (const Correction level : kLevels)
    {
        for (int version = 1; version <= Layout::kMaxVersion; ++version)
        {
            const int room = Layout::BlocksOf(version, level).Data();
            const size_t length = room - (version < 10 ? 2 : 3);
            const std::string text = TextOfLength(length, version);
            const std::optional<Code> code = Make(text, level);
            ASSERT_TRUE(code);
            EXPECT_EQ(code->Version(), version);
            EXPECT_EQ(ReadCode(*code), text) << "version " << version;
        }
    }
}

TEST(QrCode, DigitsCapitalsAndNothing)
{
    for (const std::string text : { "", "0", "12", "007", "01234567890123456789", "A", "AB",
                                    "HELLO WORLD $%*+-./:", "Hello", "caf\xC3\xA9", "WIFI:T:WPA;S:Home;P:pass;;" })
    {
        const std::optional<Code> code = Make(text);
        ASSERT_TRUE(code);
        EXPECT_EQ(ReadCode(*code), text);
    }
}

TEST(QrCode, ReadsWithDirtOnIt)
{
    std::mt19937 random(3);
    for (const std::string text : { "WIFI:T:WPA;S:Home;P:pass;;", "HELLO" })
    {
        Code code = *Make(text, Correction::High);
        // A blot over about a tenth of it, off the corners
        const int size = code.Size();
        for (int y = size / 2; y < size / 2 + size / 4; ++y)
        {
            for (int x = size / 2; x < size / 2 + size / 4; ++x)
            {
                code.Set(x, y, random() % 2 == 0);
            }
        }
        EXPECT_EQ(ReadCode(code), text);
    }
}

TEST(QrCode, ReadsWithABitOfItsFormatWrong)
{
    Code code = *Make("HELLO");
    // Three in one copy, and the other gone altogether
    Layout::ForEachFormatSquare(code.Size(), 0,
                                [&](int x, int y, int bit)
                                {
                                    if (bit % 5 == 0)
                                    {
                                        code.Set(x, y, !code.IsDark(x, y));
                                    }
                                });
    EXPECT_EQ(ReadCode(code), "HELLO");
}

TEST(QrCode, RubbishIsNoCode)
{
    std::mt19937 random(4);
    for (int i = 0; i < 200; ++i)
    {
        Code code(21 + 4 * (i % 8));
        for (int y = 0; y < code.Size(); ++y)
        {
            for (int x = 0; x < code.Size(); ++x)
            {
                code.Set(x, y, random() % 2 == 0);
            }
        }
        EXPECT_FALSE(ReadCode(code));
    }
    EXPECT_FALSE(ReadCode(Code()));
    EXPECT_FALSE(ReadCode(Code(22)));
}

// ----------------------------------------------------------- the pictures

struct Look
{
    int width = 640;
    int height = 480;
    // Pixels a square, seen straight on
    float square = 6.0f;
    float turned = 0.0f;
    // How much further away the far edge is, as a part of the distance
    float tilted = 0.0f;
    bool mirrored = false;
    // Light dots on dark, the greys between them, and what the light does
    int dark = 40;
    int light = 210;
    int noise = 0;
    int blur = 0;
    // The light falls off to this part of itself across the picture
    float shade = 1.0f;
};

struct Picture
{
    std::vector<uint8_t> grey;
    int width = 0;
    int height = 0;

    std::optional<Found> Read() { return DekiQr::Read(grey, width, height); }
};

void Blur(Picture& picture, int radius)
{
    const std::vector<uint8_t> from = picture.grey;
    for (int y = 0; y < picture.height; ++y)
    {
        for (int x = 0; x < picture.width; ++x)
        {
            int sum = 0;
            int count = 0;
            for (int dy = -radius; dy <= radius; ++dy)
            {
                for (int dx = -radius; dx <= radius; ++dx)
                {
                    const int px = std::clamp(x + dx, 0, picture.width - 1);
                    const int py = std::clamp(y + dy, 0, picture.height - 1);
                    sum += from[static_cast<size_t>(py) * picture.width + px];
                    ++count;
                }
            }
            picture.grey[static_cast<size_t>(y) * picture.width + x] = static_cast<uint8_t>(sum / count);
        }
    }
}

// A code on a light card in front of a grey wall, as a camera has it
Picture Photograph(const Code& code, const Look& look)
{
    Picture picture{ .grey = std::vector<uint8_t>(static_cast<size_t>(look.width) * look.height),
                     .width = look.width,
                     .height = look.height };
    std::mt19937 random(5);
    const float c = std::cos(look.turned);
    const float s = std::sin(look.turned);
    const float half = static_cast<float>(code.Size()) / 2.0f;
    // Each pixel is the middle of four looks, as a sensor's is
    const auto at = [&](float px, float py)
    {
        const float dx = (px - static_cast<float>(look.width) / 2.0f) / look.square;
        const float dy = (py - static_cast<float>(look.height) / 2.0f) / look.square;
        float u = c * dx + s * dy;
        float v = c * dy - s * dx;
        // The card leans away at its top
        const float away = 1.0f / (1.0f + look.tilted * v / half);
        u *= away;
        v *= away;
        if (look.mirrored)
        {
            u = -u;
        }
        const int x = static_cast<int>(std::floor(u + half));
        const int y = static_cast<int>(std::floor(v + half));
        if (x < -4 || y < -4 || x >= code.Size() + 4 || y >= code.Size() + 4)
        {
            return (look.dark + look.light) / 2;
        }
        const bool inside = x >= 0 && y >= 0 && x < code.Size() && y < code.Size();
        return inside && code.IsDark(x, y) ? look.dark : look.light;
    };
    for (int y = 0; y < look.height; ++y)
    {
        for (int x = 0; x < look.width; ++x)
        {
            const float px = static_cast<float>(x);
            const float py = static_cast<float>(y);
            int value = (at(px + 0.25f, py + 0.25f) + at(px + 0.75f, py + 0.25f) + at(px + 0.25f, py + 0.75f) +
                         at(px + 0.75f, py + 0.75f)) /
                        4;
            value = static_cast<int>(static_cast<float>(value) *
                                     std::lerp(1.0f, look.shade, px / static_cast<float>(look.width)));
            if (look.noise > 0)
            {
                value += static_cast<int>(random() % (2 * look.noise + 1)) - look.noise;
            }
            picture.grey[static_cast<size_t>(y) * look.width + x] = static_cast<uint8_t>(std::clamp(value, 0, 255));
        }
    }
    if (look.blur > 0)
    {
        Blur(picture, look.blur);
    }
    return picture;
}

const std::string kWifiText = "WIFI:T:WPA;S:The house;P:correct horse battery;H:false;;";

std::string ReadPicture(const std::string& text, const Look& look, Correction level = Correction::Medium)
{
    const std::optional<Found> found = Photograph(*Make(text, level), look).Read();
    return found ? found->text : "(none)";
}

TEST(QrPicture, StraightOnAtEverySize)
{
    for (const float square : { 2.0f, 2.5f, 3.0f, 4.0f, 5.5f, 8.0f, 11.0f })
    {
        EXPECT_EQ(ReadPicture(kWifiText, { .square = square }), kWifiText) << square;
    }
}

TEST(QrPicture, EveryVersionThatFits)
{
    for (int version = 1; version <= 25; ++version)
    {
        const std::string text(Layout::BlocksOf(version, Correction::Low).Data() - (version < 10 ? 2 : 3), 'q');
        EXPECT_EQ(ReadPicture(text, { .width = 800, .height = 600, .square = 4.0f }, Correction::Low), text)
            << "version " << version;
    }
}

TEST(QrPicture, TurnedAnyWay)
{
    for (int degrees = 0; degrees < 360; degrees += 10)
    {
        const float turned = static_cast<float>(degrees) * std::numbers::pi_v<float> / 180.0f;
        EXPECT_EQ(ReadPicture(kWifiText, { .turned = turned }), kWifiText) << degrees;
        EXPECT_EQ(ReadPicture("HELLO", { .turned = turned }), "HELLO") << degrees;
    }
}

TEST(QrPicture, TiltedAway)
{
    for (const float tilted : { -0.25f, -0.15f, 0.1f, 0.2f, 0.25f })
    {
        for (const float turned : { 0.0f, 0.4f, 1.2f, 2.5f })
        {
            EXPECT_EQ(ReadPicture(kWifiText, { .turned = turned, .tilted = tilted }), kWifiText)
                << tilted << " " << turned;
        }
    }
}

TEST(QrPicture, InAMirror)
{
    for (const float turned : { 0.0f, 0.3f, 1.6f })
    {
        EXPECT_EQ(ReadPicture(kWifiText, { .turned = turned, .mirrored = true }), kWifiText) << turned;
    }
}

TEST(QrPicture, NoisyBlurredAndInPoorLight)
{
    EXPECT_EQ(ReadPicture(kWifiText, { .turned = 0.2f, .noise = 35 }), kWifiText);
    EXPECT_EQ(ReadPicture(kWifiText, { .turned = 0.2f, .noise = 10, .blur = 2 }), kWifiText);
    EXPECT_EQ(ReadPicture(kWifiText, { .turned = 0.2f, .dark = 30, .light = 75, .noise = 5 }), kWifiText);
    EXPECT_EQ(ReadPicture(kWifiText, { .turned = 0.2f, .noise = 5, .shade = 0.3f }), kWifiText);
    // A phone's bright screen in a dark room
    EXPECT_EQ(ReadPicture(kWifiText, { .turned = 0.1f, .dark = 5, .light = 250, .noise = 8, .blur = 1 }), kWifiText);
}

TEST(QrPicture, SaysWhereTheCodeIs)
{
    const Code code = *Make("HELLO");
    ASSERT_EQ(code.Size(), 21);
    const std::optional<Found> found = Photograph(code, { .square = 8.0f }).Read();
    ASSERT_TRUE(found);
    // Seven squares either side of the picture's middle
    const std::array<Point, 4> expected{ { { 264, 184 }, { 376, 184 }, { 264, 296 }, { 376, 296 } } };
    for (int i = 0; i < 4; ++i)
    {
        EXPECT_NEAR(found->corners[i].x, expected[i].x, 1.5f) << i;
        EXPECT_NEAR(found->corners[i].y, expected[i].y, 1.5f) << i;
    }
}

TEST(QrPicture, NothingThere)
{
    for (int kind = 0; kind < 4; ++kind)
    {
        std::mt19937 random(6);
        Picture picture{ .grey = std::vector<uint8_t>(320 * 240, 128), .width = 320, .height = 240 };
        for (int i = 0; i < 320 * 240; ++i)
        {
            const int x = i % 320;
            const int y = i / 320;
            picture.grey[i] = static_cast<uint8_t>(kind == 0   ? 128
                                                   : kind == 1 ? random() % 256
                                                   : kind == 2 ? (x / 7 + y / 7) % 2 * 200
                                                               : (x / 9) % 2 * 200);
        }
        EXPECT_FALSE(picture.Read()) << kind;
    }
    std::vector<uint8_t> none;
    EXPECT_FALSE(Read(none, 0, 0));
    EXPECT_FALSE(Read(none, 640, 480));
}

TEST(QrPicture, SizesThatAreNoWholeTiles)
{
    EXPECT_EQ(ReadPicture("HELLO", { .width = 333, .height = 251, .square = 7.0f }), "HELLO");
}

// ------------------------------------------------------------- the Wi-Fi

TEST(QrWifi, AsPhonesShareIt)
{
    EXPECT_EQ(ParseWifi("WIFI:T:WPA;S:Home;P:secret;;"), (WifiNetwork{ "Home", "secret" }));
    EXPECT_EQ(ParseWifi("WIFI:S:Home;T:WPA;P:secret;H:false;;"), (WifiNetwork{ "Home", "secret" }));
    EXPECT_EQ(ParseWifi("WIFI:T:SAE;S:Home;P:secret;H:true;;"), (WifiNetwork{ "Home", "secret", true }));
    EXPECT_EQ(ParseWifi("WIFI:T:nopass;S:Cafe;;"), (WifiNetwork{ "Cafe", "" }));
    EXPECT_EQ(ParseWifi("WIFI:T:nopass;S:Cafe;P:left over;;"), (WifiNetwork{ "Cafe", "" }));
    EXPECT_EQ(ParseWifi("WIFI:S:Cafe"), (WifiNetwork{ "Cafe", "" }));
}

TEST(QrWifi, SignsThatMeanSomething)
{
    EXPECT_EQ(ParseWifi(R"(WIFI:T:WPA;S:a\;b\:c\\d;P:\"x\,y\";;)"), (WifiNetwork{ R"(a;b:c\d)", R"("x,y")" }));
    // Some phones leave the colon as it is
    EXPECT_EQ(ParseWifi("WIFI:T:WPA;S:a:b;P:c:d;;"), (WifiNetwork{ "a:b", "c:d" }));
    EXPECT_EQ(ParseWifi("WIFI:T:WPA;S:caf\xC3\xA9;P:p;;"), (WifiNetwork{ "caf\xC3\xA9", "p" }));
}

TEST(QrWifi, SomethingElse)
{
    EXPECT_FALSE(ParseWifi(""));
    EXPECT_FALSE(ParseWifi("https://dekiengine.com"));
    EXPECT_FALSE(ParseWifi("WIFI:"));
    EXPECT_FALSE(ParseWifi("WIFI:;;"));
    EXPECT_FALSE(ParseWifi("WIFI:T:WPA;P:secret;;"));
    EXPECT_FALSE(ParseWifi("WIFI:rubbish"));
}

}  // namespace
