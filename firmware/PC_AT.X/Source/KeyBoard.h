#ifndef KEYBOARD_H
#define	KEYBOARD_H

/*
 * PS/2 keyboard -> emulated IBM XT keyboard.
 * The INT2 ISR collects PS/2 bytes; Work_Kbd() (main loop) translates
 * scan code set 2 into XT set 1 make/break codes for port 60h / IRQ1.
 */

#define PS2_BUF_SIZE 64

typedef struct
{
	volatile unsigned char ps2_buffer[PS2_BUF_SIZE];
	volatile unsigned char ps2_head;	/* written by the ISR */
	volatile unsigned char ps2_tail;	/* written by Work_Kbd */
	unsigned char ps2_up;				/* F0 (break) prefix seen */
	unsigned char ps2_ext;				/* E0 prefix seen */
} Kbd_PS2_;

extern Kbd_PS2_ Kbd;

void Init_Keyboard(void);
void Work_Kbd(void);

#endif	/* KEYBOARD_H */
