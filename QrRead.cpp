// Finds a code in a picture: the three corner squares, then where each of the
// code's squares is, however it is turned and tilted.

#include "DekiQr.h"
#include "QrLayout.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace DekiQr
{

namespace
{
// The picture in black and white, 1 for dark. A pixel x covers x to x + 1.
struct Bitmap
{
    const uint8_t* pixels = nullptr;
    int width = 0;
    int height = 0;

    bool Has(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height; }
    bool IsDark(int x, int y) const { return Has(x, y) && pixels[static_cast<size_t>(y) * width + x] != 0; }
    bool IsDark(Point p) const { return IsDark(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y))); }
};

Point operator+(Point a, Point b)
{
    return { a.x + b.x, a.y + b.y };
}
Point operator-(Point a, Point b)
{
    return { a.x - b.x, a.y - b.y };
}
Point operator*(Point a, float by)
{
    return { a.x * by, a.y * by };
}
float Length(Point a)
{
    return std::hypot(a.x, a.y);
}

// Black and white by what is around each pixel, so that a shadow or a glare
// over a part of the picture does not matter: each tile's own middle grey,
// averaged with its neighbours'. A tile all of one shade is as dark as the
// ones before it say.
class Tiles
{
public:
    Tiles(std::span<uint8_t> grey, int width, int height)
        : m_Grey(grey),
          m_Width(width),
          m_Height(height),
          m_Across((width + kTile - 1) / kTile),
          m_Down((height + kTile - 1) / kTile),
          m_Middle(static_cast<size_t>(m_Across) * m_Down)
    {
        for (int ty = 0; ty < m_Down; ++ty)
        {
            for (int tx = 0; tx < m_Across; ++tx)
            {
                m_Middle[At(tx, ty)] = static_cast<uint8_t>(MiddleOf(tx, ty));
            }
        }
    }

    void ToBlackAndWhite()
    {
        for (int ty = 0; ty < m_Down; ++ty)
        {
            for (int tx = 0; tx < m_Across; ++tx)
            {
                const int threshold = Around(tx, ty);
                ForEachPixel(tx, ty, [threshold](uint8_t& pixel) { pixel = pixel <= threshold ? 1 : 0; });
            }
        }
    }

private:
    static constexpr int kTile = 8;

    size_t At(int tx, int ty) const { return static_cast<size_t>(ty) * m_Across + tx; }

    template <typename Visit>
    void ForEachPixel(int tx, int ty, Visit&& visit)
    {
        const int right = std::min(m_Width, (tx + 1) * kTile);
        const int bottom = std::min(m_Height, (ty + 1) * kTile);
        for (int y = ty * kTile; y < bottom; ++y)
        {
            uint8_t* row = m_Grey.data() + static_cast<size_t>(y) * m_Width;
            for (int x = tx * kTile; x < right; ++x)
            {
                visit(row[x]);
            }
        }
    }

    int MiddleOf(int tx, int ty)
    {
        constexpr int kLeastContrast = 24;
        int sum = 0;
        int count = 0;
        int least = 255;
        int most = 0;
        ForEachPixel(tx, ty,
                     [&](uint8_t pixel)
                     {
                         sum += pixel;
                         ++count;
                         least = std::min<int>(least, pixel);
                         most = std::max<int>(most, pixel);
                     });
        if (most - least > kLeastContrast)
        {
            return sum / count;
        }
        if (tx > 0 && ty > 0)
        {
            const int before =
                (m_Middle[At(tx, ty - 1)] + 2 * m_Middle[At(tx - 1, ty)] + m_Middle[At(tx - 1, ty - 1)]) / 4;
            if (least < before)
            {
                return before;
            }
        }
        return least / 2;
    }

    int Around(int tx, int ty) const
    {
        int sum = 0;
        int count = 0;
        for (int y = std::max(0, ty - 2); y <= std::min(m_Down - 1, ty + 2); ++y)
        {
            for (int x = std::max(0, tx - 2); x <= std::min(m_Across - 1, tx + 2); ++x)
            {
                sum += m_Middle[At(x, y)];
                ++count;
            }
        }
        return sum / count;
    }

    std::span<uint8_t> m_Grey;
    int m_Width;
    int m_Height;
    int m_Across;
    int m_Down;
    std::vector<uint8_t> m_Middle;
};

