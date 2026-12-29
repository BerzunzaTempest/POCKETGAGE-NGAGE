/* Flavor modified sound.c and sound.h from NEOPOP
 *  which was originally based on sn76496.c from MAME
 *  some ideas also taken from NeoPop-SDL code

 *---------------------------------------------------------------------------
 * Originally from
 * NEOPOP : Emulator as in Dreamland
 *
 * Copyright (c) 2001-2002 by neopop_uk
 *---------------------------------------------------------------------------

 *---------------------------------------------------------------------------
 *	This program is free software; you can redistribute it and/or modify
 *	it under the terms of the GNU General Public License as published by
 *	the Free Software Foundation; either version 2 of the License, or
 *	(at your option) any later version. See also the license.txt file for
 *	additional informations.
 *---------------------------------------------------------------------------
 */


/************************************************************************
 *                                                                      *
 *	Portions, but not all of this source file are based on MAME v0.60	*
 *	File "sn76496.c". All copyright goes to the original author.		*
 *	The remaining parts, including DAC processing, by neopop_uk			*
 *                                                                      *
 ************************************************************************/

#include "types.h"

#include <string.h>

#include "neopopsound.h"
#include "neopop_blip.h"

/* ============================================================================= */

SoundChip toneChip;
SoundChip noiseChip;

/* ==== DAC */

int fixsoundmahjong;

/* ============================================================================= */

#define SOUNDCHIPCLOCK	(3072000)	/* Unverified / sounds correct */

#define MAX_OUTPUT 0x7fff
#define STEP 0x10000		/* Fixed point adjuster */

#define MAX_OUTPUT_STEP 0x7fff0000
#define STEP_SHIFT 16

static uint32_t VolTable[16];
static uint32_t UpdateStep = 0;	/* Number of steps during one sample. */

/* Formulas for noise generator */
/* bit0 = output */

/* noise feedback for white noise mode (verified on real SN76489 by John Kortink) */
#define FB_WNOISE 0x14002	/* (16bits) bit16 = bit0(out) ^ bit2 ^ bit15 */

/* noise feedback for periodic noise mode */
#define FB_PNOISE 0x08000	/* 15bit rotate */

/* noise generator start preset (for periodic noise) */
#define NG_PRESET 0x0f35

#define max(a,b) (a>b?a:b)
#define min(a,b) (a<b?a:b)

/* ============================================================================= */

/* ============================================================================= */

static uint16_t sample_chip_noise(void)
{
   int vol3 = 0;
   unsigned int out;
   int left;

   /* vol[] keeps track of how long each square wave stays */
   /* in the 1 position during the sample period. */
   if (noiseChip.Volume[3])
   {
      left = STEP;
      do
      {
         int nextevent = min(noiseChip.Count[3],left);

         if (noiseChip.Output[3])
            vol3 += noiseChip.Count[3];
         noiseChip.Count[3] -= nextevent;
         if (noiseChip.Count[3] <= 0)
         {
            if (noiseChip.RNG & 1)
               noiseChip.RNG ^= noiseChip.NoiseFB;
            noiseChip.RNG >>= 1;
            noiseChip.Output[3] = noiseChip.RNG & 1;
            noiseChip.Count[3] += noiseChip.Period[3];
            if (noiseChip.Output[3])
               vol3 += noiseChip.Period[3];
         }
         if (noiseChip.Output[3])
            vol3 -= noiseChip.Count[3];

         left -= nextevent;
      } while (left > 0);
   }
   out = vol3 * noiseChip.Volume[3];

   if (out > MAX_OUTPUT_STEP)
      out = MAX_OUTPUT_STEP;

   return out>>STEP_SHIFT;
}

/* ============================================================================= */

/* One-pole DC-blocking high-pass removes the PSG's DC offset so the output is
 * centered (matching the Mednafen/beetle-ngp reference) instead of unipolar.
 * y[n] = x[n] - x[n-1] + R*y[n-1]. R is set from the sample rate in sound_init
 * to hold a ~10 Hz corner (below all musical content, so bass is preserved)
 * regardless of the selected output rate: R = exp(-2*pi*fc/fs). A double
 * accumulator avoids the fixed-point truncation bias that would otherwise
 * reintroduce a DC offset. */
