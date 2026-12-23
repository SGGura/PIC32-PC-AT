/*
 * LIM EMS 4.0 expanded memory (INT 67h) — see ems.h.
 *
 * Storage: logical EMS page n (16 KB) is PSRAM 0x500000 + n * 16 KB
 * (below that: 4 MB XMS for HIMEM / Win3 Standard).
 * The frame at D000 is decoded in i286.c (read8_slow / write8_slow) and
 * goes through the PSRAM cache like the rest of the PSRAM-backed RAM.
 *
 * Handles keep their pages in one array: handle i owns the slots right
 * after the slots of handles 0..i-1, so a lookup is one sum over at most
 * 32 handles and one array read.
 */
#include <string.h>
#include <stdio.h>
#include <xc.h>
#include "pc_at.h"
#include "ems.h"
#include "286/i286.h"
#include "PSRAM/aps6404l.h"

#define EMS_PAGE        0x4000u
/* XMS / HIMEM owns phys 1 MB .. 5 MB-1 (4 MB). EMS starts above that. */
#define EMS_PSRAM_BASE  0x500000u
#define EMS_MAX_PAGES   ((PSRAM_CHIP_BYTES - EMS_PSRAM_BASE) / EMS_PAGE)	/* 192 = 3 MB */
#define EMS_HANDLES     32u
#define EMS_PHYS        4u
#define NO_PAGE         0xFFFFu
#define MAP_SAVE_SIZE   (EMS_PHYS * 2u)		/* 4Eh / 5Bh context: 4 words */

/* UART log of every allocation / free / resize ("EMS: alloc ..."). Off:
 * Windows 3.0 allocates and frees all the time. Failed allocations are
 * always logged; the "EMS 4.0: ... page frame D000" line at boot stays. */
#define EMS_LOG         0

#define AH()  ((uint8_t)(cpu286->ax >> 8))
#define AL()  ((uint8_t)cpu286->ax)
#define BL()  ((uint8_t)cpu286->bx)
#define SET_AH(v)  (cpu286->ax = (uint16_t)((cpu286->ax & 0x00FFu) | ((uint16_t)(uint8_t)(v) << 8)))
#define SET_AL(v)  (cpu286->ax = (uint16_t)((cpu286->ax & 0xFF00u) | (uint8_t)(v)))
#define SET_BL(v)  (cpu286->bx = (uint16_t)((cpu286->bx & 0xFF00u) | (uint8_t)(v)))

/* LIM status codes */
#define E_OK            0x00u
#define E_INTERNAL      0x80u
#define E_HANDLE        0x83u
#define E_FUNCTION      0x84u
#define E_NO_HANDLES    0x85u
#define E_SAVE_PENDING  0x86u
#define E_TOTAL         0x87u
#define E_FREE          0x88u
#define E_ZERO          0x89u
#define E_LOGICAL       0x8Au
#define E_PHYSICAL      0x8Bu
#define E_ALREADY_SAVED 0x8Du
#define E_NOT_SAVED     0x8Eu
#define E_SUBFUNC       0x8Fu
#define E_OVERLAP_OK    0x92u
#define E_REGION        0x93u
#define E_OVERLAP_CE    0x94u
#define E_OFFSET        0x95u
#define E_LENGTH        0x96u
#define E_XCHG_OVERLAP  0x97u
#define E_MEMTYPE       0x98u
#define E_NAME_NF       0xA0u
#define E_NAME_DUP      0xA1u

typedef struct
{
	uint8_t  used;
	uint8_t  saved;				/* 47h map saved */
	uint16_t count;				/* logical pages */
	uint16_t save[EMS_PHYS];
	char     name[8];
} EmsHandle;

static uint8_t   ems_on;
static uint16_t  total_pages;
static uint8_t   page_used[(EMS_MAX_PAGES + 7u) / 8u];
static uint16_t  slot[EMS_MAX_PAGES];		/* EMS page numbers, grouped by handle */
static EmsHandle hnd[EMS_HANDLES];
static uint16_t  map_now[EMS_PHYS];			/* EMS page shown in each frame page */
static uint16_t  alt_seg, alt_off;			/* 5Bh: OS context save area */

