#include <stdio.h>
#include <string.h>
#include "disk_at.h"
#include "pc_at.h"
#include "286/i286_pm.h"
#include "fatfs/ff.h"
#include "fatfs/fatFS_Service.h"

typedef struct
{
	FIL file;
	uint8_t open;
	uint8_t hdd;
	uint32_t mount_gen;	/* SD mount generation the FIL belongs to */
	DWORD clmt[32];		/* FatFs fast seek: cluster link map of the image */
	uint32_t sectors;
	uint16_t cyl;
	uint16_t head;
	uint16_t sect;
	const char *name;	/* image file name (points into the path literal) */
} AtDisk;

static AtDisk disks[AT_DISK_MAX];

static void disk_set_geom(AtDisk *d)
{
	uint8_t bpb[64];
	UINT br = 0;
	uint16_t spt = 0, nh = 0;

	if (d->hdd)
	{
		/*
		 * Fixed disk: sector 0 is MBR, not a floppy BPB.
		 * Default ~40 MB type: 820 cyl × 6 heads × 17 spt = 83640 s.
		 */
		if (d->sectors >= 80000u && d->sectors <= 90000u)
		{
			d->cyl = 820;
			d->head = 6;
			d->sect = 17;
		}
		else
		{
			d->head = 16;
			d->sect = 63;
			d->cyl = (uint16_t)(d->sectors / ((uint32_t)d->head * d->sect));
			if (d->cyl == 0)
				d->cyl = 1;
			if (d->cyl > 1024)
				d->cyl = 1024;
		}
		return;
	}

	d->cyl = 80;
	d->head = 2;
	d->sect = 18;
	if (f_lseek(&d->file, 0) == FR_OK &&
		f_read(&d->file, bpb, 64, &br) == FR_OK && br >= 32)
	{
		spt = (uint16_t)bpb[24] | ((uint16_t)bpb[25] << 8);
		nh = (uint16_t)bpb[26] | ((uint16_t)bpb[27] << 8);
		if (spt >= 8 && spt <= 63 && nh >= 1 && nh <= 16)
		{
			d->sect = spt;
			d->head = nh;
			d->cyl = (uint16_t)(d->sectors / ((uint32_t)d->head * d->sect));
			if (d->cyl == 0)
				d->cyl = 1;
			return;
		}
	}
	if (d->sectors <= 720)
	{
		d->cyl = 40;
		d->head = 2;
		d->sect = 9;
	}
	else if (d->sectors <= 1440)
	{
		d->cyl = 80;
		d->head = 2;
		d->sect = 9;
	}
	else if (d->sectors <= 2400)
	{
		d->cyl = 80;
		d->head = 2;
		d->sect = 15;
	}
	else if (d->sectors <= 2880)
	{
		d->cyl = 80;
		d->head = 2;
		d->sect = 18;
	}
	else
	{
		d->head = 16;
		d->sect = 63;
		d->cyl = (uint16_t)(d->sectors / ((uint32_t)d->head * d->sect));
		if (d->cyl == 0)
			d->cyl = 1;
	}
}

bool AT_DiskInit(void)
{
	memset(disks, 0, sizeof(disks));
	Mount_FileSystem();	/* card-detect after boot: Timer8 ISR + SD_Service */
	return FileSestem_Present();
}

bool AT_DiskOpen(uint8_t drive, const char *path)
{
	FRESULT fr;
	AtDisk *d;

	if (drive >= AT_DISK_MAX || !path)
		return false;
	d = &disks[drive];
	if (d->open)
	{
		f_close(&d->file);
		d->open = 0;
	}
	fr = f_open(&d->file, path, FA_READ | FA_WRITE);
	if (fr != FR_OK)
		fr = f_open(&d->file, path, FA_READ);
	if (fr != FR_OK)
	{
		printf("Disk %u open fail %s (%d)\r\n", (unsigned)drive, path, (int)fr);
		return false;
	}
	/* fast seek: a seek inside the image no longer walks its cluster chain
	 * from the start (images never grow; 32 entries = 15 fragments) */
	d->clmt[0] = (DWORD)(sizeof(d->clmt) / sizeof(d->clmt[0]));
	d->file.cltbl = d->clmt;
	if (f_lseek(&d->file, CREATE_LINKMAP) != FR_OK)
	{
		printf("Disk %u: image in %lu fragments, no fast seek\r\n",
			(unsigned)drive, (unsigned long)((d->clmt[0] - 1u) / 2u));
		d->file.cltbl = NULL;
	}
	d->sectors = (uint32_t)(f_size(&d->file) / 512u);
	d->hdd = (drive >= AT_DISK_HDD) ? 1 : 0;
	d->open = 1;
	d->mount_gen = SD_MountGeneration();
	d->name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
	disk_set_geom(d);
	printf("%s%u %s: %lu sectors CHS=%u/%u/%u\r\n",
		d->hdd ? "HDD" : "Disk",
		d->hdd ? (unsigned)(drive - AT_DISK_HDD) : (unsigned)drive,
		path, (unsigned long)d->sectors,
		d->cyl, d->head, d->sect);
	return true;
}

