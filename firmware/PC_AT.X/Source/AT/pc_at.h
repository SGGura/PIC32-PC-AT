#ifndef PC_AT_H
#define PC_AT_H

#include <stdint.h>
#include <stdbool.h>
#include "286/i286.h"

#define CGA_COLS        80
#define CGA_ROWS        25
#define CGA_MEM_SIZE    0x4000
#define CGA_BASE        0xB8000u
#define BIOS_BASE       0xF0000u
/* Soft-ROM stubs at F000:(0x100+N) — unique per IRQ so DOS PUSHF/CALL FAR
 * chaining (MS-DOS 3.x INT13) still hits HLE instead of a shared bare IRET. */
#define BIOS_STUB_IP(n) ((uint16_t)(0x0100u + (uint16_t)(n)))
#define BIOS_DPT_IP     0x01E0u
#define BIOS_RESET_IP   0x0200u
/* FFFF:0000 jumps here: a jump to the reset vector resets the machine
 * like the RESET line (CMOS 0Fh checked), not just INT 19h */
#define BIOS_RESETVEC_IP 0x0205u
/* Real-code INT 08 tail: INT 1Ch, EOI, IRET (entered after HLE tick). */
#define BIOS_INT08_IP   0x0210u

/* 8253 input clock */
#define PIT_HZ          1193182u
/* Max IRQ0 ticks the guest may lag behind real time before we drop some */
#define PIT_CATCHUP_MAX 4u

/* Hybrid conventional RAM for DOS/AT:
 *  - low part in PIC32 RAM (fast: IVT, BDA, DOS)
 *  - remainder to 640 KB in APS6404L PSRAM (SPI4, CS=RA4) */
/* Low conventional RAM in MCU (heap must fit). Rest to 640 KB via PSRAM. */
#define AT_INTERNAL_RAM  (256u * 1024u)
#define AT_TOTAL_RAM     (640u * 1024u)
#define AT_DEFAULT_RAM   AT_TOTAL_RAM

/* 1 = UART trace of every INT13 read and DOS INT21 call (boot debugging) */
#define AT_TRACE         0


typedef struct
{
	uint8_t pic_imr;
	uint8_t pic_isr;
	uint8_t pic_irr;
	uint8_t pic_icw_step;
	uint8_t pic_icw4_needed;
	uint8_t pic_vector_base;
	uint8_t pic_single;		/* ICW1 SNGL */
	uint8_t pic_read_isr;	/* OCW3 RIS: 1 = port 20h reads ISR, 0 = IRR */

	/* 8253 PIT — counters run in real time (CP0 / PIC32 Timer2:3) */
	uint32_t pit_reload[3];	/* 1..65536 */
	uint32_t pit_load_t[3];	/* CP0 count at load (ch1/ch2 readback) */
	uint16_t pit_latch[3];
	uint8_t  pit_mode[3];
	uint8_t  pit_rw[3];		/* 1 LSB, 2 MSB, 3 LSB then MSB */
	uint8_t  pit_wflip[3];	/* rw=3: next write is MSB */
	uint8_t  pit_rflip[3];	/* rw=3: next read is MSB */
	uint8_t  pit_wlsb[3];
	uint8_t  pit_latched[3];

	uint8_t ppi_a;
	uint8_t ppi_b;
	uint8_t ppi_c;
	uint8_t ppi_ctrl;
	uint8_t kbd_shift;
	uint8_t speaker_gate;

	uint8_t cga_mode;
	uint8_t cga_color;
	uint8_t cga_status;
	uint8_t cga_cursor_hi;
	uint8_t cga_cursor_lo;
	uint8_t cga_index;
	uint8_t cga_crtc[16];
	uint8_t video_mode;
} PcAtMachine;

extern PcAtMachine at;
extern State286 *PC;

void AT_Init(void);
void AT_Reset(void);
/* Deliver pending hardware IRQs between guest instructions.
 * at_attention is raised by every event that may need it (timer ISR, key,
 * PIC/PPI port writes, STI/POPF/IRET ...); the main loop calls AT_Tick()
 * only while it is set, so the normal instruction stream pays one test. */
extern volatile uint8_t at_attention;
#define AT_ATTENTION()  (at_attention = 1)
void AT_Tick(void);
/* device raises IRQ n (edge) on the 8259 */
void AT_RaiseIRQ(int n);
uint8_t AT_In8(uint16_t port);
void AT_Out8(uint16_t port, uint8_t v);
void AT_InstallSoftBios(void);
void AT_CGA_PutString(int row, int col, const char *s, uint8_t attr);
void AT_ColdBoot(void);
void AT_WarmBoot(void);		/* Ctrl+Alt+Del */
/* 286 shutdown cycle (triple fault): CPU reset, CMOS 0Fh decides what follows */
void AT_Shutdown(void);
/* soft-ROM dword used by the mouse event-handler call routine */
void AT_RomSetMouseHandler(uint16_t seg, uint16_t off);

/* MC146818 CMOS/RTC (ports 70h/71h). Time of day follows the BIOS tick
 * count (0040:006C), date is fixed at build defaults. BCD values. */
void AT_RtcTime(uint8_t *hour, uint8_t *min, uint8_t *sec);
void AT_RtcDate(uint8_t *century, uint8_t *year, uint8_t *month, uint8_t *day);


/* Keyboard: host side pushes XT (set 1) scan codes, incl. E0 prefixes */
void AT_KbdScancode(uint8_t code);
/* BIOS INT 9 saw Ctrl+Break: returns 1 once, AT_Tick then raises INT 1Bh */
int  AT_KbdTakeBreak(void);
int  AT_KbdBreakPending(void);

#endif
