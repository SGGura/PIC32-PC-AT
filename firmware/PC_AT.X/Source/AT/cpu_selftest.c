#include <stdio.h>
#include <string.h>
#include "cpu_selftest.h"
/* i286.h provided by including TU when compiled via #include */

#define CODE_OFF  0x0500u
#define DATA_OFF  0x0600u
#define MAX_STEPS 256

static void load_code(const uint8_t *code, unsigned n)
{
	unsigned i;
	for (i = 0; i < n; i++)
		cpu_write8(CODE_OFF + i, code[i]);
}

static void run_until_hlt(void)
{
	int steps = 0;
	cpu_set_seg_real(cpu286, 1, 0);
	cpu286->ip = (uint16_t)CODE_OFF;
	cpu_set_seg_real(cpu286, 2, 0);
	cpu286->sp = 0x7C00;
	cpu_set_seg_real(cpu286, 3, 0);
	cpu_set_seg_real(cpu286, 0, 0);
	cpu286->flags = FLAGS_NORM_RM(F_IF);
	cpu286->hlt = 0;
	cpu286->msw = 0;	/* real mode for unit tests */
	while (!cpu286->hlt && steps < MAX_STEPS)
	{
		(void)Emulate_286();
		steps++;
	}
}

/* C7: mov word [imm16], imm16 — EA before immediate (boot loadseg). */
static int test_c7_mem_imm(void)
{
	static const uint8_t code[] =
	{
		0xC7, 0x06, 0x00, 0x06, 0x70, 0x00, /* mov word [0x0600], 0x0070 */
		0xA1, 0x00, 0x06,                   /* mov ax, [0x0600] */
		0xF4                                /* hlt */
	};
	cpu_write16(DATA_OFF, 0xB800); /* poison like DOS boot padding */
	load_code(code, sizeof(code));
	cpu286->ax = 0;
	run_until_hlt();
	if (cpu_read16(DATA_OFF) != 0x0070 || cpu286->ax != 0x0070)
	{
		printf("FAIL C7 mem-imm got mem=%04X ax=%04X\r\n",
			cpu_read16(DATA_OFF), cpu286->ax);
		return 1;
	}
	return 0;
}

/* 83 /0: add r/m16, imm8 with memory EA + disp. */
static int test_83_mem_imm(void)
{
	static const uint8_t code[] =
	{
		0xC7, 0x06, 0x00, 0x06, 0x10, 0x00, /* mov word [0x0600], 16 */
		0x83, 0x06, 0x00, 0x06, 0x0F,       /* add word [0x0600], 15 */
		0xA1, 0x00, 0x06,
		0xF4
	};
	load_code(code, sizeof(code));
	cpu286->ax = 0;
	run_until_hlt();
	if (cpu_read16(DATA_OFF) != 31 || cpu286->ax != 31)
	{
		printf("FAIL 83 mem-imm got mem=%04X ax=%04X\r\n",
			cpu_read16(DATA_OFF), cpu286->ax);
		return 1;
	}
	return 0;
}

/* 8E: mov es, ax */
static int test_mov_es_ax(void)
{
	static const uint8_t code[] =
	{
		0xB8, 0x70, 0x00, /* mov ax, 0x0070 */
		0x8E, 0xC0,       /* mov es, ax */
		0xF4
	};
	load_code(code, sizeof(code));
	cpu286->es = 0xB800;
	run_until_hlt();
	if (cpu286->es != 0x0070 || cpu286->ax != 0x0070)
	{
		printf("FAIL MOV ES,AX es=%04X ax=%04X\r\n",
			cpu286->es, cpu286->ax);
		return 1;
	}
	return 0;
}

/* STD + REP MOVSW: backward word copy (DOSBIOS init). */
static int test_std_rep_movsw(void)
{
	static const uint8_t code[] =
	{
		0xFD,             /* std */
		0xB9, 0x04, 0x00, /* mov cx, 4 */
		0xF3, 0xA5,       /* rep movsw */
		0xFC,             /* cld */
		0xF4
	};
	unsigned i;
	/* src 0x0610..: 10 20 30 40 50 60 70 80 */
	for (i = 0; i < 8; i++)
		cpu_write8(0x0610u + i, (uint8_t)((i + 1) * 0x10));
	for (i = 0; i < 8; i++)
		cpu_write8(0x0620u + i, 0xFF);
	load_code(code, sizeof(code));
	cpu286->ds = 0;
	cpu286->es = 0;
	cpu286->si = 0x0616; /* last word of src */
	cpu286->di = 0x0626;
	cpu286->cx = 0;
	run_until_hlt();
	for (i = 0; i < 8; i++)
	{
		if (cpu_read8(0x0620u + i) != cpu_read8(0x0610u + i))
		{
			printf("FAIL STD REP MOVSW dst[%u]=%02X\r\n",
				i, cpu_read8(0x0620u + i));
			return 1;
		}
	}
	if (cpu286->cx != 0)
	{
		printf("FAIL STD REP MOVSW cx=%04X\r\n", cpu286->cx);
		return 1;
	}
	return 0;
}

