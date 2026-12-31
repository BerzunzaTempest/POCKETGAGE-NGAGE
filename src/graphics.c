/*---------------------------------------------------------------------------
 *	This program is free software; you can redistribute it and/or modify
 *	it under the terms of the GNU General Public License as published by
 *	the Free Software Foundation; either version 2 of the License, or
 *	(at your option) any later version. See also the license.txt file for
 *	additional informations.
 *---------------------------------------------------------------------------
 */

/* graphics.cpp: implementation of the graphics class. */

#include "types.h"
#include "graphics.h"
#include "race-memory.h"

#if defined(ABGR1555)
#define RMASK 0x001f
#define GMASK 0x03e0
#define BMASK 0x7c00
#else
#define RMASK 0xf800
#define GMASK 0x07e0
#define BMASK 0x001f
#endif

extern struct ngp_screen* screen;
extern volatile unsigned char np_sec;   /* NP05: sampling profiler */
extern int gfx_hacks;

/*
 * 16 bit graphics buffers
 * At the moment there's no system which uses more than 16 bit
 * colors.
 * A graphics buffer holds number referencing to the color from
 * the "total palette" for that system.
 */
int    totalpalette[32*32*32];

/* Allows application of a 'dark filter' to reduce the
 * glare of white backgrounds when viewing NGP content
 * on a backlit screen
 * Note: This code has no consistency regarding variable
 * names - so we just use the normal libretro standard of
 * delimiter-separated words...
 */
static unsigned dark_filter_level = 0;

static unsigned short *drawBuffer;

/* NGP specific
 * precalculated pattern structures */
const unsigned char mypatterns[256*4] =
    {
        0,0,0,0, 0,0,0,1, 0,0,0,2, 0,0,0,3, 0,0,1,0, 0,0,1,1, 0,0,1,2, 0,0,1,3,
        0,0,2,0, 0,0,2,1, 0,0,2,2, 0,0,2,3, 0,0,3,0, 0,0,3,1, 0,0,3,2, 0,0,3,3,
        0,1,0,0, 0,1,0,1, 0,1,0,2, 0,1,0,3, 0,1,1,0, 0,1,1,1, 0,1,1,2, 0,1,1,3,
        0,1,2,0, 0,1,2,1, 0,1,2,2, 0,1,2,3, 0,1,3,0, 0,1,3,1, 0,1,3,2, 0,1,3,3,
        0,2,0,0, 0,2,0,1, 0,2,0,2, 0,2,0,3, 0,2,1,0, 0,2,1,1, 0,2,1,2, 0,2,1,3,
        0,2,2,0, 0,2,2,1, 0,2,2,2, 0,2,2,3, 0,2,3,0, 0,2,3,1, 0,2,3,2, 0,2,3,3,
        0,3,0,0, 0,3,0,1, 0,3,0,2, 0,3,0,3, 0,3,1,0, 0,3,1,1, 0,3,1,2, 0,3,1,3,
        0,3,2,0, 0,3,2,1, 0,3,2,2, 0,3,2,3, 0,3,3,0, 0,3,3,1, 0,3,3,2, 0,3,3,3,
        1,0,0,0, 1,0,0,1, 1,0,0,2, 1,0,0,3, 1,0,1,0, 1,0,1,1, 1,0,1,2, 1,0,1,3,
        1,0,2,0, 1,0,2,1, 1,0,2,2, 1,0,2,3, 1,0,3,0, 1,0,3,1, 1,0,3,2, 1,0,3,3,
        1,1,0,0, 1,1,0,1, 1,1,0,2, 1,1,0,3, 1,1,1,0, 1,1,1,1, 1,1,1,2, 1,1,1,3,
        1,1,2,0, 1,1,2,1, 1,1,2,2, 1,1,2,3, 1,1,3,0, 1,1,3,1, 1,1,3,2, 1,1,3,3,
        1,2,0,0, 1,2,0,1, 1,2,0,2, 1,2,0,3, 1,2,1,0, 1,2,1,1, 1,2,1,2, 1,2,1,3,
        1,2,2,0, 1,2,2,1, 1,2,2,2, 1,2,2,3, 1,2,3,0, 1,2,3,1, 1,2,3,2, 1,2,3,3,
        1,3,0,0, 1,3,0,1, 1,3,0,2, 1,3,0,3, 1,3,1,0, 1,3,1,1, 1,3,1,2, 1,3,1,3,
        1,3,2,0, 1,3,2,1, 1,3,2,2, 1,3,2,3, 1,3,3,0, 1,3,3,1, 1,3,3,2, 1,3,3,3,
        2,0,0,0, 2,0,0,1, 2,0,0,2, 2,0,0,3, 2,0,1,0, 2,0,1,1, 2,0,1,2, 2,0,1,3,
        2,0,2,0, 2,0,2,1, 2,0,2,2, 2,0,2,3, 2,0,3,0, 2,0,3,1, 2,0,3,2, 2,0,3,3,
        2,1,0,0, 2,1,0,1, 2,1,0,2, 2,1,0,3, 2,1,1,0, 2,1,1,1, 2,1,1,2, 2,1,1,3,
        2,1,2,0, 2,1,2,1, 2,1,2,2, 2,1,2,3, 2,1,3,0, 2,1,3,1, 2,1,3,2, 2,1,3,3,
        2,2,0,0, 2,2,0,1, 2,2,0,2, 2,2,0,3, 2,2,1,0, 2,2,1,1, 2,2,1,2, 2,2,1,3,
        2,2,2,0, 2,2,2,1, 2,2,2,2, 2,2,2,3, 2,2,3,0, 2,2,3,1, 2,2,3,2, 2,2,3,3,
        2,3,0,0, 2,3,0,1, 2,3,0,2, 2,3,0,3, 2,3,1,0, 2,3,1,1, 2,3,1,2, 2,3,1,3,
        2,3,2,0, 2,3,2,1, 2,3,2,2, 2,3,2,3, 2,3,3,0, 2,3,3,1, 2,3,3,2, 2,3,3,3,
        3,0,0,0, 3,0,0,1, 3,0,0,2, 3,0,0,3, 3,0,1,0, 3,0,1,1, 3,0,1,2, 3,0,1,3,
        3,0,2,0, 3,0,2,1, 3,0,2,2, 3,0,2,3, 3,0,3,0, 3,0,3,1, 3,0,3,2, 3,0,3,3,
        3,1,0,0, 3,1,0,1, 3,1,0,2, 3,1,0,3, 3,1,1,0, 3,1,1,1, 3,1,1,2, 3,1,1,3,
        3,1,2,0, 3,1,2,1, 3,1,2,2, 3,1,2,3, 3,1,3,0, 3,1,3,1, 3,1,3,2, 3,1,3,3,
        3,2,0,0, 3,2,0,1, 3,2,0,2, 3,2,0,3, 3,2,1,0, 3,2,1,1, 3,2,1,2, 3,2,1,3,
        3,2,2,0, 3,2,2,1, 3,2,2,2, 3,2,2,3, 3,2,3,0, 3,2,3,1, 3,2,3,2, 3,2,3,3,
        3,3,0,0, 3,3,0,1, 3,3,0,2, 3,3,0,3, 3,3,1,0, 3,3,1,1, 3,3,1,2, 3,3,1,3,
        3,3,2,0, 3,3,2,1, 3,3,2,2, 3,3,2,3, 3,3,3,0, 3,3,3,1, 3,3,3,2, 3,3,3,3,
    };

