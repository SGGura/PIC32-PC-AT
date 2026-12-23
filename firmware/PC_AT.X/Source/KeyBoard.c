#include <p32xxxx.h>
#include <stdio.h>
#include <sys/attribs.h>
#include "Board.h"
#include "KeyBoard.h"
#include "AT/pc_at.h"
#include "AT/mouse.h"

/* PS/2 lines: CLK on RE9 (INT2, falling edge), DATA on RA5 */
#define TRIS_PS2_CLK    {TRISEbits.TRISE9 = 1; ANSELEbits.ANSE9 = 0;}
#define TRIS_PS2_DAT    {TRISAbits.TRISA5 = 1; ANSELAbits.ANSA5 = 0;}
#define PS2_DAT         PORTAbits.RA5

Kbd_PS2_ Kbd = {0};

/* Host -> device transfer (to switch a mouse on, identify the device).
 * Lines are driven open-drain style: LAT = 0 and TRIS 0 pulls low, TRIS 1
 * releases the line to the pull-up. */
#define PS2_CLK_LOW()     do { LATECLR = 1u << 9; TRISECLR = 1u << 9; } while (0)
#define PS2_CLK_RELEASE() do { TRISESET = 1u << 9; } while (0)
#define PS2_DAT_LOW()     do { LATACLR = 1u << 5; TRISACLR = 1u << 5; } while (0)
#define PS2_DAT_RELEASE() do { TRISASET = 1u << 5; } while (0)
#define PS2_CP0_US        (GetSystemClock() / 2000000u)	/* CP0 ticks per us */

static volatile unsigned char rx_bits, rx_shift;	/* receiver state (ISR) */
static volatile unsigned char tx_active, tx_bit, tx_byte, tx_par, tx_done, tx_ack;

static unsigned char PS2_Read_Byte(void);
static void Matrix_Init(void);
static void Matrix_Poll(void);
static void Matrix_Ps2Mod(unsigned char xt);

//********************************************************************
void Init_Keyboard(void)
{
	PMD5bits.USBMD = 1;		/* USB module not used: power it down */

	TRIS_PS2_CLK;
	TRIS_PS2_DAT;
	INT2Rbits.INT2R = 0b1101;	/* INT2 <- RE9 */

	Kbd.ps2_head = 0;
	Kbd.ps2_tail = 0;
	Kbd.ps2_up = 0;
	Kbd.ps2_ext = 0;

	INTCONbits.INT2EP = 0;		/* falling edge */
	IPC3bits.INT2IP = 4;
	IFS0bits.INT2IF = 0;
	IEC0bits.INT2IE = 1;

	Matrix_Init();		/* built-in Micro-80 keyboard */

	printf("Init keyboard & PS/2 ........OK\r\n");
}

//*************************************
// PS/2 receiver: start bit, 8 data bits (LSB first), parity, stop bit
//*************************************
void __ISR(_EXTERNAL_2_VECTOR, IPL4AUTO) PS2_Handler(void)
{
	unsigned char bit_cnt = rx_bits;
	unsigned char shift = rx_shift;
	unsigned char val = PS2_DAT;

	if (tx_active)
	{
		/* host -> device: the device clocks; on each falling edge put the
		 * next bit on DATA (it samples on the rising edge): 8 data bits,
		 * odd parity, stop (released), then it pulls DATA low as ACK */
		unsigned char b = ++tx_bit;
		if (b <= 8)
		{
			if ((tx_byte >> (b - 1)) & 1u)
			{
				PS2_DAT_RELEASE();
				tx_par ^= 1u;
			}
			else
				PS2_DAT_LOW();
		}
		else if (b == 9)
		{
			if (tx_par)
				PS2_DAT_LOW();		/* odd number of ones already: parity 0 */
			else
				PS2_DAT_RELEASE();
		}
		else if (b == 10)
			PS2_DAT_RELEASE();		/* stop bit */
		else
		{
			tx_ack = (unsigned char)(val == 0);
			tx_active = 0;
			tx_done = 1;
		}
		IFS0bits.INT2IF = 0;
		return;
	}

	if (bit_cnt == 0)
	{
		if (val == 0)
			bit_cnt++;			/* start bit */
	}
	else if (bit_cnt <= 8)
	{
		if (val)
			shift |= (unsigned char)(1u << (bit_cnt - 1));
		else
			shift &= (unsigned char)~(1u << (bit_cnt - 1));
		bit_cnt++;
	}
	else if (bit_cnt == 9)
	{
		bit_cnt++;				/* parity (not checked) */
	}
	else
	{
		if (val == 1)			/* stop bit */
		{
			unsigned char next = (unsigned char)((Kbd.ps2_head + 1) % PS2_BUF_SIZE);
			if (next != Kbd.ps2_tail)
			{
				Kbd.ps2_buffer[Kbd.ps2_head] = shift;
				Kbd.ps2_head = next;
			}
		}
		bit_cnt = 0;
		shift = 0;
	}
	rx_bits = bit_cnt;
	rx_shift = shift;
	IFS0bits.INT2IF = 0;
}

