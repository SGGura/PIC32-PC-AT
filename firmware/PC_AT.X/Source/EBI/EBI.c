#include <xc.h>
#include <stdbool.h>
#include "EBI.h"
#include "UART.h"
#include "Board.h"

volatile unsigned char  *TFT_Data;
volatile unsigned char  *TFT_Command;

void Init_EBI(void)
{
	CFGEBIA = 0;
	CFGEBIAbits.EBIA6EN = 1;		// Разрешить A6 TFT_DC
	CFGEBIAbits.EBIA12EN = 1;		// Разрешить A12 TFT_CS
    
	CFGEBIC = 0;
	CFGEBICbits.EBIDEN0 = 1;
	CFGEBICbits.EBIDEN1 = 0;		// 8ми битная шина данных
	//CFGEBICbits.EBICSEN0 = 1;		// Разрешить CS0    TFT

	CFGEBICbits.EBIOEEN = 1;		// Разрешить RD
	CFGEBICbits.EBIWEEN = 1;		// Разрешить WR

	// Настройка таймингов
	// TFT и FPGA
	EBISMT0 = 0;
	EBISMT0bits.RDYMODE = 0;
	EBISMT0bits.PAGEMODE = 0;
	EBISMT0bits.TBTA = 0b000;
	
	Set_Fast_Speed_EBI(true);
	
	EBISMT0bits.TRC = 0b001001;         //Read Cycle Time bits
    EBISMCONbits.SMDWIDTH0 = 0b100;		//8bit
	

	// Настроить EBI для CS0 TFT
 //   EBICS0  = CS_TFT;                  //External Bus Interface Chip Select Register
	EBIMSK0bits.MEMTYPE = 0b001;        // SRAM
	EBIMSK0bits.MEMSIZE = 0b00001;      // RAMSIZE 64K 
	EBIMSK0bits.REGSEL = 0;             // Использовать тайминги 0
	PutS_UART("Init EBI ........OK\r\n");
}
//***************************************
void Set_Fast_Speed_EBI(bool en)
{
	if(en)
	{
		/* turbo 300 MHz: one more cycle, the write strobe stays >= the 252 MHz one */
		EBISMT0bits.TWP = g_turbo ? 0b000011 : 0b000010;	//Write Pulse Width bits
		EBISMT0bits.TWR = 0b10;             //Write Address/Data Hold Time bits
		EBISMT0bits.TAS = 0b10;             //Write Address Setup Time bits
		/*
		EBISMT0bits.TWP = 0b000001;         //Write Pulse Width bits
		EBISMT0bits.TWR = 0b01;             //Write Address/Data Hold Time bits
		EBISMT0bits.TAS = 0b01;             //Write Address Setup Time bits
		 */
	}
	else
	{
		EBISMT0bits.TWP = 0b000111;         //Write Pulse Width bits
		EBISMT0bits.TWR = 0b11;             //Write Address/Data Hold Time bits
		EBISMT0bits.TAS = 0b11;             //Write Address Setup Time bits
	}
}