// Turns over each pixel that most of those around it are not like, for a
// picture so noisy that single dots break the code's squares up.
void RemoveSpecks(std::span<uint8_t> pixels, int width, int height)
{
    // The rows as they were: this one's and the one before it
    std::vector<uint8_t> above(pixels.begin(), pixels.begin() + width);
    std::vector<uint8_t> here(width);
    for (int y = 1; y + 1 < height; ++y)
    {
        uint8_t* row = pixels.data() + static_cast<size_t>(y) * width;
        const uint8_t* below = row + width;
        std::copy(row, row + width, here.begin());
        const auto column = [&](int x) { return above[x] + here[x] + below[x]; };
        int left = column(0);
        int middle = column(1);
        for (int x = 1; x + 1 < width; ++x)
        {
            const int right = column(x + 1);
            row[x] = left + middle + right >= 5 ? 1 : 0;
            left = middle;
            middle = right;
        }
        std::swap(above, here);
    }
}

// ------------------------------------------------------- the corner squares

// A corner square's centre: dark, light, dark, light, dark, as 1 to 1 to 3
// to 1 to 1 whichever way it is crossed.
struct Finder
{
    Point at;
    // How wide one of the code's squares is there, in pixels
    float square = 0.0f;
    // Rows that crossed it
    int seen = 0;
};

using Runs = std::array<int, 5>;

// The width of one square when the runs are a finder's; zero when not
float SquareOf(const Runs& runs)
{
    const int total = runs[0] + runs[1] + runs[2] + runs[3] + runs[4];
    if (total < 7 || std::ranges::find(runs, 0) != runs.end())
    {
        return 0.0f;
    }
    const float square = static_cast<float>(total) / 7.0f;
    const float off = square * 0.6f;
    const auto isNear = [&](int run, float squares)
    { return std::abs(static_cast<float>(run) - squares * square) < squares * off; };
    const bool is = isNear(runs[0], 1.0f) && isNear(runs[1], 1.0f) && isNear(runs[2], 3.0f) && isNear(runs[3], 1.0f) &&
                    isNear(runs[4], 1.0f);
    return is ? square : 0.0f;
}

struct Crossing
{
    float centre = 0.0f;
    float square = 0.0f;
};

// Follows the runs both ways from a dark pixel, along x or y: where the
// middle one's centre is on that line, when they are a finder's `total`
// pixels long or about that.
std::optional<Crossing> Cross(const Bitmap& bitmap, int x, int y, bool across, float total)
{
    const int dx = across ? 1 : 0;
    const int dy = across ? 0 : 1;
    const int longest = static_cast<int>(total) + 2;
    // The pixels from `start` on that are dark, or light
    const auto run = [&](int start, int way, bool dark)
    {
        int length = 0;
        while (length <= longest)
        {
            const int at = start + length * way;
            const int px = x + dx * at;
            const int py = y + dy * at;
            if (!bitmap.Has(px, py) || bitmap.IsDark(px, py) != dark)
            {
                break;
            }
            ++length;
        }
        return length;
    };
    Runs runs{};
    const int back = run(0, -1, true);
    runs[1] = run(-back, -1, false);
    runs[0] = run(-back - runs[1], -1, true);
    const int on = run(1, 1, true);
    runs[3] = run(1 + on, 1, false);
    runs[4] = run(1 + on + runs[3], 1, true);
    runs[2] = back + on;
    const float square = SquareOf(runs);
    if (square == 0.0f || std::abs(square * 7.0f - total) > total * 0.5f)
    {
        return std::nullopt;
    }
    const int start = (across ? x : y) - back + 1;
    return Crossing{ .centre = static_cast<float>(start) + static_cast<float>(runs[2]) / 2.0f, .square = square };
}

void AddFinder(std::vector<Finder>& finders, Point at, float square)
{
    for (Finder& f : finders)
    {
        if (Length(f.at - at) < std::max(f.square, square) * 2.0f)
        {
            const float n = static_cast<float>(f.seen);
            f.at = (f.at * n + at) * (1.0f / (n + 1.0f));
            f.square = (f.square * n + square) / (n + 1.0f);
            ++f.seen;
            return;
        }
    }
    finders.push_back({ .at = at, .square = square, .seen = 1 });
}