/* Send one byte to the device. Called from the main loop, rarely
 * (identify, mouse enable); waits at most ~20 ms. 1 = device ACKed. */
static int ps2_send(unsigned char b)
{
	unsigned int t0;
	IEC0bits.INT2IE = 0;
	PS2_CLK_LOW();						/* inhibit >= 100 us */
	t0 = _CP0_GET_COUNT();
	while (_CP0_GET_COUNT() - t0 < 120u * PS2_CP0_US);
	PS2_DAT_LOW();						/* request to send = start bit */
	rx_bits = 0;
	rx_shift = 0;
	tx_byte = b;
	tx_bit = 0;
	tx_par = 0;
	tx_ack = 0;
	tx_done = 0;
	tx_active = 1;
	PS2_CLK_RELEASE();
	IFS0bits.INT2IF = 0;
	IEC0bits.INT2IE = 1;
	t0 = _CP0_GET_COUNT();
	while (!tx_done && _CP0_GET_COUNT() - t0 < 20000u * PS2_CP0_US);
	if (!tx_done)
	{
		IEC0bits.INT2IE = 0;
		tx_active = 0;
		PS2_DAT_RELEASE();
		rx_bits = 0;
		IFS0bits.INT2IF = 0;
		IEC0bits.INT2IE = 1;
		return 0;
	}
	return tx_ack;
}

//********************************************************************
static unsigned char PS2_Read_Byte(void)
{
	unsigned char val;
	if (Kbd.ps2_head == Kbd.ps2_tail)
		return 0;
	val = Kbd.ps2_buffer[Kbd.ps2_tail];
	Kbd.ps2_tail = (unsigned char)((Kbd.ps2_tail + 1) % PS2_BUF_SIZE);
	return val;
}

/* =====================================================================
 * PS/2 (scan code set 2) -> IBM XT keyboard (scan code set 1)
 *
 * The emulated machine gets raw make/break codes through port 60h + IRQ1,
 * exactly like a real XT keyboard; translation to ASCII happens in the
 * guest BIOS (INT 9), so programs that hook INT 9 / read port 60h
 * (Windows, Cyrillic drivers, games) see real scan codes.
 * =================================================================== */

/* set 2 -> set 1, codes without E0 prefix (0 = no XT equivalent) */
static const unsigned char ps2_to_xt[0x84] =
{
	/* 00 */ 0x00, 0x43, 0x00, 0x3F, 0x3D, 0x3B, 0x3C, 0x58,
	/* 08 */ 0x00, 0x44, 0x42, 0x40, 0x3E, 0x0F, 0x29, 0x00,
	/* 10 */ 0x00, 0x38, 0x2A, 0x00, 0x1D, 0x10, 0x02, 0x00,
	/* 18 */ 0x00, 0x00, 0x2C, 0x1F, 0x1E, 0x11, 0x03, 0x00,
	/* 20 */ 0x00, 0x2E, 0x2D, 0x20, 0x12, 0x05, 0x04, 0x00,
	/* 28 */ 0x00, 0x39, 0x2F, 0x21, 0x14, 0x13, 0x06, 0x00,
	/* 30 */ 0x00, 0x31, 0x30, 0x23, 0x22, 0x15, 0x07, 0x00,
	/* 38 */ 0x00, 0x00, 0x32, 0x24, 0x16, 0x08, 0x09, 0x00,
	/* 40 */ 0x00, 0x33, 0x25, 0x17, 0x18, 0x0B, 0x0A, 0x00,
	/* 48 */ 0x00, 0x34, 0x35, 0x26, 0x27, 0x19, 0x0C, 0x00,
	/* 50 */ 0x00, 0x00, 0x28, 0x00, 0x1A, 0x0D, 0x00, 0x00,
	/* 58 */ 0x3A, 0x36, 0x1C, 0x1B, 0x00, 0x2B, 0x00, 0x00,
	/* 60 */ 0x00, 0x56, 0x00, 0x00, 0x00, 0x00, 0x0E, 0x00,
	/* 68 */ 0x00, 0x4F, 0x00, 0x4B, 0x47, 0x00, 0x00, 0x00,
	/* 70 */ 0x52, 0x53, 0x50, 0x4C, 0x4D, 0x48, 0x01, 0x45,
	/* 78 */ 0x57, 0x4E, 0x51, 0x4A, 0x37, 0x49, 0x46, 0x00,
	/* 80 */ 0x00, 0x00, 0x00, 0x41
};

