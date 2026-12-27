#!/bin/sh
# Reference harness: every engine against its frozen copy in tests/ref, bit for bit. Each comparison is tried first with one tiny planted change
# in the copy, which it must find.
#   sh tests/run_ref.sh            self-test + compare
#   sh tests/run_ref.sh --freeze   accept the current engines as the new references (after a deliberate, reviewed change)
set -e
cd "$(dirname "$0")"
TMP="${TMPDIR:-/tmp}/juice_ref_$$"; mkdir -p "$TMP"
if [ "$1" = "--freeze" ]; then
  sed -e 's/namespace detunedsp$/namespace detunedspref/' -e 's/} \/\/ namespace detunedsp$/} \/\/ namespace detunedspref/' \
      -e 's/DETUNE_PLANT_HARD_SPLICE/DETUNEREF_PLANT_HARD_SPLICE/' \
      -e "1s|.*|// DetuneEngineRef.h - FROZEN copy of Source/dsp/DetuneEngine.h accepted $(date +%Y-%m-%d). Namespace detunedspref. Do not edit; refreeze with tests/run_ref.sh --freeze.|" \
      ../Source/dsp/DetuneEngine.h > ref/DetuneEngineRef.h
  sed -e 's|"EffectTap.h"|"dsp/EffectTap.h"|' -e 's/^namespace reverbdsp {/namespace reverbdspref {/' -e 's|^} // namespace reverbdsp$|} // namespace reverbdspref|' \
      -e "1s|.*|// ReverbRef.h - FROZEN copy of Source/dsp/Reverb.h accepted $(date +%Y-%m-%d). Namespace reverbdspref. Do not edit; refreeze with tests/run_ref.sh --freeze.|" \
      ../Source/dsp/Reverb.h > ref/ReverbRef.h
  sed -e 's/^namespace gatedsp$/namespace gatedspref/' -e 's|^} // namespace gatedsp$|} // namespace gatedspref|' \
      -e "1s|.*|// GateEngineRef.h - FROZEN copy of Source/dsp/GateEngine.h accepted $(date +%Y-%m-%d). Namespace gatedspref. Do not edit; refreeze with tests/run_ref.sh --freeze.|" \
      ../Source/dsp/GateEngine.h > ref/GateEngineRef.h
  sed -e 's|"EffectTap.h"|"dsp/EffectTap.h"|' -e 's/^namespace delaydsp$/namespace delaydspref/' -e 's|^} // namespace delaydsp$|} // namespace delaydspref|' \
      -e "1s|.*|// DelayEngineRef.h - FROZEN copy of Source/dsp/DelayEngine.h accepted $(date +%Y-%m-%d). Namespace delaydspref. Do not edit; refreeze with tests/run_ref.sh --freeze.|" \
      ../Source/dsp/DelayEngine.h > ref/DelayEngineRef.h
  echo "frozen: DetuneEngineRef.h, ReverbRef.h, GateEngineRef.h, DelayEngineRef.h in tests/ref"; exit 0