/* target window */
/*
unsigned short p2[16] = {
                            0x0001, 0x0002, 0x0004, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080,
                            0x0100, 0x0200, 0x0400, 0x0800, 0x1000, 0x2000, 0x4000, 0x8000
                        };
*/

#define BLIT_X_OFFSET 8
#define BLIT_Y_OFFSET 8
#define BLIT_OFFSET (BLIT_X_OFFSET + (BLIT_Y_OFFSET*SIZEX))

/*
 *
 * Palette Initialization
 *
 */

void (*palette_init)(uint32_t dwRBitMask, uint32_t dwGBitMask, uint32_t dwBBitMask);

/* Dark filter: fixed-point luminosity-weighted darkening.
 *
 * Note: This is *very* approximate (matching the prior float
 * implementation it replaces)...
 * - Should be done in linear colour space. It isn't.
 * - Should alter brightness by performing an RGB->HSL->RGB
 *   conversion. We just do simple linear scaling instead.
 * It is intended for use on devices too weak to run shaders
 * (i.e. why would you want a 'dark filter' if your device supports
 * proper LCD shaders?), so we cut corners for the sake of
 * performance and determinism.
 *
 * Luminosity factors: Digital ITU BT.601 (better results here than
 * BT.709), expressed in Q14 fixed point so the LUT precompute is
 * integer-only and bit-reproducible across compilers/ABIs:
 *   0.299 -> 4899, 0.587 -> 9617, 0.114 -> 1868  (sum == 1<<14)
 *
 * For a channel value c in [0,0xF] and a precomputed
 *   lumasum = LUMA_R*r + LUMA_G*g + LUMA_B*b   (Q14, range [0, (1<<14)*15])
 * the original float math reduces (the /15 normalise and *15 rescale
 * cancel) to:
 *   dark_factor = 1 - (level/100) * lumasum / ((1<<14)*15)
 *   c_out       = round(c * dark_factor),  dark_factor clamped to >= 0
 * Computed below in exact rational arithmetic with round-half-up.
 *
 * This is byte-identical to the old float path except at a handful of
 * half-LSB rounding boundaries (verified: 65 of 1,228,800 (level,r,g,b)
 * combinations differ, all by <=1 on a 4-bit gun), where this
 * exact-rational form is the more correct result. All intermediates
 * fit in signed 32-bit (max observed 737,280,000), so this is MSVC
 * C89 safe with no 64-bit dependency.
 */
#define DARK_LUMA_R     4899
#define DARK_LUMA_G     9617
#define DARK_LUMA_B     1868
#define DARK_LUMA_SHIFT 14
/* 100 (level scale) * 15 (channel rescale) * (1<<14) = 24,576,000 */
#define DARK_ONE        (1500 * (1 << DARK_LUMA_SHIFT))

static int darken_channel(int c, int lumasum, int level)
{
    int num, den;
    /* dark_factor < 0  <=>  level * lumasum > DARK_ONE -> clamp to black */
    if (level * lumasum > DARK_ONE)
        return 0;
    den = 2 * DARK_ONE;
    num = 2 * ((DARK_ONE * c) - (c * level * lumasum)) + DARK_ONE; /* +0.5 round */
    return (num / den) & 0xF;
}

void palette_init16(uint32_t dwRBitMask, uint32_t dwGBitMask, uint32_t dwBBitMask)
{
    char RShiftCount = 0, GShiftCount = 0, BShiftCount = 0;
    char RBitCount = 0, GBitCount = 0, BBitCount = 0;
    int  r,g,b;
    uint32_t i;

    i = dwRBitMask;
    while (!(i&1))
    {
        i = i >> 1;
        RShiftCount++;
    }
    while (i&1)
    {
        i = i >> 1;
        RBitCount++;
    }
    i = dwGBitMask;
    while (!(i&1))
    {
        i = i >> 1;
        GShiftCount++;
    }
    while (i&1)
    {
        i = i >> 1;
        GBitCount++;
    }
    i = dwBBitMask;
    while (!(i&1))
    {
        i = i >> 1;
        BShiftCount++;
    }
    while (i&1)
    {
        i = i >> 1;
        BBitCount++;
    }
    switch(m_emuInfo.machine)
    {
        case NGP:
        case NGPC:
            if (dark_filter_level > 0)
            {
                int r_final, g_final, b_final;
                int lumasum;

                /* Perform RGB assignment with colour conversion */
                for (b=0; b<16; b++)
                {
                    for (g=0; g<16; g++)
                    {
                        for (r=0; r<16; r++)
                        {
                            /* Luminosity (Q14), shared by all channels */
                            lumasum = (DARK_LUMA_R * r) +
                                      (DARK_LUMA_G * g) +
                                      (DARK_LUMA_B * b);
                            /* Perform image darkening (fixed point) */
                            r_final = darken_channel(r, lumasum, dark_filter_level);
                            g_final = darken_channel(g, lumasum, dark_filter_level);
                            b_final = darken_channel(b, lumasum, dark_filter_level);

                            totalpalette[b*256+g*16+r] =
                                (((b_final<<(BBitCount-4))+(b_final>>(4-(BBitCount-4))))<<BShiftCount) +
                                (((g_final<<(GBitCount-4))+(g_final>>(4-(GBitCount-4))))<<GShiftCount) +
                                (((r_final<<(RBitCount-4))+(r_final>>(4-(RBitCount-4))))<<RShiftCount);
                        }
                    }
                }
            }
            else
            {
                /* Use fast RGB assignment */
                for (b=0; b<16; b++)
                    for (g=0; g<16; g++)
                        for (r=0; r<16; r++)
                            totalpalette[b*256+g*16+r] =
                                (((b<<(BBitCount-4))+(b>>(4-(BBitCount-4))))<<BShiftCount) +
                                (((g<<(GBitCount-4))+(g>>(4-(GBitCount-4))))<<GShiftCount) +
                                (((r<<(RBitCount-4))+(r>>(4-(RBitCount-4))))<<RShiftCount);
            }
            break;
    }
}

/* Again, there is no consistency in naming...
 * Most interface functions seem to use camel case,
 * so do the same here...
 */
void graphicsSetDarkFilterLevel(unsigned filterLevel)
{
    unsigned prev_dark_filter_level = dark_filter_level;

    dark_filter_level = filterLevel;
    dark_filter_level = (dark_filter_level > 100) ? 100 : dark_filter_level;

    if (dark_filter_level != prev_dark_filter_level)
        palette_init16(RMASK, GMASK, BMASK);      
}

/*
 *
 * Neogeo Pocket & Neogeo Pocket color rendering
 *
 */

/* NOTA Color para juegos b/n */
static const unsigned short bwTable[8] =
    {
        /* NOTA  nose,nose,window,nose,nose,nose,nose,nose
         * B, G,R */
        0x0FFF, 0x0DDD, 0x0BBB, 0x0999, 0x0777, 0x0555, 0x0333, 0x0000
    };

/* used for rendering the sprites */

unsigned short palettes[16*4+16*4+16*4]; /* placeholder for the converted palette */

/* I think there's something wrong with this on the GP2X, because CFC2's intro screen is all red */
/* sort all the sprites according to their priorities */

/* initialize drawing/blitting of a screen */
/*
 * THOR'S GRAPHIC CORE
 */

typedef struct
{
	unsigned char flip;
	unsigned char x;
	unsigned char pal;
} MYSPRITE;

typedef struct
{
	unsigned short tile;
	unsigned char id;
} MYSPRITEREF;

typedef struct
{
	unsigned char count[152];
	MYSPRITEREF refs[152][64];
} MYSPRITEDEF;

MYSPRITEDEF mySprPri40,mySprPri80,mySprPriC0;
MYSPRITE mySprites[64];
unsigned short myPalettes[192];