/* set 2 codes after E0 -> set 1 code (sent with E0 prefix) */
static unsigned char ps2_ext_to_xt(unsigned char c)
{
	switch (c)
	{
		case 0x11: return 0x38;	/* Right Alt */
		case 0x14: return 0x1D;	/* Right Ctrl */
		case 0x4A: return 0x35;	/* Keypad / */
		case 0x5A: return 0x1C;	/* Keypad Enter */
		case 0x69: return 0x4F;	/* End */
		case 0x6B: return 0x4B;	/* Left */
		case 0x6C: return 0x47;	/* Home */
		case 0x70: return 0x52;	/* Insert */
		case 0x71: return 0x53;	/* Delete */
		case 0x72: return 0x50;	/* Down */
		case 0x74: return 0x4D;	/* Right */
		case 0x75: return 0x48;	/* Up */
		case 0x7A: return 0x51;	/* Page Down */
		case 0x7D: return 0x49;	/* Page Up */
		case 0x7C: return 0x37;	/* Print Screen */
		case 0x7E: return 0x46;	/* Ctrl+Pause = Break */
		case 0x1F: return 0x5B;	/* Left Win */
		case 0x27: return 0x5C;	/* Right Win */
		case 0x2F: return 0x5D;	/* Menu */
		default:   return 0x00;	/* incl. fake shifts E0 12 / E0 59 */
	}
}

/* =====================================================================
 * One PS/2 port: keyboard or mouse, detected by the device's answers.
 *  - ~1.5 s after start: Identify (F2): keyboard FA AB 83, mouse FA 00
 *    (03 / 04 with a wheel);
 *  - any time: self-test result AA (power-on, hot plug); a mouse adds its
 *    ID 00 right after it, a keyboard sends AA alone.
 * A mouse is switched on with F4 and then streams 3-byte packets:
 *   b0: Y ovf, X ovf, Y sign, X sign, 1, M, R, L;  b1: dX;  b2: dY (up +)
 * =================================================================== */
#define DEV_KBD    0
#define DEV_MOUSE  1
static unsigned char ps2_dev = DEV_KBD;
static unsigned char id_wait;		/* 1: FA after F2, 2: ID byte, 3: 2nd ID byte */
static unsigned char bat_wait;		/* AA seen: 00 next means a mouse */
static unsigned int  id_t0, bat_t0;
static unsigned char probe_done, id_ack;
static unsigned char id_buf[8], id_n;	/* bytes received in the Identify window */
static unsigned char mpkt[3], mpos;
static unsigned int  mpkt_t;		/* when the last byte of a packet was taken */

static unsigned int ms_since(unsigned int t0)
{
	return (_CP0_GET_COUNT() - t0) / (1000u * PS2_CP0_US);
}

static void ps2_set_mouse(unsigned char id)
{
	ps2_dev = DEV_MOUSE;
	mpos = 0;
	Kbd.ps2_up = 0;
	Kbd.ps2_ext = 0;
	/* F6: defaults (100 reports/s, 4 counts/mm, stream mode), whatever
	 * the mouse kept from before; F4: start reporting (once more if the
	 * first try was not ACKed) */
	ps2_send(0xF6);
	printf("PS/2: mouse (ID %02X)%s\r\n", (unsigned)id,
		(ps2_send(0xF4) || ps2_send(0xF4)) ? "" : " - enable not ACKed");
}

static void ps2_set_kbd(void)
{
	if (ps2_dev != DEV_KBD)
		printf("PS/2: keyboard\r\n");
	ps2_dev = DEV_KBD;
}