/* ------------------------------------------------------------------ */

static uint16_t rd16g(uint16_t seg, uint16_t off)
{
	return cpu_read16(seg_phys(seg, off));
}

static void wr16g(uint16_t seg, uint16_t off, uint16_t v)
{
	cpu_write16(seg_phys(seg, off), v);
}

static uint16_t free_pages(void)
{
	uint16_t i, n = 0;
	for (i = 0; i < total_pages; i++)
		if (!(page_used[i >> 3] & (1u << (i & 7u))))
			n++;
	return n;
}

static uint16_t used_slots(void)
{
	uint16_t i, n = 0;
	for (i = 0; i < EMS_HANDLES; i++)
		if (hnd[i].used)
			n = (uint16_t)(n + hnd[i].count);
	return n;
}

static uint16_t first_slot(uint16_t h)
{
	uint16_t i, n = 0;
	for (i = 0; i < h; i++)
		if (hnd[i].used)
			n = (uint16_t)(n + hnd[i].count);
	return n;
}

static int handle_ok(uint16_t h)
{
	return h < EMS_HANDLES && hnd[h].used;
}

static void map_phys(unsigned phys, uint16_t page)
{
	map_now[phys] = page;
	APS6404L_FrameMap(phys, page == NO_PAGE ? APS6404L_UNMAPPED
		: EMS_PSRAM_BASE + (uint32_t)page * EMS_PAGE);
}

/* unmap frame pages that show one of the given EMS pages */
static void unmap_page(uint16_t page)
{
	unsigned p;
	for (p = 0; p < EMS_PHYS; p++)
		if (map_now[p] == page)
			map_phys(p, NO_PAGE);
}

/* give handle h n more pages at the end of its list */
static uint8_t grow(uint16_t h, uint16_t n)
{
	uint16_t at, tail, i, pg = 0;
	if (n == 0)
		return E_OK;
	if (n > total_pages)
		return E_TOTAL;
	if (n > free_pages())
		return E_FREE;
	at = (uint16_t)(first_slot(h) + hnd[h].count);
	tail = (uint16_t)(used_slots() - at);
	memmove(&slot[at + n], &slot[at], (size_t)tail * sizeof(slot[0]));
	for (i = 0; i < n; i++)
	{
		while (page_used[pg >> 3] & (1u << (pg & 7u)))
			pg++;
		page_used[pg >> 3] |= (uint8_t)(1u << (pg & 7u));
		slot[at + i] = pg;
	}
	hnd[h].count = (uint16_t)(hnd[h].count + n);
	return E_OK;
}

/* take the last n pages away from handle h */
static void shrink(uint16_t h, uint16_t n)
{
	uint16_t at, tail, i;
	if (n > hnd[h].count)
		n = hnd[h].count;
	if (n == 0)
		return;
	at = (uint16_t)(first_slot(h) + hnd[h].count - n);
	for (i = 0; i < n; i++)
	{
		uint16_t pg = slot[at + i];
		page_used[pg >> 3] &= (uint8_t)~(1u << (pg & 7u));
		unmap_page(pg);
	}
	tail = (uint16_t)(used_slots() - at - n);
	memmove(&slot[at], &slot[at + n], (size_t)tail * sizeof(slot[0]));
	hnd[h].count = (uint16_t)(hnd[h].count - n);
}

static uint8_t alloc_handle(uint16_t pages, uint16_t *out)
{
	uint16_t h;
	uint8_t st;
	if (pages > total_pages)
		return E_TOTAL;
	if (pages > free_pages())
		return E_FREE;
	for (h = 1; h < EMS_HANDLES; h++)
		if (!hnd[h].used)
			break;
	if (h >= EMS_HANDLES)
		return E_NO_HANDLES;
	memset(&hnd[h], 0, sizeof(hnd[h]));
	hnd[h].used = 1;
	st = grow(h, pages);
	if (st != E_OK)
	{
		hnd[h].used = 0;
		return st;
	}
	*out = h;
	return E_OK;
}

