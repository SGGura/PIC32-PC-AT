#ifndef Timer_H
#define  Timer_H
#include <stdbool.h>
//#define SECUNDA     1000
#define SECUNDA     200
void DelayMs(unsigned int time);
void DelayUs(unsigned int us);
#define us_SCALE   (GetSystemClock()/2000000)
#define ms_SCALE   (GetSystemClock()/2000)
#define SYS_NS_10   250                     // период тактовой в ns*10

typedef struct
{
    unsigned int Time_Out_SD;
    unsigned int Check_SD;
    unsigned int Common_Timer;
    unsigned int Sound;
}TIMER_;

//extern volatile unsigned int tic_timer;
extern volatile char Enable_Update_Bat;
extern volatile int Period_refresh_View; // Период регенерации изображения на экране
extern TIMER_ TIMER;

void WDT_Clear( void );
void WDT_Enable(void);
void WDT_Disable(void);
void Init_Timer(void);
bool Time_Out(unsigned int ms);
bool Time_Out_us(unsigned int us);
unsigned int ReadCoreTimer(void);

#endif