fi
# self-test: change the wet make-up constant by 5e-8 (relative); the harness must report a difference
sed 's/kWetMakeup = 1.1547005383792515/kWetMakeup = 1.1547006/' ref/DetuneEngineRef.h > "$TMP/planted.h"
g++ -std=c++17 -O2 -I../Source/dsp -I. -DREF_HEADER="\"$TMP/planted.h\"" compare_detune.cpp -o "$TMP/cmp_planted"
if "$TMP/cmp_planted" > "$TMP/planted.txt"; then echo "SELF-TEST FAILED: planted change not detected"; cat "$TMP/planted.txt"; exit 1; fi
echo "self-test ok: planted change detected ($(head -1 "$TMP/planted.txt"))"
g++ -std=c++17 -O2 -I../Source/dsp -I. compare_detune.cpp -o "$TMP/cmp"
"$TMP/cmp"
# Detune unit: plant a 1 % longer bypass fade in the frozen path; the harness must report a difference
sed 's/(0.010 \* sampleRate)/(0.0101 * sampleRate)/' ref/DetuneLoopRef.h > "$TMP/planted_detune.h"
grep -q '0.0101' "$TMP/planted_detune.h" || { echo "SELF-TEST FAILED: plant not applied"; exit 1; }
g++ -std=c++17 -O2 -I../Source -I. -DDETUNE_LOOP_REF_HEADER="\"$TMP/planted_detune.h\"" compare_detune_unit.cpp -o "$TMP/cmpu_planted"
if "$TMP/cmpu_planted" > "$TMP/plantedu.txt"; then echo "SELF-TEST FAILED: planted Detune change not detected"; cat "$TMP/plantedu.txt"; exit 1; fi
echo "self-test ok: planted Detune change detected ($(head -1 "$TMP/plantedu.txt"))"
g++ -std=c++17 -O2 -I../Source -I. compare_detune_unit.cpp -o "$TMP/cmpu"
"$TMP/cmpu"
# Space and Ambient units: plant a change of 6e-7 (relative) in the wet level of the frozen reverb engine
sed 's/tgt.wetComp = 1.6f/tgt.wetComp = 1.600001f/' ref/ReverbRef.h > "$TMP/planted_reverb.h"
grep -q '1.600001f' "$TMP/planted_reverb.h" || { echo "SELF-TEST FAILED: plant not applied"; exit 1; }
g++ -std=c++17 -O2 -I../Source -I. -DREVERB_REF_HEADER="\"$TMP/planted_reverb.h\"" compare_reverb.cpp -o "$TMP/cmpr_planted"
if "$TMP/cmpr_planted" > "$TMP/plantedr.txt"; then echo "SELF-TEST FAILED: planted reverb change not detected"; cat "$TMP/plantedr.txt"; exit 1; fi
echo "self-test ok: planted reverb change detected ($(head -1 "$TMP/plantedr.txt"))"
g++ -std=c++17 -O2 -I../Source -I. compare_reverb.cpp -o "$TMP/cmpr"
"$TMP/cmpr"
# Gate engine: plant a hysteresis of 6.01 dB in the frozen engine
sed 's/kHysteresisDb = 6.0,/kHysteresisDb = 6.01,/' ref/GateEngineRef.h > "$TMP/planted_gate.h"
grep -q '6.01' "$TMP/planted_gate.h" || { echo "SELF-TEST FAILED: plant not applied"; exit 1; }
g++ -std=c++17 -O2 -I../Source -I. -DGATE_REF_HEADER="\"$TMP/planted_gate.h\"" compare_gate.cpp -o "$TMP/cmpg_planted"
if "$TMP/cmpg_planted" > "$TMP/plantedg.txt"; then echo "SELF-TEST FAILED: planted gate change not detected"; cat "$TMP/plantedg.txt"; exit 1; fi
echo "self-test ok: planted gate change detected ($(head -1 "$TMP/plantedg.txt"))"
g++ -std=c++17 -O2 -I../Source -I. compare_gate.cpp -o "$TMP/cmpg"
"$TMP/cmpg"
# Delay engine: three plants in the frozen engine, each must be found: the waver 5.30001 instead of 5.3 Hz, the crossfade 30.1 ms, the
# start of the soft ceiling 0.01 dB higher
plant_delay() {   # $1 = name, $2 = text in the frozen engine, $3 = planted text
  sed "s/$2/$3/" ref/DelayEngineRef.h > "$TMP/planted_delay_$1.h"
  if cmp -s ref/DelayEngineRef.h "$TMP/planted_delay_$1.h"; then echo "SELF-TEST FAILED: plant $1 not applied"; exit 1; fi
  g++ -std=c++17 -O2 -I../Source -I. -DDELAY_REF_HEADER="\"$TMP/planted_delay_$1.h\"" compare_delay.cpp -o "$TMP/cmpd_$1"
  if "$TMP/cmpd_$1" > "$TMP/plantedd.txt"; then echo "SELF-TEST FAILED: planted delay change ($1) not detected"; cat "$TMP/plantedd.txt"; exit 1; fi
  echo "self-test ok: planted delay change ($1) detected ($(head -1 "$TMP/plantedd.txt"))"
}
plant_delay waver 'kFlutterHz = 5.3;' 'kFlutterHz = 5.30001;'
plant_delay crossfade 'kFadeMs = 30.0;' 'kFadeMs = 30.1;'
plant_delay ceiling 'kCeilingKnee = 0.5;' 'kCeilingKnee = 0.5006;'
g++ -std=c++17 -O2 -I../Source -I. compare_delay.cpp -o "$TMP/cmpd"
"$TMP/cmpd"
