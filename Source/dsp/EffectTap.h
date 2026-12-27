// EffectTap.h - what an engine can hand out besides its normal output: only its effect (level and ducking included) and, per sample, the gain it
// gives the dry sound. Normal output = own * input + effect. Used by the rack Juice Factory in parallel, where the dry
// sound must be there once and not three times. Empty pointers (the start value): nothing is written and nothing changes.
#pragma once

struct EffectTap { float* left = nullptr; float* right = nullptr; float* own = nullptr; };