std::vector<Finder> FindFinders(const Bitmap& bitmap)
{
    std::vector<Finder> finders;
    // Dark runs that end at x, seen from row y
    const auto look = [&](const Runs& runs, int x, int y)
    {
        const float square = SquareOf(runs);
        if (square == 0.0f)
        {
            return;
        }
        const float middle = static_cast<float>(x - runs[4] - runs[3]) - static_cast<float>(runs[2]) / 2.0f;
        const float total = square * 7.0f;
        const auto down = Cross(bitmap, static_cast<int>(middle), y, false, total);
        if (!down)
        {
            return;
        }
        if (const auto across = Cross(bitmap, static_cast<int>(middle), static_cast<int>(down->centre), true, total))
        {
            AddFinder(finders, { across->centre, down->centre }, (across->square + down->square) / 2.0f);
        }
    };
    for (int y = 1; y < bitmap.height; y += 2)
    {
        const uint8_t* row = bitmap.pixels + static_cast<size_t>(y) * bitmap.width;
        // The one going on is the last
        Runs runs{};
        bool dark = false;
        for (int x = 0; x < bitmap.width; ++x)
        {
            const bool is = row[x] != 0;
            if (is == dark)
            {
                ++runs[4];
                continue;
            }
            if (dark)
            {
                look(runs, x, y);
            }
            std::ranges::copy(runs.begin() + 1, runs.end(), runs.begin());
            runs[4] = 1;
            dark = is;
        }
        if (dark)
        {
            look(runs, bitmap.width, y);
        }
    }
    // Large ones crossed by many rows are the surest: what a picture's grain
    // makes is small, and seen once or twice
    std::ranges::stable_sort(finders, std::ranges::greater{},
                             [](const Finder& f) { return f.square * static_cast<float>(f.seen); });
    constexpr size_t kMost = 12;
    finders.resize(std::min(finders.size(), kMost));
    return finders;
}

// Three finders as a code's corners, and how far they are from a right angle
// between two sides alike
struct Corners
{
    Point topLeft;
    Point topRight;
    Point bottomLeft;
    float off = 0.0f;
};

std::optional<Corners> CornersFrom(std::array<const Finder*, 3> f)
{
    // First the one across from the longest side
    const std::array<float, 3> facing{ Length(f[1]->at - f[2]->at), Length(f[0]->at - f[2]->at),
                                       Length(f[0]->at - f[1]->at) };
    std::swap(f[0], f[std::ranges::max_element(facing) - facing.begin()]);

    const float a = Length(f[1]->at - f[0]->at);
    const float b = Length(f[2]->at - f[0]->at);
    const float c = Length(f[1]->at - f[2]->at);
    const auto [least, most] = std::minmax({ f[0]->square, f[1]->square, f[2]->square });
    // As much as a code held at a slant comes to
    constexpr float kMostOff = 0.45f;
    const float sides = std::abs(a - b) / std::max(a, b);
    const float angle = std::abs(c * c - a * a - b * b) / (c * c);
    if (most > least * 2.2f || std::min(a, b) < least * 10.0f || sides > kMostOff || angle > kMostOff)
    {
        return std::nullopt;
    }
    // Clockwise in the picture: top left, top right, bottom left
    const Point u = f[1]->at - f[0]->at;
    const Point v = f[2]->at - f[0]->at;
    if (u.x * v.y - u.y * v.x < 0.0f)
    {
        std::swap(f[1], f[2]);
    }
    return Corners{ .topLeft = f[0]->at,
                    .topRight = f[1]->at,
                    .bottomLeft = f[2]->at,
                    .off = sides + angle + (most / least - 1.0f) * 0.5f };
}

std::vector<Corners> CornersOf(const std::vector<Finder>& finders)
{
    std::vector<Corners> all;
    for (size_t i = 0; i < finders.size(); ++i)
    {
        for (size_t j = i + 1; j < finders.size(); ++j)
        {
            for (size_t k = j + 1; k < finders.size(); ++k)
            {
                if (const std::optional<Corners> corners = CornersFrom({ &finders[i], &finders[j], &finders[k] }))
                {
                    all.push_back(*corners);
                }
            }
        }
    }
    std::ranges::stable_sort(all, {}, &Corners::off);
    constexpr size_t kMost = 8;
    all.resize(std::min(all.size(), kMost));
    return all;
}