/* UART log: who takes EMS (allocation, free, resize вЂ” not every map) */
static void ems_log_alloc(uint16_t pages, uint16_t h, uint8_t st)
{
	if (st == E_OK)
	{
		if (EMS_LOG)
			printf("EMS: alloc %u pages (%u KB) -> handle %u, free %u of %u\r\n",
			(unsigned)pages, (unsigned)pages * 16u, (unsigned)h,
			(unsigned)free_pages(), (unsigned)total_pages);
	}
	else
		printf("EMS: alloc %u pages FAILED, error %02Xh\r\n",
			(unsigned)pages, (unsigned)st);
}

/* frame segment -> physical page, or -1 */
static int seg_to_phys(uint16_t seg)
{
	uint16_t d = (uint16_t)(seg - EMS_FRAME_SEG);
	if (d < 0x1000u && (d & 0x3FFu) == 0)
		return (int)(d >> 10);
	return -1;
}

/* map logical page lp of handle h (0xFFFF = unmap) into physical page */
static uint8_t map_one(uint16_t h, uint16_t lp, int phys)
{
	if (!handle_ok(h))
		return E_HANDLE;
	if (phys < 0 || phys >= (int)EMS_PHYS)
		return E_PHYSICAL;
	if (lp == NO_PAGE)
	{
		map_phys((unsigned)phys, NO_PAGE);
		return E_OK;
	}
	if (lp >= hnd[h].count)
		return E_LOGICAL;
	map_phys((unsigned)phys, slot[first_slot(h) + lp]);
	return E_OK;
}

static void put_map(uint16_t seg, uint16_t off)
{
	unsigned p;
	for (p = 0; p < EMS_PHYS; p++)
		wr16g(seg, (uint16_t)(off + p * 2u), map_now[p]);
}

static uint8_t get_map(uint16_t seg, uint16_t off)
{
	unsigned p;
	uint16_t pg[EMS_PHYS];
	for (p = 0; p < EMS_PHYS; p++)
	{
		pg[p] = rd16g(seg, (uint16_t)(off + p * 2u));
		if (pg[p] != NO_PAGE && pg[p] >= total_pages)
			return E_INTERNAL;		/* not a context we wrote */
	}
	for (p = 0; p < EMS_PHYS; p++)
		map_phys(p, pg[p]);
	return E_OK;
}

/* ---- 57h: move / exchange memory region -------------------------- */

typedef struct
{
	uint8_t  ems;		/* 0 = conventional, 1 = expanded */
	uint16_t handle;
	uint16_t off;
	uint16_t segpage;
} Region;

static void read_region(uint16_t seg, uint16_t off, Region *r)
{
	r->ems = cpu_read8(seg_phys(seg, off));
	r->handle = rd16g(seg, (uint16_t)(off + 1u));
	r->off = rd16g(seg, (uint16_t)(off + 3u));
	r->segpage = rd16g(seg, (uint16_t)(off + 5u));
}

/* linear address of byte pos: conventional (20-bit) or PSRAM */
static uint32_t region_addr(const Region *r, uint32_t pos)
{
	if (!r->ems)
		return (((uint32_t)r->segpage << 4) + r->off + pos) & 0xFFFFFu;
	{
		uint32_t o = (uint32_t)r->off + pos;
		uint16_t lp = (uint16_t)(r->segpage + (o >> 14));
		uint16_t pg = slot[first_slot(r->handle) + lp];
		return EMS_PSRAM_BASE + (uint32_t)pg * EMS_PAGE + (o & (EMS_PAGE - 1u));
	}
}

/* bytes from pos to the end of the current 16 KB page (EMS side) */
static uint32_t region_run(const Region *r, uint32_t pos)
{
	if (!r->ems)
		return 0xFFFFFFFFu;
	return EMS_PAGE - (((uint32_t)r->off + pos) & (EMS_PAGE - 1u));
}

static uint8_t region_check(const Region *r, uint32_t len)
{
	if (r->ems > 1u)
		return E_MEMTYPE;
	if (!r->ems)
		return (((uint32_t)r->segpage << 4) + r->off + len > 0x100000u) ? E_REGION : E_OK;
	if (!handle_ok(r->handle))
		return E_HANDLE;
	if (r->off >= EMS_PAGE)
		return E_OFFSET;
	if (len && (uint32_t)r->segpage + (((uint32_t)r->off + len - 1u) >> 14) >= hnd[r->handle].count)
		return E_LOGICAL;
	return E_OK;
}