int AT_DiskCloseFile(const char *path)
{
	const char *b = path;
	const char *p;
	int i, n = 0;
	for (p = path; *p; p++)
		if (*p == '/' || *p == '\\' || *p == ':')
			b = p + 1;
	for (i = 0; i < AT_DISK_MAX; i++)
	{
		AtDisk *d = &disks[i];
		const char *x = d->name, *y = b;
		if (!d->open || !x)
			continue;
		while (*x && *y && ((*x | 0x20) == (*y | 0x20)))
		{
			x++;
			y++;
		}
		if (*x || *y)
			continue;
		f_close(&d->file);
		d->open = 0;
		n++;
		printf("Disk %u (%s) closed for HostLink\r\n", (unsigned)i, d->name);
	}
	return n;
}

/* image file name for the POST screen ("DOS.IMG"), "" when closed */
const char *AT_DiskName(uint8_t drive)
{
	if (drive >= AT_DISK_MAX || !disks[drive].open || !disks[drive].name)
		return "";
	return disks[drive].name;
}

bool AT_DiskIsOpen(uint8_t drive)
{
	if (drive >= AT_DISK_MAX || !disks[drive].open)
		return false;
	/* Card was re-mounted/removed: the FIL is stale — never touch it. */
	if (disks[drive].mount_gen != SD_MountGeneration() || !FileSestem_Present())
	{
		disks[drive].open = 0;
		printf("Disk %u: SD card changed — image closed\r\n", (unsigned)drive);
		return false;
	}
	return true;
}

int AT_DiskIsHDD(uint8_t drive)
{
	return AT_DiskIsOpen(drive) && disks[drive].hdd != 0;
}

int AT_DiskFromBiosDl(uint8_t dl)
{
	if (dl < 0x80)
	{
		if (dl >= AT_DISK_FLOPPY_MAX)
			return -1;
		return (int)dl;
	}
	{
		unsigned idx = (unsigned)AT_DISK_HDD + (unsigned)(dl - 0x80);
		if (idx >= AT_DISK_MAX)
			return -1;
		return (int)idx;
	}
}

uint8_t AT_FloppyCount(void)
{
	uint8_t n = 0;
	uint8_t i;

	for (i = 0; i < AT_DISK_FLOPPY_MAX; i++)
	{
		if (disks[i].open)
			n++;
	}
	return n;
}

uint8_t AT_HdCount(void)
{
	uint8_t n = 0;
	uint8_t i;

	for (i = AT_DISK_HDD; i < AT_DISK_MAX; i++)
	{
		if (disks[i].open)
			n++;
	}
	return n;
}

uint8_t AT_DiskCount(void)
{
	return (uint8_t)(AT_FloppyCount() + AT_HdCount());
}

uint32_t AT_DiskSectors(uint8_t drive)
{
	if (!AT_DiskIsOpen(drive))
		return 0;
	return disks[drive].sectors;
}

void AT_DiskGeom(uint8_t drive, uint16_t *cyl, uint16_t *head, uint16_t *sect)
{
	if (!AT_DiskIsOpen(drive))
	{
		*cyl = 80;
		*head = 2;
		*sect = 18;
		return;
	}
	*cyl = disks[drive].cyl;
	*head = disks[drive].head;
	*sect = disks[drive].sect;
}

uint32_t AT_DiskCHSToLBA(uint8_t drive, uint16_t cyl, uint8_t head, uint8_t sect)
{
	uint16_t h = 2, s = 18;

	if (AT_DiskIsOpen(drive))
	{
		h = disks[drive].head;
		s = disks[drive].sect;
	}
	if (sect == 0)
		sect = 1;
	return ((uint32_t)cyl * h + head) * s + (uint32_t)(sect - 1);
}

bool AT_DiskReadLBA(uint8_t drive, uint32_t lba, uint8_t *dst, uint16_t count)
{
	UINT br;
	FRESULT fr;
	AtDisk *d;

	if (!AT_DiskIsOpen(drive))
		return false;
	d = &disks[drive];
	if (lba + count > d->sectors)
		return false;
	fr = f_lseek(&d->file, (FSIZE_t)lba * 512u);
	if (fr != FR_OK)
		return false;
	fr = f_read(&d->file, dst, (UINT)count * 512u, &br);
	return fr == FR_OK && br == (UINT)count * 512u;
}

