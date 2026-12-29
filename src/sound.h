/*---------------------------------------------------------------------------
 *	This program is free software; you can redistribute it and/or modify
 *	it under the terms of the GNU General Public License as published by
 *	the Free Software Foundation; either version 2 of the License, or
 *	(at your option) any later version. See also the license.txt file for
 *	additional informations.
 *---------------------------------------------------------------------------
 */

/* sound.h: interface for the sound class. */

#ifndef AFX_SOUND_H
#define AFX_SOUND_H

#include "types.h"
#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

/* General sound system functions */
void soundStep(int cycles);

#define NUM_CHANNELS 32

/* Neogeo pocket sound functions */
void ngpSoundStart(void);
void ngpSoundExecute(void);
void ngpSoundOff(void);
void ngpSoundControl(unsigned int addr, unsigned char data);   /* NP41 */
#define NP_SNDEVS 24   /* NP42 */
struct np_sndEv { unsigned int pc; unsigned char what, data; };
extern struct np_sndEv np_sndEv[NP_SNDEVS];
extern unsigned np_sndEvN, np_sndEvLost, np_vcCode[8];
extern int np_vcN, np_vcLeft;
void np_sndTrace(int what, unsigned int data);
void np_voiceStart(void);
void ngpSoundInterrupt(void);

#ifdef __cplusplus
}
#endif

#endif /* !defined(AFX_SOUND_H) */