static void chunk_read(const Region *r, uint32_t pos, uint8_t *buf, uint32_t n)
{
	uint32_t a = region_addr(r, pos);
	if (r->ems)
		APS6404L_RawRead(a, buf, n);
	else
	{
		uint32_t i;
		for (i = 0; i < n; i++)
			buf[i] = cpu_read8((a + i) & 0xFFFFFu);
	}
}

static void chunk_write(const Region *r, uint32_t pos, const uint8_t *buf, uint32_t n)
{
	uint32_t a = region_addr(r, pos);
	if (r->ems)
		APS6404L_RawWrite(a, buf, n);
	else
	{
		uint32_t i;
		for (i = 0; i < n; i++)
			cpu_write8((a + i) & 0xFFFFFu, buf[i]);
	}
}

static uint8_t move_region(int exchange)
{
	static uint8_t b1[256], b2[256];
	uint16_t seg = cpu286->ds, off = cpu286->si;
	uint32_t len = (uint32_t)rd16g(seg, off) | ((uint32_t)rd16g(seg, (uint16_t)(off + 2u)) << 16);
	Region src, dst;
	uint32_t s_lo, d_lo, pos;
	int overlap = 0, backward = 0;
	uint8_t st;

	read_region(seg, (uint16_t)(off + 4u), &src);
	read_region(seg, (uint16_t)(off + 0x0Bu), &dst);
	if (len > 0x100000u)
		return E_LENGTH;
	if ((st = region_check(&src, len)) != E_OK)
		return st;
	if ((st = region_check(&dst, len)) != E_OK)
		return st;
	if (len == 0)
		return E_OK;

	/* overlap only within the same memory (same handle for EMS) */
	if (src.ems == dst.ems && (!src.ems || src.handle == dst.handle))
	{
		if (src.ems)
		{
			s_lo = (uint32_t)src.segpage * EMS_PAGE + src.off;
			d_lo = (uint32_t)dst.segpage * EMS_PAGE + dst.off;
		}
		else
		{
			s_lo = ((uint32_t)src.segpage << 4) + src.off;
			d_lo = ((uint32_t)dst.segpage << 4) + dst.off;
		}
		if (s_lo < d_lo + len && d_lo < s_lo + len)
		{
			if (exchange)
				return E_XCHG_OVERLAP;
			overlap = 1;
			backward = d_lo > s_lo;
		}
	}

	APS6404L_FrameSync();
	pos = backward ? len : 0;
	while (backward ? pos > 0 : pos < len)
	{
		uint32_t n, a;
		if (backward)
		{
			/* last chunk before pos, not crossing a 16 KB page on either side */
			n = pos > sizeof(b1) ? sizeof(b1) : pos;
			a = pos - n;
			if (src.ems && ((src.off + pos - 1u) >> 14) != ((src.off + a) >> 14))
				a = ((src.off + pos - 1u) & ~(EMS_PAGE - 1u)) - src.off;
			if (dst.ems && ((dst.off + pos - 1u) >> 14) != ((dst.off + a) >> 14))
			{
				uint32_t a2 = ((dst.off + pos - 1u) & ~(EMS_PAGE - 1u)) - dst.off;
				if (a2 > a)
					a = a2;
			}
			n = pos - a;
			chunk_read(&src, a, b1, n);
			chunk_write(&dst, a, b1, n);
			pos = a;
		}
		else
		{
			n = len - pos;
			if (n > sizeof(b1))
				n = sizeof(b1);
			if (n > region_run(&src, pos))
				n = region_run(&src, pos);
			if (n > region_run(&dst, pos))
				n = region_run(&dst, pos);
			chunk_read(&src, pos, b1, n);
			if (exchange)
			{
				chunk_read(&dst, pos, b2, n);
				chunk_write(&src, pos, b2, n);
			}
			chunk_write(&dst, pos, b1, n);
			pos += n;
		}
		APS6404L_FrameSync();	/* conventional side may be the frame itself */
	}
	return overlap ? E_OVERLAP_OK : E_OK;
}

