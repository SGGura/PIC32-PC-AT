#ifndef DISK_AT_H
#define DISK_AT_H

#include <stdint.h>
#include <stdbool.h>

/* 0,1 = floppies A:/B: ; 2 = first HDD (BIOS DL=0x80, DOS C:);
 * 3 = second HDD (DL=0x81, DOS D:) */
#define AT_DISK_FLOPPY_MAX 2
#define AT_DISK_HDD        2
#define AT_DISK_HDD2       3
#define AT_DISK_MAX        4

bool AT_DiskInit(void);
bool AT_DiskOpen(uint8_t drive, const char *path);
bool AT_DiskIsOpen(uint8_t drive);
const char *AT_DiskName(uint8_t drive);	/* "DOS.IMG", "" if closed */
uint8_t AT_FloppyCount(void);
uint8_t AT_HdCount(void);
/* Legacy: total mounted images (prefer AT_FloppyCount / AT_HdCount). */
uint8_t AT_DiskCount(void);
uint32_t AT_DiskSectors(uint8_t drive);
int AT_DiskIsHDD(uint8_t drive);

/* Map BIOS INT13 DL → internal drive index; -1 if invalid. */
int AT_DiskFromBiosDl(uint8_t dl);

/* INT 13h geometry helpers. */
void AT_DiskGeom(uint8_t drive, uint16_t *cyl, uint16_t *head, uint16_t *sect);

/* Read/write 512-byte sectors. */
bool AT_DiskReadLBA(uint8_t drive, uint32_t lba, uint8_t *dst, uint16_t count);
bool AT_DiskWriteLBA(uint8_t drive, uint32_t lba, const uint8_t *src, uint16_t count);
/* f_sync the image: call once after a (multi-sector) INT 13h write. */
bool AT_DiskFlush(uint8_t drive);
uint32_t AT_DiskCHSToLBA(uint8_t drive, uint16_t cyl, uint8_t head, uint8_t sect);

/* Close the image whose file name (without folder, any case) matches the
 * last part of path; returns how many were closed. HostLink does this
 * before it writes to an image file through its own FIL. */
int AT_DiskCloseFile(const char *path);
void AT_DiskOpenImages(void);	/* open A:, B:, C:, D: images on the SD */
bool AT_BootFloppy(void);

#endif
