# CHORDWAVE 2 for the Korg NTS-1 (mk1)

A chord synth in one oscillator slot. One MIDI note in, a chord out: four notes of two oscillators each, their own
envelope and 24 dB filter, a sub, a little noise, an ensemble chorus. A new chord does not cut the last one: it rings
out on a second set of voices.

- **Knob A, WAVE**: through the sound's six waves, dark to bright.
- **Knob B, ENVELOPE**: left a short dark pluck, middle the dub stab, right a slow pad (attack, decay, release, filter).
- **Menu** (hold OSC, TYPE picks, B sets; the display counts from 1, so 1 = AUTO): Sound (2 DUB, 3 POLY, 4 BRASS,
  5 STRING, 6 WAVE, 7 VOX, 8 GLASS, 9 METAL), Chord, Voicing, Chorus, Sub, Motion.
- Set the NTS-1's **EG type to OPEN**: the oscillator has its own envelope.
- A note under E2 (MIDI 40) is a bass: one note with its sub.

Chords and sounds from a sequencer, on CC 55, 5-8 ms between the values, so the knob stays free:
`0, 127, c` = chord (c: see cw_cc in chordwave_core.h); `127, 0, 4n+2` = n 0-7 the sound, 8-11 the voicing, 12-15 the sub.

Build with Korg's logue SDK (with its CMSIS submodule) and arm-none-eabi-gcc: copy ld/ and tpl/ from
platform/nutekt-digital/dummy-osc next to these files, then

    python3 gen_tables.py                 # writes chordwave_tables.h (original tables, from formulas)
    make LOGUE_SDK=/path/to/logue-sdk GCC_BIN_PATH=/usr/bin clean all install

Code, tables and RAM take about 30 of the 32 KB. Host test (no SDK needed):

    gcc -O2 -Wall -I. -o cw_test tests/cw_test.c -lm && ./cw_test