static void ps2_mouse_packet(void)
{
	int dx, dy;
	dx = (int)mpkt[1] - ((mpkt[0] & 0x10) ? 256 : 0);
	dy = (int)mpkt[2] - ((mpkt[0] & 0x20) ? 256 : 0);
	/* overflow (a very fast flick): the count is lost, the direction is
	 * not - move as far as one report can instead of standing still */
	if (mpkt[0] & 0x40)
		dx = (mpkt[0] & 0x10) ? -255 : 255;
	if (mpkt[0] & 0x80)
		dy = (mpkt[0] & 0x20) ? -255 : 255;
	Mouse_ExtMotion(dx, -dy, (unsigned char)(mpkt[0] & 0x03));
}

//*************************************
// Main Processing Loop
//*************************************
void Work_Kbd(void)
{
	static unsigned char e1_skip;	/* Pause key: E1 14 77 E1 F0 14 F0 77 */
	static unsigned int t_start;
	static unsigned char started;

	Matrix_Poll();		/* built-in keyboard, one column per call */

	if (!started)
	{
		started = 1;
		t_start = _CP0_GET_COUNT();
	}
	if (!probe_done && ms_since(t_start) > 1500u)
	{
		/* which device is on the port? Its replies (FA AB 83 from a
		 * keyboard) are taken as replies even when the ACK of our byte was
		 * not seen - otherwise "83" reaches the PC as a stuck F7 key */
		probe_done = 1;
		id_n = 0;
		id_wait = 1;
		id_ack = (unsigned char)ps2_send(0xF2);
		id_t0 = _CP0_GET_COUNT();
	}
	/* The main loop can stand still for a long time (paced diskette boot,
	 * POST): take what has already arrived before deciding that a window
	 * is over - else a reply that is sitting in the buffer is missed and
	 * then read as keys (keyboard Identify reply 83 = F7). */
	while (id_wait && Kbd.ps2_head != Kbd.ps2_tail)
	{
		unsigned char b = PS2_Read_Byte();
		if (id_n < sizeof(id_buf))
			id_buf[id_n++] = b;
	}
	if (bat_wait && Kbd.ps2_head != Kbd.ps2_tail)
		bat_t0 = _CP0_GET_COUNT();	/* next byte is there: decided below */
	if (id_wait && ms_since(id_t0) > 150u)
	{
		/* window over: every byte of it was a reply (none went to the PC) */
		unsigned char i, mouse_id = 0xFF, kbd = 0;
		printf("PS/2: Identify (ACK %u), reply:", (unsigned)id_ack);
		for (i = 0; i < id_n; i++)
		{
			printf(" %02X", (unsigned)id_buf[i]);
			if (id_buf[i] == 0xAB)
				kbd = 1;
			if (i && id_buf[i - 1] == 0xFA &&
				(id_buf[i] == 0x00 || id_buf[i] == 0x03 || id_buf[i] == 0x04))
				mouse_id = id_buf[i];
		}
		printf(id_n ? "\r\n" : " none - no device, or the lines are receive-only\r\n");
		id_wait = 0;
		if (kbd)
			ps2_set_kbd();
		else if (mouse_id != 0xFF)
			ps2_set_mouse(mouse_id);
	}
	if (bat_wait && ms_since(bat_t0) > 30u)
	{
		bat_wait = 0;			/* AA alone: a keyboard was plugged in */
		ps2_set_kbd();
	}
	/* a packet cut short (a byte lost on the wire) would shift every later
	 * packet by one byte: buttons and direction go wild. The bytes of one
	 * packet come within ~3 ms, packets 10 ms apart: a gap means restart. */
	if (ps2_dev == DEV_MOUSE && mpos && Kbd.ps2_head == Kbd.ps2_tail &&
		ms_since(mpkt_t) > 20u)
		mpos = 0;

	while (Kbd.ps2_head != Kbd.ps2_tail)
	{
		unsigned char sc = PS2_Read_Byte();
		unsigned char xt;

		if (id_wait)
		{
			/* Identify window: collect, decide when it is over (above) */
			if (id_n < sizeof(id_buf))
				id_buf[id_n++] = sc;
			continue;
		}
		if (bat_wait)
		{
			bat_wait = 0;
			if (sc == 0x00)
			{
				ps2_set_mouse(0);	/* AA 00: a mouse was plugged in */
				continue;
			}
			ps2_set_kbd();
		}
		if (ps2_dev == DEV_MOUSE)
		{
			if (mpos == 0)
			{
				if (sc == 0xAA)
				{
					bat_wait = 1;	/* self-test: mouse again, or a keyboard */
					bat_t0 = _CP0_GET_COUNT();
					continue;
				}
				if (sc == 0xFA || !(sc & 0x08))
					continue;		/* ACK, or out of sync */
			}
			mpkt[mpos++] = sc;
			mpkt_t = _CP0_GET_COUNT();
			if (mpos == 3)
			{
				mpos = 0;
				ps2_mouse_packet();
			}
			continue;
		}
		if (sc == 0xAA)
		{
			bat_wait = 1;		/* keyboard self-test or a mouse plugged in */
			bat_t0 = _CP0_GET_COUNT();
			Kbd.ps2_up = 0;
			Kbd.ps2_ext = 0;
			continue;
		}

		if (e1_skip)
		{
			e1_skip--;
			continue;
		}
		if (sc == 0xE1)
		{
			e1_skip = 7;	/* Pause is not on the XT keyboard — drop it */
			continue;
		}
		if (sc == 0xF0)
		{
			Kbd.ps2_up = 1;
			continue;
		}
		if (sc == 0xE0)
		{
			Kbd.ps2_ext = 1;
			continue;
		}
		/* keyboard replies: BAT OK, ACK, echo, resend, overrun */
		if (sc == 0xAA || sc == 0xFA || sc == 0xEE || sc == 0xFE ||
			sc == 0x00 || sc == 0xFF)
		{
			Kbd.ps2_up = 0;
			Kbd.ps2_ext = 0;
			continue;
		}

		if (Kbd.ps2_ext)
			xt = ps2_ext_to_xt(sc);
		else
			xt = (sc < sizeof(ps2_to_xt)) ? ps2_to_xt[sc] : 0;

		if (xt)
		{
			if (Kbd.ps2_ext)
				AT_KbdScancode(0xE0);
			AT_KbdScancode(Kbd.ps2_up ? (unsigned char)(xt | 0x80) : xt);
			if (!Kbd.ps2_ext)
				Matrix_Ps2Mod(Kbd.ps2_up ? (unsigned char)(xt | 0x80) : xt);
		}
		Kbd.ps2_up = 0;
		Kbd.ps2_ext = 0;
	}
}