/* NP05: integer version (no floating point on the N-Gage, and soft-float
 * cost ~5 ms per frame): R in Q15, y kept with 6 extra fraction bits. */
static int dcblock_xprev = 0;
static int dcblock_yq = 0;            /* y << 6 */
static int dcblock_rq = 32511;        /* exp(-2*pi*10/8000) in Q15; set in sound_init */

/* NP37: the same sound, channel by channel for the whole frame instead of
 * all channels sample by sample. A silent tone channel only needs its state
 * at the end, which takes one division instead of a loop per sample (many
 * games leave unused channels at the highest frequency, 24 turns a sample). */
#define NP_SNDMAX 400
static unsigned int np_mix[NP_SNDMAX];
static void np_toneBlock(int c, int n)
{
   unsigned int *o = np_mix, *e = np_mix + n;
   const int period = toneChip.Period[c];
   const unsigned int v = toneChip.Volume[c];
   int count = toneChip.Count[c], on = toneChip.Output[c];
   if (!v)
   {
      count -= n * STEP;
      if (count <= 0)
      {
         unsigned int k = (unsigned int)(-count) / (unsigned int)period + 1;
         count += (int)(k * period);
         on ^= k & 1;
      }
   }
   else while (o < e)
   {
      int left = count - STEP;
      if (left > 0)
      {
         /* no change of the wave during this sample */
         count = left;
         if (on) *o += STEP * v;
      }
      else
      {
         int vol = on ? count : 0;
         count = left;
         while (count <= 0)
         {
            count += period;
            if (count > 0)
            {
               on ^= 1;
               if (on) vol += period;
               break;
            }
            count += period;
            vol += period;
         }
         if (on) vol -= count;
         *o += vol * v;
      }
      o++;
   }
   toneChip.Count[c] = count;
   toneChip.Output[c] = on;
}

void sound_update(uint16_t* chip_buffer, int length_bytes)
{
   int left = length_bytes >> 1; /* words */
   while (left)
   {
      int n = left > NP_SNDMAX ? NP_SNDMAX : left, i;
      int yq = dcblock_yq, xprev = dcblock_xprev;
      const int rq = dcblock_rq, noise = noiseChip.Volume[3] != 0;
      left -= n;
      memset(np_mix, 0, n * sizeof(np_mix[0]));
      np_toneBlock(0, n);
      np_toneBlock(1, n);
      np_toneBlock(2, n);
      for (i = 0; i < n; i++)
      {
         /* Mix a mono track out of: (Tone + Noise) >> 1, then remove DC. */
         unsigned int out = np_mix[i];
         int x, s;
         if (out > MAX_OUTPUT_STEP) out = MAX_OUTPUT_STEP;
         x = out >> STEP_SHIFT;
         if (noise) x += sample_chip_noise();
         x >>= 1;
         yq = ((x - xprev) << 6) + (int)(((long long)yq * rq) >> 15);
         xprev = x;
         s = (yq + (yq >= 0 ? 32 : -32)) >> 6;
         if (s >  32767) s =  32767;
         if (s < -32768) s = -32768;
         *(chip_buffer++) = (uint16_t)(int16_t)s;
      }
      dcblock_yq = yq;
      dcblock_xprev = xprev;
   }
}

/* ============================================================================= */

