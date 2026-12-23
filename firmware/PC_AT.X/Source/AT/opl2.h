#ifndef OPL2_H
#define OPL2_H
#include <stdint.h>

/* Simplified YM3812 (OPL2, AdLib): 9 two-operator channels, rhythm mode.
 * Pure C, no hardware: the same code runs in the model on the PC. */

#define OPL_RATE	11025u		/* FM samples per second */
#define OPL_ENVDIV	16u			/* envelope and LFO step every 16 samples (1.45 ms) */
#define OPL_SHIFT	6			/* mix: channel full scale 4084 -> +-64 (Prince: 0.9 % clipped) */

void OPL_Reset(void);
void OPL_Write(uint8_t reg, uint8_t val);	/* not timers 02..04 */
int  OPL_Active(void);					/* operators sounding */
/* n samples (a multiple of OPL_ENVDIV), signed 8 bit; returns the peak |sum| */
uint32_t OPL_Render(int8_t *out, unsigned n);

#endif