bool AT_DiskWriteLBA(uint8_t drive, uint32_t lba, const uint8_t *src, uint16_t count)
{
	UINT bw;
	FRESULT fr;
	AtDisk *d;

	if (!AT_DiskIsOpen(drive))
		return false;
	d = &disks[drive];
	if (lba + count > d->sectors)
		return false;
	fr = f_lseek(&d->file, (FSIZE_t)lba * 512u);
	if (fr != FR_OK)
		return false;
	fr = f_write(&d->file, src, (UINT)count * 512u, &bw);
	return fr == FR_OK && bw == (UINT)count * 512u;
}

bool AT_DiskFlush(uint8_t drive)
{
	if (!AT_DiskIsOpen(drive))
		return false;
	return f_sync(&disks[drive].file) == FR_OK;
}

/* Open the images found on the SD card (A:, B:, C:, then D:), keeping
 * those already open. Called by the POST screen and again at boot. */
void AT_DiskOpenImages(void)
{
	static const char *const a_paths[] =
	{
		"0:/DOS.IMG",
		"0:/FLOPPY.IMG",
		"0:/PCXT/DOS.IMG",
		"0:/PCXT/FLOPPY.IMG",
		NULL
	};
	static const char *const b_paths[] =
	{
		"0:/B.IMG",
		"0:/VC.IMG",
		"0:/PCXT/B.IMG",
		"0:/PCXT/VC.IMG",
		NULL
	};
	static const char *const hd_paths[] =
	{
		"0:/HDD.IMG",
		"0:/HD.IMG",
		"0:/PCXT/HDD.IMG",
		"0:/PCXT/HD.IMG",
		NULL
	};
	const char *const *p;

	if (!AT_DiskIsOpen(0))
	{
		for (p = a_paths; *p; p++)
		{
			if (AT_DiskOpen(0, *p))
				break;
		}
	}

	if (!AT_DiskIsOpen(1))
	{
		for (p = b_paths; *p; p++)
		{
			if (AT_DiskOpen(1, *p))
				break;
		}
	}

	if (!AT_DiskIsOpen(AT_DISK_HDD))
	{
		for (p = hd_paths; *p; p++)
		{
			if (AT_DiskOpen(AT_DISK_HDD, *p))
				break;
		}
	}

	/* second hard disk (D:) only after the first: BIOS disks must be
	 * numbered 80h, 81h without a gap */
	if (AT_DiskIsOpen(AT_DISK_HDD) && !AT_DiskIsOpen(AT_DISK_HDD2))
	{
		static const char *const hd2_paths[] =
		{
			"0:/HDD2.IMG",
			"0:/D.IMG",
			"0:/PCXT/HDD2.IMG",
			"0:/PCXT/D.IMG",
			NULL
		};
		for (p = hd2_paths; *p; p++)
		{
			if (AT_DiskOpen(AT_DISK_HDD2, *p))
				break;
		}
	}

}

bool AT_BootFloppy(void)
{
	uint8_t sec[512];
	uint16_t i;
	uint8_t nfl;
	uint16_t eq;

	AT_DiskOpenImages();
	if (!AT_DiskIsOpen(0))
		return false;

	if (!AT_DiskReadLBA(0, 0, sec, 1))
		return false;
	if (sec[510] != 0x55 || sec[511] != 0xAA)
		printf("Boot sector signature bad\r\n");

	for (i = 0; i < 512; i++)
		cpu_write8(0x7C00u + i, sec[i]);

	cpu_set_seg_real(cpu286, 1, 0x0000);
	cpu286->ip = 0x7C00;
	cpu_set_seg_real(cpu286, 2, 0x0000);
	cpu286->sp = 0x7C00;
	cpu_set_seg_real(cpu286, 3, 0);
	cpu_set_seg_real(cpu286, 0, 0);
	cpu286->si = 0;
	cpu286->dx = 0x0000; /* boot drive A: */
	/* Mask IRQ0 until DOS/STI — avoids stack smash while SP is low in IO.SYS */
	at.pic_imr |= 0x01;
	cpu286->flags &= ~F_IF;
	/* BDA equipment floppy count (bits 6–7); HDD count at 0040:0075 */
	nfl = AT_FloppyCount();
	if (nfl == 0)
		nfl = 1;
	if (nfl > 4)
		nfl = 4;
	eq = cpu_read16(0x410u);
	eq = (uint16_t)((eq & (uint16_t)~0x00C1u) | 0x0001u |
		(uint16_t)((nfl - 1u) << 6));
	cpu_write16(0x410u, eq);
	cpu_write8(0x475u, AT_HdCount());
	printf("Boot -> 0000:7C00 (floppies=%u HDD=%u)\r\n",
		(unsigned)AT_FloppyCount(), (unsigned)AT_HdCount());
	return true;
}