void WriteSoundChip(SoundChip* chip, uint8_t data)
{
	/* Command */
	if (data & 0x80)
	{
		int r = (data & 0x70) >> 4;
		int c = r>>1;

		chip->LastRegister = r;
		chip->Register[r] = (chip->Register[r] & 0x3f0) | (data & 0x0f);

		switch(r)
      {
         case 0:	/* tone 0 : frequency */
         case 2:	/* tone 1 : frequency */
         case 4:	/* tone 2 : frequency */
            chip->Period[c] = UpdateStep * chip->Register[r];
            if (chip->Period[c] == 0)
               chip->Period[c] = UpdateStep;
            if (r == 4)
            {
               /* update noise shift frequency */
               if ((chip->Register[6] & 0x03) == 0x03)
                  chip->Period[3] = chip->Period[2]<<1;
            }
            break;

         case 1:	/* tone 0 : volume */
         case 3:	/* tone 1 : volume */
         case 5:	/* tone 2 : volume */
         case 7:	/* noise  : volume */
            chip->Volume[c] = VolTable[data & 0xF];
            break;

         case 6:	/* noise  : frequency, mode */
            {
               int n = chip->Register[6];
               chip->NoiseFB = (n & 4) ? FB_WNOISE : FB_PNOISE;
               n &= 3;
               /* N/512,N/1024,N/2048,Tone #2 output */
               chip->Period[3] = (n == 3) ? 2 * chip->Period[2] : (UpdateStep << (5+n));

               /* reset noise shifter */
               chip->RNG = NG_PRESET;
               chip->Output[3] = chip->RNG & 1;

            }
            break;
      }
	}
	else
	{
		int r = chip->LastRegister;
		int c = r/2;

		switch (r)
      {
         case 0:	/* tone 0 : frequency */
         case 2:	/* tone 1 : frequency */
         case 4:	/* tone 2 : frequency */
            chip->Register[r] = (chip->Register[r] & 0x0f) | ((data & 0x3f) << 4);
            chip->Period[c] = UpdateStep * chip->Register[r];
            if (chip->Period[c] == 0) chip->Period[c] = UpdateStep;
            if (r == 4)
            {
               /* update noise shift frequency */
               if ((chip->Register[6] & 0x03) == 0x03)
                  chip->Period[3] = chip->Period[2]<<1;
            }
            break;
      }
	}
}

/* ============================================================================= */

/* NP41: the voice channel (DAC). Until 1.53 each byte written was repeated 5
 * or 6 times (44100 Hz of output); here the output is 8000 Hz, so voices came
 * out 5.5 times too slow and low: a rumble the phone's speaker cannot play.
 * Now the bytes wait in a queue and are played at the speed the game sends
 * them: exactly as recorded when that is 8000 Hz (the usual), converted
 * otherwise. */
unsigned int np_dacT = 0;            /* states run since the last dac_update */
int np_dacAdd = 0;                   /* moment of a transfer made by a timer, after np_dacT; 0 = by the program */
int np_dacDmaPer = 0;                /* states between those transfers */
unsigned np_dacCount = 0, np_dacByDma = 0, np_dacDry = 0;   /* for the log */
int np_dacPer = 768;
#define NP_DACQ 2048
static short np_dacQ[NP_DACQ];
static unsigned int np_dacW = 0, np_dacR0 = 0;   /* written, read */
static int np_dacFrac = 0, np_dacV = 0, np_dacQuiet = 0, np_dacGo = 0;
static unsigned int np_dacFirst = 0, np_dacLast = 0, np_dacRun = 0;   /* moments (np_dacBase + np_dacT) of a steady run and its length */
static unsigned int np_dacBase = 0, np_dacPairT = 0;
static unsigned char np_dacL = 0x80, np_dacR = 0x80, np_dacSeen = 0;   /* 1 left, 2 right used lately */