// ------------------------------------------------------- the code's squares

// How wide a square is on the way from one finder to another: three and a
// half from its centre out to its far dark edge, seven both ways. Zero when
// there is no such edge.
float SquareToward(const Bitmap& bitmap, Point from, Point to)
{
    const float length = Length(to - from);
    const Point step = (to - from) * (1.0f / length);
    const auto reach = [&](float way)
    {
        constexpr float kStep = 0.25f;
        int changes = 0;
        bool dark = true;
        for (float t = 0.0f; t < length; t += kStep)
        {
            const bool is = bitmap.IsDark(from + step * (t * way));
            if (is != dark)
            {
                dark = is;
                if (++changes == 3)
                {
                    return t;
                }
            }
        }
        return 0.0f;
    };
    const float out = reach(1.0f);
    const float back = reach(-1.0f);
    return (out + back) / (out > 0.0f && back > 0.0f ? 7.0f : 3.5f);
}

// Takes a place on the code to where it is in the picture, however the code
// is tilted, from four places known on both: top left, top right, bottom
// right, bottom left.
class Perspective
{
public:
    Perspective(const std::array<Point, 4>& code, const std::array<Point, 4>& picture)
    {
        const std::array<float, 9> f = FromSquare(code);
        const std::array<float, 9> to = FromSquare(picture);
        // The way back, up to a scale that does not matter here
        const std::array<float, 9> back{
            f[4] * f[8] - f[5] * f[7], f[2] * f[7] - f[1] * f[8], f[1] * f[5] - f[2] * f[4],
            f[5] * f[6] - f[3] * f[8], f[0] * f[8] - f[2] * f[6], f[2] * f[3] - f[0] * f[5],
            f[3] * f[7] - f[4] * f[6], f[1] * f[6] - f[0] * f[7], f[0] * f[4] - f[1] * f[3],
        };
        for (int r = 0; r < 3; ++r)
        {
            for (int c = 0; c < 3; ++c)
            {
                for (int i = 0; i < 3; ++i)
                {
                    m_Matrix[r * 3 + c] += to[r * 3 + i] * back[i * 3 + c];
                }
            }
        }
    }

    Point operator()(float x, float y) const
    {
        const auto& m = m_Matrix;
        const float w = m[6] * x + m[7] * y + m[8];
        return { (m[0] * x + m[1] * y + m[2]) / w, (m[3] * x + m[4] * y + m[5]) / w };
    }

private:
    // The unit square's corners onto `p`
    static std::array<float, 9> FromSquare(const std::array<Point, 4>& p)
    {
        const Point all = p[0] - p[1] + p[2] - p[3];
        const Point one = p[1] - p[2];
        const Point two = p[3] - p[2];
        const float scale = one.x * two.y - two.x * one.y;
        const float g = scale == 0.0f ? 0.0f : (all.x * two.y - two.x * all.y) / scale;
        const float h = scale == 0.0f ? 0.0f : (one.x * all.y - all.x * one.y) / scale;
        return { p[1].x - p[0].x + g * p[1].x,
                 p[3].x - p[0].x + h * p[3].x,
                 p[0].x,
                 p[1].y - p[0].y + g * p[1].y,
                 p[3].y - p[0].y + h * p[3].y,
                 p[0].y,
                 g,
                 h,
                 1.0f };
    }

    std::array<float, 9> m_Matrix{};
};

