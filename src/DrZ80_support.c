/*---------------------------------------------------------------------------
 *	This program is free software; you can redistribute it and/or modify
 *	it under the terms of the GNU General Public License as published by
 *	the Free Software Foundation; either version 2 of the License, or
 *	(at your option) any later version. See also the license.txt file for
 *	additional informations.
 *---------------------------------------------------------------------------
 */

/*
 * Support functions for interfacing with DrZ80
 */

#include "types.h"
#include "main.h"
#include "race-memory.h"

#include "DrZ80_support.h"
#include "neopopsound.h"

#define INT_IRQ 0x01
#define NMI_IRQ 0x08

struct Z80_Regs Z80;

#define Z80_INT()          Z80.regs.Z80_IRQ = INT_IRQ
#define Z80_NMI()          Z80.regs.Z80IF |= NMI_IRQ

unsigned int z80_rebaseSP(unsigned short address)
{
   Z80.regs.Z80SP_BASE = (uintptr_t)&mainram[0x3000];
   Z80.regs.Z80SP = Z80.regs.Z80SP_BASE + address;
   return Z80.regs.Z80SP_BASE + address;
}

unsigned int z80_rebasePC(unsigned short address)
{
   Z80.regs.Z80PC_BASE = (uintptr_t)&mainram[0x3000];
   Z80.regs.Z80PC = Z80.regs.Z80PC_BASE + address;
   return Z80.regs.Z80PC_BASE + address;
}

static void z80_irq_callback(void)
{
   Z80.regs.Z80_IRQ = 0x00;
}

/* Re-bind all host-address fields (PC/SP bases and the I/O callback
 * pointers) of the live Z80 context to the current process image.  Used
 * after loading a savestate, whose stored pointers belong to whatever
 * process wrote the state and are meaningless here. */
void np_zForget(void);
void z80_relink_callbacks(void)
{
   np_zForget();
   Z80.regs.z80_rebasePC     = z80_rebasePC;
   Z80.regs.z80_rebaseSP     = z80_rebaseSP;
   Z80.regs.z80_read8        = z80MemReadB;
   Z80.regs.z80_read16       = z80MemReadW;
   Z80.regs.z80_write8       = DrZ80ngpMemWriteB;
   Z80.regs.z80_write16      = DrZ80ngpMemWriteW;
   Z80.regs.z80_in           = DrZ80ngpPortReadB;
   Z80.regs.z80_out          = DrZ80ngpPortWriteB;
   Z80.regs.z80_irq_callback = z80_irq_callback;
}


/****************************************************************************
 * Reset registers to their initial values
 ****************************************************************************/
void Z80_Reset(void)
{
   np_zForget();
   memset (&Z80, 0, sizeof(struct Z80_Regs));
   Z80.regs.z80_rebasePC=z80_rebasePC;
   Z80.regs.z80_rebaseSP=z80_rebaseSP /* 0 */;
   Z80.regs.z80_read8   =z80MemReadB; /* z80_read8 */
   Z80.regs.z80_read16  =z80MemReadW;
   Z80.regs.z80_write8  =DrZ80ngpMemWriteB;
   Z80.regs.z80_write16 =DrZ80ngpMemWriteW;
   Z80.regs.z80_in      =DrZ80ngpPortReadB;
   Z80.regs.z80_out     =DrZ80ngpPortWriteB;

   Z80.regs.z80_irq_callback=z80_irq_callback;
   Z80.regs.Z80BC = 0013;
   Z80.regs.Z80DE = 0x00D8;
   Z80.regs.Z80HL = 0x014D;

   Z80.regs.Z80PC=Z80.regs.z80_rebasePC(0);
   Z80.regs.Z80SP=Z80.regs.z80_rebaseSP(0xFFFE);

   Z80_Clear_Pending_Interrupts();
}

void Z80_Cause_Interrupt(int type)
{
   if (type == Z80_NMI_INT) 
   {
      Z80_NMI();
   }
   else if (type != Z80_IGNORE_INT)
   {
      Z80_INT();
   }
}

void Z80_Clear_Pending_Interrupts(void)
{
    Z80.regs.Z80_IRQ = 0x00;
}

