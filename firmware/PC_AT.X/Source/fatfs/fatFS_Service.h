#ifndef FATFS_SERVICE_H
#define	FATFS_SERVICE_H

typedef struct
{
    char CurrentDIR[100];
    int Active_Drive;
    bool SD_Present;
    bool Enable_SD;
    bool NAND_Mount;
}Config_FS_;
extern Config_FS_ Config_FS;


void wInitCard(char mount);
void Check_Init_SD_Card(void);
void Mount_FileSystem(void);
void Deinit_SD(void);
bool FileSestem_Present(void);
bool SD_CARD_Present(void);
void Set_Mode_FS(char tmp);
int GetFreeSpaceMemory(unsigned int *Free, unsigned int *All);
bool Check_NAND(void);
bool Check_SD(void);
void Enable_SD_CARD(bool en);
/* Card-detect is debounced in the Timer8 ISR, but (un)mounting is done here,
 * in main context, so it can never interleave with f_read/f_write. */
void SD_Service(void);
/* Bumped on every (un)mount; open FIL objects from older generations are stale. */
unsigned int SD_MountGeneration(void);

#endif	/* FATFS_SERVICE_H */