/* NP34: pixel-pair tables for the scroll planes. For each 4-colour palette
 * (48 of them in myPalettes) and each 4-bit half-byte of a tile row (two
 * pixels), the two colours ready as one 32-bit word, in screen order:
 * np_pairN for normal tiles, np_pairF for horizontally flipped ones. A tile
 * row with no transparent pixel is then written with 4 lookups and 4 word
 * stores instead of 8 tests, 8 lookups and 8 halfword stores. Built only
 * when a palette is used and only again after its colours change. */
static unsigned int np_pairN[48][16], np_pairF[48][16];
static unsigned char np_pairOk[48];
static unsigned short np_palShadow[192];
int np_planeOld = 0;   /* PLANOS_VIEJO.TXT: the old way, to compare */
static void np_pairBuild(unsigned int p)
{
	const unsigned short *pal = &myPalettes[p << 2];
	unsigned int n;
	for (n = 0; n < 16; n++)
	{
		unsigned int a = n >> 2, b = n & 3;
		np_pairN[p][n] = pal[a] | ((unsigned int)pal[b] << 16);
		np_pairF[p][n] = pal[b] | ((unsigned int)pal[a] << 16);
	}
	np_pairOk[p] = 3;
}
/* called after myPalettes was refreshed: forget the tables of palettes
 * whose colours changed */
static void np_pairCheck(void)
{
	unsigned int p, k;
	for (p = 0; p < 48; p++)
	{
		const unsigned short *a = &myPalettes[p << 2];
		unsigned short *b = &np_palShadow[p << 2];
		if (a[0] != b[0] || a[1] != b[1] || a[2] != b[2] || a[3] != b[3])
		{
			for (k = 0; k < 4; k++) b[k] = a[k];
			np_pairOk[p] = 0;
		}
	}
}
/* a full 8-pixel tile row with no transparent pixel */
static inline __attribute__((always_inline)) void np_plotOpaque(unsigned short *gb, unsigned int pattern, unsigned int palIdx, unsigned int flip)
{
	unsigned int w0, w1, w2, w3;
	if (!np_pairOk[palIdx]) np_pairBuild(palIdx);
	if (flip)
	{
		const unsigned int *t = np_pairF[palIdx];
		w0 = t[pattern & 15]; w1 = t[(pattern >> 4) & 15]; w2 = t[(pattern >> 8) & 15]; w3 = t[pattern >> 12];
	}
	else
	{
		const unsigned int *t = np_pairN[palIdx];
		w0 = t[pattern >> 12]; w1 = t[(pattern >> 8) & 15]; w2 = t[(pattern >> 4) & 15]; w3 = t[pattern & 15];
	}
	if (!((unsigned long)gb & 2))
	{
		unsigned int *d = (unsigned int *)gb;
		d[0] = w0; d[1] = w1; d[2] = w2; d[3] = w3;
	}
	else
	{
		unsigned int *d = (unsigned int *)(gb + 1);
		gb[0] = (unsigned short)w0;
		d[0] = (w0 >> 16) | (w1 << 16);
		d[1] = (w1 >> 16) | (w2 << 16);
		d[2] = (w2 >> 16) | (w3 << 16);
		gb[7] = (unsigned short)(w3 >> 16);
	}
}

void sortSprites(unsigned int bw)
{
    unsigned int spriteCode;
    unsigned char x, y, prevx=0, prevy=0;
    unsigned int i, j;
    unsigned short tile;
    MYSPRITEREF *spr;

    /* initialize the number of sprites in each structure */
    memset(mySprPri40.count, 0, 152);
    memset(mySprPri80.count, 0, 152);
    memset(mySprPriC0.count, 0, 152);

    for (i=0;i<64;i++)
    {
        spriteCode = *((unsigned short *)(sprite_table+4*i));

        prevx = (spriteCode & 0x0400 ? prevx : 0) + *(sprite_table+4*i+2);
        x = prevx + *scrollSpriteX;

        prevy = (spriteCode & 0x0200 ? prevy : 0) + *(sprite_table+4*i+3);
        y = prevy + *scrollSpriteY;

        if ((x>167 && x<249) || (y>151 && y<249) || (spriteCode<=0xff) || ((spriteCode & 0x1800)==0))
            continue;

		mySprites[i].x = x;
		mySprites[i].pal = bw ? ((spriteCode>>11)&0x04) : ((sprite_palette_numbers[i]&0xf)<<2);
		mySprites[i].flip = spriteCode>>8;
		tile = (spriteCode & 0x01ff)<<3;

        for (j = 0; j < 8; ++j,++y)
        {
        	if (y>151)
        		continue;
            switch (spriteCode & 0x1800)
            {
                case 0x1800:
                spr = &mySprPriC0.refs[y][mySprPriC0.count[y]++];
                break;
                case 0x1000:
                spr = &mySprPri80.refs[y][mySprPri80.count[y]++];
                break;
                case 0x0800:
                spr = &mySprPri40.refs[y][mySprPri40.count[y]++];
                break;
                default: continue;
            }
            spr->id = i;
            spr->tile = tile + (spriteCode&0x4000 ? 7-j : j);
        }
    }
}

void drawSprites(unsigned short* draw,
				 MYSPRITEREF *sprites,int count,
				 int x0,int x1)
{
	unsigned short*pal;
	unsigned int pattern,pix,cnt;
	MYSPRITE *spr;
	int i,cx;

	for (i=count-1;i>=0;--i)
	{
		pattern = patterns[sprites[i].tile];
		if (pattern==0)
			continue;

		spr = &mySprites[sprites[i].id];

		if (spr->x>248)
			cx = spr->x-256;
        else
			cx = spr->x;

		if (cx+8<=x0 || cx>=x1)
			continue;

		pal = &myPalettes[spr->pal];

        if (cx<x0)
        {
			cnt = 8-(x0-cx);
			if (spr->flip&0x80)
			{
                pattern>>=((8-cnt)<<1);
                for (cx=x0;pattern;++cx)
                {
                    pix = pattern & 0x3;
                    if (pix)
                        draw[cx] = pal[pix];
                    pattern>>=2;
                }
			}
			else
			{
                pattern &= (0xffff>>((8-cnt)<<1));
                for (cx = x0+cnt-1;pattern;--cx)
                {
                    pix = pattern & 0x3;
                    if (pix)
                        draw[cx] = pal[pix];
                    pattern>>=2;
                }
			}
        }
        else if (cx+7<x1)
        {
			/* Full 8-pixel sprite row: expand each pattern byte through the
			 * mypatterns LUT and write the pixels straight out (bit-identical
			 * to the per-pixel shift loop, verified for all pattern values). */
			unsigned short* gb = &draw[cx];
			const unsigned char* p2;
			unsigned char lo = pattern & 0xff;
			unsigned char hi = (pattern >> 8) & 0xff;
			if (spr->flip&0x80)
			{
				p2 = &mypatterns[lo<<2];
				if (p2[3]) gb[0] = pal[p2[3]];
				if (p2[2]) gb[1] = pal[p2[2]];
				if (p2[1]) gb[2] = pal[p2[1]];
				if (p2[0]) gb[3] = pal[p2[0]];
				p2 = &mypatterns[hi<<2];
				if (p2[3]) gb[4] = pal[p2[3]];
				if (p2[2]) gb[5] = pal[p2[2]];
				if (p2[1]) gb[6] = pal[p2[1]];
				if (p2[0]) gb[7] = pal[p2[0]];
			}
			else
			{
				p2 = &mypatterns[hi<<2];
				if (p2[0]) gb[0] = pal[p2[0]];
				if (p2[1]) gb[1] = pal[p2[1]];
				if (p2[2]) gb[2] = pal[p2[2]];
				if (p2[3]) gb[3] = pal[p2[3]];
				p2 = &mypatterns[lo<<2];
				if (p2[0]) gb[4] = pal[p2[0]];
				if (p2[1]) gb[5] = pal[p2[1]];
				if (p2[2]) gb[6] = pal[p2[2]];
				if (p2[3]) gb[7] = pal[p2[3]];
			}
        }
        else
        {
			cnt = x1-cx;
			if (spr->flip&0x80)
			{
                pattern &= (0xffff>>((8-cnt)<<1));
                for (;pattern;++cx)
                {
                    pix = pattern & 0x3;
                    if (pix)
                        draw[cx] = pal[pix];
                    pattern>>=2;
                }
			}
			else
			{
                pattern>>=((8-cnt)<<1);
                for (cx+=cnt-1;pattern;--cx)
                {
                    pix = pattern & 0x3;
                    if (pix)
                        draw[cx] = pal[pix];
                    pattern>>=2;
                }
			}
        }
	}
}

