/* PSRAM chip model for the simulator: the project's own aps6404l.c cache
 * runs unchanged (run_bench.ps1 builds a copy whose psram_raw_read/write
 * call the functions below instead of SPI4).
 * The chip is a 96 KB array: 40000..57FFF map 1:1 (the 48 KB copy test
 * and its check), other addresses wrap modulo 96 KB; the tests keep their
 * code/data/stack in different aliases, so nothing collides.
 * SPI wire time is not simulated as a busy wait (the simulator is slow):
 * it is counted in bench_psram_wire (CP0 ticks) and added to the result.
 *   SCK = PBCLK2/(2*(SPI_BRG_RUN+1)) = 126/6 = 21 MHz -> 1 byte = 48 ticks
 *   each burst <= 12 data bytes + header (read 5, write 4) + CS gap ~0.1 us */
#include <stdint.h>
#include <string.h>

#define TICKS_PER_BYTE 48u
#define BURST          12u
#define CS_GAP_TICKS   12u

#define CHIP_BYTES     0x18000u
#define CHIP_BASE      0x40000u
static uint8_t chip[CHIP_BYTES];

static inline uint32_t chip_ix(uint32_t a)
{
	return (a - CHIP_BASE) % CHIP_BYTES;
}
volatile uint32_t bench_psram_wire;
volatile uint32_t bench_psram_fills;
volatile uint32_t bench_psram_wbytes;

static void wire(uint32_t len, uint32_t hdr)
{
	uint32_t bursts = (len + BURST - 1u) / BURST;
	bench_psram_wire += (len + bursts * hdr) * TICKS_PER_BYTE + bursts * CS_GAP_TICKS;
}

void bench_wire_read(uint32_t addr, uint8_t *dst, uint32_t len)
{
	uint32_t i;
	for (i = 0; i < len; i++)
		dst[i] = chip[chip_ix(addr + i)];
	wire(len, 5u);
	bench_psram_fills++;
}

void bench_wire_write(uint32_t addr, const uint8_t *src, uint32_t len)
{
	uint32_t i;
	for (i = 0; i < len; i++)
		chip[chip_ix(addr + i)] = src[i];
	wire(len, 4u);
	bench_psram_wbytes += len;
}