/* CALL near / RET:
 * 0500 E8 04 00   call 0507
 * 0503 B8 22 22   mov ax,0x2222
 * 0506 F4         hlt
 * 0507 B8 33 33   mov ax,0x3333
 * 050A C3         ret
 */
static int test_call_ret(void)
{
	static const uint8_t code[] =
	{
		0xE8, 0x04, 0x00,
		0xB8, 0x22, 0x22,
		0xF4,
		0xB8, 0x33, 0x33,
		0xC3
	};
	load_code(code, sizeof(code));
	cpu286->ax = 0;
	run_until_hlt();
	if (cpu286->ax != 0x2222)
	{
		printf("FAIL CALL/RET ax=%04X\r\n", cpu286->ax);
		return 1;
	}
	return 0;
}

/* LES DI, [0x0600] — dword pointer load (DOS device packets). */
static int test_les(void)
{
	static const uint8_t code[] =
	{
		0xC4, 0x3E, 0x00, 0x06, /* les di, [0x0600] */
		0xF4
	};
	cpu_write16(DATA_OFF, 0x1234);
	cpu_write16(DATA_OFF + 2, 0x0070);
	load_code(code, sizeof(code));
	cpu286->di = 0;
	cpu286->es = 0;
	run_until_hlt();
	if (cpu286->di != 0x1234 || cpu286->es != 0x0070)
	{
		printf("FAIL LES di=%04X es=%04X\r\n",
			cpu286->di, cpu286->es);
		return 1;
	}
	return 0;
}

/* LDS SI, [0x0600] */
static int test_lds(void)
{
	static const uint8_t code[] =
	{
		0xC5, 0x36, 0x00, 0x06, /* lds si, [0x0600] */
		0xF4
	};
	cpu_write16(DATA_OFF, 0xABCD);
	cpu_write16(DATA_OFF + 2, 0x0200);
	load_code(code, sizeof(code));
	cpu286->si = 0;
	cpu286->ds = 0;
	run_until_hlt();
	if (cpu286->si != 0xABCD || cpu286->ds != 0x0200)
	{
		printf("FAIL LDS si=%04X ds=%04X\r\n",
			cpu286->si, cpu286->ds);
		return 1;
	}
	return 0;
}

/* TEST AL,imm8 (A8) — must consume imm or CPU desyncs. */
static int test_test_al_imm(void)
{
	static const uint8_t code[] =
	{
		0xB0, 0x0F,       /* mov al, 0x0F */
		0xA8, 0x08,       /* test al, 0x08  → ZF=0 */
		0x74, 0x03,       /* jz fail */
		0xB0, 0x5A,       /* mov al, 0x5A */
		0xF4,             /* hlt */
		0xB0, 0x00,       /* fail: mov al, 0 */
		0xF4
	};
	load_code(code, sizeof(code));
	run_until_hlt();
	if ((uint8_t)cpu286->ax != 0x5A)
	{
		printf("FAIL TEST AL,imm al=%02X flags=%04X\r\n",
			(unsigned)(uint8_t)cpu286->ax, (unsigned)cpu286->flags);
		return 1;
	}
	return 0;
}

/* XLAT: AL = [DS:BX+AL] */
static int test_xlat(void)
{
	static const uint8_t code[] =
	{
		0xB3, 0x00,       /* mov bl, 0 */
		0xB7, 0x06,       /* mov bh, 0x06 → BX=0x0600 */
		0xB0, 0x04,       /* mov al, 4 */
		0xD7,             /* xlat */
		0xF4
	};
	cpu_write8(DATA_OFF + 4, 0xC3);
	load_code(code, sizeof(code));
	cpu286->ds = 0;
	run_until_hlt();
	if ((uint8_t)cpu286->ax != 0xC3)
	{
		printf("FAIL XLAT al=%02X\r\n", (unsigned)(uint8_t)cpu286->ax);
		return 1;
	}
	return 0;
}

