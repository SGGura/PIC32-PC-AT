#ifndef SOUND_H
#define	SOUND_H

void Init_Sound(void);
void SetSound(int set);
/* PC speaker: port 61h value, 8253 channel 2 mode and reload (1..65536) */
void Speaker_Update(uint8_t port61, uint8_t ch2_mode, uint32_t ch2_reload);
void Speaker_Beep(void);	/* BIOS beep, non-blocking */
void Speaker_Poll(void);	/* main loop: ends the BIOS beep */
void Beep(unsigned int time);

#endif	/* SOUND_H */

