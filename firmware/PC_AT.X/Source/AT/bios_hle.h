#ifndef BIOS_HLE_H
#define BIOS_HLE_H

#include <stdint.h>
#include <stdbool.h>

void AT_BiosInstallIVT(void);
void AT_BiosInitBDA(void);
/* Mandatory POST: real conventional RAM test + "xxx KB OK" on CGA. */
void AT_BiosPostMemTest(void);
bool AT_BiosIsHLEVector(int int_num);
void AT_BiosHLE(int int_num);

/* Put a ready ASCII/scan pair into the BDA keyboard buffer. */
void AT_KbdPut(uint8_t ascii, uint8_t scan);
int  AT_KbdHasKey(void);

/* After AT_BiosHLE(): what to do with the interrupt frame.
 *  0 = normal IRET (pop IP/CS/FLAGS, merge CF/ZF)
 *  1 = retry: keep the frame, re-enter the same BIOS stub (INT 16h wait)
 *  2 = CS:IP was replaced (Ctrl+Alt+Del): do not touch it */
#define HLE_IRET   0
#define HLE_RETRY  1
#define HLE_JUMP   2
uint8_t AT_BiosHLEAction(void);
/* POST screen kept while DOS boots (paced diskette, DOS output dropped) */
extern uint8_t at_post_boot;
/* INT 21h AX=4B00 right after POST: the first program clears the screen */
void AT_BiosOnExec(uint32_t name_addr);

#endif
