// LcdText.h - text in the 5x7 dots of LcdFont.h: the SETTINGS display and the preset display of the rack. Message thread.
#pragma once
#include <juce_graphics/juce_graphics.h>
#include "LcdFont.h"

namespace rack
{
inline juce::Colour colourOf (const juce::var& v)      // "#rrggbb" in layout.json
{
    return juce::Colour ((juce::uint32) (0xff000000u | (juce::uint32) v.toString().trimCharactersAtStart ("#").getHexValue32()));
}

// The character the display shows for c: capitals only, letters with an accent without it, "?" for a letter from another alphabet
inline char lcdChar (juce::juce_wchar c)
{
    if (c < 128) return c < 32 ? ' ' : (char) (c >= 'a' && c <= 'z' ? c - 32 : c);
    if (c == 0x2019 || c == 0x2018) return '\'';                            // typographic apostrophes and dashes
    if (c == 0x2013 || c == 0x2014) return '-';
    static const char latin1[] = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYTSAAAAAAACEEEEIIIIDNOOOOO/OUUUUYTY";      // U+00C0 to U+00FF
    if (c >= 0x00c0 && c <= 0x00ff) return latin1[c - 0x00c0];
    static const char extendedA[] = "AAAAAACCCCCCCCDDDDEEEEEEEEEEGGGGGGGGHHHHIIIIIIIIIIIIJJKKKLLLLLLLLLLNNNNNNNNNOOOOOOOORRRRRRSSSSSSSSTTTTTTUUUUUUUUUUUUWWYYYZZZZZZS";      // U+0100 to U+017F
    if (c >= 0x0100 && c <= 0x017f) return extendedA[c - 0x0100];
    return c < 0x00c0 ? ' ' : '?';
}

// calls dot (character, column 0 to 4, row 0 to 6) for every lit dot of the first `most` characters
template <class Dot>
inline void lcdDots (const juce::String& text, int most, Dot&& dot)
{
    int i = 0;
    for (auto p = text.getCharPointer(); i < most && ! p.isEmpty(); ++p, ++i)
    {
        const auto* glyph = lcdGlyph (lcdChar (*p));
        for (int y = 0; y < 7; ++y)
            for (int x = 0; x < 5; ++x)
                if (glyph->rows[y] & (0x10 >> x)) dot (i, x, y);
    }
}
} // namespace rack