void drawScrollPlane(unsigned short* draw,
					 unsigned short* tile_table,int scrpal,
					 unsigned char dx,unsigned char dy,
					 int x0,int x1,unsigned int bw)
{
	unsigned short*tiles;
	unsigned short*pal;
	unsigned int pattern;
	unsigned int j,count,pix,idy,tile;
	int i,x2;

	dx+=x0;
	tiles = tile_table+((dy>>3)<<5)+(dx>>3);

	count = 8-(dx&0x7);
	dx &= 0xf8;
	dy &= 0x7;
	idy = 7-dy;

	i = x0;

    if (count<8)
    {
		tile = *(tiles++);
		pattern = patterns[(((tile&0x1ff))<<3) + (tile&0x4000 ? idy:dy)];
		if (pattern)
		{
			pal = &myPalettes[scrpal + (bw ? (tile&0x2000 ? 4 : 0) : ((tile>>7)&0x3c))];
			if (tile&0x8000)
			{
                pattern>>=((8-count)<<1);
                for (j=i;pattern;++j)
                {
                    pix = pattern & 0x3;
                    if (pix)
                        draw[j] = pal[pix];
                    pattern>>=2;
                }
			}
			else
			{
                pattern &= (0xffff>>((8-count)<<1));
                for (j=i+count-1;pattern;--j)
                {
                    pix = pattern & 0x3;
                    if (pix)
                        draw[j] = pal[pix];
                    pattern>>=2;
                }
			}
		}
        i+=count;
		dx+=8;
		if (dx==0)
			tiles-=32;
    }

    x2 = i+((x1-i)&0xf8);

	for (;i<x2;i+=8)
	{
		tile = *(tiles++);
		pattern = patterns[(((tile&0x1ff))<<3) + (tile&0x4000 ? idy:dy)];
		if (pattern)
		{
			unsigned int palOff = scrpal + (bw ? (tile&0x2000 ? 4 : 0) : ((tile>>7)&0x3c));
			pal = &myPalettes[palOff];
			if (!np_planeOld && ((pattern | (pattern >> 1)) & 0x5555) == 0x5555)
				np_plotOpaque(&draw[i], pattern, palOff >> 2, tile & 0x8000);
			else
			/* Plot a full 8-pixel tile row by expanding each byte of the
			 * pattern through the mypatterns LUT (byte -> 4 pixel indices)
			 * and writing the 8 pixels straight out, skipping transparent
			 * (index 0) pixels. This avoids the data-dependent shift loop and
			 * is bit-identical to it (verified for all pattern values). */
			{
				unsigned short* gb = &draw[i];
				const unsigned char* p2;
				unsigned char lo = pattern & 0xff;
				unsigned char hi = (pattern >> 8) & 0xff;
				if (tile&0x8000)
				{
					/* horizontal flip: reverse pixel order */
					p2 = &mypatterns[lo<<2];
					if (p2[3]) gb[0] = pal[p2[3]];
					if (p2[2]) gb[1] = pal[p2[2]];
					if (p2[1]) gb[2] = pal[p2[1]];
					if (p2[0]) gb[3] = pal[p2[0]];
					p2 = &mypatterns[hi<<2];
					if (p2[3]) gb[4] = pal[p2[3]];
					if (p2[2]) gb[5] = pal[p2[2]];
					if (p2[1]) gb[6] = pal[p2[1]];
					if (p2[0]) gb[7] = pal[p2[0]];
				}
				else
				{
					p2 = &mypatterns[hi<<2];
					if (p2[0]) gb[0] = pal[p2[0]];
					if (p2[1]) gb[1] = pal[p2[1]];
					if (p2[2]) gb[2] = pal[p2[2]];
					if (p2[3]) gb[3] = pal[p2[3]];
					p2 = &mypatterns[lo<<2];
					if (p2[0]) gb[4] = pal[p2[0]];
					if (p2[1]) gb[5] = pal[p2[1]];
					if (p2[2]) gb[6] = pal[p2[2]];
					if (p2[3]) gb[7] = pal[p2[3]];
				}
			}
		}
		dx+=8;
		if (dx==0)
			tiles-=32;
	}

	if (x2!=x1)
	{
        count = x1-x2;
		tile = *(tiles++);
		pattern = patterns[(((tile&0x1ff))<<3) + (tile&0x4000 ? idy:dy)];
		if (pattern)
		{
			pal = &myPalettes[scrpal + (bw ? (tile&0x2000 ? 4 : 0) : ((tile>>7)&0x3c))];
			if (tile&0x8000)
			{
                pattern &= (0xffff>>((8-count)<<1));
                for (j=i;pattern;++j)
                {
                    pix = pattern & 0x3;
                    if (pix)
                        draw[j] = pal[pix];
                    pattern>>=2;
                }
			}
			else
			{
			    pattern>>=((8-count)<<1);
                for (j=i+count-1;pattern;--j)
                {
                    pix = pattern & 0x3;
                    if (pix)
                        draw[j] = pal[pix];
                    pattern>>=2;
                }
			}
		}
	}
}

/* NP09: one line of the picture, as RACE draws it (the body of the old
 * myGraphicsBlitLine). 'sy' is the line number. */
/* NP09: the same drawing calls, tagged for the sampling profiler */
static void npSpr(unsigned short* draw, MYSPRITEREF *sprites, int count, int x0, int x1)
{
	np_sec = 9;
	drawSprites(draw, sprites, count, x0, x1);
	np_sec = 3;
}
static void npPlane(unsigned short* draw, unsigned short* tile_table, int scrpal,
					unsigned char dx, unsigned char dy, int x0, int x1, unsigned int bw)
{
	np_sec = 10;
	drawScrollPlane(draw, tile_table, scrpal, dx, dy, x0, x1, bw);
	np_sec = 3;
}

