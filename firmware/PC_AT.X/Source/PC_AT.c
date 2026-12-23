#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "UART.h"
#include "Timer.h"
#include "EBI/EBI.h"
#include "KD035HVFBA062.h"
#include "Graphics/Primitive.h"
#include "Board.h"
#include "PC_AT.h"
#include "KeyBoard.h"
#include "Sound.h"
#include "AT/sblaster.h"
#include "286/i286.h"
#include "Timer_Tact_286.h"
#include "AT/pc_at.h"
#include "AT/cga.h"
#include "AT/ega.h"
#include "AT/mouse.h"
#include "Touch/TouchScreen.h"
#include "Touch/Touch_I2C.h"
#include "fatfs/fatFS_Service.h"
#include "HostLink.h"
#include "HostLink.c"	/* compiled via this TU - avoids MPLAB makefile churn */

/* ---------------------------------------------------------------------
 * Stack high-water meter.
 * The linker gives the stack everything between _splim (bottom) and
 * _stack (top). At boot the unused part is painted with a pattern; later
 * the first overwritten word from the bottom shows the deepest use.
 * ------------------------------------------------------------------- */
#define STACK_PAINT  0xA5C3A5C3u

extern uint32_t _splim[];
extern uint32_t _stack[];

static uint32_t *stack_mark;	/* lowest overwritten word seen so far */

static void Stack_Paint(void)
{
	uint32_t *p = _splim;
	uint32_t *sp;
	__asm__ volatile("move %0, $sp" : "=r"(sp));
	sp -= 128;	/* keep 512 bytes below the live frame untouched */
	while (p < sp)
		*p++ = STACK_PAINT;
	stack_mark = sp;
}

/* Silent unless the stack gets dangerously deep (measured peak ~1.7 KB) */
#define STACK_WARN_FREE  8192u

static void Stack_Check(void)
{
	uint32_t *p = _splim;
	uint32_t free_bytes;
	while (p < stack_mark && *p == STACK_PAINT)
		p++;
	if (p >= stack_mark)
		return;		/* no new maximum */
	stack_mark = p;
	free_bytes = (uint32_t)((uint8_t *)p - (uint8_t *)_splim);
	if (free_bytes < STACK_WARN_FREE)
		printf("WARNING: stack nearly full, %lu bytes left\r\n",
			(unsigned long)free_bytes);
}

/* ---------------------------------------------------------------------
 * The guest CPU always runs as fast as the host can interpret it.
 * Real time (PIT/IRQ0, PIT readback, keyboard, display refresh) comes
 * from Timer2:3 and the CP0 counter, not from guest cycles.
 * ------------------------------------------------------------------- */
#define CP0_HZ  (GetSystemClock() / 2u)

/* one TFT line of whichever adapter is active */
static void render_step(void)
{
	static unsigned int cga_line;	/* 0..249 */
	if (EGA_IsActive())
		EGA_RenderNext();
	else
	{
		int cursor_pos = ((int)at.cga_cursor_hi << 8) | at.cga_cursor_lo;
		CGA_Render_Scanline((int)cga_line, PC->cga, cursor_pos, 1);
		if (++cga_line >= 250u)
			cga_line = 0;
	}
}

