#include <p32xxxx.h>
#include <stdlib.h>
#include <stdio.h>
#include "Touch_I2C.h"
#include "Timer.h"
#include "../Board.h"

#define	ACK	0
#define CON1 (0b10000000)
#define CON2 (0b01000000)

//-----------------------------------------------------------------------------------------------------------------------
void I2C_Touch_Init(void)                                                                                            //инит I2C
{
    TRISAbits.TRISA2 = 0;
    TRISAbits.TRISA3 = 0;
    
	I2C2CON = 0;			// Turn off I2C1 module
    I2C2CONbits.DISSLW = 1; // Disable slew rate for 100kHz
    I2C2BRG = (unsigned)(115ul * (GetPeripheralClock() / 1000000ul) / 126ul);	// 115 at PBCLK2 = 126 MHz (~400 kHz), scaled
    I2C2CONbits.ON = 1;		// Turn on I2C4 module

	printf("Init I2C touch .. ........OK\r\n");
}
//-----------------------------------------------------------------------------------------------------------------------
void I2C_Touch_Start(void)                                                                                          //I2C старт
{
    I2C2CONbits.SEN = 1;
    while (I2C2CONbits.SEN == 1);
}
//-----------------------------------------------------------------------------------------------------------------------
void I2C_Touch_RStart(void)                                                                               //I2C повторный старт
{
	I2C_Touch_Wait();                                                                       
    I2C2CONbits.RSEN = 1;
    while(I2C2CONbits.RSEN == 1);
}
//-----------------------------------------------------------------------------------------------------------------------
void I2C_Touch_Stop(void)                                                                                            //I2C стоп
{
	I2C_Touch_Wait();                                                                       
    I2C2CONbits.PEN = 1;
}
//-----------------------------------------------------------------------------------------------------------------------
void I2C_Touch_Wait(void)                                                                        //ожидание завершения передачи
{
    while(I2C2CON & 0x1F); // Acknowledge sequence not in progress
                                // Receive sequence not in progress
                                // Stop condition not in progress
                                // Repeated Start condition not in progress
                                // Start condition not in progress
    while(I2C2STATbits.TRSTAT); // Bit = 0 ? Master transmit is not in progress
}
//***********************************************************************************
void I2C_Touch_ACK(void)    
{
	I2C_Touch_Wait();                                                                       
    I2C2CONbits.ACKDT = 0; // Set hardware to send ACK bit
    I2C2CONbits.ACKEN = 1; // Send ACK bit, will be automatically cleared by hardware when sent  
    while(I2C2CONbits.ACKEN); // Wait until ACKEN bit is cleared, meaning ACK bit has been sent
}
//***********************************************************************************
void I2C_Touch_NACK(void) // Acknowledge Data bit
{
	I2C_Touch_Wait();                                                                       
    I2C2CONbits.ACKDT = 1; // Set hardware to send NACK bit
    I2C2CONbits.ACKEN = 1; // Send NACK bit, will be automatically cleared by hardware when sent  
    while(I2C2CONbits.ACKEN); // Wait until ACKEN bit is cleared, meaning NACK bit has been sent
}
//***********************************************************************************
void I2C_Touch_Write(unsigned char address, char wait_ack)
{
    I2C2TRN = address | 0;				// Send slave address with Read/Write bit cleared
    while (I2C2STATbits.TBF == 1);		// Wait until transmit buffer is empty
	I2C_Touch_Wait();                                                                       
    if (wait_ack) while(I2C2STATbits.ACKSTAT == 1); // Wait until ACK is received  
}
//***********************************************************************************
void I2C_Touch_Read(unsigned char *value, char ack_nack)
{
    I2C2CONbits.RCEN = 1;				// Receive enable
    while (I2C2CONbits.RCEN);			// Wait until RCEN is cleared (automatic)  
    while (!I2C2STATbits.RBF);    		// Wait until Receive Buffer is Full (RBF flag)  
    *value = I2C2RCV;    				// Retrieve value from I2C1RCV
    
    if (!ack_nack)	I2C_Touch_ACK();		// Send ACK			// Do we need to send an ACK or a NACK?  
    else			I2C_Touch_NACK();	// Send NACK
}
//***********************************************************************************
//***********************************************************************************
int I2C_Touch_Check_Present(unsigned char adr)
{
	I2C_Touch_Start();                    
	I2C2TRN = adr;
	I2C_Touch_Wait();
	I2C_Touch_Stop();                    
	return(!I2C2STATbits.ACKSTAT);
}