/****************************************************************************
 * NP37: skipping the Z80's waiting
 *
 * The sound program does its work after each timer interrupt and then goes
 * round and round until the next one. The Z80 runs in long stretches (from
 * one interrupt to the next) during which nothing else can change its
 * memory, so if one whole turn leaves everything exactly as it was
 * (registers, memory, sound chip), all the other turns of that stretch do
 * the same: only the time left over after the whole turns has to be run.
 * The result is the same, instruction by instruction.
 *
 * A turn is proved by running it one instruction at a time with memory
 * functions that take notes. Where the loop lives and how long a turn is are
 * remembered, so the next times the Z80 runs at full speed until it is back
 * there, and only then a single turn is proved again.
 ****************************************************************************/
#include <string.h>
int np_zSkip = 1;                         /* 0 = run everything, to compare */
unsigned np_zSkipT = 0, np_zRunT = 0;     /* T-states skipped / asked for, for the log */
unsigned np_zSteps = 0, np_zFound = 0, np_zTurn = 0;

#define ZN_REGS  0x44                     /* bytes of DrZ80 up to HL' */
#define ZN_STACK 64                       /* return addresses and saved registers above SP */
typedef struct { unsigned char regs[ZN_REGS]; unsigned short ifim; unsigned int i; unsigned char stack[ZN_STACK]; } ZN_STATE;
static unsigned int zn_spMax;             /* highest SP seen in the turn */
static struct
{
   int ok, steps, period, miss, lead;     /* the loop: instructions and T-states of a turn, T-states of work before it */
   unsigned int lo, hi, sp;               /* where it is, and its stack level */
} zn;
static int zn_dirty, zn_bad;              /* notes of the turn under test */
static SoundChip zn_tone, zn_noise;
static int zn_wait = 0, zn_back = 1;      /* stretches to leave alone after a failure */

static void zn_write8(unsigned char d, unsigned short a)
{
   if (a < 0x4000) { if (mainram[0x3000 + a] != d) zn_dirty = 1; }
   else if (a == 0x8000) { if (cpuram[0xBC] != d) zn_dirty = 1; }
   else if (a == 0xC000) zn_bad = 1;      /* interrupts the main CPU */
   DrZ80ngpMemWriteB(d, a);
}
static void zn_write16(unsigned short d, unsigned short a)
{
   if (a < 0x3fff) { if (mainram[0x3000 + a] != (d & 255) || mainram[0x3001 + a] != (d >> 8)) zn_dirty = 1; }
   else if (a == 0x4000 || a == 0x4001) ;
   else zn_bad = 1;
   DrZ80ngpMemWriteW(d, a);
}
static void zn_hooks(int on)
{
   Z80.regs.z80_write8  = on ? zn_write8 : DrZ80ngpMemWriteB;
   Z80.regs.z80_write16 = on ? zn_write16 : DrZ80ngpMemWriteW;
}
static void zn_save(ZN_STATE *s)
{
   memcpy(s->regs, &Z80.regs, ZN_REGS);
   s->ifim = Z80.regs.Z80IF | (Z80.regs.Z80IM << 8);
   s->i = Z80.regs.Z80I;
   memcpy(s->stack, (const void *)Z80.regs.Z80SP, ZN_STACK);
   zn_spMax = Z80.regs.Z80SP;
}
static int zn_same(const ZN_STATE *s)
{
   return *(const unsigned int *)s->regs == Z80.regs.Z80PC && !memcmp(s->regs, &Z80.regs, ZN_REGS)
      && s->ifim == (Z80.regs.Z80IF | (Z80.regs.Z80IM << 8)) && s->i == Z80.regs.Z80I;
}
#define ZN_EVENT() (Z80.regs.Z80_IRQ || (Z80.regs.Z80IF & NMI_IRQ))
/* the bytes of the stack that a turn may use must be the same too: the same
 * function called from two places looks alike except for where it returns */
static int zn_sameStack(const ZN_STATE *s, int depth)
{
   return depth <= ZN_STACK && !memcmp(s->stack, (const void *)Z80.regs.Z80SP, depth);
}
/* one instruction; returns its T-states, 0 if the CPU halted */
static inline int zn_step(void) { np_zSteps++; return -DrZ80Run(&Z80.regs, 0); }

