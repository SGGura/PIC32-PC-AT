#ifndef Touch_I2C_H
#define Touch_I2C_H

void I2C_Touch_Init(void);  
void I2C_Touch_Stop(void);
void I2C_Touch_Start(void);
void I2C_Touch_Wait(void);
void I2C_Touch_RStart(void);
void I2C_Touch_ACK(void);
void I2C_Touch_NACK(void);

void I2C_Touch_Write(unsigned char address, char wait_ack);
void I2C_Touch_Read(unsigned char *value, char ack_nack);
int I2C_Touch_Check_Present(unsigned char adr);

void I2C_Touch_Read_Buf(unsigned char adr, char *buf, int n);
#endif