static void np_drawLine(unsigned int sy)
{
	int i,x0,x1;
		{
			unsigned short* draw = &drawBuffer[(sy)*(screen->w)];
			unsigned short bgcol;
            unsigned int bw = (m_emuInfo.machine == NGP);
            unsigned short OOWCol = NGPC_TO_RGB565(oowTable[*oowSelect & 0x07]);
            unsigned short* pal;
            unsigned short* mempal;

			if (sy==0)
			{
				np_sec = 8;
				sortSprites(bw);
				np_sec = 3;
			}
			if (sy<*wndTopLeftY || sy>*wndTopLeftY+*wndSizeY || *wndSizeX==0 || *wndSizeY==0)
			{

				for (i=0;i<NGPC_SIZEX;i++)
					draw[i] = OOWCol;
			}
			else
			{
				if (((sy)&7) == 0)
				{
		            if (bw)
    		        {
        		        for(i=0;i<4;i++)
            		    {
	                	    myPalettes[i]     = NGPC_TO_RGB565(bwTable[bw_palette_table[i]    & 0x07]);
		                    myPalettes[4+i]   = NGPC_TO_RGB565(bwTable[bw_palette_table[4+i]  & 0x07]);
    		                myPalettes[64+i]  = NGPC_TO_RGB565(bwTable[bw_palette_table[8+i]  & 0x07]);
        		            myPalettes[68+i]  = NGPC_TO_RGB565(bwTable[bw_palette_table[12+i] & 0x07]);
            		        myPalettes[128+i] = NGPC_TO_RGB565(bwTable[bw_palette_table[16+i] & 0x07]);
                		    myPalettes[132+i] = NGPC_TO_RGB565(bwTable[bw_palette_table[20+i] & 0x07]);
		                }
    		        }
        		    else
					{
						pal = myPalettes;
						mempal = palette_table;

						for (i=0;i<192;i++)
							*(pal++) = NGPC_TO_RGB565(*(mempal++));
        		    }
					np_pairCheck();   /* NP34 */
				}


	            if(*bgSelect & 0x80)
    	            bgcol = NGPC_TO_RGB565(bgTable[*bgSelect & 0x07]);
        	    else if(bw)
	                bgcol = NGPC_TO_RGB565(bwTable[0]);
    	        else
        	        bgcol = NGPC_TO_RGB565(bgTable[0]); /* maybe 0xFFF? */
        	        
        	    /* NOTA arregla algo en m pure tlcsMemWriteB(0x83E0, 0xFF);     */
        	        

				x0 = *wndTopLeftX;
				x1 = x0+*wndSizeX;
				if (x1>NGPC_SIZEX)
					x1 = NGPC_SIZEX;

				/* NP34: background colour two pixels at a time */
				{
					unsigned short *d = draw + x0, *e = draw + x1;
					unsigned int w = bgcol | ((unsigned int)bgcol << 16);
					if (d < e && ((unsigned long)d & 2)) *d++ = bgcol;
					while (d + 2 <= e) { *(unsigned int *)d = w; d += 2; }
					if (d < e) *d = bgcol;
				}

				if (mySprPri40.count[sy])
					npSpr(draw,mySprPri40.refs[sy],mySprPri40.count[sy],x0,x1);

	            if (*frame1Pri & 0x80)
	            {
        			npPlane(draw,tile_table_front,64,*scrollFrontX,*scrollFrontY+sy,x0,x1,bw);
	            	if (mySprPri80.count[sy])
						npSpr(draw,mySprPri80.refs[sy],mySprPri80.count[sy],x0,x1);
		        	 
		        	/* NOTA  Wrestling Madness && Big Bang Pro Wrestling */
		        	if (mainrom[0x000020] != 0x66)
		        	npPlane(draw,tile_table_back,128,*scrollBackX,*scrollBackY+sy,x0,x1,bw);
		        	
		        	else{
		        	if (*scrollBackY > 0)
		        	npPlane(draw,tile_table_back,128,*scrollBackX,*scrollBackY+sy,x0,x1,bw);
		        	else 
		        	npPlane(draw,tile_table_back,128,1,*scrollBackY+sy,x0,x1,bw);}
	            
	            }
	            else
	            {
		        	npPlane(draw,tile_table_back,128,*scrollBackX,*scrollBackY+sy,x0,x1,bw);
					if (mySprPri80.count[sy])
						npSpr(draw,mySprPri80.refs[sy],mySprPri80.count[sy],x0,x1);
	    	    	npPlane(draw,tile_table_front,64,*scrollFrontX,*scrollFrontY+sy,x0,x1,bw);
	            }

				if (mySprPriC0.count[sy])
					npSpr(draw,mySprPriC0.refs[sy],mySprPriC0.count[sy],x0,x1);

				for (i=0;i<x0;i++)
					draw[i] = OOWCol;
				for (i=x1;i<NGPC_SIZEX;i++)
					draw[i] = OOWCol;

	        }
        }
}

/* ------------------------------------------------------------------------
 * NP37: the whole picture at once (np_frameMode 1), tile by tile.
 * In this mode nothing changes while the picture is drawn, so there is no
 * need to go line by line: each layer is drawn whole, 8x8 tiles at a time.
 *  - the lower plane writes every pixel, with the background colour in place
 *    of colour 0: the background fill disappears;
 *  - a tile's map entry, palette and flips are looked up once, not 8 times;
 *  - sprites need no sorting into lines;
 *  - palettes are converted only when the game changed them;
 *  - the picture goes straight to the phone's screen memory (np_frameDst).
 * The pixels are the same as the line renderer's. */
typedef void (*np_tileFn)(unsigned short *d, const unsigned short *src, int rows, const unsigned int *tab, int step, int pitch);
#ifdef __arm__
void np_tONA(unsigned short*,const unsigned short*,int,const unsigned int*,int,int);
void np_tONU(unsigned short*,const unsigned short*,int,const unsigned int*,int,int);
void np_tOFA(unsigned short*,const unsigned short*,int,const unsigned int*,int,int);
void np_tOFU(unsigned short*,const unsigned short*,int,const unsigned int*,int,int);
void np_tTNA(unsigned short*,const unsigned short*,int,const unsigned int*,int,int);
void np_tTNU(unsigned short*,const unsigned short*,int,const unsigned int*,int,int);
void np_tTFA(unsigned short*,const unsigned short*,int,const unsigned int*,int,int);
void np_tTFU(unsigned short*,const unsigned short*,int,const unsigned int*,int,int);
#endif
int np_fastDraw = 1;                 /* 0 = the old line by line way, to compare */
unsigned short *np_frameDst = 0;     /* where the picture goes (0: screen->pixels) */
int np_framePitch = 160;             /* pixels from one line to the next */
int np_palForce = 1;                 /* totalpalette changed: convert everything again */
static unsigned short np_rawPal[192];
static unsigned int np_bgLast = 0x10000;

static const unsigned int *np_tab(unsigned int p, unsigned int flip)
{
	unsigned int bit = flip ? 2 : 1;
	unsigned int *t = flip ? np_pairF[p] : np_pairN[p];
	if (!(np_pairOk[p] & bit))
	{
		unsigned short c[4];
		unsigned int n;
		c[0] = p >= 16 ? (unsigned short)np_bgLast : 0;
		c[1] = myPalettes[p * 4 + 1]; c[2] = myPalettes[p * 4 + 2]; c[3] = myPalettes[p * 4 + 3];
		for (n = 0; n < 16; n++)
		{
			unsigned int a = c[n >> 2], b = c[n & 3];
			t[n] = flip ? (b | (a << 16)) : (a | (b << 16));
		}
		np_pairOk[p] |= bit;
	}
	return t;
}