/* look for a turn that changes nothing */
static int zn_prove(int *left, int budget, int move)
{
   static ZN_STATE at;
   int steps = 0, period = 0, c, ok = 0, depth;
   unsigned int lo = Z80.regs.Z80PC, hi = lo, sp = Z80.regs.Z80SP;
   zn_hooks(1);
   zn_dirty = zn_bad = 0;
   zn_save(&at); zn_tone = toneChip; zn_noise = noiseChip;
   while (budget--)
   {
      if (ZN_EVENT()) break;
      c = zn_step();
      if (c <= 0) { *left = -1; break; }
      *left -= c; period += c; steps++;
      if (*left < 0) break;
      if (Z80.regs.Z80SP > zn_spMax) zn_spMax = Z80.regs.Z80SP;
      if (Z80.regs.Z80SP < sp) sp = Z80.regs.Z80SP;
      if (Z80.regs.Z80PC < lo) lo = Z80.regs.Z80PC;
      else if (Z80.regs.Z80PC > hi) hi = Z80.regs.Z80PC;
      if (zn_same(&at))
      {
         depth = (int)(zn_spMax - Z80.regs.Z80SP) + 2;
         if (!zn_dirty && !zn_bad && zn_sameStack(&at, depth) && !memcmp(&zn_tone, &toneChip, sizeof(toneChip)) && !memcmp(&zn_noise, &noiseChip, sizeof(noiseChip)))
         {
            ok = 1;
            break;
         }
         zn_dirty = zn_bad = 0; steps = period = 0;
         zn_save(&at); zn_tone = toneChip; zn_noise = noiseChip;
         lo = hi = Z80.regs.Z80PC; sp = Z80.regs.Z80SP;
      }
      else if (steps >= move)
      {
         /* the start may not have been inside the loop: try from here */
         move *= 2; steps = period = 0;
         zn_dirty = zn_bad = 0;
         zn_save(&at); zn_tone = toneChip; zn_noise = noiseChip;
         lo = hi = Z80.regs.Z80PC; sp = Z80.regs.Z80SP;
      }
   }
   zn_hooks(0);
   if (!ok) return 0;
   zn.ok = 1; zn.steps = steps; zn.period = period; zn.miss = 0;
   zn.lo = lo; zn.hi = hi; zn.sp = sp;
   np_zFound++; np_zTurn = steps;
   return 1;
}
static int zn_run(int left)
{
   /* DrZ80Run goes on while the count is not negative */
   const int total = left;
   /* an interrupt that is waiting and will not be taken right now: DrZ80 only
    * looks at it when it is entered (or on EI), so this stretch must not be cut */
   if (Z80.regs.Z80_IRQ && (!(Z80.regs.Z80IF & 1) || (Z80.regs.Z80IF & NMI_IRQ))) return left;
   if (zn.ok)
   {
      int fails = 0, chunk = 256;
      while (left > chunk + zn.period * 3)
      {
         left -= chunk - DrZ80Run(&Z80.regs, chunk);
         if (left < 0) return left;
         chunk = 256;
         if (Z80.regs.Z80PC - zn.lo <= zn.hi - zn.lo && Z80.regs.Z80SP - zn.sp < 32)
         {
            int lead = total - left;
            if (zn_prove(&left, zn.steps + 2, zn.steps + 2)) { zn.lead = lead; goto found; }
            if (left < 0) return left;
            if (++fails == 4) break;
         }
      }
      if (++zn.miss > 60) { zn.ok = 0; zn_wait = 0; }
      return left;
   }
   if (zn_wait > 0) { zn_wait--; return left; }
   {
      /* nothing known: the waiting is at the end of the stretch */
      int chunk = left > 6000 ? left - 4000 : left / 3;
      int lead;
      left -= chunk - DrZ80Run(&Z80.regs, chunk);
      if (left < 0) return left;
      lead = total - left;
      if (!zn_prove(&left, 700, 8))
      {
         zn_wait = zn_back;
         if (zn_back < 64) zn_back *= 2;
         return left;
      }
      zn_back = 1; zn.lead = lead;
   }
found:
   {
      int k = left / zn.period;
      np_zSkipT += k * zn.period;
      return left - k * zn.period;
   }
}
void np_zForget(void) { zn.ok = 0; zn_wait = 0; zn_back = 1; }

/****************************************************************************
 * Execute IPeriod T-states. Return number of T-states really executed
 ****************************************************************************/
int Z80_Execute(int cycles)
{
    int left = cycles;
    Z80.regs.cycles = cycles;
    np_zRunT += cycles;
    if (np_zSkip && cycles > 1000) left = zn_run(cycles);
    if (left >= 0) DrZ80Run(&Z80.regs, left);
    return cycles; /* (cycles-Z80.regs.cycles); */
}
