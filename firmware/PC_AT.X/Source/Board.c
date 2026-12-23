#include <p32xxxx.h>
#include <xc.h>
#include <sys/attribs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "Board.h"
#include "Timer.h"
#include "UART.h"

static void CLK_Initialize( void );

/* ---- system clock: normal 252 MHz or turbo 300 MHz -----------------------
 * POSC = 40 MHz external clock, SPLL input /5 = 8 MHz, VCO = 8 x MULT,
 * SYSCLK = VCO / 2 (config bits: FPLLMULT = MUL_63 -> 252 MHz).
 * Turbo: MULT 75 -> VCO 600 MHz (VCO range 350..700), SYSCLK 300 MHz.
 * Beyond the PIC32MZ spec (252 MHz): flash gets 4 wait states (more margin
 * than 3 at 252), the SD card and the TFT bus are slowed to stay where they
 * were (see mmcPIC32.c, EBI.c), I2C and UART baud rates follow PBCLK2.
 */
#define POSC_HZ        40000000ul
#define TURBO_MULT     75u	/* 300 MHz (VCO 600 MHz) */

unsigned long g_sysclk = 252000000ul;
unsigned char g_turbo;

static unsigned long spll_hz(void)
{
	static const unsigned char odiv[8] = { 2, 2, 4, 8, 16, 32, 32, 32 };
	unsigned long in = POSC_HZ / (SPLLCONbits.PLLIDIV + 1u);
	return in * (SPLLCONbits.PLLMULT + 1u) / odiv[SPLLCONbits.PLLODIV & 7u];
}

/* CC key (RG15, pull-up, 0 = pressed) read at start-up */
static int cc_key_held(void)
{
	unsigned long t0;
	int i, n = 0;
	ANSELGCLR = (1u << 15);
	TRISGSET = (1u << 15);
	CNPUGSET = (1u << 15);
	t0 = _CP0_GET_COUNT();
	while ((_CP0_GET_COUNT() - t0) < 20000u)	/* pull-up settles (>100 us) */
		;
	for (i = 0; i < 8; i++)
	{
		if (!PORTGbits.RG15)
			n++;
		t0 = _CP0_GET_COUNT();
		while ((_CP0_GET_COUNT() - t0) < 2000u)
			;
	}
	return n == 8;
}

void Clock_Select(void)
{
	if (cc_key_held() && SPLLCONbits.PLLMULT + 1u != TURBO_MULT)
	{
		/* the SPLL may only be changed while it does not clock the CPU:
		 * run from FRC (8 MHz), set the multiplier, switch back (the
		 * switch completes when the PLL has locked). Flash wait states
		 * are still at their reset maximum here. */
		SYSKEY = 0x00000000;
		SYSKEY = 0xAA996655;
		SYSKEY = 0x556699AA;
		OSCCONbits.NOSC = 0;			/* FRC */
		OSCCONbits.OSWEN = 1;
		while (OSCCONbits.OSWEN)
			;
		SPLLCONbits.PLLMULT = TURBO_MULT - 1u;
		OSCCONbits.NOSC = 1;			/* SPLL */
		OSCCONbits.OSWEN = 1;
		while (OSCCONbits.OSWEN)
			;
		while (!CLKSTATbits.DIVSPLLRDY)	/* SPLL locked */
			;
		SYSKEY = 0x33333333;
	}
	g_sysclk = spll_hz();
	g_turbo = (unsigned char)(g_sysclk > 260000000ul);
}
// **************************************************
void Init_Contr(void)
{
    __builtin_disable_interrupts();
    Clock_Select();					// CC held: turbo 300 MHz
    CLK_Initialize();
    /* Configure Prefetch, Wait States and ECC */
    PRECONbits.PREFEN = 3;
    PRECONbits.PFMWS = g_turbo ? 4 : 3;	// 252 MHz: 2 is not enough; turbo: one more			// Задержка для FLASH c 2 не работает
    CFGCONbits.ECCCON = 3;
    INTCONSET = _INTCON_MVEC_MASK;
    
	DMACON = 0;
	DMACONbits.ON = 1;							// dma module on

	/* SPI4 NOR FLASH CS (RA15) idle-high — never leave floating/selected */
	LATASET = (1u << 15);
	TRISAbits.TRISA15 = 0;
	
	TRIS_TEST_PIN;
	TEST_PIN_0;
    
	__builtin_enable_interrupts();
}
//********************************************************
static void CLK_Initialize( void )
{
    /* unlock system for clock configuration */
    SYSKEY = 0x00000000;
    SYSKEY = 0xAA996655;
    SYSKEY = 0x556699AA;

    /* Peripheral Bus clocks — SPI1 on PIC32MZ EF uses PBCLK2 */
    PB2DIVbits.PBDIV = 1;	/* SYSCLK/2 */
    PB2DIVbits.ON = 1;
    while (!PB2DIVbits.PBDIVRDY);

    PB4DIVbits.PBDIV = 0;
    PB4DIVbits.ON = 1;
    while (!PB4DIVbits.PBDIVRDY);

    /* Unlock PPS: SPI1 (SD) + SPI4 (FLASH/PSRAM) pin remap */
    CFGCONbits.IOLOCK = 0;

    /* Set up Reference Clock 1 */
    REFO1CON = 0;
	REFO1TRIMbits.ROTRIM = 1;
	REFO1CONbits.RODIV = 6;
	REFO1CONbits.ON = 1;

    SYSKEY = 0x33333333;
}

/* Code identifying the cause of the exception (CP0 Cause register). */
static unsigned int _excep_code;
/* Address of instruction that caused the exception. */
static unsigned int _excep_addr;
/* Pointer to the string describing the cause of the exception. */
static char *_cause_str;
/* Array identifying the cause (indexed by _exception_code). */
static char *cause[] =
{
    "Interrupt",
    "Undefined",
    "Undefined",
    "Undefined",
    "Load/fetch address error",
    "Store address error",
    "Instruction bus error",
    "Data bus error",
    "Syscall",
    "Breakpoint",
    "Reserved instruction",
    "Coprocessor unusable",
    "Arithmetic overflow",
    "Trap",
    "Reserved",
    "Reserved",
    "Reserved",
    "Reserved",
    "Reserved"
};
//*******************************************************************************
void _general_exception_handler ( void )
{
    asm volatile("mfc0 %0,$13" : "=r" (_excep_code));
    asm volatile("mfc0 %0,$14" : "=r" (_excep_addr));

    _excep_code = (_excep_code & 0x0000007C) >> 2;
    _cause_str  = cause[_excep_code];
    printf("\n\rGeneral Exception %s (cause=%d, addr=%x).\n\r", _cause_str, _excep_code, _excep_addr);
    while (1)
    {
        #if defined(__DEBUG) || defined(__DEBUG_D) && defined(__XC32)
            __builtin_software_breakpoint();
        #endif
    }
}