// The small pattern near the code's fourth corner, looked for around where
// `place` has its centre, `at` squares in both ways.
std::optional<Point> FindAlignment(const Bitmap& bitmap, const Perspective& place, float at, int size)
{
    const Point guess = place(at, at);
    const Point u = place(at + 1.0f, at) - guess;
    const Point v = place(at, at + 1.0f) - guess;
    const float square = (Length(u) + Length(v)) / 2.0f;
    const float reach = std::max(4.0f, static_cast<float>(size) * 0.15f);
    const float step = std::max(0.2f, 0.7f / square);
    const auto rightAt = [&](Point centre)
    {
        // Most places are no pattern's centre
        if (!bitmap.IsDark(centre) || bitmap.IsDark(centre + u) + bitmap.IsDark(centre - u) +
                                              bitmap.IsDark(centre + v) + bitmap.IsDark(centre - v) >
                                          1)
        {
            return 0;
        }
        int right = 0;
        for (int j = -2; j <= 2; ++j)
        {
            for (int i = -2; i <= 2; ++i)
            {
                const bool dark = std::max(std::abs(i), std::abs(j)) != 1;
                right += bitmap.IsDark(centre + u * static_cast<float>(i) + v * static_cast<float>(j)) == dark ? 1 : 0;
            }
        }
        return right;
    };
    // Of its 25 squares; what is under this is something else
    int best = 22;
    std::vector<Point> places;
    for (float a = -reach; a <= reach; a += step)
    {
        for (float b = -reach; b <= reach; b += step)
        {
            const Point centre = guess + u * a + v * b;
            const int right = rightAt(centre);
            if (right > best)
            {
                best = right;
                places.clear();
            }
            if (right == best)
            {
                places.push_back(centre);
            }
        }
    }
    if (places.empty())
    {
        return std::nullopt;
    }
    // The nearest, and the middle of those right beside it
    const Point nearest = *std::ranges::min_element(places, {}, [guess](Point p) { return Length(p - guess); });
    Point sum;
    float count = 0.0f;
    for (const Point p : places)
    {
        if (Length(p - nearest) <= square * 1.2f)
        {
            sum = sum + p;
            count += 1.0f;
        }
    }
    return sum * (1.0f / count);
}

Code Sample(const Bitmap& bitmap, const Perspective& place, int size, float square)
{
    Code code(size);
    // Five looks at each square, so that a speck does not turn it over; one
    // where five would be the same pixel
    const bool five = square > 2.5f;
    constexpr float kOff = 0.22f;
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            const float cx = static_cast<float>(x) + 0.5f;
            const float cy = static_cast<float>(y) + 0.5f;
            const auto look = [&](float dx, float dy) { return bitmap.IsDark(place(cx + dx, cy + dy)) ? 1 : 0; };
            const int dark = look(0.0f, 0.0f);
            code.Set(x, y,
                     five ? dark + look(-kOff, 0.0f) + look(kOff, 0.0f) + look(0.0f, -kOff) + look(0.0f, kOff) >= 3
                          : dark != 0);
        }
    }
    return code;
}

// Whether the dotted lines between the finders, dark and light in turn, are
// there for a code of `size`. Quick to tell, and most wrong sizes and corners
// that are none end here.
bool HasTiming(const Bitmap& bitmap, const Perspective& place, int size)
{
    int right = 0;
    int count = 0;
    for (int i = 8; i < size - 8; ++i)
    {
        const float at = static_cast<float>(i) + 0.5f;
        const bool dark = i % 2 == 0;
        right += (bitmap.IsDark(place(at, 6.5f)) == dark ? 1 : 0) + (bitmap.IsDark(place(6.5f, at)) == dark ? 1 : 0);
        count += 2;
    }
    return right * 100 >= count * 65;
}

Code Transposed(const Code& code)
{
    Code out(code.Size());
    for (int y = 0; y < code.Size(); ++y)
    {
        for (int x = 0; x < code.Size(); ++x)
        {
            out.Set(y, x, code.IsDark(x, y));
        }
    }
    return out;
}

// How a code is seen: its version by the distance between its corners, and
// where its fourth one is.
struct View
{
    int version = 0;
    Point fourth;
};

