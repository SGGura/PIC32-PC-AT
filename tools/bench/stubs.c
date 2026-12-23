/* Peripheral stubs: the benchmark touches only MCU RAM */
#include <stdint.h>

static uint8_t plane0[16384];

/* APS6404L_*: the project's real aps6404l.c over psram_sim.c */

/* Board.c: system clock chosen at start-up (here: the normal 252 MHz) */
unsigned long g_sysclk = 252000000ul;
unsigned char g_turbo;

int      EGA_IsActive(void) { return 0; }
int      EGA_RomRead(uint32_t a, uint8_t *v) { (void)a; (void)v; return 0; }
uint8_t  EGA_MemRead(uint32_t off) { (void)off; return 0xFF; }
void     EGA_MemWrite(uint32_t off, uint8_t v) { (void)off; (void)v; }
uint8_t *EGA_Plane0(void) { return plane0; }
void     Mouse_RomHook(uint16_t ip) { (void)ip; }

#if CORE_AT
volatile uint8_t at_attention;
void    AT_Tick(void) { at_attention = 0; }
void    AT_Shutdown(void) { }
uint8_t at_post_boot;
void    AT_BiosOnExec(uint32_t a) { (void)a; }
void    AT_BiosHLE(int n) { (void)n; }
uint8_t AT_BiosHLEAction(void) { return 0; }
uint8_t AT_In8(uint16_t p) { (void)p; return 0xFF; }
void    AT_Out8(uint16_t p, uint8_t v) { (void)p; (void)v; }
#else
volatile uint8_t xt_attention;
uint8_t xt_post_boot;
void    XT_Tick(void) { xt_attention = 0; }
void    XT_BiosHLE(int n) { (void)n; }
uint8_t XT_BiosHLEAction(void) { return 0; }
void    XT_BiosOnExec(uint32_t a) { (void)a; }
uint8_t XT_In8(uint16_t p) { (void)p; return 0xFF; }
void    XT_Out8(uint16_t p, uint8_t v) { (void)p; (void)v; }
#endif
