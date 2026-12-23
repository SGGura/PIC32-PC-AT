#include <p32xxxx.h>
#include <xc.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <math.h>
#include "TouchScreen.h"
#include "Touch_I2C.h"
#include "../UART.h"
#include "../Timer.h"
#include "../Board.h"

#define ADR_TOOCH   (0x38 << 1)  // FT6336U
#define ADR_GEST_ID		0x01
#define ADR_XY_COORD	0x02

#define MIN_INTERVAL_TOUCH ((SECUNDA/10)/10)
#define MAX_INTERVAL_TOUCH ((SECUNDA/10)/4)


#define TRIS_TOUCH_RESET    {TRISAbits.TRISA0 = 0; ANSELAbits.ANSA0 = 0;} 
#define TOUCH_RESET			LATAbits.LATA0

#define TRIS_TOUCH_INT    {TRISEbits.TRISE8 = 1; ANSELEbits.ANSE8 = 0;}

volatile _MSG_Touch MSG_Touch = {1,0,0,0};
volatile _TOUCH_REGS Touch_Reg_Struct;

void Read_Touch(unsigned char *buf, unsigned char reg, int len);
//*********************************************************************
/*
 * The FT6336U pulls INT low when it has new data, but while a finger moves
 * it gives only ~10-15 edges per second here, and the 50 ms "no data =
 * released" timeout cut one drag into many short touches (jerky or stuck
 * cursor). So:
 *  - the interrupt only flags "new data" (no I2C inside the ISR);
 *  - Touch_Service() (main loop) reads the panel when flagged, and every
 *    TOUCH_POLL_MS while the finger is down, whatever the interrupt does;
 *  - a release is the panel's own report: 0 points or a lift event.
 */
#define TOUCH_POLL_MS  10u
static volatile unsigned char touch_irq_pending;

/* SOFT, not AUTO: XC32 4.21 -O3 AUTO prologue of this small handler saved v0
 * at -4(sp), outside its frame, after re-enabling interrupts; a nested
 * higher-priority interrupt overwrote it and the interrupted code got a
 * garbage v0 (EGA renderer stuck for tens of seconds, 22.12.2026).
 * No shadow register sets are used, so SOFT saves the same registers. */
void __attribute__((interrupt(ipl6SOFT), vector(_EXTERNAL_1_VECTOR))) ExtInt2(void)
{
	touch_irq_pending = 1;
	IFS0bits.INT1IF = 0;
}

void Touch_Service(void)
{
	static unsigned long last;
	unsigned long now = _CP0_GET_COUNT();
	unsigned long tick = (GetSystemClock() / 2u / 1000u) * TOUCH_POLL_MS;
	int down = (MSG_Touch.Stat == TOUCH_PRESSED) || !PORTEbits.RE8;
	int pts, ev;

	if (!touch_irq_pending && !(down && (now - last) >= tick))
		return;
	touch_irq_pending = 0;
	last = now;

	Read_Touch((unsigned char *)&Touch_Reg_Struct, ADR_XY_COORD, sizeof(_TOUCH_REGS));
	pts = Touch_Reg_Struct.points & 0x0F;
	ev = Touch_Reg_Struct.xy[0].xh >> 6;		/* 0 down, 1 lift, 2 contact */
	if (pts == 0 || pts > 2 || ev == 1)
	{
		if (MSG_Touch.Stat == TOUCH_PRESSED)
			MSG_Touch.Stat = TOUCH_RELEASED;
		return;
	}
	{
		int X = (Touch_Reg_Struct.xy[0].xh & 0x0f) << 8 | Touch_Reg_Struct.xy[0].xl;
		int Y = (Touch_Reg_Struct.xy[0].yh & 0x0f) << 8 | Touch_Reg_Struct.xy[0].yl;
		MSG_Touch.X[0] = Y;
		MSG_Touch.Y[0] = 319 - X;
	}
	MSG_Touch.Time_Out = 0;
	MSG_Touch.Stat = TOUCH_PRESSED;
}
//*********************************************************************
void Touch_Init(void)
{
	I2C_Touch_Init();
    
	TRIS_TOUCH_INT;
    TRIS_TOUCH_RESET;
    TOUCH_RESET = 1;
    DelayMs(1);
    TOUCH_RESET = 0;
    DelayMs(20);
    TOUCH_RESET = 1;
    DelayMs(100);
	
	INT1Rbits.INT1R = 0b1101; // // INT1 на RPE8 
	
	IPC2bits.INT1IP = 6;					
	IPC2bits.INT1IS = 0;					
	INTCONbits.INT1EP = 0;   // прерывние по спаду              
	IFS0bits.INT1IF = 0;
	IEC0bits.INT1IE = 1;					
 	printf("Touch .. ........OK\r\n");

    //MSG_Touch.enable = 1;
}
//*********************************************************************
void Read_Reg_Touch(unsigned char *data, unsigned char reg)
{
	char tmp;
	I2C_Touch_Start();						//I2C старт
	I2C_Touch_Write(ADR_TOOCH,0);			//идентификатор, запись
	I2C_Touch_Write(reg,0);				//адрес
	I2C_Touch_RStart();                                                                              
	I2C_Touch_Write(ADR_TOOCH | 1,0);		//идентификатор, чтение
	I2C_Touch_Read((char *)&tmp, 1);
	I2C_Touch_Stop();							//I2C стоп
	*data = tmp;
}
//***********************************************************
void Read_Touch(unsigned char *buf, unsigned char reg, int len)
{
	I2C_Touch_Start();                    
	I2C_Touch_Write(ADR_TOOCH,0);			//идентификатор, запись
	I2C_Touch_Write(reg,0);					//адрес
	I2C_Touch_RStart();	
	I2C_Touch_Write(ADR_TOOCH | 1,0);		//идентификатор, чтение
	for(int i=0;i<len;++i)
	{
		I2C2CONbits.RCEN = 1;               
		while (I2C2CONbits.RCEN);
		if(i<(len-1))	I2C_Touch_ACK(); 
		else		    I2C_Touch_NACK();
		buf[i] = I2C2RCV;
	}
	I2C_Touch_Stop();
}
//*********************************************************************
void Togle_BlockTouch(void)
{
    if(MSG_Touch.enable) {MSG_Touch.enable = 0;}
    else                 {MSG_Touch.enable = 1;}
}
//*********************************************************************
void Clear_BlockTouch(void)
{
    MSG_Touch.enable = 1;
}
//****************************
void Check_Press_Unpress(void)
{
	if (MSG_Touch.Stat == TOUCH_PRESSED)
    {
		if(++MSG_Touch.Time_Out > (SECUNDA*3)/20)	/* fallback: 150 ms */ 
        {
            MSG_Touch.Stat = TOUCH_RELEASED; 
            MSG_Touch.Time_Out = 0;
        }
    }
}