/* =====================================================================
 * Built-in keyboard: Micro-80 key matrix, keys labelled as on Micro-80.
 *
 *  columns (outputs, open drain, 0 = selected): RF0..RF5, RF8, RF12
 *  rows    (inputs, pull-up,     0 = pressed):  RG0, RG1, RG6..RG9, RG12
 *  separate keys (0 = pressed): RUS RG13, UC RG14, CC RG15
 *  LEDs (0 = on): UC RB2, CC RB3, RUS RB4
 *
 * One column per Work_Kbd call (2 ms): the column driven on one call is
 * read on the next, so no settling delay is needed; a full scan takes
 * 16 ms, a key counts after two equal scans. Cost: a few register
 * accesses per call.
 *
 * Keys are sent as XT scan codes into the same queue as the PS/2
 * keyboard. CC = Shift, UC = Ctrl. A symbol whose Micro-80 shift
 * differs from the PC one (CC+2 = '"', ':' without CC, ...) is sent
 * with the PC key that produces it, Shift being pressed or released
 * around it. RUS held = extra PC keys:
 * CLR = Tab, ↖ = Home.
 *   RUS+1..9,0 F1..F10   RUS+CLR Esc      RUS+↖ End    RUS+space Ins
 *   RUS+Up/Down PgUp/PgDn  RUS+Left Backspace  RUS+Right Del  RUS+UC Alt
 * LEDs: UC = Ctrl held, CC = Shift held (on either keyboard),
 *       RUS = RUS held.
 * =================================================================== */
#define MX_COLS		8
#define MX_ROWS		7
#define MX_COL_MASK	0x113Fu		/* RF0..RF5, RF8, RF12 */

/* Key codes in the layout table: printable ASCII, or K_SC | XT scan code */
#define K_SC		0x80u
#define SC_ESC		0x01u
#define SC_BS		0x0Eu
#define SC_TAB		0x0Fu
#define SC_ENTER	0x1Cu
#define SC_LCTRL	0x1Du
#define SC_LSHIFT	0x2Au
#define SC_RSHIFT	0x36u
#define SC_ALT		0x38u
#define SC_F1		0x3Bu
#define SC_HOME		0x47u
#define SC_UP		0x48u
#define SC_PGUP		0x49u
#define SC_LEFT		0x4Bu
#define SC_RIGHT	0x4Du
#define SC_END		0x4Fu
#define SC_DOWN		0x50u
#define SC_PGDN		0x51u
#define SC_INS		0x52u
#define SC_DEL		0x53u