// None when the three are no code's corners.
std::optional<View> ViewOf(const Bitmap& bitmap, const Corners& corners)
{
    const auto& [tl, tr, bl, off] = corners;
    const Point u = tr - tl;
    const Point v = bl - tl;
    // A square's width at each corner, along the code's two ways
    struct Widths
    {
        float u = 0.0f;
        float v = 0.0f;
    };
    const auto widthsAt = [&](Point at, Point right, Point down)
    { return Widths{ SquareToward(bitmap, at, right), SquareToward(bitmap, at, down) }; };
    const Widths atTl = widthsAt(tl, tr, bl);
    const Widths atTr = widthsAt(tr, tl, tr + v);
    const Widths atBl = widthsAt(bl, bl + u, tl);
    if (atTl.u * atTl.v * atTr.u * atTr.v * atBl.u * atBl.v == 0.0f)
    {
        return std::nullopt;
    }
    // Along a line seen at a slant the squares shrink evenly: as many fit as
    // if all were as wide as the geometric mean of those at its ends
    const float across = Length(u) / std::sqrt(atTl.u * atTr.u);
    const float down = Length(v) / std::sqrt(atTl.v * atBl.v);

    // What is further away looks smaller, by the cube of its distance in
    // area. The distances go evenly over the code, so three give the fourth,
    // and with them the places do too.
    const auto nearness = [](Widths w) { return 1.0f / std::cbrt(w.u * w.v); };
    const float wTl = nearness(atTl);
    const float wTr = nearness(atTr);
    const float wBl = nearness(atBl);
    const float w = wTr + wBl - wTl;
    if (w <= 0.0f)
    {
        return std::nullopt;
    }
    return View{ .version = static_cast<int>(std::lround(((across + down) / 2.0f - 10.0f) / 4.0f)),
                 .fourth = (tr * wTr + bl * wBl - tl * wTl) * (1.0f / w) };
}

// Reads the code as one of `size` squares a side
std::optional<Found> ReadAs(const Bitmap& bitmap, const Corners& corners, Point fourth, int size)
{
    // The finders' centres are three and a half squares in
    const float far = static_cast<float>(size) - 3.5f;
    const auto& [tl, tr, bl, off] = corners;
    const float square = (Length(tr - tl) + Length(bl - tl)) / 2.0f / (far - 3.5f);

    // With the fourth place `at` squares in, both ways
    const auto placed = [&](Point place, float at)
    {
        return Perspective({ { { 3.5f, 3.5f }, { far, 3.5f }, { at, at }, { 3.5f, far } } }, { { tl, tr, place, bl } });
    };
    const auto attempt = [&](const Perspective& place) -> std::optional<Found>
    {
        const Code code = Sample(bitmap, place, size, square);
        std::optional<std::string> text = ReadCode(code);
        if (!text)
        {
            // Seen in a mirror, its rows are its columns
            text = ReadCode(Transposed(code));
        }
        if (!text)
        {
            return std::nullopt;
        }
        return Found{ .text = std::move(*text), .corners = { tl, tr, bl, place(far, far) } };
    };
    const Perspective slanted = placed(fourth, far);
    if (!HasTiming(bitmap, slanted, size))
    {
        return std::nullopt;
    }
    // Version 1 has no alignment pattern
    if (size > 21)
    {
        const float at = far - 3.0f;
        if (const std::optional<Point> alignment = FindAlignment(bitmap, slanted, at, size))
        {
            if (std::optional<Found> found = attempt(placed(*alignment, at)))
            {
                return found;
            }
        }
    }
    if (std::optional<Found> found = attempt(slanted))
    {
        return found;
    }
    // As if seen straight on
    return attempt(placed(tr + bl - tl, far));
}

std::optional<Found> ReadBitmap(const Bitmap& bitmap)
{
    for (const Corners& corners : CornersOf(FindFinders(bitmap)))
    {
        const std::optional<View> view = ViewOf(bitmap, corners);
        if (!view || view->version < 1)
        {
            continue;
        }
        // A square's width is measured to a part of a pixel at best: the
        // sizes beside the one it comes to are tried too, more of them on
        // large codes, where a little off is several squares
        const int most = view->version < 7 ? 1 : 2;
        for (const int near : { 0, 1, -1, 2, -2 })
        {
            const int tried = view->version + near;
            if (std::abs(near) > most || tried < 1 || tried > Layout::kMaxVersion)
            {
                continue;
            }
            if (std::optional<Found> found = ReadAs(bitmap, corners, view->fourth, tried * 4 + 17))
            {
                return found;
            }
        }
    }
    return std::nullopt;
}
}  // namespace

std::optional<Found> Read(std::span<uint8_t> grey, int width, int height)
{
    if (width < 21 || height < 21 || grey.size() < static_cast<size_t>(width) * height)
    {
        return std::nullopt;
    }
    Tiles(grey, width, height).ToBlackAndWhite();
    const Bitmap bitmap{ .pixels = grey.data(), .width = width, .height = height };
    if (std::optional<Found> found = ReadBitmap(bitmap))
    {
        return found;
    }
    RemoveSpecks(grey, width, height);
    return ReadBitmap(bitmap);
}

}  // namespace DekiQr
