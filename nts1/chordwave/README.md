# CHORDWAVE 1.0 for the Korg NTS-1 (mk1)

Build with Korg's logue SDK (github.com/korginc/logue-sdk, with its CMSIS submodule) and arm-none-eabi-gcc:

    python3 gen_tables.py                 # writes chordwave_tables.h (original tables, from formulas)
    make LOGUE_SDK=/path/to/logue-sdk GCC_BIN_PATH=/usr/bin clean all install

The result is chordwave.ntkdigunit (about 21 KB of the 32 KB a user oscillator may use).

Host test and demo audio (no SDK needed):

    gcc -O2 -Wall -I. -o cw_test tests/cw_test.c -lm && ./cw_test /tmp/cw

chordwave_core.h holds all the sound code in plain C; chordwave.c is the small NTS-1 wrapper.