static const unsigned char *np_bwSrc = 0;
static unsigned char np_lineBw[24];
static __attribute__((noinline)) void np_framePal(unsigned int bw, unsigned int bgcol, const unsigned short *palsrc)
{
	unsigned int p, i;
	if (np_bgLast != bgcol) { np_bgLast = bgcol; for (p = 16; p < 48; p++) np_pairOk[p] = 0; }
	if (bw)
	{
		for (i = 0; i < 24; i++)
		{
			unsigned int d = ((i >> 3) << 6) + (i & 7);
			unsigned short c = NGPC_TO_RGB565(bwTable[np_bwSrc[i] & 0x07]);
			if (myPalettes[d] != c) { myPalettes[d] = c; np_pairOk[d >> 2] = 0; }
		}
		if (np_palForce) { for (p = 0; p < 48; p++) np_pairOk[p] = 0; np_palForce = 0; }
		for (p = 0; p < 192; p++) np_rawPal[p] = 0xffff;
		return;
	}
	for (p = 0; p < 48; p++)
	{
		const unsigned short *s = palsrc + p * 4;
		unsigned short *r = np_rawPal + p * 4;
		if (r[0] != s[0] || r[1] != s[1] || r[2] != s[2] || r[3] != s[3] || np_palForce)
		{
			for (i = 0; i < 4; i++) { r[i] = s[i]; myPalettes[p * 4 + i] = NGPC_TO_RGB565(s[i]); }
			np_pairOk[p] = 0;
		}
	}
	np_palForce = 0;
}

/* a tile cut by the left or right edge of the window */
static __attribute__((noinline)) void np_tileClip(unsigned short *d, const unsigned short *src, int h, const unsigned int *tab,
	int step, int pitch, int from, int to, int flip, int opaque)
{
	int k;
	while (h--)
	{
		unsigned int pat = *src;
		if (pat || opaque)
			for (k = from; k < to; k++)
			{
				/* the pair of pixels k&~1, k|1 */
				unsigned int sh = flip ? (k & 6) * 2 : 12 - (k & 6) * 2;
				unsigned int n = (pat >> sh) & 15, one = (k & 1) != flip ? n & 3 : n >> 2;
				if (one || opaque) d[k] = (unsigned short)(tab[n] >> ((k & 1) << 4));
			}
		src = (const unsigned short *)((const char *)src + step);
		d = (unsigned short *)((char *)d + pitch);
	}
}

#ifndef __arm__
static void np_tileC(unsigned short *d, const unsigned short *src, int h, const unsigned int *tab, int step, int pitch, int flip, int opaque)
{ np_tileClip(d, src, h, tab, step, pitch, 0, 8, flip, opaque); }
#endif

typedef struct { unsigned short *dst; int pitch, x0, x1, y0, y1; unsigned int bw; } NP_FRAME;

/* what each tile looks like, found out once per picture: 1 = blank,
 * 2 = has no transparent pixel, 4 = the rest, 0 = not looked at yet */
static unsigned char np_tileKind[512] __attribute__((aligned(4)));
static __attribute__((noinline)) unsigned int np_kindOf(unsigned int num)
{
	const unsigned int *w = (const unsigned int *)(patterns + (num << 3));
	unsigned int a = w[0], b = w[1], c = w[2], d = w[3], m = 0x55555555, k = 4;
	if (!(a | b | c | d)) k = 1;
	else if (((a | (a >> 1)) & (b | (b >> 1)) & (c | (c >> 1)) & (d | (d >> 1)) & m) == m) k = 2;
	np_tileKind[num] = k;
	return k;
}
/* tiles of the upper plane that hide everything under them */
static unsigned char np_cover[21][24];
static __attribute__((noinline)) int np_frameCover(const NP_FRAME *f, const unsigned short *map, unsigned int sx, unsigned int sy)
{
	unsigned int c0 = ((sx + f->x0) & 255) >> 3, r0 = ((sy + f->y0) & 255) >> 3, r, c;
	unsigned int nc = (((sx + f->x0) & 7) + (f->x1 - f->x0) + 7) >> 3, nr = (((sy + f->y0) & 7) + (f->y1 - f->y0) + 7) >> 3;
	int any = 0;
	for (r = 0; r < nr; r++)
	{
		const unsigned short *tl = map + (((r0 + r) & 31) << 5);
		unsigned char *o = np_cover[r];
		for (c = 0; c < nc; c++)
		{
			unsigned int num = tl[(c0 + c) & 31] & 0x1ff, k = np_tileKind[num];
			if (!k) k = np_kindOf(num);
			k &= 2;
			o[c] = k;
			any += k;
		}
	}
	return any;
}

static __attribute__((noinline)) void np_framePlane(const NP_FRAME *f, const unsigned short *map, unsigned int palBase,
	unsigned int sx, unsigned int sy, int opaque, int cover, unsigned int ux, unsigned int uy)
{
	int y = f->y0;
	int pitchB = f->pitch * 2;
#ifdef __arm__
	static const np_tileFn fnT[4] = { np_tTNA, np_tTNU, np_tTFA, np_tTFU }, fnO[4] = { np_tONA, np_tONU, np_tOFA, np_tOFU };
#endif
	while (y < f->y1)
	{
		unsigned int row = (sy + y) & 255, fy = row & 7, col = ((sx + f->x0) & 255) >> 3;
		const unsigned short *tl = map + ((row >> 3) << 5);
		int h = 8 - fy, x = f->x0 - (int)((sx + f->x0) & 7);
		unsigned short *line = f->dst + y * f->pitch;
#ifdef __arm__
		const unsigned int un = ((unsigned long)(line + x) >> 1) & 1;
		const np_tileFn *fo = fnO + un, *ft = fnT + un;
#endif
		const unsigned char *cv0 = 0, *cv1 = 0;
		int cx = 0, c2 = 0;
		if (h > f->y1 - y) h = f->y1 - y;
		if (cover)
		{
			/* the rows and columns of the upper plane's tiles over this strip */
			int uy0 = (uy + f->y0) & 7, ux0 = (ux + f->x0) & 7;
			cv0 = np_cover[(uy0 + y - f->y0) >> 3];
			cv1 = np_cover[(uy0 + y + h - 1 - f->y0) >> 3];
			cx = ux0 + x - f->x0;          /* may be negative for a cut tile */
			c2 = f->x1 - f->x0 + ux0 - 1;
		}
		for (; x < f->x1; x += 8, cx += 8, col = (col + 1) & 31)
		{
			unsigned int tile = tl[col], num = tile & 0x1ff, flip = tile >> 15;
			const unsigned short *src = patterns + (num << 3);
			const unsigned int *tab;
			int step = 2, op = opaque;
			if (cover)
			{
				/* fully hidden by the upper plane: not drawn at all */
				int l = cx < 0 ? 0 : cx >> 3, r = (cx + 7 > c2 ? c2 : cx + 7) >> 3;
				if (cv0[l] & cv0[r] & cv1[l] & cv1[r]) continue;
			}
			if (!opaque)
			{
				unsigned int k = np_tileKind[num];
				if (!k) k = np_kindOf(num);
				if (k & 1) continue;   /* nothing to draw in a blank tile */
				op = k & 2;
			}
			if (tile & 0x4000) { src += 7 - fy; step = -2; }
			else src += fy;
			tab = np_tab(palBase + (f->bw ? (tile >> 13) & 1 : (tile >> 9) & 15), flip);
			if (x < f->x0 || x + 8 > f->x1)
				np_tileClip(line + x, src, h, tab, step, pitchB, x < f->x0 ? f->x0 - x : 0, x + 8 > f->x1 ? f->x1 - x : 8, flip, op);
			else
#ifdef __arm__
				(op ? fo : ft)[flip << 1](line + x, src, h, tab, step, pitchB);
#else
				np_tileC(line + x, src, h, tab, step, pitchB, flip, op);
#endif
		}
		y += h;
	}
}

typedef struct { short x, y; unsigned short code; unsigned char pal, prio; } NP_SPR;
static NP_SPR np_spr[64];
static unsigned int np_sprCount[4];

