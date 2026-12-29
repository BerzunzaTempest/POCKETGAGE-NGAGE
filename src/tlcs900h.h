/*---------------------------------------------------------------------------
 *	This program is free software; you can redistribute it and/or modify
 *	it under the terms of the GNU General Public License as published by
 *	the Free Software Foundation; either version 2 of the License, or
 *	(at your option) any later version. See also the license.txt file for
 *	additional informations.
 *---------------------------------------------------------------------------

 * tlcs900h.h: interface for the tlcs900h class.
 */

#ifndef AFX_TLCS900H_H
#define AFX_TLCS900H_H

#include <time.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


extern unsigned char *rasterY;
/* NP36: the CPU's state in one structure. The ARM code then reaches every
 * field from one base address (one literal per function) instead of one
 * literal per variable, which saves loads in every instruction handler. The
 * old names stay as macros. */
struct np_cpuState
{
  unsigned char *my_pc;
  unsigned int pc, sr;          /* NP36: pc = PC at my_pc == pcBase */
  unsigned char *pcBase;
  int memoryCycles;
  /* NP37: everything the instruction loop must look at, in one word: a level
   * waiting, HALT / wait loop, DMA time to add. Usually all zero. */
  union { unsigned int all; struct { unsigned char pend, halted; unsigned short dma; } f; } attn;
  unsigned int mem, memL;
  unsigned char *regB;
  unsigned short *regW;
  unsigned int *regL;
  unsigned short memW;
  unsigned char memB, opcode, lastbyte, F2;
  unsigned char *cregsB[8];
  unsigned short *cregsW[8];
  unsigned int *cregsL[8];
  unsigned int r[23];
  int state, checkstate, tlcsClockMulti;
  unsigned char pendingInterrupts[7][4];
};
extern struct np_cpuState np_c;
#define gen_regsPC (np_c.pc)
#define gen_regsSR (np_c.sr)
#define F2 (np_c.F2)
#define gen_regsXWA0 (np_c.r[0])
#define gen_regsXBC0 (np_c.r[1])
#define gen_regsXDE0 (np_c.r[2])
#define gen_regsXHL0 (np_c.r[3])
#define gen_regsXWA1 (np_c.r[4])
#define gen_regsXBC1 (np_c.r[5])
#define gen_regsXDE1 (np_c.r[6])
#define gen_regsXHL1 (np_c.r[7])
#define gen_regsXWA2 (np_c.r[8])
#define gen_regsXBC2 (np_c.r[9])
#define gen_regsXDE2 (np_c.r[10])
#define gen_regsXHL2 (np_c.r[11])
#define gen_regsXWA3 (np_c.r[12])
#define gen_regsXBC3 (np_c.r[13])
#define gen_regsXDE3 (np_c.r[14])
#define gen_regsXHL3 (np_c.r[15])
#define gen_regsXIX (np_c.r[16])
#define gen_regsXIY (np_c.r[17])
#define gen_regsXIZ (np_c.r[18])
#define gen_regsXSP (np_c.r[19])
#define gen_regsSP (np_c.r[20])
#define gen_regsXSSP (np_c.r[21])
#define gen_regsXNSP (np_c.r[22])

extern int timer0, timer1, timer2, timer3;
extern unsigned char ldcRegs[64];
extern int setting_ngp_language;

#define XWA0	0
#define XBC0	1
#define XDE0	2
#define XHL0	3
#define XWA1	4
#define XBC1	5
#define XDE1	6
#define XHL1	7
#define XWA2	8
#define XBC2	9
#define XDE2	10
#define XHL2	11
#define XWA3	12
#define XBC3	13
#define XDE3	14
#define XHL3	15
#define XIX		16
#define XIY		17
#define XIZ		18
#define XSP		19
#define PC		20
#define SR		21
#define XSSP	22
#define XNSP	23
/* initialize registers, etc.. */
void tlcs_init(void);
void tlcs_reinit(void);
/* execute interrupt */
void tlcs_interrupt_wrapper(int irq);
void tlcs_execute(int cycles, int skipRender); /* skipRender != 0: run the frame but render no video */

/* Real-time clock determinism (see tlcs900h.c). rtc_reset captures the base
 * time; rtc_tick_frame advances the emulated clock once per frame. */
extern int      rtc_deterministic;
extern time_t   rtc_base_time;
extern uint32_t rtc_frame_counter;
void rtc_reset(void);
void rtc_tick_frame(void);

#ifdef __cplusplus
}
#endif

#endif /* !defined(AFX_TLCS900H_H) */