/* ------------------------------------------------------------------ */

void EMS_Reset(void)
{
	unsigned p;
	ems_on = 0;
	total_pages = APS6404L_Ok() ? (uint16_t)EMS_MAX_PAGES : 0u;
	memset(page_used, 0, sizeof(page_used));
	memset(hnd, 0, sizeof(hnd));
	hnd[0].used = 1;				/* handle 0: operating system, 0 pages */
	alt_seg = alt_off = 0;
	for (p = 0; p < EMS_PHYS; p++)
		map_phys(p, NO_PAGE);
}

static uint8_t ems_dispatch(void)
{
	uint16_t h = cpu286->dx;
	uint16_t i;

	switch (AH())
	{
		case 0x40:		/* status */
			return E_OK;

		case 0x41:		/* page frame segment */
			cpu286->bx = EMS_FRAME_SEG;
			return E_OK;

		case 0x42:		/* unallocated / total pages */
			cpu286->bx = free_pages();
			cpu286->dx = total_pages;
			return E_OK;

		case 0x43:		/* allocate pages */
		{
			uint16_t nh;
			uint8_t st;
			if (cpu286->bx == 0)
				return E_ZERO;
			st = alloc_handle(cpu286->bx, &nh);
			if (st == E_OK)
				cpu286->dx = nh;
			ems_log_alloc(cpu286->bx, nh, st);
			return st;
		}

		case 0x44:		/* map / unmap one page */
			return map_one(h, cpu286->bx, AL());

		case 0x45:		/* deallocate */
			if (!handle_ok(h))
				return E_HANDLE;
			if (hnd[h].saved)
				return E_SAVE_PENDING;
			if (EMS_LOG)
				printf("EMS: free handle %u (%u pages), free %u of %u\r\n",
				(unsigned)h, (unsigned)hnd[h].count,
				(unsigned)(free_pages() + hnd[h].count), (unsigned)total_pages);
			shrink(h, hnd[h].count);
			memset(hnd[h].name, 0, sizeof(hnd[h].name));
			if (h != 0)
				hnd[h].used = 0;
			return E_OK;

		case 0x46:		/* version */
			SET_AL(0x40);
			return E_OK;

		case 0x47:		/* save page map */
			if (!handle_ok(h))
				return E_HANDLE;
			if (hnd[h].saved)
				return E_ALREADY_SAVED;
			memcpy(hnd[h].save, map_now, sizeof(map_now));
			hnd[h].saved = 1;
			return E_OK;

		case 0x48:		/* restore page map */
		{
			unsigned p;
			if (!handle_ok(h))
				return E_HANDLE;
			if (!hnd[h].saved)
				return E_NOT_SAVED;
			for (p = 0; p < EMS_PHYS; p++)
				map_phys(p, hnd[h].save[p]);
			hnd[h].saved = 0;
			return E_OK;
		}

		case 0x4B:		/* handle count */
		{
			uint16_t n = 0;
			for (i = 0; i < EMS_HANDLES; i++)
				if (hnd[i].used)
					n++;
			cpu286->bx = n;
			return E_OK;
		}

		case 0x4C:		/* pages of a handle */
			if (!handle_ok(h))
				return E_HANDLE;
			cpu286->bx = hnd[h].count;
			return E_OK;

		case 0x4D:		/* pages of all handles -> ES:DI */
		{
			uint16_t n = 0, di = cpu286->di;
			for (i = 0; i < EMS_HANDLES; i++)
				if (hnd[i].used)
				{
					wr16g(cpu286->es, di, i);
					wr16g(cpu286->es, (uint16_t)(di + 2u), hnd[i].count);
					di = (uint16_t)(di + 4u);
					n++;
				}
			cpu286->bx = n;
			return E_OK;
		}

		case 0x4E:		/* get / set page map */
			switch (AL())
			{
				case 0: put_map(cpu286->es, cpu286->di); return E_OK;
				case 1: return get_map(cpu286->ds, cpu286->si);
				case 2:
					put_map(cpu286->es, cpu286->di);
					return get_map(cpu286->ds, cpu286->si);
				case 3: SET_AL(MAP_SAVE_SIZE); return E_OK;
				default: return E_SUBFUNC;
			}

		case 0x4F:		/* partial page map */
			switch (AL())
			{
				case 0:		/* DS:SI = count, segments -> ES:DI */
				{
					uint16_t n = rd16g(cpu286->ds, cpu286->si);
					uint16_t di = cpu286->di;
					if (n > EMS_PHYS)
						return E_PHYSICAL;
					wr16g(cpu286->es, di, n);
					di = (uint16_t)(di + 2u);
					for (i = 0; i < n; i++)
					{
						uint16_t sg = rd16g(cpu286->ds, (uint16_t)(cpu286->si + 2u + i * 2u));
						int p = seg_to_phys(sg);
						if (p < 0)
							return E_PHYSICAL;
						wr16g(cpu286->es, di, sg);
						wr16g(cpu286->es, (uint16_t)(di + 2u), map_now[p]);
						di = (uint16_t)(di + 4u);
					}
					return E_OK;
				}
				case 1:		/* restore from DS:SI */
				{
					uint16_t n = rd16g(cpu286->ds, cpu286->si);
					if (n > EMS_PHYS)
						return E_PHYSICAL;
					for (i = 0; i < n; i++)
					{
						uint16_t so = (uint16_t)(cpu286->si + 2u + i * 4u);
						int p = seg_to_phys(rd16g(cpu286->ds, so));
						uint16_t pg = rd16g(cpu286->ds, (uint16_t)(so + 2u));
						if (p < 0)
							return E_PHYSICAL;
						if (pg != NO_PAGE && pg >= total_pages)
							return E_INTERNAL;
						map_phys((unsigned)p, pg);
					}
					return E_OK;
				}
				case 2:
					if (cpu286->bx > EMS_PHYS)
						return E_PHYSICAL;
					SET_AL(2u + cpu286->bx * 4u);
					return E_OK;
				default:
					return E_SUBFUNC;
			}

		case 0x50:		/* map multiple pages */
		{
			uint16_t n = cpu286->cx;
			if (AL() > 1)
				return E_SUBFUNC;
			for (i = 0; i < n; i++)
			{
				uint16_t so = (uint16_t)(cpu286->si + i * 4u);
				uint16_t lp = rd16g(cpu286->ds, so);
				uint16_t pp = rd16g(cpu286->ds, (uint16_t)(so + 2u));
				int p = AL() ? seg_to_phys(pp) : (pp < EMS_PHYS ? (int)pp : -1);
				uint8_t st = map_one(h, lp, p);
				if (st != E_OK)
					return st;
			}
			return E_OK;
		}

		case 0x51:		/* reallocate */
		{
			uint16_t want = cpu286->bx;
			uint8_t st = E_OK;
			if (!handle_ok(h))
				return E_HANDLE;
			if (want > hnd[h].count)
				st = grow(h, (uint16_t)(want - hnd[h].count));
			else
				shrink(h, (uint16_t)(hnd[h].count - want));
			cpu286->bx = hnd[h].count;
			if (EMS_LOG || st)
				printf("EMS: resize handle %u to %u pages -> %u%s, free %u\r\n",
				(unsigned)h, (unsigned)want, (unsigned)hnd[h].count,
				st ? " (FAIL)" : "", (unsigned)free_pages());
			return st;
		}

		case 0x52:		/* handle attribute: only volatile */
			if (!handle_ok(h))
				return E_HANDLE;
			if (AL() == 0 || AL() == 2)
			{
				SET_AL(0);
				return E_OK;
			}
			if (AL() == 1)
				return BL() ? 0x91u : E_OK;
			return E_SUBFUNC;

		case 0x53:		/* handle name */
			if (!handle_ok(h))
				return E_HANDLE;
			if (AL() == 0)
			{
				for (i = 0; i < 8u; i++)
					cpu_write8(seg_phys(cpu286->es, (uint16_t)(cpu286->di + i)), (uint8_t)hnd[h].name[i]);
				return E_OK;
			}
			if (AL() == 1)
			{
				char nm[8];
				uint16_t k;
				int blank = 1;
				for (i = 0; i < 8u; i++)
				{
					nm[i] = (char)cpu_read8(seg_phys(cpu286->ds, (uint16_t)(cpu286->si + i)));
					if (nm[i])
						blank = 0;
				}
				if (!blank)
					for (k = 0; k < EMS_HANDLES; k++)
						if (k != h && hnd[k].used && memcmp(hnd[k].name, nm, 8) == 0)
							return E_NAME_DUP;
				memcpy(hnd[h].name, nm, 8);
				return E_OK;
			}
			return E_SUBFUNC;

		case 0x54:		/* handle directory */
			if (AL() == 0)
			{
				uint16_t n = 0, di = cpu286->di, k;
				for (i = 0; i < EMS_HANDLES; i++)
					if (hnd[i].used)
					{
						wr16g(cpu286->es, di, i);
						for (k = 0; k < 8u; k++)
							cpu_write8(seg_phys(cpu286->es, (uint16_t)(di + 2u + k)), (uint8_t)hnd[i].name[k]);
						di = (uint16_t)(di + 10u);
						n++;
					}
				SET_AL(n);
				return E_OK;
			}
			if (AL() == 1)
			{
				char nm[8];
				for (i = 0; i < 8u; i++)
					nm[i] = (char)cpu_read8(seg_phys(cpu286->ds, (uint16_t)(cpu286->si + i)));
				for (i = 0; i < EMS_HANDLES; i++)
					if (hnd[i].used && memcmp(hnd[i].name, nm, 8) == 0)
					{
						cpu286->dx = i;
						return E_OK;
					}
				return E_NAME_NF;
			}
			if (AL() == 2)
			{
				cpu286->bx = EMS_HANDLES;
				return E_OK;
			}
			return E_SUBFUNC;

		case 0x57:		/* move / exchange memory region */
			if (AL() > 1)
				return E_SUBFUNC;
			return move_region(AL() == 1);

		case 0x58:		/* mappable physical address array */
			if (AL() == 0)
			{
				uint16_t di = cpu286->di;
				for (i = 0; i < EMS_PHYS; i++)
				{
					wr16g(cpu286->es, di, (uint16_t)(EMS_FRAME_SEG + i * 0x400u));
					wr16g(cpu286->es, (uint16_t)(di + 2u), i);
					di = (uint16_t)(di + 4u);
				}
			}
			else if (AL() != 1)
				return E_SUBFUNC;
			cpu286->cx = EMS_PHYS;
			return E_OK;

		case 0x59:		/* hardware information */
			if (AL() == 0)
			{
				uint16_t di = cpu286->di;
				wr16g(cpu286->es, di, EMS_PAGE / 16u);		/* raw page, paragraphs */
				wr16g(cpu286->es, (uint16_t)(di + 2u), 0);		/* alternate register sets */
				wr16g(cpu286->es, (uint16_t)(di + 4u), MAP_SAVE_SIZE);
				wr16g(cpu286->es, (uint16_t)(di + 6u), 0);		/* DMA register sets */
				wr16g(cpu286->es, (uint16_t)(di + 8u), 0);		/* DMA channel operation */
				return E_OK;
			}
			if (AL() == 1)
			{
				cpu286->bx = free_pages();
				cpu286->dx = total_pages;
				return E_OK;
			}
			return E_SUBFUNC;

		case 0x5A:		/* allocate standard / raw pages (0 allowed) */
		{
			uint16_t nh;
			uint8_t st;
			if (AL() > 1)
				return E_SUBFUNC;
			st = alloc_handle(cpu286->bx, &nh);
			if (st == E_OK)
				cpu286->dx = nh;
			ems_log_alloc(cpu286->bx, nh, st);
			return st;
		}

		case 0x5B:		/* alternate map register set: emulated through a save area */
			switch (AL())
			{
				case 0:
					SET_BL(0);
					cpu286->es = alt_seg;
					cpu286->di = alt_off;
					if (alt_seg || alt_off)
						put_map(alt_seg, alt_off);
					return E_OK;
				case 1:
					if (BL() != 0)
						return 0x9Cu;
					alt_seg = cpu286->es;
					alt_off = cpu286->di;
					if (alt_seg || alt_off)
						return get_map(alt_seg, alt_off);
					return E_OK;
				case 2:
					cpu286->dx = MAP_SAVE_SIZE;
					return E_OK;
				case 3: case 5:
					SET_BL(0);			/* no hardware sets */
					return E_OK;
				case 4: case 6: case 7: case 8:
					return E_OK;
				default:
					return E_SUBFUNC;
			}

		case 0x5C:		/* prepare for warm boot */
			return E_OK;

		case 0x5D:		/* OS/E functions: always allowed */
			if (AL() > 2)
				return E_SUBFUNC;
			cpu286->bx = 0;
			cpu286->cx = 0;
			return E_OK;

		default:
			return E_FUNCTION;
	}
}