static __attribute__((noinline)) void np_frameSprList(unsigned int bw, unsigned int sx, unsigned int sy)
{
	unsigned int i, px = 0, py = 0;
	const unsigned char *t = sprite_table;
	np_sprCount[1] = np_sprCount[2] = np_sprCount[3] = 0;
	for (i = 0; i < 64; i++, t += 4)
	{
		unsigned int code = *(const unsigned short *)t, pr = (code >> 11) & 3, x, y;
		np_spr[i].prio = 0;
		px = ((code & 0x0400 ? px : 0) + t[2]) & 255;
		py = ((code & 0x0200 ? py : 0) + t[3]) & 255;
		if (!pr || code <= 0xff) continue;
		x = (px + sx) & 255;
		y = (py + sy) & 255;
		if ((x > 167 && x < 249) || (y > 151 && y < 249)) continue;
		np_spr[i].x = x > 248 ? (int)x - 256 : (int)x;
		np_spr[i].y = y > 248 ? (int)y - 256 : (int)y;
		np_spr[i].code = code;
		np_spr[i].pal = bw ? (code >> 13) & 1 : sprite_palette_numbers[i] & 15;
		np_spr[i].prio = pr;
		np_sprCount[pr]++;
	}
}

static __attribute__((noinline)) void np_frameSprites(const NP_FRAME *f, unsigned int pr)
{
	int i;
	int pitchB = f->pitch * 2;
	unsigned int left = np_sprCount[pr];
#ifdef __arm__
	static const np_tileFn fnT[4] = { np_tTNA, np_tTNU, np_tTFA, np_tTFU };
#endif
	for (i = 63; left; i--)
	{
		const NP_SPR *s = &np_spr[i];
		const unsigned short *src;
		const unsigned int *tab, *w;
		unsigned short *d;
		int x, y, h, a = 0, step = 2, flip;
		if (s->prio != pr) continue;
		left--;
		x = s->x; y = s->y; h = 8;
		if (x + 8 <= f->x0 || x >= f->x1) continue;
		if (y < f->y0) { a = f->y0 - y; h -= a; y = f->y0; }
		if (y + h > f->y1) h = f->y1 - y;
		if (h <= 0) continue;
		src = patterns + ((s->code & 0x1ff) << 3);
		w = (const unsigned int *)src;
		if (!(w[0] | w[1] | w[2] | w[3])) continue;
		if (s->code & 0x4000) { src += 7 - a; step = -2; }
		else src += a;
		flip = s->code >> 15;
		tab = np_tab(s->pal, flip);
		d = f->dst + y * f->pitch + x;
		if (x < f->x0 || x + 8 > f->x1)
			np_tileClip(d, src, h, tab, step, pitchB, x < f->x0 ? f->x0 - x : 0, x + 8 > f->x1 ? f->x1 - x : 8, flip, 0);
		else
#ifdef __arm__
			fnT[(((unsigned long)d >> 1) & 1) + (flip << 1)](d, src, h, tab, step, pitchB);
#else
			np_tileC(d, src, h, tab, step, pitchB, flip, 0);
#endif
	}
}

static __attribute__((noinline)) void np_fill(const NP_FRAME *f, int x0, int x1, int y0, int y1, unsigned int c)
{
	int y;
	c |= c << 16;
	for (y = y0; y < y1; y++)
	{
		unsigned short *d = f->dst + y * f->pitch + x0, *e = f->dst + y * f->pitch + x1;
		if (d < e && ((unsigned long)d & 2)) *d++ = (unsigned short)c;
		while (d + 2 <= e) { *(unsigned int *)d = c; d += 2; }
		if (d < e) *d = (unsigned short)c;
	}
}

/* NP39: the picture registers as they were on a line */
typedef struct
{
	unsigned int win;       /* window x, y, width, height */
	unsigned int plane;     /* priority | front x << 16 | front y << 24 */
	unsigned int scr;       /* back x, back y, sprites x, sprites y */
	unsigned int col;       /* background colour | outside colour << 16 (raw) */
} NP_REGS;
static inline __attribute__((always_inline)) void np_readRegs(NP_REGS *g)
{
	const unsigned char *v = wndTopLeftX - 2;   /* 0x8000 */
	unsigned int bg;
	g->win = *(const unsigned short *)(v + 2) | ((unsigned int)*(const unsigned short *)(v + 4) << 16);
	g->plane = v[0x30] | ((unsigned int)*(const unsigned short *)(v + 0x32) << 16);
	g->scr = *(const unsigned short *)(v + 0x34) | ((unsigned int)*(const unsigned short *)(v + 0x20) << 16);
	if (v[0x118] & 0x80) bg = bgTable[v[0x118] & 7];
	else bg = m_emuInfo.machine == NGP ? bwTable[0] : bgTable[0];
	g->col = bg | ((unsigned int)oowTable[v[0x12] & 7] << 16);
}
static int np_palSame(const unsigned short *a, const unsigned short *b)
{
	const unsigned int *p = (const unsigned int *)a, *q = (const unsigned int *)b;
	int n = 24;
	do { if (p[0] != q[0] || p[1] != q[1] || p[2] != q[2] || p[3] != q[3]) return 0; p += 4; q += 4; } while (--n);
	return 1;
}
static __attribute__((noinline)) void np_drawBand(const NP_REGS *g, int ya, int yb, const unsigned short *palsrc, int whole)
{
	NP_FRAME f;
	unsigned int bg, oow, front, bx, fx, by, fy;
	int full, ww, wh;
	f.dst = np_frameDst ? np_frameDst : drawBuffer;
	f.pitch = np_frameDst ? np_framePitch : 160;
	f.bw = m_emuInfo.machine == NGP;
	oow = (unsigned short)NGPC_TO_RGB565((g->col >> 16));
	bg = (unsigned short)NGPC_TO_RGB565((g->col & 0xffff));
	ww = (g->win >> 16) & 255; wh = g->win >> 24;
	f.x0 = g->win & 255; f.x1 = f.x0 + ww;
	f.y0 = (g->win >> 8) & 255; f.y1 = f.y0 + wh + 1;
	if (f.x1 > NGPC_SIZEX) f.x1 = NGPC_SIZEX;
	if (f.y0 < ya) f.y0 = ya;
	if (f.y1 > yb) f.y1 = yb;
	if (!ww || !wh || f.x0 >= f.x1 || f.y0 >= f.y1)
	{
		np_fill(&f, 0, NGPC_SIZEX, ya, yb, oow);
		return;
	}
	np_sec = 8;
	np_bwSrc = whole ? bw_palette_table : np_lineBw;
	np_framePal(f.bw, bg, palsrc);
	if (whole) np_frameSprList(f.bw, (g->scr >> 16) & 255, g->scr >> 24);
	front = g->plane & 0x80;   /* set: the front plane is the lower one */
	fx = (g->plane >> 16) & 255; fy = g->plane >> 24;
	bx = g->scr & 255; by = (g->scr >> 8) & 255;
	/* Wrestling Madness, Big Bang Pro Wrestling (as in np_drawLine) */
	if (front && mainrom[0x000020] == 0x66 && !by) bx = 1;
	full = !np_sprCount[1];      /* no sprites behind both planes: the lower plane paints the background too */
	if (!full)
	{
		np_sec = 3; np_fill(&f, f.x0, f.x1, f.y0, f.y1, bg);
		np_sec = 9; np_frameSprites(&f, 1);
	}
	np_sec = 10;
	{
		int cover = f.y1 - f.y0 < 16 ? 0 : front ? np_frameCover(&f, tile_table_back, bx, by) : np_frameCover(&f, tile_table_front, fx, fy);
		if (front) np_framePlane(&f, tile_table_front, 16, fx, fy, full, cover, bx, by);
		else np_framePlane(&f, tile_table_back, 32, bx, by, full, cover, fx, fy);
	}
	np_sec = 9; if (np_sprCount[2]) np_frameSprites(&f, 2);
	np_sec = 10;
	if (front) np_framePlane(&f, tile_table_back, 32, bx, by, 0, 0, 0, 0);
	else np_framePlane(&f, tile_table_front, 16, fx, fy, 0, 0, 0, 0);
	np_sec = 9; if (np_sprCount[3]) np_frameSprites(&f, 3);
	np_sec = 3;
	if (f.x0 | (NGPC_SIZEX - f.x1) | (f.y0 - ya) | (yb - f.y1))
	{
		np_fill(&f, 0, NGPC_SIZEX, ya, f.y0, oow);
		np_fill(&f, 0, NGPC_SIZEX, f.y1, yb, oow);
		np_fill(&f, 0, f.x0, f.y0, f.y1, oow);
		np_fill(&f, f.x1, NGPC_SIZEX, f.y0, f.y1, oow);
	}
}

