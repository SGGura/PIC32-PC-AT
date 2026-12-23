#include <xc.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/attribs.h>
#include "Board.h"
#include "Timer.h"
#include "Sound.h"

/* Speaker output: RD12 */
#define TRIS_SOUND	{TRISDbits.TRISD12 = 0;}
#define SOUND_OFF	{LATDCLR = (1u << 12);}
#define SOUND_ON	{LATDSET = (1u << 12);}

/* PC speaker = (8253 channel 2 OUT AND port 61h bit 0 gate) AND bit 1.
 * A square wave from channel 2 (modes 2/3) is made by Timer4: its
 * interrupt toggles RD12 at twice the tone frequency. Everything else
 * (gate off, one-shot modes, programs that toggle bit 1 themselves)
 * drives RD12 straight from port 61h bit 1. */
#define PIT_HZ_SND		1193182u
#define SPK_MIN_RELOAD	80u		/* above ~15 kHz: inaudible, kept silent */

static uint32_t spk_reload;		/* tone running now (0 = timer off) */
/* last state written by the guest (restored after a BIOS beep) */
static uint8_t  g_port61, g_mode;
static uint32_t g_reload;
static uint8_t  beep_on;
static uint32_t beep_end;		/* CP0 count */
#define BEEP_RELOAD	0x533u		/* 896 Hz, as the IBM BIOS */
#define BEEP_MS		200u

/* SOFT, not AUTO: XC32 4.21 -O3 AUTO prologue of this small handler saved v0
 * at -4(sp), outside its frame, after re-enabling interrupts; a nested
 * higher-priority interrupt overwrote it and the interrupted code got a
 * garbage v0 (EGA renderer stuck for tens of seconds, 22.12.2026).
 * No shadow register sets are used, so SOFT saves the same registers. */
void __ISR(_TIMER_4_VECTOR, IPL5SOFT) SpeakerHandler(void)
{
	LATDINV = (1u << 12);
	IFS0bits.T4IF = 0;
}

static void tone_stop(void)
{
	T4CONbits.ON = 0;
	IEC0bits.T4IE = 0;
	IFS0bits.T4IF = 0;
	spk_reload = 0;
}

static void tone_start(uint32_t reload)
{
	/* half period in timer ticks: PBCLK/presc * reload / (2 * 1.193 MHz) */
	uint32_t clk = GetPeripheralClock();
	uint32_t pr = (uint32_t)(((uint64_t)(clk / 64u) * reload) / (2u * PIT_HZ_SND));
	uint8_t presc = 0b110;		/* 1:64 */

	if (reload == spk_reload)
		return;
	if (pr > 65535u)
	{
		pr = (uint32_t)(((uint64_t)(clk / 256u) * reload) / (2u * PIT_HZ_SND));
		presc = 0b111;		/* 1:256 */
		if (pr > 65535u)
			pr = 65535u;
	}
	if (pr < 2u)
		pr = 2u;

	T4CONbits.ON = 0;
	T4CONbits.TCKPS = presc;
	TMR4 = 0;
	PR4 = pr - 1u;
	IFS0bits.T4IF = 0;
	IEC0bits.T4IE = 1;
	T4CONbits.ON = 1;
	spk_reload = reload;
}

void Init_Sound(void)
{
	TRIS_SOUND;
	SOUND_OFF;
	T4CON = 0;
	T4CONbits.TCS = 0;			/* PBCLK3 */
	IPC4bits.T4IP = 5;
	IPC4bits.T4IS = 0;
	tone_stop();
}

void Speaker_Update(uint8_t port61, uint8_t ch2_mode, uint32_t ch2_reload)
{
	g_port61 = port61;
	g_mode = ch2_mode;
	g_reload = ch2_reload;
	if (beep_on)
		return;		/* BIOS beep plays to the end */
	if (!(port61 & 0x02))
	{
		/* speaker data off: silence */
		tone_stop();
		SOUND_OFF;
	}
	else if ((port61 & 0x01) && (ch2_mode == 3 || ch2_mode == 2))
	{
		/* tone from channel 2 */
		if (ch2_reload >= SPK_MIN_RELOAD)
			tone_start(ch2_reload);
		else
		{
			tone_stop();
			SOUND_OFF;
		}
	}
	else
	{
		/* gate off (OUT2 high) or one-shot modes: speaker follows bit 1 */
		tone_stop();
		SOUND_ON;
	}
}

/* BIOS beep (BEL in teletype output): non-blocking, ends in Speaker_Poll */
void Speaker_Beep(void)
{
	beep_on = 1;
	beep_end = _CP0_GET_COUNT() + (GetSystemClock() / 2u / 1000u) * BEEP_MS;
	tone_start(BEEP_RELOAD);
}

void Speaker_Poll(void)
{
	if (beep_on && (int32_t)(_CP0_GET_COUNT() - beep_end) >= 0)
	{
		beep_on = 0;
		Speaker_Update(g_port61, g_mode, g_reload);
	}
}

void SetSound(int set)
{
	if (set)
	{
		SOUND_ON;
	}
	else
	{
		SOUND_OFF;
	}
}

/* time — условная длительность «тиков» (~мс при busy-wait на 1 кГц) */
void Beep(unsigned int time)
{
	unsigned int i;
	unsigned int half;

	if (time == 0)
		time = 40;
	TIMER.Sound = time;

	/* Простой меандр ~1 кГц, чтобы BEL/клавиши реально звучали */
	for (i = 0; i < time; i++)
	{
		SOUND_ON;
		for (half = 0; half < 200; half++)
			Nop();
		SOUND_OFF;
		for (half = 0; half < 200; half++)
			Nop();
	}
	SOUND_OFF;
}
