#ifndef TIMER_TACT_286_H
#define TIMER_TACT_286_H

#include "Board.h"

/* Target guest clock (XT ~4.77 MHz). Lower if host cannot keep up. */
#define CPU_FREQ_286       4772727ul
#define FPS_XT              60
#define TICKS_PER_CYCLE_AT  (GetPeripheralClock() / CPU_FREQ_286)
#define CYCLES_PER_LINE_AT  (CPU_FREQ_286 / FPS_XT / 262)

void Init_Timer_286(void);

#endif