static void np_dacPut(void)
{
   unsigned int t = np_dacBase + np_dacT + np_dacAdd;
   int v;
   if (np_dacSeen == 3) v = (np_dacL + np_dacR - 0x100) << 7;
   else v = ((np_dacSeen == 2 ? np_dacR : np_dacL) - 0x80) << 8;
   np_dacCount++;
   if (np_dacAdd) { np_dacByDma++; np_dacPer = np_dacDmaPer; np_dacRun = 0; }
   else
   {
      /* written by the program: the speed is measured */
      if (!np_dacRun || t - np_dacLast > 6144000) np_voiceStart();   /* NP42: a second without voices */
      if (!np_dacRun || t - np_dacLast > 4000) { np_dacFirst = t; np_dacRun = 0; }
      np_dacRun++;
      np_dacLast = t;
      if (np_dacRun >= 16)
      {
         int per = (int)((t - np_dacFirst) / (np_dacRun - 1));
         np_dacPer = per < 96 ? 96 : per;
         if (np_dacRun >= 2000) { np_dacFirst += (t - np_dacFirst) / 2; np_dacRun = (np_dacRun + 1) / 2; }
      }
   }
   if (np_dacW - np_dacR0 >= NP_DACQ) np_dacR0++;
   np_dacQ[np_dacW++ & (NP_DACQ - 1)] = (short)v;
}
void dac_writeL(unsigned char data)
{
   if (neopop_audio_accurate)
   {
      /* In band-limited mode the DAC change is emitted as a Blip transition at
       * the current timestamp. */
      neopop_blip_dac(data);
      return;
   }
   np_dacL = data;
   np_dacSeen |= 1;
   np_dacPairT = np_dacBase + np_dacT + np_dacAdd + 1;
   np_dacPut();
}
void dac_writeR(unsigned char data)
{
   if (neopop_audio_accurate) return;
   np_dacR = data;
   np_dacSeen |= 2;
   if (np_dacPairT == np_dacBase + np_dacT + np_dacAdd + 1 && np_dacW != np_dacR0)
   {
      /* both sides at once: one sample */
      np_dacPairT = 0;
      np_dacQ[(np_dacW - 1) & (NP_DACQ - 1)] = (short)((np_dacL + np_dacR - 0x100) << 7);
   }
   else np_dacPut();
}
static void np_dacMix(uint16_t *o, int v)
{
   int s = (int)(int16_t)*o + v;
   if (s >  32767) s =  32767;
   if (s < -32768) s = -32768;
   *o = (uint16_t)(int16_t)s;
}
void dac_update(uint16_t* dac_buffer, int length_bytes)
{
   int n = length_bytes >> 1, have = (int)(np_dacW - np_dacR0), i = 0, step, v = np_dacV;
   np_dacBase += np_dacT;
   np_dacT = 0;
   if (n <= 0) return;
   if (!have)
   {
      np_dacGo = 0; np_dacFrac = 0;
      if (++np_dacQuiet > 30) np_dacSeen = 0;
      /* nothing left: the level goes back to the middle */
      for (; i < n && v; i++)
      {
         np_dacMix(dac_buffer + i, v);
         v = v > 32 ? v - (v >> 5) : v < -32 ? v + (-v >> 5) : 0;
      }
      np_dacV = v;
      return;
   }
   np_dacQuiet = 0;
   step = np_dacPer >= 752 && np_dacPer <= 776 ? 256 : 768 * 256 / np_dacPer;   /* of the queue for each output sample, 24.8 */
   if (step < 1) step = 1;
   if (!np_dacGo)
   {
      /* it starts: late enough for the queue not to run dry (6 samples) */
      int wait = n - (have << 8) / step + 6;
      np_dacGo = 1;
      for (; i < n && i < wait; i++) if (v) np_dacMix(dac_buffer + i, v);
   }
   for (; i < n; i++)
   {
      if (step == 256 && !np_dacFrac)
      {
         if (np_dacW == np_dacR0) { np_dacDry++; }
         else
         {
            v = np_dacQ[np_dacR0++ & (NP_DACQ - 1)];
            if (np_dacW - np_dacR0 > 320 && !(i & 63)) np_dacR0++;   /* too late: catch up little by little */
         }
         np_dacMix(dac_buffer + i, v);
      }
      else
      {
         int left = step, acc = 0;
         while (left > 0)
         {
            int room = 256 - np_dacFrac, k = room < left ? room : left;
            if (np_dacW == np_dacR0) { acc += v * left; np_dacFrac = 0; np_dacDry++; break; }
            v = np_dacQ[np_dacR0 & (NP_DACQ - 1)];
            acc += v * k;
            left -= k;
            np_dacFrac += k;
            if (np_dacFrac >= 256) { np_dacFrac = 0; np_dacR0++; }
         }
         if (np_dacW - np_dacR0 > 640 && !(i & 31)) np_dacR0++;
         np_dacMix(dac_buffer + i, acc / step);
      }
   }
   np_dacV = v;
}
static void np_dacReset(void)
{
   np_dacT = np_dacBase = np_dacW = np_dacR0 = np_dacRun = np_dacPairT = 0;
   np_dacAdd = np_dacFrac = np_dacV = np_dacQuiet = np_dacGo = 0;
   np_dacPer = 768; np_dacL = np_dacR = 0x80; np_dacSeen = 0;
}
/* NP41: 0xB8 = 0xAA: the tone chip is off (the voice channel is used) */
void np_psgReset(void)
{
   int i;
   for (i = 0; i < 4; i++) toneChip.Volume[i] = noiseChip.Volume[i] = 0;
   for (i = 1; i < 8; i += 2) toneChip.Register[i] = noiseChip.Register[i] = 0x0F;
}

/*============================================================================= */

