#ifndef UART_H
#define  UART_H
#include <stdbool.h>                    
#include <stdint.h>
#include <p32xxxx.h>

#define FLAG_UART             0xaa

#define LEN_COMMAND 50

#define PUTS_UART(string) \
    { \
        char *str = (string); \
        while (*str) \
        { \
            U4TXREG = *str; \
            while (!U4STAbits.TRMT); \
            ++str; \
        } \
    }

typedef struct
{
    bool ready;
    int Counter;
    char Buffer[LEN_COMMAND];
}Command_;
extern Command_ UART_Command;

void Init_UART(void);
void PutS_UART(char *String);
void Put_UART(unsigned char byte);
void UART_add(char sym);
bool UART_get(char *sym);
void UART_Write(char data); 
int UART_stat(void);
int UART_RxByte(void);			/* next received byte, -1 if none */
uint32_t UART_RxLost(void);		/* bytes dropped (ring full / overrun) */
void Check_Command_UART(void);
bool  Ready_USB(void);
void Check_USB(void);
bool GetStatPower_USB(void);
bool GetStatUSB(void);
void putch_UART(unsigned char byte);

#endif
