#ifndef BOARD_H
#define	BOARD_H

/* SYSCLK is chosen at start-up (Clock_Select, Board.c): 252 MHz, or the
 * turbo 300 MHz while the CC key of the built-in keyboard is held at power-on
 * or reset. Everything derived from it reads the variable. */
extern unsigned long g_sysclk;
extern unsigned char g_turbo;		/* 1: started at the turbo clock */
#define GetSystemClock()    (g_sysclk)
void Clock_Select(void);			/* first thing in Init_Contr */

#define GetPeripheralClock()    (GetSystemClock() / (2))
#define GetInstructionClock()   (GetSystemClock() / PFMWSbits.CHECON)


#define BOARD_NAME                "PC-XT"

#define BOOTLOADER_ADDRESS      (0xBFC00000)
#define ADR_FLAG_REBOOT         (int *)0xA007FFFC
#define FLAG_REBOOT             0x03071963
#define FLAG_DEL_CONFIG         0x12345678

#define TRIS_TEST_PIN      {TRISFbits.TRISF13 = 0; ANSELFbits.ANSF13 = 0;}
#define TEST_PIN_1		   {LATFSET = 0b0010000000000000;}
#define TEST_PIN_0		   {LATFCLR = 0b0010000000000000;}


typedef struct
{
    unsigned int Ver_HW;
    unsigned int Type;
    unsigned int Reserve;
    unsigned int Day;
    unsigned int Month;
    unsigned int Year;
    unsigned int Serial;
    unsigned long long  Full_ID;
	unsigned char Hash_ID;
    char *SW_Ver;
} __attribute__((packed)) _ID_Device;
extern _ID_Device ID_Device;

unsigned long Get_ID_Device(void);
unsigned long GetVerBoard(void);
unsigned long GetIDBoard(void);
unsigned long GetSerialBoard(void);
unsigned long GetTypeBoard(void);
void Check_HW_Ver(void);
char *GetSWver(void);
void JumpToBootloader(void);

void Init_Contr(void);
unsigned char crc8(unsigned char *ptr, int  count);

#endif	/* BOARD_H */