typedef struct
{
	unsigned char norm;		/* without CC */
	unsigned char shift;	/* with CC */
	unsigned char fn;		/* with RUS (K_SC | code), 0 = as norm */
} MxKey;

#define SK(sc)	((unsigned char)(K_SC | (sc)))

/* [column][row] - positions as in the Micro-80 matrix */
static const MxKey mx_layout[MX_COLS][MX_ROWS] =
{
	{ {'0','0',SK(SC_F1+9)}, {'1','!',SK(SC_F1+0)}, {'2','"',SK(SC_F1+1)},
	  {'3','#',SK(SC_F1+2)}, {'4','$',SK(SC_F1+3)}, {'5','%',SK(SC_F1+4)},
	  {'6','&',SK(SC_F1+5)} },
	{ {'7','\'',SK(SC_F1+6)}, {'8','(',SK(SC_F1+7)}, {'9',')',SK(SC_F1+8)},
	  {':','*',0}, {';','+',0}, {',','<',0}, {'-','=',0} },
	{ {'.','>',0}, {'/','?',0}, {'@','`',0}, {'a','A',0}, {'b','B',0},
	  {'c','C',0}, {'d','D',0} },
	{ {'e','E',0}, {'f','F',0}, {'g','G',0}, {'h','H',0}, {'i','I',0},
	  {'j','J',0}, {'k','K',0} },
	{ {'l','L',0}, {'m','M',0}, {'n','N',0}, {'o','O',0}, {'p','P',0},
	  {'q','Q',0}, {'r','R',0} },
	{ {'s','S',0}, {'t','T',0}, {'u','U',0}, {'v','V',0}, {'w','W',0},
	  {'x','X',0}, {'y','Y',0} },
	{ {'z','Z',0}, {'[','{',0}, {'\\','|',0}, {']','}',0}, {'^','~',0},
	  {SK(SC_TAB),SK(SC_TAB),0}, {' ',' ',SK(SC_INS)} },
	{ {SK(SC_RIGHT),SK(SC_RIGHT),SK(SC_DEL)}, {SK(SC_LEFT),SK(SC_LEFT),SK(SC_BS)},
	  {SK(SC_UP),SK(SC_UP),SK(SC_PGUP)}, {SK(SC_DOWN),SK(SC_DOWN),SK(SC_PGDN)},
	  {SK(SC_ENTER),SK(SC_ENTER),0},				/* ВК */
	  {SK(SC_TAB),SK(SC_TAB),SK(SC_ESC)},			/* CLR = Tab, RUS+CLR = Esc */
	  {SK(SC_HOME),SK(SC_HOME),SK(SC_END)} },		/* ↖ = Home, RUS+↖ = End */
};

/* PC (US) key for an ASCII character: scan code, Shift needed */
static const unsigned char letter_sc[26] =
{
	0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
	0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C
};

typedef struct { char ch; unsigned char sc; unsigned char sh; } PcSym;

static const PcSym pc_sym[] =
{
	{' ',0x39,2}, {'!',0x02,1}, {'"',0x28,1}, {'#',0x04,1}, {'$',0x05,1},
	{'%',0x06,1}, {'&',0x08,1}, {'\'',0x28,0}, {'(',0x0A,1}, {')',0x0B,1},
	{'*',0x09,1}, {'+',0x0D,1}, {',',0x33,0}, {'-',0x0C,0}, {'.',0x34,0},
	{'/',0x35,0}, {':',0x27,1}, {';',0x27,0}, {'<',0x33,1}, {'=',0x0D,0},
	{'>',0x34,1}, {'?',0x35,1}, {'@',0x03,1}, {'[',0x1A,0}, {'\\',0x2B,0},
	{']',0x1B,0}, {'^',0x07,1}, {'_',0x0C,1}, {'`',0x29,0}, {'{',0x1A,1},
	{'|',0x2B,1}, {'}',0x1B,1}, {'~',0x29,1}
};