/*Resets the sound chips, also used whenever sound options are changed */
void sound_init(int SampleRate)
{
	int i;
	int out;   /* NP05: integer */

	/* the base clock for the tone generators is the chip clock divided by 16; */
	/* for the noise generator, it is clock / 256. */
	/* Here we calculate the number of steps which happen during one sample */
	/* at the given sample rate. No. of events = sample rate / (clock/16). */
	/* STEP is a multiplier used to turn the fraction into a fixed point */
	/* number. */
	UpdateStep = (uint32_t)(((unsigned long long)STEP * SampleRate * 16) / SOUNDCHIPCLOCK);   /* NP05: integer */

	/* DC-blocker pole for a ~10 Hz corner at the chosen rate: R = exp(-2*pi*fc/fs).
	 * Precomputed for the supported rates so this stays free of a libm dependency
	 * (the band-limited path was deliberately kept libm-free). Falls back to the
	 * 44100 value for any unexpected rate. */
	/* NP05: Q15 values of exp(-2*pi*10/fs) */
	if (SampleRate <= 8000)
		dcblock_rq = 32511;
	else if (SampleRate <= 11025)
		dcblock_rq = 32581;
	else if (SampleRate <= 22050)
		dcblock_rq = 32675;
	else
		dcblock_rq = 32721;
	dcblock_xprev = 0;
	dcblock_yq = 0;

	/* Initialise Left Chip */
	memset(&toneChip, 0, sizeof(SoundChip));

	/* Initialise Right Chip */
	memset(&noiseChip, 0, sizeof(SoundChip));

	/* Default register settings */
	for (i = 0;i < 8;i+=2)
	{
		toneChip.Register[i] = 0;
		toneChip.Register[i + 1] = 0x0f;	/* volume = 0 */
		noiseChip.Register[i] = 0;
		noiseChip.Register[i + 1] = 0x0f;	/* volume = 0 */
	}

	for (i = 0;i < 4;i++)
	{
		toneChip.Output[i] = 0;
		toneChip.Period[i] = toneChip.Count[i] = UpdateStep;
		noiseChip.Output[i] = 0;
		noiseChip.Period[i] = noiseChip.Count[i] = UpdateStep;
	}

	/* Build the volume table */
	out = MAX_OUTPUT / 3;

	/* build volume table (2dB per step) */
	for (i = 0;i < 15;i++)
	{
		VolTable[i] = (uint32_t)out;
		out = (int)(((long long)out * 52057) >> 16);	/* NP05: /1.258925412 (2 dB) in integers */
	}
	VolTable[15] = 0;

	np_dacReset();

	/* Initialise the band-limited (accurate) path as well; it is only used
	 * when neopop_audio_accurate is set, but keeping it in sync here means a
	 * mid-game quality switch starts from a clean state. */
	neopop_blip_init(SampleRate);
}

/* ============================================================================= */

/* NP37 (test): empties the DAC queue, so that each run starts alike */
void system_sound_dacClear(void)
{
   np_dacReset();
   dcblock_xprev = dcblock_yq = 0;
}

void system_sound_chipreset(int sample_rate)
{
   /* Initialises sound chips, matching frequencies */
   sound_init(sample_rate);
}

/* Accessors for the band-limited (Blip) audio path, so it reads exactly the
 * same decoded oscillator state that sample_chip_tone/sample_chip_noise use,
 * rather than re-decoding the registers (which split tone frequency and volume
 * across the two T6W28 chips and is easy to get wrong). */
int neopop_sound_tone_divider(int chan)
{
   if (chan < 0 || chan > 2 || UpdateStep == 0)
      return 1;
   /* Period[c] == UpdateStep * raw_divider; recover the raw divider. */
   return (int)(toneChip.Period[chan] / UpdateStep);
}

int neopop_sound_tone_volume(int chan)
{
   if (chan < 0 || chan > 2)
      return 0;
   return toneChip.Volume[chan];
}

int neopop_sound_noise_divider(void)
{
   if (UpdateStep == 0)
      return 1;
   return (int)(noiseChip.Period[3] / UpdateStep);
}

int neopop_sound_noise_volume(void)
{
   return noiseChip.Volume[3];
}

int neopop_sound_noise_feedback_periodic(void)
{
   /* FB_PNOISE (periodic) vs FB_WNOISE (white). Match on the periodic mask. */
   return (noiseChip.NoiseFB == FB_PNOISE) ? 1 : 0;
}
