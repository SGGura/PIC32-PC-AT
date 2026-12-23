#include <p32xxxx.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>
#include <stdbool.h>
#include "UART.h"
#include "Timer.h"
#include "Board.h"

#define LEN_BUFER_UART_RX		200
#define LEN_BUFER_UART_TX		200
struct
{
	int Head_TX;
	int Tail_TX;
	int Head_RX;
	int Tail_RX;
	unsigned char Sym_RX;
	char Bufer_TX[LEN_BUFER_UART_TX];
	/* RX: rx_ring below */
	int Count;
	bool Full;
	bool Empty;
}UART = {0};

Command_ UART_Command;

volatile bool  USB_Detect = false;
volatile bool  Flag_Int_SUSPEND = false;
	
//**************************************************************************************
#define _U1STA_UTXEN_MASK                        0x00000400
#define _U1STA_URXEN_MASK                        0x00001000
#define _U1MODE_ON_MASK                          0x00008000
void Init_UART(void)
{
	__C32_UART = 0;
	
	
    TRISDbits.TRISD5 = 1;	// RXD
    TRISDbits.TRISD4 = 0;	// TXD
	
    U4RXRbits.U4RXR =	0b0110;		// RXD UART4 на RPD5 
    RPD4Rbits.RPD4R = 0b0010;		// TXD UART4 на RPD4 

	U4MODE = 0;
	U4MODEbits.BRGH = 1;
	U4BRG = (GetPeripheralClock()/4/921600-1); ;		//921600
	U4MODEbits.PDSEL = 0b00;							// 8и USART_8N1
	U4STAbits.UTXEN = 1;								// Enable TX
	U4STAbits.URXEN = 1;								// Енабле RX
	U4STAbits.URXISEL = 0;								// Прерывыание по каждому принятому байту

	// Configure UART_USB RX Interrupt
	IPC42bits.U4RXIP = 3;					// Приоритет 6
	IPC42bits.U4RXIS = 0;					// суб Приоритет 0
	IPC43bits.U4TXIP = 3;					// Приоритет 6
	IPC43bits.U4TXIS = 0;					// суб Приоритет 0
	
	IFS5bits.U4RXIF = 0;					// Сбросить флан
	IEC5bits.U4RXIE = 1;					// Разрешить прерывание по приему
	IFS5bits.U4TXIF = 0;					// Сбросить флан
	IEC5bits.U4TXIE = 0;					// Разрешить прерывание по передаче
	DelayMs(300);
	
	U4MODEbits.ON = 1;										// Включить модуль
	PutS_UART("Init UART 921600b/s ........OK\r\n");
}
//*******************************************************************
/* RX ring: the ISR is the only writer of rx_head, the main loop the only
 * writer of rx_tail, so no counter is shared (the old Count++/Count--
 * from both sides could lose updates). 1 KB = 11 ms of the line; while stopped it is polled every loop. */
#define RX_RING_SIZE	1024u				/* power of two */
static volatile uint8_t  rx_ring[RX_RING_SIZE];
static volatile uint32_t rx_head;			/* ISR */
static volatile uint32_t rx_tail;			/* main loop */
static volatile uint32_t rx_lost;			/* bytes dropped: ring full / overrun */

/* SOFT, not AUTO: XC32 4.21 -O3 AUTO prologue of this small handler saved v0
 * at -4(sp), outside its frame, after re-enabling interrupts; a nested
 * higher-priority interrupt overwrote it and the interrupted code got a
 * garbage v0 (EGA renderer stuck for tens of seconds, 22.12.2026).
 * No shadow register sets are used, so SOFT saves the same registers. */
void __attribute__((interrupt(ipl3SOFT), vector(_UART4_RX_VECTOR))) Interrup_RX_USART_4(void)
{
	while (U4STAbits.URXDA)
		UART_add((char)U4RXREG);
	if (U4STAbits.OERR)
	{
		U4STAbits.OERR = 0;		/* an overrun stops the receiver until cleared */
		rx_lost++;
	}
	IFS5bits.U4RXIF = 0;					// Сбросить флан
}
//*******************************************************************
void putch_UART(unsigned char byte)
{
	UART_Write(byte); 
}
//*******************************************************************
void Put_UART(unsigned char byte)
{
	UART_Write(byte); 
}
//*******************************************************************
void PutS_UART(char *String)
{
	int i = 0;
	while (*(String+i))
	{
		UART_Write(*(String+i)); 
		++i;
	}
}
//*****************************************
/* bytes waiting in the RX ring */
int UART_stat(void)
{
	return (int)((rx_head - rx_tail) & (RX_RING_SIZE - 1u));
}
//*****************************************
/* ISR side: store one received byte (dropped if the ring is full) */
void UART_add(char sym)
{
	uint32_t h = rx_head;
	uint32_t n = (h + 1u) & (RX_RING_SIZE - 1u);
	if (n == rx_tail)
	{
		rx_lost++;
		return;
	}
	rx_ring[h] = (uint8_t)sym;
	rx_head = n;
}
//*****************************************
/* main loop: next byte; returns true when the ring is now empty */
bool UART_get(char *sym)
{
	uint32_t t = rx_tail;
	if (t != rx_head)
	{
		*sym = (char)rx_ring[t];
		rx_tail = (t + 1u) & (RX_RING_SIZE - 1u);
	}
	return rx_tail == rx_head;
}
//*****************************************
/* main loop: next byte or -1 */
int UART_RxByte(void)
{
	uint32_t t = rx_tail;
	uint8_t b;
	if (t == rx_head)
		return -1;
	b = rx_ring[t];
	rx_tail = (t + 1u) & (RX_RING_SIZE - 1u);
	return b;
}
//*****************************************
uint32_t UART_RxLost(void)
{
	return rx_lost;
}
//******************************************************
// Функция для записи данных в буфер UART
void UART_Write(char data) 
{
    U4TXREG = data;
	while(!U4STAbits.TRMT);
/*
	// Если буфер полный, ждем, пока место освободится
    while (((UART.Head_TX + 1) % LEN_BUFER_UART_TX) == UART.Tail_TX);
    UART.Bufer_TX[UART.Head_TX] = data;								// Записываем данные в буфер
    UART.Head_TX = (UART.Head_TX + 1) % LEN_BUFER_UART_TX;				// Перемещаем указатель на следующий элемент
    IEC3bits.U4TXIE = 1;
 */
 										// Разрешаем прерывание передачи
}
//*****************************************************************
/*
 * printf -> UART in Windows-1251: the sources are UTF-8, so a string like
 * "PSRAM OK — 640 KB" arrives here as UTF-8 bytes. They are decoded on the
 * fly; Cyrillic and the usual typographic marks are sent as CP1251, symbols
 * that CP1251 lacks as an ASCII look-alike, anything else as '?'.
 */
