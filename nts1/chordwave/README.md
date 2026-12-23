# CHORDWAVE 5 for the Korg NTS-1 (mk1)

A chord synth in one oscillator slot, mixed for a club. One MIDI note in, a chord out: four notes of two oscillators
each, their own envelope and 24 dB filter, a mix EQ, an ensemble chorus, a duck on the kick. A new chord lets the last
one ring out on a second set of voices.

- **Knob A, WAVE**: one trip through 24 waves in eight families, from small to wide: GLASS, TAPE, ORGAN,
  DUB, POLY, STRING, SAWS, HORN. Detune, drift, filter and a three-voice ensemble morph with the wave. Nothing in it
  distorts or adds noise.
- **Knob B, ENVELOPE**: left a short dark pluck, middle the dub stab, right a slow pad.
- **Menu** (hold OSC, TYPE picks, B sets; the first three count from 1, so 1 = AUTO): Sound (AUTO = the whole row, or one
  family), Chord, Voicing, Width, Mix EQ (-100 off, 0 as designed, 100 stronger), Motion.
- No chord is major, in any voicing.
- Set the NTS-1's **EG type to OPEN**: the oscillator has its own envelope.
- A note under E2 (MIDI 40) is a bass: one note on a clean sine, past the low cut.

How it stays clean on a big system: every harmonic of every wave starts at zero phase, the fundamental is the same in all
of them, no DC, no harmonic over a line falling 4 dB an octave, 16 bit, a four-point interpolator (least squares), waves
with fewer harmonics over 480 Hz and nothing over 1150 Hz. Mix EQ: 160 Hz low cut 24 dB, -3 dB wide at 320 Hz, -2 dB at
3.7 kHz, 9 kHz low-pass. A soft clip at the end.

From a sequencer, on CC 55, 5-8 ms between the values, so the knob stays free:
`0, 127, c` = chord (cw_cc in chordwave_core.h); `127, 0, 4n+2` = n 0-7 one family, 8-11 the voicing, 12-15 the energy
(wider, more open), 16-22 the whole row
(19 the middle, less darker, more brighter), 24-31 how deep a kick ducks (0, 1.5, 2.5, 3.5, 4.5, 6, 8, 10 dB);
`32, 95` = a kick, now.

Build with Korg's logue SDK (with its CMSIS submodule) and arm-none-eabi-gcc: copy ld/ and tpl/ from
platform/nutekt-digital/dummy-osc next to these files, then

    python3 gen_tables.py                 # writes chordwave_tables.h (original tables, from formulas)
    make LOGUE_SDK=/path/to/logue-sdk GCC_BIN_PATH=/usr/bin clean all install

Code, tables and RAM take nearly all of the 32 KB. Host test (no SDK needed):

    gcc -O2 -Wall -I. -o cw_test tests/cw_test.c -lm && ./cw_test

## The NTS-1's own keyboard

With TAKT 1.6 playing (it tells the oscillator the FM-1's scale), a touch on the NTS-1's keys plays one long note over the
chords, an octave up, always in that scale: 5 s with knob B left, 15 s right. It begins with the next kick or chord, half a
second later at the most, and changes nothing of what the FM-1 plays. It works because those keys only have the notes 45-62
(Korg's MIDI chart): TAKT sends its own notes from that range 64 higher. Without TAKT the keyboard plays chords as before.