/* Debug: trace the first INT 67h calls to the UART. Line: AX BX DX in ->
 * AX BX DX out, caller CS:IP and the INT 67h vector with the 8 bytes at
 * <vector seg>:000A. Found the lost-AL bug (Windows 3.0 saw version 0.3);
 * set to 1 to debug other EMS clients. */
#define EMS_TRACE      0
#define EMS_TRACE_MAX  64u

#if EMS_TRACE
static uint16_t trace_n;
static void EMS_Int67_body(void);

static void ems_trace(uint16_t ax, uint16_t bx, uint16_t dx)
{
	uint16_t vo = cpu_read16(0x67u * 4u), vs = cpu_read16(0x67u * 4u + 2u);
	char nm[9];
	unsigned i;
	if (trace_n >= EMS_TRACE_MAX)
		return;
	trace_n++;
	for (i = 0; i < 8u; i++)
	{
		uint8_t ch = cpu_read8(seg_phys(vs, (uint16_t)(0x0Au + i)));
		nm[i] = (ch >= 0x20u && ch < 0x7Fu) ? (char)ch : '.';
	}
	nm[8] = 0;
	/* caller's CS:IP is on the guest stack (INT pushed IP, CS, FLAGS) */
	printf("I67 #%u AX=%04X BX=%04X DX=%04X -> AX=%04X BX=%04X DX=%04X"
		" from %04X:%04X vec %04X:%04X [%s] on=%u\r\n",
		(unsigned)trace_n, (unsigned)ax, (unsigned)bx, (unsigned)dx,
		(unsigned)cpu286->ax, (unsigned)cpu286->bx, (unsigned)cpu286->dx,
		(unsigned)cpu_read16(seg_phys(cpu286->ss, (uint16_t)(cpu286->sp + 2u))),
		(unsigned)cpu_read16(seg_phys(cpu286->ss, cpu286->sp)),
		(unsigned)vs, (unsigned)vo, nm, (unsigned)ems_on);
}
#endif

void EMS_Int67(void)
{
#if EMS_TRACE
	uint16_t t_ax = cpu286->ax, t_bx = cpu286->bx, t_dx = cpu286->dx;
	EMS_Int67_body();
	ems_trace(t_ax, t_bx, t_dx);
}

static void EMS_Int67_body(void)
{
#endif
	if (cpu286->ax == EMS_ENABLE_AX)
	{
		if (!ems_on)
		{
			ems_on = 1;
			printf("EMS 4.0: %u KB in PSRAM, page frame %04X\r\n",
				(unsigned)total_pages * 16u, (unsigned)EMS_FRAME_SEG);
		}
		cpu286->ax = 0x5AA5u;
		return;
	}
	if (!ems_on)
		return;		/* no EMS.SYS: behave like the bare IRET stub */
	{
		/* call first, then merge AH: SET_AH(ems_dispatch()) read the old
		 * AX before the call and threw away every AL result (46h version,
		 * 4E03h, 4F02h, 52h, 54h) - Windows 3.0 saw EMS "version 0.3" */
		uint8_t st = ems_dispatch();
		SET_AH(st);
	}
}
