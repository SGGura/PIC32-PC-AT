#ifndef SBLASTER_H
#define SBLASTER_H
#include <stdint.h>

/* 1: FM synthesizer OPL2 (AdLib) at 388h and 228h. 0: digital sound only
 * (rollback: everything FM is under this switch, opl2.c compiles empty) */
#define SB_FM	1

/* Sound Blaster 2.0 digital output: port 220h, IRQ 7, DMA 1 */
void SB_Init(void);
void SB_Pump(void);					/* main loop: DMA -> ring, IRQ */
int  SB_PortIn(uint16_t port, uint8_t *v);	/* 1 = port handled */
int  SB_PortOut(uint16_t port, uint8_t v);
void SB_Debug(const char *arg);		/* UART "SB [LOG 0|1|FMT]" */

#endif