static __attribute__((noinline)) void np_drawFrame(void)
{
	NP_REGS g;
	memset(np_tileKind, 0, sizeof(np_tileKind));
	np_readRegs(&g);
	np_drawBand(&g, 0, NGPC_SIZEY, palette_table, 1);
}

/* ------------------------------------------------------------------------
 * NP39: line by line (np_frameMode 0), but fast. The picture is the one the
 * line renderer (np_drawLine) makes, to the pixel; only the moment of the
 * drawing changes. Each line is noted when its time comes. The noted lines
 * are drawn together, by tiles, when something they depend on is about to
 * change: a picture register, the colours (looked at every 8 lines) or the
 * tiles and maps in video memory (the CPU's writes call np_vramFlush first,
 * see mem_writeB). Most games touch none of it in the middle of the picture,
 * and then the whole picture is one piece. */
int np_linePend = 0;                        /* there are noted lines not drawn yet */
static NP_REGS np_lineRegs;
static int np_lineFrom, np_lineTo;
static unsigned short np_linePal[192];
unsigned np_bandSum = 0, np_bandFrames = 0;   /* for the log */

static __attribute__((noinline)) void np_lineFlush(void)
{
	if (!np_linePend) return;
	np_linePend = 0;
	np_bandSum++;
	np_drawBand(&np_lineRegs, np_lineFrom, np_lineTo + 1, np_linePal, 0);
}
void np_vramFlush(void)
{
	unsigned char ps = np_sec;
	np_lineFlush();
	memset(np_tileKind, 0, sizeof(np_tileKind));   /* the tiles may look different from now on */
	np_sec = ps;
}
static __attribute__((noinline)) void np_noteLine(int y)
{
	NP_REGS g;
	const unsigned int bw = m_emuInfo.machine == NGP;
	np_readRegs(&g);
	if (y == 0)
	{
		np_linePend = 0;
		np_bandFrames++;
		memset(np_tileKind, 0, sizeof(np_tileKind));
		np_frameSprList(bw, (g.scr >> 16) & 255, g.scr >> 24);   /* as the line renderer: the sprites of the first line */
	}
	g.scr &= 0xffff;
	if (!(y & 7))
	{
		if (!bw)
		{
			if (!np_palSame(np_linePal, palette_table)) { np_lineFlush(); memcpy(np_linePal, palette_table, 384); }
		}
		else if (memcmp(np_lineBw, bw_palette_table, 24)) { np_lineFlush(); memcpy(np_lineBw, bw_palette_table, 24); }
	}
	if (np_linePend && (np_lineRegs.win != g.win || np_lineRegs.plane != g.plane || np_lineRegs.scr != g.scr || np_lineRegs.col != g.col))
		np_lineFlush();
	if (!np_linePend) { np_lineRegs = g; np_lineFrom = y; np_linePend = 1; }
	np_lineTo = y;
}

/* NP09: picture mode. 0 = line by line as the real hardware (RACE), 1 = the
 * whole picture at once at the start of vblank, from the state the game left
 * at that moment. Mode 1 hides changes the game makes to sprites and tiles
 * while the picture is being drawn; it loses mid-picture scroll effects. */
int np_frameMode = 1;
/* NP48: pictures that are the same as the last one are neither drawn nor sent
 * to the screen again: many games move things only every other frame.
 * np_vdpChanged: something was written since the last drawn picture was begun
 * (tlcs900h.c). One in 30 is drawn anyway, just in case. */
int np_vdpChanged = 1, np_samePic = 0;
unsigned np_sameN = 0;
static int np_picWhole = 0, np_picDirty = 1, np_sameRun = 0;

void myGraphicsBlitLine(unsigned char render)  /* NOTA */
{
	unsigned char np_prev = np_sec;
	np_sec = 3;
    if (*scanlineY < 152)
    {
        if (*scanlineY == 0)
        {
            np_picWhole = render;
            if (render) { np_picDirty |= np_vdpChanged; np_vdpChanged = 0; }
        }
        if (render && !np_frameMode)
        {
            if (np_fastDraw) np_noteLine(*scanlineY);
            else np_drawLine(*scanlineY);
        }
        if (*scanlineY == 151)
        {
            static unsigned char lastFast = 2;
            unsigned char fast = np_fastDraw;
            if (render && fast != lastFast)
            {
                /* the two renderers keep their colour tables differently */
                unsigned int p;
                lastFast = fast; np_palForce = 1;
                for (p = 0; p < 48; p++) np_pairOk[p] = 0;
            }
            np_samePic = 0;
            if (render)
            {
                if (np_picWhole && !np_picDirty && !np_vdpChanged && !np_palForce && np_sameRun < 30)
                {
                    np_samePic = 1; np_sameRun++; np_sameN++;
                    np_linePend = 0;
                }
                else
                {
                    np_sameRun = 0;
                    /* begun half way through (after a frame that was not drawn): the next one is needed */
                    np_picDirty = !np_picWhole;
                }
            }
            if (np_samePic) ;
            else if (render && fast && !np_frameMode)
                np_lineFlush();
            else if (render && fast)
                np_drawFrame();
            else if (render && np_frameMode)
            {
                unsigned int y;
                for (y = 0; y < 152; y++)
                    np_drawLine(y);
            }
            /* start VBlank period */
            tlcsMemWriteB(0x00008010,tlcsMemReadB(0x00008010) | 0x40);
            graphics_paint(render);
        }
        *scanlineY+= 1;
    }
    else if (*scanlineY == 198)
    {
        /* stop VBlank period */
        tlcsMemWriteB(0x00008010,tlcsMemReadB(0x00008010) & ~0x40);

        *scanlineY = 0;
    }
    else
        *scanlineY+= 1;
	np_sec = np_prev;
}


/*
 *
 * General Routines
 *
 */

void graphics_init(void)
{
    palette_init = palette_init16;
    palette_init(RMASK, GMASK, BMASK);
    drawBuffer = (unsigned short*)screen->pixels;

    switch(m_emuInfo.machine)
    {
	    case NGP:
		    bgTable  = (unsigned short *)bwTable;
		    oowTable = (unsigned short *)bwTable;
		    *scanlineY = 0;
		    break;
	    case NGPC:
		    bgTable  = (unsigned short *)get_address(0x000083E0);
		    oowTable  = (unsigned short *)get_address(0x000083F0);
		    *scanlineY = 0;
		    break;
    }
}
