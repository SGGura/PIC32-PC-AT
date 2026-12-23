
#ifndef _TOUCHSCREEN_H
#define _TOUCHSCREEN_H

#define TOUCH_IDLE     0
#define TOUCH_PRESSED  1
#define TOUCH_RELEASED 2

typedef struct
{
    char enable;
    char Stat;
    char Stat_Old;
    int couter;
    char Numbers;
    char Gesture;
    char Events[5];
    short X[5];
    short Y[5];
    unsigned int Time_Out;
    
}__attribute__((packed))_MSG_Touch;

typedef struct 
{
    unsigned  char   xh;
    unsigned char    xl;
    unsigned char    yh;
    unsigned char    yl;
    unsigned char weight;
    unsigned char area;
}__attribute__((packed)) xy_touch_;
    
typedef struct 
{
    unsigned char points;
    xy_touch_ xy[2];
} __attribute__((packed))_TOUCH_REGS;

typedef enum
{
    EVENT_INVALID   = 0,            // An invalid event.
    EVENT_RELEASE = 0x01,           // A release event.
    EVENT_PRESS = 0x02,             // A press event.
    EVENT_STILLPRESS,               // A continuous press event.
    EVENT_MOVE,                    // A release event.
} INPUT_DEVICE_EVENT;

typedef enum
{
    MOVE_LEFT   = 0x1c,
    MOVE_RIGHT  = 0x14,
    MOVE_UP  = 0x10,
    MOVE_DOWN = 0x18,
    ZOOM_IN = 0x48,
    ZOOM_OUT = 0x49,
    //DOUBLE_TAP = 0x40
} INPUT_DEVICE_GESTURES;


//#define SENS_X  10
//#define SENS_Y  10
#define SENS_X  5
#define SENS_Y  5

extern volatile _MSG_Touch     MSG_Touch;
extern volatile short   Vibro_Time; 			// Длительность вибрации
extern volatile short   Sound_Tooch_Enable; 	// Разрешение звука
extern unsigned char TouchBuf[];
extern volatile _TOUCH_REGS Touch_Reg_Struct;
void Read_Touch(unsigned char *buf, unsigned char reg, int len);
void Read_Reg_Touch(unsigned char *data, unsigned char reg);
void Check_Press_Unpress(void);
void Touch_Service(void);	/* main loop: read the panel (see TouchScreen.c) */


/*********************************************************************
* Function: void TouchInit(void)
*
* PreCondition: none
*
* Input: none
*
* Output: none
*
* Side Effects: none
*
* Overview: sets ADC
*
* Note: none
*
********************************************************************/
void                    TouchInit(void);

/*********************************************************************
* Function: short TouchGetX()
*
* PreCondition: none
*
* Input: none
*
* Output: x coordinate
*
* Side Effects: none
*
* Overview: returns x coordinate if touch screen is pressed
*           and -1 if not
*
* Note: none
*
********************************************************************/
short                   TouchGetX(void);

/*********************************************************************
* Function: SHORT TouchGetY()
*
* PreCondition: none
*
* Input: none
*
* Output: y coordinate
*
* Side Effects: none
*
* Overview: returns y coordinate if touch screen is pressed
*           and -1 if not
*
* Note: none
*
********************************************************************/
short                   TouchGetY(void);

//*********************************************************************
void Touch_Init(void);
void TouchGetMsg(void);

#endif