int main(void)
{
	uint32_t render_period, poll_period;
	uint32_t t_now, t_render, t_poll, t_sec, t_a, t_b, fills0 = 0, wbs0 = 0;
	const int slice = 512;

	Stack_Paint();
	Init_Contr();
	Init_UART();
	printf("\r\n=== PC AT (80286) emulator ===\r\n");
	printf("SYSCLK %lu MHz%s\r\n", GetSystemClock() / 1000000ul,
		g_turbo ? " (turbo: CC held at start)" : "");

	Init_EBI();
	Init_Sound();
	InitTFT();
	Init_Keyboard();
	Init_Timer_286();
	Init_Timer();
	Touch_Init();
	Set_Fast_Speed_EBI(true);

	AT_Init();
	SB_Init();
	PC = cpu286;
	if (!PC)
	{
		printf("FATAL: no guest RAM\r\n");
		while (1);
	}

	/* Host work is scheduled by real time, not by guest cycles:
	 * ~16000 TFT lines/s (CGA 250 lines -> 64 fps, EGA 320 -> 50 fps,
	 * unchanged lines are skipped), keyboard/mouse/SD every 2 ms. */
	render_period = CP0_HZ / 16000u;
	poll_period = CP0_HZ / 500u;
	t_now = _CP0_GET_COUNT();
	t_render = t_poll = t_now;
	t_sec = t_now + CP0_HZ;

	while (1)
	{
		/* 1. a slice of guest code */
		TEST_PIN_1;
		/* Larger slice → less host loop overhead; AT_Tick still gated by at_attention. */
		/* 512: less host-loop overhead; still yields often enough for TFT/IRQ */
		t_a = _CP0_GET_COUNT();
		if (hostlink_run)	/* UART command STOP clears it */
		{
			Run_286(slice);	/* AT_Tick inside, gated by at_attention */
			SB_Pump();		/* Sound Blaster DMA -> sample ring */
			perf_acc.slices++;
			perf_acc.instr_n += (uint32_t)slice;
		}
		else
			HostLink_Service();	/* stopped: serve file transfers at full speed */
		TEST_PIN_0;

		/* 2. host work that is due */
		t_now = _CP0_GET_COUNT();
		perf_acc.run += t_now - t_a;
		if ((int32_t)(t_now - t_render) >= 0)
		{
			/* a slice of 512 instructions takes ~0.3 ms = ~5 line periods:
			 * draw every line that is due (one line a pass gave only
			 * ~3400 lines/s: 14 fps instead of 64), at most 16 at a time (a slice
			 * in Windows takes ~0.75 ms) */
			unsigned k = 0;
			do
			{
				if (hostlink_run)	/* stopped: picture frozen, the PSRAM cache is lent */
				{
					render_step();
					perf_acc.lines++;
				}
				t_render += render_period;
			} while (++k < 16u && (int32_t)(t_now - t_render) >= 0);
			t_b = _CP0_GET_COUNT();
			perf_acc.render += t_b - t_now;
			t_now = t_b;
			if ((int32_t)(t_now - t_render) > (int32_t)(render_period * 64u))
				t_render = t_now;	/* fell far behind: skip, don't burst */
		}
		if ((int32_t)(t_now - t_poll) >= 0)
		{
			Work_Kbd();
			Touch_Service();	/* touch panel: I2C read, 100 Hz while touched */
			Mouse_Poll();	/* touch panel -> mouse (INT 33h, COM1) */
			SD_Service();	/* SD (un)mount requests from the Timer8 ISR */
			HostLink_Service();	/* UART commands: STOP/RUN/RESET, SD files */
			Speaker_Poll();	/* end of a BIOS beep */
			t_poll = t_now + poll_period;
			perf_acc.poll += _CP0_GET_COUNT() - t_now;
		}
		if ((int32_t)(t_now - t_sec) >= 0)
		{
			t_sec += CP0_HZ;
			/* statistics of the second that ended (UART command PERF) */
			perf_acc.instr = perf_acc.instr_n;
			perf_acc.fills = g_psram_fills - fills0;
			perf_acc.wbs = g_psram_wbs - wbs0;
			fills0 = g_psram_fills;
			wbs0 = g_psram_wbs;
			{
				uint32_t used = perf_acc.run + perf_acc.render + perf_acc.poll;
				perf_acc.other = CP0_HZ > used ? CP0_HZ - used : 0;
			}
			perf_last = perf_acc;
			memset(&perf_acc, 0, sizeof(perf_acc));
			Stack_Check();	/* warns only if the stack gets close to full */
		}
	}
}
