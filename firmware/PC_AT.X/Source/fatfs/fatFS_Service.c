//*************************************************************************************
#include <stdbool.h>
#include <p32xxxx.h>
#include <stdbool.h>
#include <pic_types.h>
#include <stdio.h>
#include "diskio.h"
#include "ff.h"
#include "./../Timer.h"
#include "./../UART.h"
#include "fatFS_Service.h"

FATFS Fatfs;
Config_FS_ Config_FS = {0};

/* Card-detect events from the Timer8 ISR, consumed by SD_Service():
 * 0 = none, 2 = card removed (unmount), 3 = card inserted (notify only) */
#define SD_REQ_REMOVED   2
#define SD_REQ_INSERTED  3
static volatile unsigned char sd_request;
static volatile char sd_stat_known = 10;	/* last debounced RD9 level */
static unsigned int sd_generation;

//*************************************************************************************
void wInitCard(char mount)
{
	volatile int Time = 0;
	bool err = false;
	short stat;
	Time = 0;
	Time_Out(10000); 
	if(mount)
	{
		do
		{
			if(Time_Out(0)) 
			{
				err = true;
				break;
			}
		} while((stat = f_mount(&Fatfs, "", 0)) != FR_OK);
		if(!err) 
		{
			if(stat == FR_OK) 
				Config_FS.SD_Present = true;
		}
	}
	else
	{
		do
		{
			if(Time_Out(0)) break;
		} while(f_mount(NULL, "", 0) != FR_OK);
		Config_FS.SD_Present = false;
	}
}
//*************************************************************************************
void Check_Init_SD_Card(void)
{
	/*
	 * Timer8 ISR, every 100 ms. Only debounces card-detect (RD9, 1 = card)
	 * and posts an event — never calls FatFs (main loop may be inside
	 * f_read/f_write). Mount happens once at boot in Mount_FileSystem().
	 */
	static char cand = 10;
	static unsigned char cnt;
	char stat;

	if(!Config_FS.Enable_SD)
	{
		cnt = 0;
		return;
	}
	stat = SOCKINS;
	if(stat == sd_stat_known)
	{
		cand = stat;
		cnt = 0;
		return;
	}
	if(stat != cand)
	{
		cand = stat;
		cnt = 0;
		return;
	}
	if(++cnt < 2)			/* new level stable for ~200..300 ms */
		return;
	cnt = 0;
	sd_stat_known = stat;
	if(stat != 1)
	{
		Config_FS.SD_Present = false;	/* stop new disk I/O at once */
		sd_request = SD_REQ_REMOVED;
	}
	else
		sd_request = SD_REQ_INSERTED;
}
//*************************************************************************************
void SD_Service(void)
{
	unsigned char req;
	/* Timer8 ISR is the only writer — mask it for the read-and-clear */
	IEC1bits.T8IE = 0;
	req = sd_request;
	sd_request = 0;
	IEC1bits.T8IE = 1;
	if(req == SD_REQ_REMOVED)
	{
		wInitCard(0);
		sd_generation++;		/* open disk images become stale */
		PutS_UART("\r\nSD card removed - disk images closed\r\n");
	}
	else if(req == SD_REQ_INSERTED)
	{
		/* Images were closed on removal; the guest must reboot to use it */
		PutS_UART("\r\nSD card inserted - reset the board to use it\r\n");
	}
}

unsigned int SD_MountGeneration(void)
{
	return sd_generation;
}
//*************************************************************************************
bool SD_CARD_Present(void)
{
	return(Config_FS.SD_Present);
}

bool FileSestem_Present(void)
{
	return Config_FS.SD_Present;
}
//*************************************************************************************
void Enable_SD_CARD(bool en)
{
	Config_FS.Enable_SD = en;
	Config_FS.SD_Present = false;
	if(!en)
	{
		TRISCbits.TRISC14 = 1;
		SPI1CONbits.ON = 0;
		TRISDbits.TRISD1 = 1;
		TRISDbits.TRISD2 = 1;
		TRISDbits.TRISD3 = 1;
	}
}
//**************************************************
void Mount_FileSystem(void)
{
	/* Mount directly at boot (no waiting for the ISR debounce). */
	SET_TRIS_SOCKINS;
	sd_stat_known = SOCKINS;	/* ISR reports only changes from here on */
	Enable_SD_CARD(true);
	if(sd_stat_known == 1)
	{
		wInitCard(1);
		sd_generation++;
		PutS_UART("\r\nMount SD\r\n");
	}
	else
		PutS_UART("\r\nNo SD card\r\n");
}
 