/* sh: 0 = without Shift, 1 = with Shift, 2 = as is */
static int pc_key(unsigned char k, unsigned char *sc, unsigned char *sh)
{
	unsigned int i;
	if (k & K_SC)
	{
		*sc = (unsigned char)(k & 0x7F);
		*sh = 2;
		return 1;
	}
	if (k >= 'a' && k <= 'z') { *sc = letter_sc[k - 'a']; *sh = 0; return 1; }
	if (k >= 'A' && k <= 'Z') { *sc = letter_sc[k - 'A']; *sh = 1; return 1; }
	if (k >= '1' && k <= '9') { *sc = (unsigned char)(0x02 + (k - '1')); *sh = 0; return 1; }
	if (k == '0') { *sc = 0x0B; *sh = 0; return 1; }
	for (i = 0; i < sizeof(pc_sym) / sizeof(pc_sym[0]); i++)
		if ((unsigned char)pc_sym[i].ch == k)
		{
			*sc = pc_sym[i].sc;
			*sh = pc_sym[i].sh;
			return 1;
		}
	return 0;
}

static unsigned char mx_col;				/* column driven now */
static unsigned char mx_raw[MX_COLS];		/* this scan, 1 = pressed */
static unsigned char mx_last[MX_COLS];		/* previous scan */
static unsigned char mx_state[MX_COLS];		/* debounced */
static unsigned char mx_sent_sc[MX_COLS][MX_ROWS];	/* scan code sent on press */
static signed char   mx_sent_adj[MX_COLS][MX_ROWS];	/* Shift +1 pressed / -1 released around it */
static unsigned char mod_cnt[3];			/* debounce of RUS, UC, CC */
static unsigned char mod_on[3];
static unsigned char ctrl_sc;				/* Ctrl or Alt sent for UC */
static unsigned char ps2_shift, ps2_ctrl;	/* PS/2 modifiers, for the LEDs */

#define MOD_RUS	0
#define MOD_UC	1
#define MOD_CC	2

static void mx_drive(unsigned char col)
{
	static const unsigned short col_bit[MX_COLS] =
		{ 1u << 0, 1u << 1, 1u << 2, 1u << 3, 1u << 4, 1u << 5, 1u << 8, 1u << 12 };
	LATFSET = MX_COL_MASK;			/* open drain: released */
	LATFCLR = col_bit[col];
}

static unsigned char mx_read_rows(void)
{
	unsigned int g = PORTG;
	unsigned char r = (unsigned char)(
		((g >> 0) & 1u) | (((g >> 1) & 1u) << 1) |
		(((g >> 6) & 1u) << 2) | (((g >> 7) & 1u) << 3) |
		(((g >> 8) & 1u) << 4) | (((g >> 9) & 1u) << 5) |
		(((g >> 12) & 1u) << 6));
	return (unsigned char)(~r & 0x7Fu);
}

static void Matrix_Init(void)
{
	/* columns: outputs, open drain, all released */
	ANSELFCLR = MX_COL_MASK;
	ODCFSET = MX_COL_MASK;
	LATFSET = MX_COL_MASK;
	TRISFCLR = MX_COL_MASK;
	/* rows and the three keys: digital inputs with pull-ups */
	ANSELGCLR = (1u << 6) | (1u << 7) | (1u << 8) | (1u << 9) | (1u << 15);
	TRISGSET = 0xF3C3u;			/* RG0,1,6..9,12..15 */
	CNPUGSET = 0xF3C3u;
	/* LEDs off (0 = on) */
	ANSELBCLR = (1u << 2) | (1u << 3) | (1u << 4);
	LATBSET = (1u << 2) | (1u << 3) | (1u << 4);
	TRISBCLR = (1u << 2) | (1u << 3) | (1u << 4);

	mx_col = 0;
	mx_drive(0);
}

/* PS/2 side reports its Shift / Ctrl (XT make/break code) for the LEDs */
static void Matrix_Ps2Mod(unsigned char xt)
{
	unsigned char sc = (unsigned char)(xt & 0x7F);
	unsigned char down = (unsigned char)((xt & 0x80) == 0);
	if (sc == SC_LSHIFT || sc == SC_RSHIFT)
		ps2_shift = down;
	else if (sc == SC_LCTRL)
		ps2_ctrl = down;
}

