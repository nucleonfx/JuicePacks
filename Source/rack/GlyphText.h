// GlyphText.h - short texts from the outlines in ReadoutFont.h (knob readout, button labels of Juice Factory): the same on every system, sharp at
// every size, no font file needed. Message thread.
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <string>
#include <vector>
#include "ReadoutFont.h"

namespace rack
{
class GlyphText
{
public:
    GlyphText()
    {
        for (const auto& q : kReadoutGlyphs) { Glyph a { q.ch, (float) q.advance, {} }; a.shape.restoreFromString (q.shape); glyphs.push_back (std::move (a)); }
    }
    // centred on centreX; the current colour is used
    void draw (juce::Graphics& g, const std::string& text, float centreX, float baseline, float size) const
    {
        const float k = size / 1000.f;                            // glyphs: 1000 units per em
        float x = centreX - 0.5f * width (text, size);
        juce::Path letters;
        for (char c : text) { const auto& q = find (c); letters.addPath (q.shape, juce::AffineTransform::scale (k).translated (x, baseline)); x += k * q.advance; }
        g.fillPath (letters);
    }
    float width (const std::string& text, float size) const { float x = 0; for (char c : text) x += find (c).advance; return x * size / 1000.f; }

private:
    struct Glyph { char ch; float advance; juce::Path shape; };
    const Glyph& find (char c) const { for (const auto& q : glyphs) if (q.ch == c) return q; return glyphs.front(); }   // unknown: a space
    std::vector<Glyph> glyphs;
};
} // namespace rack
