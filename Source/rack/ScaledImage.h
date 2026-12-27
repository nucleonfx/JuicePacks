// ScaledImage.h - pictures at the size of the window, for the single plugins and the rack. Message thread.
//   resampled       makes a picture smaller (or larger) once, properly: Lanczos with a filter as wide as the reduction needs. JUCE's own drawing
//                   looks at a few neighbouring pixels only; below half size the fine grooves of the wheels then turn into spokes. It takes a few
//                   tens of ms per picture, so:
//   PictureScale    knows for which size of the window the pictures were made, and when they have to be made again
//   ScaledPicture   one picture: the original and the copy that fits
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <cmath>
#include <vector>

namespace rack
{
inline juce::Image resampled (const juce::Image& source, int w, int h)
{
    if (! source.isValid() || w < 1 || h < 1) return {};
    const auto src = juce::SoftwareImageType().convert (source);
    const int sw = src.getWidth(), sh = src.getHeight();
    if (sw == w && sh == h) return source;
    struct Taps { int first; std::vector<float> k; };
    const auto taps = [] (int from, int to)
    {
        const double step = (double) from / to, wide = std::fmax (1.0, step), pi = juce::MathConstants<double>::pi;
        const auto sinc = [pi] (double x) { return std::abs (x) < 1e-9 ? 1.0 : std::sin (pi * x) / (pi * x); };
        std::vector<Taps> all ((size_t) to);
        for (int i = 0; i < to; ++i)
        {
            const double at = (i + 0.5) * step - 0.5; const int a = (int) std::ceil (at - 3 * wide), b = (int) std::floor (at + 3 * wide);
            auto& t = all[(size_t) i]; t.first = juce::jmax (0, a); t.k.assign ((size_t) (juce::jmin (from - 1, b) - t.first + 1), 0.f); double sum = 0;
            for (int q = a; q <= b; ++q)                         // beyond the edge: the edge itself
            {
                const double d = (q - at) / wide, v = std::abs (d) < 3 ? sinc (d) * sinc (d / 3) : 0.0; sum += v;
                t.k[(size_t) (juce::jlimit (0, from - 1, q) - t.first)] += (float) v;
            }
            for (auto& v : t.k) v /= (float) sum;
        }
        return all;
    };
    const auto tx = taps (sw, w), ty = taps (sh, h);
    juce::Image out (src.getFormat(), w, h, false, juce::SoftwareImageType());
    const juce::Image::BitmapData in (src, juce::Image::BitmapData::readOnly); juce::Image::BitmapData to (out, juce::Image::BitmapData::writeOnly);
    const int ch = in.pixelStride; jassert (ch == to.pixelStride);      // colours are premultiplied: every channel is treated alike
    std::vector<float> mid ((size_t) sh * (size_t) w * (size_t) ch), sum ((size_t) (w * ch));
    for (int y = 0; y < sh; ++y)
    {
        const auto* s = in.getLinePointer (y); auto* m = mid.data() + (size_t) y * (size_t) w * (size_t) ch;
        for (int x = 0; x < w; ++x, m += ch)
        {
            const auto& t = tx[(size_t) x]; const auto* p = s + t.first * ch; float v[4] {};
            for (const float k : t.k) { for (int c = 0; c < ch; ++c) v[c] += k * (float) p[c]; p += ch; }
            for (int c = 0; c < ch; ++c) m[c] = v[c];
        }
    }
    const bool alpha = src.hasAlphaChannel(); constexpr int kA = juce::PixelARGB::indexA;
    for (int y = 0; y < h; ++y)
    {
        const auto& t = ty[(size_t) y]; std::fill (sum.begin(), sum.end(), 0.f);
        for (size_t q = 0; q < t.k.size(); ++q)
        {
            const auto* m = mid.data() + ((size_t) t.first + q) * (size_t) w * (size_t) ch; const float k = t.k[q];
            for (size_t i = 0; i < sum.size(); ++i) sum[i] += k * m[i];
        }
        auto* d = to.getLinePointer (y);
        for (int x = 0; x < w; ++x)
        {
            const float top = alpha ? juce::jlimit (0.f, 255.f, std::round (sum[(size_t) (x * ch + kA)])) : 255.f;    // premultiplied: no colour above its alpha
            for (int c = 0; c < ch; ++c) *d++ = (juce::uint8) juce::jlimit (0.f, top, std::round (sum[(size_t) (x * ch + c)]));
        }
    }
    return out;
}

// While a window on screen is being dragged to another size the pictures of the old size are stretched; once it stands still for kWaitMs they are made
// again, once. Drawing that is not on screen (a snapshot) gets fitting pictures at once.
class PictureScale
{
public:
    static constexpr double kWaitMs = 150.0;

    // first thing in every paint
    void see (const juce::Graphics& g, bool onScreen)
    {
        const float now = g.getInternalContext().getPhysicalPixelScaleFactor();              // real pixels per unit
        if (onScreen && made > 0.f) { if (differ (now, asked)) { asked = now; askedAt = juce::Time::getMillisecondCounterHiRes(); } }
        else if (differ (now, made)) start (now);
        steady = ! differ (now, made);
    }
    // from a timer: true = the window stands still in its new size, draw again
    bool settle (double nowMs)
    {
        if (! differ (asked, made) || nowMs - askedAt < kWaitMs) return false;
        start (asked); return true;
    }
    float get() const       { return made; }
    bool  isSteady() const  { return steady; }               // false: being dragged, make nothing
    int   round() const     { return rounds; }               // goes up when all pictures have to be made again

private:
    static bool differ (float a, float b) { return std::abs (a - b) > 1e-4f; }
    void start (float scale) { made = asked = scale; ++rounds; }
    float made = 0.f, asked = 0.f; double askedAt = 0; int rounds = 0; bool steady = true;
};

class ScaledPicture
{
public:
    ScaledPicture() = default;
    explicit ScaledPicture (juce::Image original) : full (std::move (original)) {}
    ScaledPicture (const char* file, int size) : data (file), dataSize (size) {}             // unpacked when it is needed, and dropped once the copy is made

    void draw (juce::Graphics& g, juce::Rectangle<float> at, const PictureScale& scale)
    {
        if (madeIn != scale.round()) { fitting = {}; madeIn = scale.round(); }
        if (! fitting.isValid())
        {
            if (! full.isValid() && data != nullptr) full = juce::ImageFileFormat::loadFrom (data, (size_t) dataSize);
            if (scale.isSteady())
            {
                const auto pixels = [&scale] (float units) { return juce::roundToInt (units * scale.get()); };
                fitting = juce::NativeImageType().convert (resampled (full, pixels (at.getWidth()), pixels (at.getHeight())));
                if (data != nullptr) full = {};
            }
        }
        const auto& i = fitting.isValid() ? fitting : full;
        if (! i.isValid()) return;
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImageTransformed (i, juce::AffineTransform::scale (at.getWidth() / (float) i.getWidth(), at.getHeight() / (float) i.getHeight()).translated (at.getX(), at.getY()));
    }
    const juce::Image& original() const { return full; }

private:
    juce::Image full, fitting;
    const char* data = nullptr; int dataSize = 0;
    int madeIn = -1;
};
} // namespace rack