static void mx_leds(void)
{
	if (mod_on[MOD_UC] || ps2_ctrl)
		LATBCLR = (1u << 2);
	else
		LATBSET = (1u << 2);
	if (mod_on[MOD_CC] || ps2_shift)
		LATBCLR = (1u << 3);
	else
		LATBSET = (1u << 3);
	if (mod_on[MOD_RUS])
		LATBCLR = (1u << 4);
	else
		LATBSET = (1u << 4);
}

static void mx_shift(int down)
{
	AT_KbdScancode(down ? SC_LSHIFT : (unsigned char)(SC_LSHIFT | 0x80));
}

static void mx_key(unsigned char col, unsigned char row, int down)
{
	if (down)
	{
		const MxKey *k = &mx_layout[col][row];
		unsigned char code = mod_on[MOD_CC] ? k->shift : k->norm;
		unsigned char sc, sh;
		signed char adj = 0;

		if (mod_on[MOD_RUS] && k->fn)
			code = k->fn;
		if (!pc_key(code, &sc, &sh))
			return;
		if (sh == 1 && !mod_on[MOD_CC])
		{
			mx_shift(1);
			adj = 1;
		}
		else if (sh == 0 && mod_on[MOD_CC])
		{
			mx_shift(0);
			adj = -1;
		}
		AT_KbdScancode(sc);
		mx_sent_sc[col][row] = sc;
		mx_sent_adj[col][row] = adj;
	}
	else
	{
		unsigned char sc = mx_sent_sc[col][row];
		if (!sc)
			return;
		AT_KbdScancode((unsigned char)(sc | 0x80));
		if (mx_sent_adj[col][row] > 0)
			mx_shift(0);
		else if (mx_sent_adj[col][row] < 0 && mod_on[MOD_CC])
			mx_shift(1);
		mx_sent_sc[col][row] = 0;
	}
}

static void mx_modifier(int m, int down)
{
	mod_on[m] = (unsigned char)down;
	if (m == MOD_CC)
		mx_shift(down);
	else if (m == MOD_UC)
	{
		if (down)
		{
			ctrl_sc = mod_on[MOD_RUS] ? SC_ALT : SC_LCTRL;
			AT_KbdScancode(ctrl_sc);
		}
		else if (ctrl_sc)
		{
			AT_KbdScancode((unsigned char)(ctrl_sc | 0x80));
			ctrl_sc = 0;
		}
	}
	/* RUS only selects the extra layer */
}

static void Matrix_Poll(void)
{
	unsigned int g;
	int m;

	/* RUS / UC / CC: two equal reads in a row (2 ms apart) */
	g = PORTG;
	for (m = 0; m < 3; m++)
	{
		unsigned char now = (unsigned char)(((g >> (13 + m)) & 1u) == 0);
		if (now == mod_on[m])
			mod_cnt[m] = 0;
		else if (++mod_cnt[m] >= 2)
		{
			mod_cnt[m] = 0;
			mx_modifier(m, now);
		}
	}

	/* CC + UC + RUS together = reset, like Ctrl+Alt+Del. Done here on the
	 * host side (between guest instructions), so it works whatever the
	 * guest does with the keyboard (Windows, games, protected mode) and
	 * when it hangs. Once per press: all three must be released first. */
	{
		static unsigned char reset_armed = 1;
		if (mod_on[MOD_CC] && mod_on[MOD_UC] && mod_on[MOD_RUS])
		{
			if (reset_armed)
			{
				reset_armed = 0;
				AT_WarmBoot();
			}
		}
		else if (!mod_on[MOD_CC] && !mod_on[MOD_UC] && !mod_on[MOD_RUS])
			reset_armed = 1;
	}

	/* matrix: read the column driven since the last call, drive the next */
	mx_raw[mx_col] = mx_read_rows();
	mx_col = (unsigned char)((mx_col + 1u) & (MX_COLS - 1u));
	mx_drive(mx_col);

	if (mx_col == 0)
	{
		unsigned char c, r;
		for (c = 0; c < MX_COLS; c++)
		{
			unsigned char stable = (unsigned char)~(mx_raw[c] ^ mx_last[c]);
			unsigned char next = (unsigned char)((mx_state[c] & ~stable) | (mx_raw[c] & stable));
			unsigned char chg = (unsigned char)(next ^ mx_state[c]);
			mx_last[c] = mx_raw[c];
			if (!chg)
				continue;
			mx_state[c] = next;
			for (r = 0; r < MX_ROWS; r++)
				if (chg & (1u << r))
					mx_key(c, r, (next >> r) & 1u);
		}
	}
	mx_leds();
}
