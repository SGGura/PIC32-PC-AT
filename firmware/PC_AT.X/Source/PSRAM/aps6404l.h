#ifndef APS6404L_H
#define APS6404L_H

#include <stdint.h>
#include <stdbool.h>

/* APS6404L 64Mbit SPI PSRAM on SPI4 (bus shared with the on-board NOR FLASH):
 *   SCK4=RD10 (dedicated), SDO4=RD0, SDI4=RD11
 *   CS PSRAM=RA4, CS FLASH=RA15 (held high while PSRAM active). */

#define PSRAM_CHIP_BYTES   (8u * 1024u * 1024u)

bool APS6404L_Init(void);
bool APS6404L_Ok(void);
void APS6404L_GetLastId(uint8_t out[4]);

uint8_t APS6404L_Read8(uint32_t addr);
void    APS6404L_Write8(uint32_t addr, uint8_t v);
uint16_t APS6404L_Read16(uint32_t addr);	/* one cache lookup per word */
void    APS6404L_Write16(uint32_t addr, uint16_t v);
void    APS6404L_Read(uint32_t addr, uint8_t *dst, uint32_t len);
void    APS6404L_Write(uint32_t addr, const uint8_t *src, uint32_t len);
void    APS6404L_Flush(void);
/* emulation stopped: cache written back and emptied, its 64 KB lent out */
uint8_t *APS6404L_Borrow(uint32_t *size);
extern uint32_t g_psram_fills, g_psram_wbs;	/* line fills / write-backs */
void    APS6404L_Return(void);
/* guest extended memory (XMS, INT 15h 88h = 4096 KB) at the same PSRAM address */
#define APS6404L_XMS_BASE  0x100000u
#define APS6404L_XMS_BYTES 0x400000u
/* direct access to a cached guest-RAM line (see aps6404l.c) */
uint8_t *APS6404L_LinePtr(uint32_t addr, uint8_t **dirty);
void    APS6404L_EvictHook(void);		/* weak; the CPU core overrides it */
void    APS6404L_EvictLineHook(const uint8_t *line);	/* weak, one line */
void    APS6404L_RefHook(void);			/* weak: core marks lines in use */
void    APS6404L_MarkRef(const uint8_t *line);

/* EMS page frame at D000 (64 KB = 4 pages of 16 KB) */
#define APS6404L_UNMAPPED  0xFFFFFFFFu
uint8_t APS6404L_FrameRead8(uint32_t off);			/* off 0..FFFF */
void    APS6404L_FrameWrite8(uint32_t off, uint8_t v);
void    APS6404L_FrameMap(unsigned phys, uint32_t addr);
void    APS6404L_FrameSync(void);
/* EGA planes 8000h..FFFFh (256 KB card): off = plane*8000h + (o - 8000h) */
uint8_t APS6404L_EgaRead8(uint32_t off);
void    APS6404L_EgaWrite8(uint32_t off, uint8_t v);
void    APS6404L_RawRead(uint32_t addr, uint8_t *dst, uint32_t len);
void    APS6404L_RawWrite(uint32_t addr, const uint8_t *src, uint32_t len);

/* Hold CS high — call before SD card transactions if needed. */
void APS6404L_Deselect(void);

#endif
