/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* The MIDI IN jack's optocoupler output (PH8, the pin fm1_uart.h hands to UART1) read as a plain input: TAKT's
 * tuner times its edges. 1 = idle (the opto dark), 0 = current through the jack's ring -> tip.
 *   fm1_midi_pin_init()   before TIMER5 starts (PORTH read-modify-write)
 *   fm1_midi_pin()        the level now */
#pragma once
#include <stdint.h>
#include "fm1_cc.h"
#include "fm1_gpio.h"

FM1_INLINE void fm1_midi_pin_init(void)
{
    FM1_PR(FM1_PH, FM1_PD) &= ~(1u << 8);
    FM1_PR(FM1_PH, FM1_DIE) |= 1u << 8;
    FM1_PR(FM1_PH, FM1_DIR) |= 1u << 8;
    FM1_PR(FM1_PH, FM1_PU) |= 1u << 8;
}
FM1_INLINE uint32_t fm1_midi_pin(void) { return (FM1_PR(FM1_PH, FM1_IN) >> 8) & 1u; }
