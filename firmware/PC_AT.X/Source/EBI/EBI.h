#ifndef EBI_H
#define EBI_H
#include <stdbool.h>
//#define CS_TFT              0x20000000                  // Физический адрес CS TFT
#define ADR_TFT_DATA        (0xE0000000 + 0b0000000001000000)
#define ADR_TFT_COMMAND     (0xE0000000 + 0b0000000000000000)
#define ADR_FPGA            (0xE0000000 + 0b0001000000100000)
#define ADR_FPGA_REST_ADR   (0xE0000000 + 0b0001000000000000)

extern volatile unsigned char  *TFT_Data;
extern volatile volatile unsigned char  *TFT_Command;

void Init_EBI(void);
void Set_Fast_Speed_EBI(bool en);

#endif