/* REP STOSB with CX=0 must not store anything (DOS name packer). */
static int test_rep_stosb_cx0(void)
{
	static const uint8_t code[] =
	{
		0x33, 0xC9,       /* xor cx, cx */
		0xB0, 0x20,       /* mov al, 0x20 */
		0xF3, 0xAA,       /* rep stosb */
		0xF4
	};
	load_code(code, sizeof(code));
	cpu_write8(DATA_OFF, 0x5A);
	cpu286->es = 0;
	cpu286->di = DATA_OFF;
	run_until_hlt();
	if (cpu_read8(DATA_OFF) != 0x5A || cpu286->cx != 0 || cpu286->di != DATA_OFF)
	{
		printf("FAIL REP STOSB CX=0 mem=%02X cx=%04X di=%04X\r\n",
			(unsigned)cpu_read8(DATA_OFF), (unsigned)cpu286->cx,
			(unsigned)cpu286->di);
		return 1;
	}
	return 0;
}

/* 286 real mode: FLAGS bits 12..15 always read as 0 (unlike 8086). */
static int test_flags_286(void)
{
	static const uint8_t code[] =
	{
		0x9C,             /* pushf */
		0x58,             /* pop ax */
		0x0D, 0x00, 0xF0, /* or ax, 0F000h */
		0x50,             /* push ax */
		0x9D,             /* popf */
		0x9C,             /* pushf */
		0x58,             /* pop ax */
		0x25, 0x00, 0xF0, /* and ax, 0F000h */
		0x3D, 0x00, 0x00, /* cmp ax, 0 — must stay clear on 286 */
		0x75, 0x03,       /* jne fail */
		0xB0, 0x5A,       /* mov al, 5Ah */
		0xF4,
		0xB0, 0x00,       /* fail: mov al, 0 */
		0xF4
	};
	load_code(code, sizeof(code));
	run_until_hlt();
	if ((uint8_t)cpu286->ax != 0x5A)
	{
		printf("FAIL FLAGS 12..15 (not 286 RM) ax=%04X\r\n",
			(unsigned)cpu286->ax);
		return 1;
	}
	return 0;
}

/* 286 PUSH SP stores the original SP (8086 stored SP-2). */
static int test_push_sp(void)
{
	static const uint8_t code[] =
	{
		0x8B, 0xDC,       /* mov bx, sp */
		0x54,             /* push sp */
		0x58,             /* pop ax */
		0x3B, 0xC3,       /* cmp ax, bx */
		0x75, 0x03,       /* jne fail */
		0xB0, 0x5A,       /* mov al, 5Ah */
		0xF4,
		0xB0, 0x00,       /* fail: mov al, 0 */
		0xF4
	};
	load_code(code, sizeof(code));
	run_until_hlt();
	if ((uint8_t)cpu286->ax != 0x5A)
	{
		printf("FAIL PUSH SP (286) ax=%04X\r\n", (unsigned)cpu286->ax);
		return 1;
	}
	return 0;
}

/* IN AX,imm8 / OUT imm8,AX take a BYTE port operand (was fetch16 → desync). */
static int test_in_out_ax_imm8(void)
{
	static const uint8_t code[] =
	{
		0xE5, 0x61,       /* in ax, 61h */
		0xE7, 0x80,       /* out 80h, ax (unused port) */
		0xB0, 0x5A,       /* mov al, 5Ah */
		0xF4
	};
	load_code(code, sizeof(code));
	run_until_hlt();
	if ((uint8_t)cpu286->ax != 0x5A || cpu286->ip != (uint16_t)(CODE_OFF + sizeof(code)))
	{
		printf("FAIL IN/OUT AX,imm8 ax=%04X ip=%04X\r\n",
			(unsigned)cpu286->ax, (unsigned)cpu286->ip);
		return 1;
	}
	return 0;
}

int AT_CpuSelfTest(void)
{
	int fail = 0;

	if (!cpu286)
		return -1;

	printf("286 self-test...\r\n");
	fail += test_c7_mem_imm();
	fail += test_83_mem_imm();
	fail += test_mov_es_ax();
	fail += test_std_rep_movsw();
	fail += test_call_ret();
	fail += test_les();
	fail += test_lds();
	fail += test_test_al_imm();
	fail += test_xlat();
	fail += test_rep_stosb_cx0();
	fail += test_flags_286();
	fail += test_push_sp();
	fail += test_in_out_ax_imm8();

	if (fail == 0)
		printf("286 self-test: PASS\r\n");
	else
		printf("286 self-test: %d FAIL\r\n", fail);
	return fail;
}