static void uart_put_cp(uint32_t cp)
{
	const char *s = 0;
	uint8_t c = '?';

	if (cp < 0x80u)
		c = (uint8_t)cp;
	else if (cp >= 0x0410u && cp <= 0x044Fu)	/* А..я */
		c = (uint8_t)(cp - 0x0410u + 0xC0u);
	else
		switch (cp)
		{
			case 0x0401: c = 0xA8; break;		/* Ё */
			case 0x0451: c = 0xB8; break;		/* ё */
			case 0x2014: c = 0x97; break;		/* — */
			case 0x2013: c = 0x96; break;		/* – */
			case 0x2026: c = 0x85; break;		/* … */
			case 0x2022: c = 0x95; break;		/* • */
			case 0x00AB: c = 0xAB; break;		/* « */
			case 0x00BB: c = 0xBB; break;		/* » */
			case 0x00B0: c = 0xB0; break;		/* ° */
			case 0x00B5: c = 0xB5; break;		/* µ */
			case 0x00B1: c = 0xB1; break;		/* ± */
			case 0x2116: c = 0xB9; break;		/* № */
			case 0x00A0: c = 0xA0; break;		/* nbsp */
			case 0x2192: s = "->"; break;		/* → */
			case 0x2190: s = "<-"; break;		/* ← */
			case 0x2264: s = "<="; break;		/* ≤ */
			case 0x2265: s = ">="; break;		/* ≥ */
			case 0x2248: c = '~'; break;		/* ≈ */
			case 0x00D7: c = 'x'; break;		/* × */
			case 0x2212: c = '-'; break;		/* − */
			default: break;
		}
	if (s)
		while (*s)
			UART_Write(*s++);
	else
		UART_Write((char)c);
}

void _mon_putc(char byte)
{
	static uint32_t cp;		/* code point being assembled */
	static uint8_t need;	/* continuation bytes still expected */
	uint8_t b = (uint8_t)byte;

	if (b < 0x80u)
	{
		if (need)
			uart_put_cp('?');	/* truncated sequence */
		need = 0;
		UART_Write(byte);
		return;
	}
	if ((b & 0xC0u) == 0x80u)	/* continuation byte */
	{
		if (!need)
		{
			uart_put_cp('?');
			return;
		}
		cp = (cp << 6) | (b & 0x3Fu);
		if (--need == 0)
			uart_put_cp(cp);
		return;
	}
	if (need)
		uart_put_cp('?');
	if ((b & 0xE0u) == 0xC0u)		{ cp = b & 0x1Fu; need = 1; }
	else if ((b & 0xF0u) == 0xE0u)	{ cp = b & 0x0Fu; need = 2; }
	else if ((b & 0xF8u) == 0xF0u)	{ cp = b & 0x07u; need = 3; }
	else							{ need = 0; uart_put_cp('?'); }
}
//*******************************************************************************
void Check_Command_UART(void)
{
	while(UART_stat())
	{
		char sym;
		UART_get(&sym);
		
		if(!iscntrl(sym))
		{
			Put_UART(sym);			
			if(UART_Command.Counter < (LEN_COMMAND-1))
			{
				//sym = tolower(sym);
				UART_Command.Buffer[UART_Command.Counter++] = sym;
			}
		}
		else
		{
			switch(sym)
			{
				case '\b':
				{
					if(UART_Command.Counter > 0)
					{
						Put_UART('\b');			
						UART_Command.Counter--;
						UART_Command.Buffer[UART_Command.Counter] = 0;
						Put_UART(' ');
						Put_UART('\r');
						Put_UART('>');
						PutS_UART(UART_Command.Buffer);
					}
					break;
				}
				case '\r':
				{
					UART_Command.ready = true;
					UART_Command.Buffer[UART_Command.Counter] = 0;
					UART_Command.Buffer[UART_Command.Counter+1] = FLAG_UART;
					UART_Command.Counter = 0;
//					Parser_command(UART_Command.Buffer);
					break;
				}
			}
		}
	}
}
