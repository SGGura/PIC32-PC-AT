#include <xc.h>
#include <sys/attribs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "Timer.h"
#include "Board.h"
#include "Sound.h"
#include "KeyBoard.h"
#include "Touch/TouchScreen.h"
#include "fatfs/diskio.h"

uint32_t ReadCoreTimer(void);
TIMER_ TIMER = {0};
//********************************************************
void Init_Timer(void)
{
	T8CONbits.TCS = 0;							// PBCLK3
	T8CONbits.TCKPS = 0b111;					// 
	TMR8 = 0;
	PR8 = (GetPeripheralClock()/256)/SECUNDA;
	
	IPC9bits.T8IP =	1;	// 	
	IPC9bits.T8IS =	0;	// 	
	IFS1bits.T8IF = 0;	// 
	IEC1bits.T8IE = 1;	// 
	T8CONbits.ON = 1;	// 
	printf("Init timer ........OK\r\n");
}
//************************************************************
void __attribute__((interrupt(ipl1AUTO), vector(_TIMER_8_VECTOR))) TimerHandler(void)
{
	++TIMER.Time_Out_SD;
	++TIMER.Common_Timer;
	++TIMER.Check_SD;
	Check_Press_Unpress();
	
	disk_timerproc();					// call the low level disk IO timer functions
	if(TIMER.Check_SD > SECUNDA/10)
	{
		TIMER.Check_SD = 0;
		Check_Init_SD_Card();
	}
	IFS1bits.T8IF = 0;	
}
//**************************************
void Start_Stop_Timer(char mode)
{
    T6CONbits.ON = mode;
}
//***********************************************************
inline uint32_t ReadCoreTimer(void)
{
    volatile uint32_t timer;

    // get the count reg
    asm volatile("mfc0   %0, $9" : "=r"(timer));

    return(timer);
}
//***********************************************************
void DelayMs(unsigned int time)
{
	//CORETIMER_DelayMs(time);
	
	register unsigned int startCntms = ReadCoreTimer();
    register unsigned int waitCntms = time * ms_SCALE;
 
    while( (ReadCoreTimer() - startCntms) < waitCntms );
	 
}
//***********************************************************
void DelayMs_LVGL(unsigned int time)
{
	//CORETIMER_DelayMs(time);
/*	
	register unsigned int startCntms = ReadCoreTimer();
    register unsigned int waitCntms = time * ms_SCALE;
 
    while( (ReadCoreTimer() - startCntms) < waitCntms )
	{
		lv_timer_handler();
	}
 */
}
// ++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void DelayUs(unsigned int us)
{
	//CORETIMER_DelayUs(us);
	
	register unsigned int startCntms = ReadCoreTimer();
    register unsigned int waitCntms = us * us_SCALE;
 
    while( ReadCoreTimer() - startCntms < waitCntms );
	 
}
//***************************************************************
bool Time_Out(unsigned int ms)
{
	static unsigned int  Time_Out;
	static unsigned int  startCntms;
	bool flag = false;
	if(ms == 0)
	{
		if((ReadCoreTimer() - startCntms) > Time_Out) flag = true; 
	}
	else
	{
		startCntms = ReadCoreTimer();
		Time_Out = ms * ms_SCALE;
	}
	return(flag);
}
//***************************************************************
bool Time_Out_us(unsigned int us)
{
	static unsigned int  Time_Out;
	static unsigned int  startCntms;
	bool flag = false;
	if(us == 0)
	{
		if((ReadCoreTimer() - startCntms) > Time_Out) flag = true; 
	}
	else
	{
		startCntms = ReadCoreTimer();
		Time_Out = us * us_SCALE;
	}
	return(flag);
}
//***************************************************************
void WDT_Enable( void )
{
    WDTCONbits.ON = 1;
}
//***************************************************************
void WDT_Disable( void )
{
    WDTCONbits.ON = 0;
}
//***************************************************************
void WDT_Clear( void )
{
    volatile uint16_t * wdtclrkey = ( (volatile uint16_t *)&WDTCON ) + 1;
    *wdtclrkey = 0x5743;
}