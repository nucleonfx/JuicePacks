// denormals.h - flush denormals to zero in a JUCE-free test, as the plugin wrapper does around every block.
#pragma once
#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86)
#include <xmmintrin.h>
inline void flushDenormals() { _mm_setcsr (_mm_getcsr() | 0x8040); }
#else
inline void flushDenormals() {}
#endif
