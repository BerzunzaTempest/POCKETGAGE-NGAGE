/* NP01 - Neo Geo Pocket / Color emulator for the Nokia N-Gage QD.
 * Emulation core: RACE! (GPL 2; Judge_, Flavor, Akop Karapetyan, theelf and
 * the libretro team). This file is the N-Gage front end: it reuses what the
 * GPFCE, Keen 4 and Metal Gear Solid Mobile ports learned (direct screen,
 * pencil keys, 8 kHz sound with an adaptive cushion, background pause).
 *
 * E:\NGPC\        the first .ngc / .ngp / .npc found is loaded
 * E:\NGPC\NP01.LOG timing and diagnostics
 * E:\NGPC\*.ngf   game saves (written by the core when leaving)
 */
#include <SDL3/SDL.h>
#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

#include "types.h"
#include "main.h"
#include "race-memory.h"
#include "graphics.h"
#include "tlcs900h.h"
#include "neopopsound.h"
#include "sound.h"
#include "flash.h"
#include "np_libretro.h"
#include "state.h"

#define NP_TAG      "v1.56"
/* NP29: NP16-NP27 closed at random places; NP28 ran well once the menu and
 * report functions stopped being merged ("inlined") by GCC 4.6 into the
 * huge NP_Run. They are now kept as separate functions on purpose. */
#define NP_NOINL __attribute__((noinline))
#define NP_DIR      "E:\\NGPC\\"
static char NP_LOGFILE[40] = NP_DIR "POCKETGAGE.LOG";
#define NP_NAME     "PocketGage"    /* NP31: the emulator's name (NP32: one word) */
#define NP_VERSION  "1.56"
/* 1.54: 1 = test build: speed reports, sampling thread, voice trace, processor
 * notes and the pencil + 5 / 7 / 8 / 9 tools; 0 = release */
#ifndef NP_DIAG
#define NP_DIAG 0
#endif
#define NP_RATE     8000            /* sound output, mono */
#define NP_CPU_FREQ 6144000         /* TLCS-900H, as in RACE's libretro front end */
#define NP_SCR_X    8               /* 160x152 centred in 176x208 */
#define NP_SCR_Y    28

/* ---- Symbian helpers (np_sys.cpp) ---- */
void MG_MakeDir(void);
unsigned short *MG_ScreenBase(void);
int MG_ScreenUpdate(void);
void MG_KeepAwake(void);
int MG_PenInit(void);
int MG_PenPoll(void);
void MG_PenCapture(int on);
int MG_Foreground(void);
int MG_ForegroundInfo(void);
int MG_FindRom(const char *dir, char *out, int outLen);
void MG_RamInfo(int *total, int *freeb, int *maxfree);
void *MG_RFOpen(const char *path, unsigned *size);
int MG_RFRead(void *h, unsigned pos, void *buf, unsigned len);
void MG_RFClose(void *h);
int MG_ProfStart(volatile unsigned char *sec, volatile unsigned *counts, volatile int *stop,
	volatile unsigned *pc, volatile unsigned *pcBuf, volatile unsigned *pcIdx,
	volatile unsigned *zpc, volatile unsigned *zBuf, volatile unsigned *zIdx);

/* ---- what the RACE core expects from its front end ---- */
struct ngp_screen *screen = 0;
int setting_ngp_language = 0;        /* 0x6F87: 0 = English, 1 = Japanese (RACE main.c); NP15 */
int gfx_hacks = 0;
int tipo_consola = 0;                /* 0 = colour console */
char retro_save_directory[2048] = NP_DIR;
uint8_t ngpInputState = 0;            /* NP01: pad bits read by the core (libretro.c defined it) */
static void NP_CoreLog(enum retro_log_level level, const char *fmt, ...);
retro_log_printf_t log_cb = NP_CoreLog;
extern int neopop_audio_accurate;

/* ---------------- log ---------------- */
static FILE *np_log = 0;
static Uint64 np_t0 = 0;
static int np_lazy = 0;
#define NP_LOGBUF 49152
static int np_logHeld = 0;   /* NP41: bytes of the log not written yet */
static int np_logSync = 0;
static unsigned *np_stackLo = 0;   /* NP21: our own stack, to report how much of it was used */
static unsigned NP_StackUsed(void);
int MG_ExeStackSize(void);                  /* NP24: main stack size written in our own .exe */
static unsigned *np_wmLo = 0, *np_wmHi = 0;  /* NP24: painted part of the normal stack */
static unsigned NP_NormalStackUsed(void)
{
	unsigned *p = np_wmLo;
	if (!p) return 0;
	while (p < np_wmHi && *p == 0x5AA5C33Cu) p++;
	return (unsigned)((char *)np_wmHi - (char *)p);
}   /* NP21: close and reopen the log after each line (survives a crash) */
static void NP_AudioKeepAlive(void);   /* NP26 */
static unsigned np_exitAt = 0;         /* 1.54: when the exit screen appeared */
static int np_inExc = 0;
static void __attribute__((noinline)) NP_Spin(unsigned n)
{
	__asm__ volatile("1:\n\tsubs %0, %0, #1\n\tbne 1b" : "+r"(n) : : "cc");
}
static unsigned NP_Ms(void) { return (unsigned)(SDL_GetTicks() - np_t0); }
static void NPL(const char *fmt, ...)
{
	char line[300];
	va_list ap;
	if (!np_inExc) NP_AudioKeepAlive();   /* NP26: writing the log can stop the game for a while */
	if (!np_log)
	{
		FILE *q = fopen(NP_DIR "SINSONIDO.TXT", "rb");
		if (q) { fclose(q); SDL_strlcpy(NP_LOGFILE, NP_DIR "POCKETGAGE_S.LOG", sizeof(NP_LOGFILE)); }
		np_log = fopen(NP_LOGFILE, "w");
		if (!np_log) return;
		/* NP41: 8 KB filled in about a minute, and writing them stopped the
		 * game for 0.3 s. Now the log waits in memory while playing: it goes
		 * to the card when the menu opens, in the background and on exit. */
		{
			char *b = (char *)malloc(NP_LOGBUF);
			if (b) setvbuf(np_log, b, _IOFBF, NP_LOGBUF);
			else setvbuf(np_log, 0, _IOFBF, 8192);
		}
	}
	va_start(ap, fmt);
	SDL_vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	np_logHeld += fprintf(np_log, "%7u %s\r\n", NP_Ms(), line);
	/* NP27: back to NP15's way (fflush); closing and reopening the log after
	 * each line (NP21-NP26) is no longer done */
	if (np_logSync || !np_lazy) { fflush(np_log); np_logHeld = 0; }
}
#if NP_DIAG
#define NPD NPL
#else
#define NPD(...) ((void)0)   /* release: a line reaches the card in 60 ms, too long for every key */
#endif
static void NP_CoreLog(enum retro_log_level level, const char *fmt, ...)
{
	char line[256];
	size_t n;
	va_list ap;
	va_start(ap, fmt);
	SDL_vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	n = strlen(line);
	while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
	NPL("RACE(%d): %s", (int)level, line);
}

/* ---------------- screen helpers and text (from MG36) ---------------- */
static void NP_Rect(unsigned short *lcd, int x0, int y0, int w, int h, unsigned short c)
{
	int x, y;
	for (y = y0; y < y0 + h; y++)
		if (y >= 0 && y < 208)
			for (x = x0; x < x0 + w; x++)
				if (x >= 0 && x < 176) lcd[y * 176 + x] = c;
}
#include "np_font.h"
static int NP_TextW(const MgFont *f, const char *str)
{
	const unsigned char *t = (const unsigned char *)str;
	int w = 0;
	for (; *t; t++) { unsigned c = *t < 128 ? *t : '?'; if (f->off[c] == 0xFFFF) c = '?'; w += f->adv[c]; }
	return w;
}
static void NP_Text(unsigned short *lcd, int x, int y, const char *str, const MgFont *f, unsigned short col)
{
	const unsigned char *t = (const unsigned char *)str;
	unsigned fr = (col >> 8) & 15u, fg = (col >> 4) & 15u, fb = col & 15u;
	for (; *t; t++)
	{
		unsigned c = *t < 128 ? *t : '?';
		const unsigned char *b;
		int w, gx, gy, i = 0;
		if (f->off[c] == 0xFFFF) c = '?';
		w = f->w[c]; b = f->bits + f->off[c];
		for (gy = 0; gy < f->h; gy++)
		{
			int py = y + gy;
			for (gx = 0; gx < w; gx++, i++)
			{
				unsigned al = (b[i >> 1] >> ((i & 1) * 4)) & 15u;
				int px = x + f->xo[c] + gx;
				if (al && px >= 0 && px < 176 && py >= 0 && py < 208)
				{
					unsigned short *q = lcd + py * 176 + px;
					if (al == 15) *q = col;
					else
					{
						unsigned o = *q, r = (o >> 8) & 15u, g = (o >> 4) & 15u, bl = o & 15u;
						r = (r * (15u - al) + fr * al + 7u) / 15u; g = (g * (15u - al) + fg * al + 7u) / 15u; bl = (bl * (15u - al) + fb * al + 7u) / 15u;
						*q = (unsigned short)((r << 8) | (g << 4) | bl);
					}
				}
			}
		}
		x += f->adv[c];
	}
}
static void NP_TextC(unsigned short *lcd, int y, const char *text, const MgFont *f, unsigned short col)
{
	NP_Text(lcd, (176 - NP_TextW(f, text)) / 2, y, text, f, col);
}
/* grey screens, as chosen for Metal Gear Solid Mobile */
#define NP_SCR_BG   0x0102          /* NP16: purple, as the menu */
#define NP_SCR_LINE 0x095D
#define NP_SCR_ACC  0x0C9F
#define NP_SCR_DIM  0x0777

/* ---------------- skins (NP31) ----------------
 * A 176x208 BMP in E:\NGPC\SKINS\ covers the bands around the 160x152
 * picture (8 px at the sides, 28 above and below). It is drawn only when
 * the whole screen is redrawn (start, after the menu, after the volume bar),
 * so it costs nothing while playing. SKIN.TXT keeps the chosen file. */
static unsigned short *np_skin = 0;
static char np_skinName[64] = "";
static void NP_Border(unsigned short *lcd, int x, int y, int w, int h)
{
	int r;
	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > 176) w = 176 - x;
	if (y + h > 208) h = 208 - y;
	if (w <= 0 || h <= 0) return;
	if (!np_skin) { NP_Rect(lcd, x, y, w, h, 0x0000); return; }
	for (r = y; r < y + h; r++) memcpy(lcd + r * 176 + x, np_skin + r * 176 + x, w * 2);
}
static unsigned NP_Rd16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static unsigned NP_Rd32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }
/* name "" = no skin. Returns 1 if it worked; on failure the old skin stays */
static NP_NOINL int NP_LoadSkin(const char *name)
{
	char p[160];
	FILE *f;
	unsigned char *buf = 0;
	unsigned short *sk = 0;
	long size;
	unsigned off = 0, dib = 0, bpp = 0, comp = 0, ncol = 0, stride = 0, rmask = 0;
	int w = 0, h = 0, top = 0, x, y;
	const char *why = 0;
	if (!name || !name[0])
	{
		if (np_skin) SDL_free(np_skin);
		np_skin = 0; np_skinName[0] = 0;
		NPL("SKIN: ninguno");
		return 1;
	}
	SDL_snprintf(p, sizeof(p), "%sSKINS\\%s", NP_DIR, name);
	f = fopen(p, "rb");
	if (!f) { NPL("SKIN: no se pudo abrir %s", p); return 0; }
	fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
	if (size < 54 || size > 600 * 1024) why = "tamano de archivo raro";
	else if (!(buf = (unsigned char *)SDL_malloc(size))) why = "sin memoria";
	else if (fread(buf, 1, size, f) != (size_t)size) why = "no se pudo leer";
	fclose(f);
	if (!why && (buf[0] != 'B' || buf[1] != 'M')) why = "no es un BMP";
	if (!why)
	{
		off = NP_Rd32(buf + 10); dib = NP_Rd32(buf + 14);
		w = (int)NP_Rd32(buf + 18); h = (int)NP_Rd32(buf + 22);
		bpp = NP_Rd16(buf + 28); comp = NP_Rd32(buf + 30); ncol = dib >= 40 ? NP_Rd32(buf + 46) : 0;
		top = h < 0; if (top) h = -h;
		if (comp == 3 && size >= 58) rmask = NP_Rd32(buf + 54);
		stride = ((w * bpp + 31) / 32) * 4;
		if (w != 176 || h != 208) why = "debe medir 176x208";
		else if (!(bpp == 24 || bpp == 32 || bpp == 16 || bpp == 8 || bpp == 4)) why = "colores no soportados (usa 24 bits)";
		else if (!(comp == 0 || (comp == 3 && (bpp == 16 || bpp == 32)))) why = "BMP comprimido (guardalo sin compresion)";
		else if (off + stride * (unsigned)h > (unsigned)size) why = "archivo incompleto";
		else if (!(sk = (unsigned short *)SDL_malloc(176 * 208 * 2))) why = "sin memoria";
	}
	if (why)
	{
		NPL("SKIN: %s: %s", name, why);
		if (buf) SDL_free(buf);
		return 0;
	}
	if (!ncol || ncol > 256) ncol = 1u << (bpp <= 8 ? bpp : 8);
	for (y = 0; y < 208; y++)
	{
		const unsigned char *row = buf + off + (top ? y : 207 - y) * stride;
		for (x = 0; x < 176; x++)
		{
			unsigned r, g, b, v, i;
			if (bpp == 24) { b = row[x * 3]; g = row[x * 3 + 1]; r = row[x * 3 + 2]; }
			else if (bpp == 32) { b = row[x * 4]; g = row[x * 4 + 1]; r = row[x * 4 + 2]; }
			else if (bpp == 16)
			{
				v = NP_Rd16(row + x * 2);
				if (rmask == 0xF800) { r = (v >> 11) << 3; g = ((v >> 5) & 63) << 2; b = (v & 31) << 3; }
				else { r = ((v >> 10) & 31) << 3; g = ((v >> 5) & 31) << 3; b = (v & 31) << 3; }
			}
			else
			{
				unsigned po;
				i = bpp == 8 ? row[x] : (x & 1 ? row[x >> 1] & 15 : row[x >> 1] >> 4);
				if (i >= ncol) i = 0;
				po = 14 + dib + i * 4;
				if (po + 3 > (unsigned)size) { b = g = r = 0; }
				else { b = buf[po]; g = buf[po + 1]; r = buf[po + 2]; }
			}
			sk[y * 176 + x] = (unsigned short)(((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4));
		}
	}
	SDL_free(buf);
	if (np_skin) SDL_free(np_skin);
	np_skin = sk;
	SDL_strlcpy(np_skinName, name, sizeof(np_skinName));
	NPL("SKIN: %s (%u bits)", name, bpp);
	return 1;
}
static void NP_SaveSkinChoice(void)
{
	FILE *f = fopen(NP_DIR "SKIN.TXT", "wb");
	if (f) { fputs(np_skinName, f); fclose(f); }
}
static void NP_LoadSkinChoice(void)
{
	char n[64];
	size_t k;
	FILE *f = fopen(NP_DIR "SKIN.TXT", "rb");
	if (!f)
	{
		/* 1.54: the first time, the black one with dots (choosing None is kept) */
		NPL("SKIN: el de fabrica");
		NP_LoadSkin("PUNTOS.bmp");
		return;
	}
	k = fread(n, 1, sizeof(n) - 1, f);
	fclose(f);
	n[k] = 0;
	while (k && (n[k - 1] == '\r' || n[k - 1] == '\n' || n[k - 1] == ' ')) n[--k] = 0;
	if (n[0]) NP_LoadSkin(n);
}

static void npm_splash(void);
static void npm_loading(void);
static void npm_intro(void);
static NP_NOINL void NP_Message(const char *line1, const char *line2)
{
	unsigned short *lcd = MG_ScreenBase();
	if (!lcd) return;
	NP_Rect(lcd, 0, 0, 176, 208, NP_SCR_BG);
	NP_Rect(lcd, 0, 86, 176, 1, NP_SCR_LINE);
	NP_Rect(lcd, 0, 121, 176, 1, NP_SCR_LINE);
	NP_TextC(lcd, 95, line1, &mgf_msg, 0x0FFF);
	if (line2) NP_TextC(lcd, 177, line2, &mgf_body, NP_SCR_DIM);
	MG_ScreenUpdate();
}

/* ---------------- colours and brightness ----------------
 * The NGPC has 4096 colours, 4 bits per channel, like the N-Gage screen:
 * RACE's colour table is filled with the screen's own format (0x0RGB), so a
 * finished frame is copied as it is. Brightness is applied in that table. */
/* NP04: brightness curves 1.0, 0.85, 0.72, 0.6, 0.5 worked out beforehand
   (no floating point on the N-Gage) */
static const unsigned char np_gamma4[5][16] = {
	{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15},
	{0,2,3,4,5,6,7,8,9,10,11,12,12,13,14,15},
	{0,2,4,5,6,7,8,9,10,10,11,12,13,14,14,15},
	{0,3,4,6,7,8,9,9,10,11,12,12,13,14,14,15},
	{0,4,5,7,8,9,9,10,11,12,12,13,13,14,14,15}
};
static int np_bright = 1;
/* NP37: the new renderer (graphics.c). np_drawMode: 0 = line by line as in
 * 1.53, 1 = by tiles into memory and then copied, 2 = by tiles straight to
 * the screen memory. Pencil + 8 changes it. */
extern int np_fastDraw, np_framePitch, np_palForce, np_zSkip;
extern unsigned short *np_frameDst;
extern unsigned np_zSkipT, np_zRunT, np_zSteps, np_zFound, np_zTurn;
static int np_drawMode = 1;   /* NP38: 2 shows half drawn pictures: the phone is still sending the last one */
int flashSaveTick(void);
int flashSaveNow(void);
extern unsigned np_flashWrites;
extern unsigned np_bandSum, np_bandFrames;   /* NP39 */
extern unsigned np_dacCount, np_dacByDma, np_dacDry; extern int np_dacPer;   /* NP41: voices */
static unsigned np_gapMax = 0, np_gapLast = 0;   /* longest time between two frames */
static const char *const np_drawName[3] = { "como 1.53", "nuevo con copia", "nuevo directo" };
static NP_NOINL void NP_BuildPalette(void)
{
	const unsigned char *lut = np_gamma4[np_bright];
	int i;
	/* RACE index: b*256 + g*16 + r (the NGPC's own 0x0BGR) */
	for (i = 0; i < 4096; i++)
		totalpalette[i] = (lut[i & 15] << 8) | (lut[(i >> 4) & 15] << 4) | lut[(i >> 8) & 15];
	np_palForce = 1;   /* NP37: the renderer converts its colours again */
}

/* ---------------- on-screen bar (volume / brightness) ---------------- */
static int np_userVol = 8;          /* 0..10 */
static unsigned np_osdUntil = 0;
static int np_osdKind = 0;          /* 0 volume, 1 brightness, 2 text (NP09) */
static char np_osdText[48];
static int np_fpsShow = 1, np_fpsDirty = 1;              /* NP12: fps counter */
static unsigned np_fpsShownVal = 0, np_fpsEmuVal = 0;
static void NP_SetSize(int n);
static void NP_ShowOsd(int kind) { np_osdKind = kind; np_osdUntil = NP_Ms() + 1500; }
static void NP_ShowText(const char *t)
{
	SDL_strlcpy(np_osdText, t, sizeof(np_osdText));
	np_osdKind = 2; np_osdUntil = NP_Ms() + 2000;
}
/* NP46: size of the picture: 0 = 160x152 (the real one), 1 = 176x167 (as wide
 * as the screen, right shape), 2 = 176x208 (whole screen; 1.56: the default).
 * TAMANO.TXT keeps it. In 1 and 2 the counter and the bars go over the picture. */
void np_scale(unsigned short *lcd, const unsigned short *src, int lines, const unsigned short *ov, int ox, int oy, int ow, int oh, int force);
extern unsigned np_linesSent, np_linesAll;
static int np_size = 0;
static const char *const np_sizeName[3] = { "original 160x152", "ancha 176x167", "llena 176x208" };
/* y0: its first line, 182 on the screen. (NP46 passed "np_ov - 182 lines"
 * here: an address outside any object, which the N-Gage's program format
 * moves together with the wrong section: it wrote over other memory) */
static void NP_DrawOsd(unsigned short *lcd, int y0)
{
	const int h = 22;
	int i, n, val, segW;
	unsigned short on = np_osdKind ? 0x0FD3 : 0x03F6;
	if (!np_osdUntil) return;
	if ((int)(NP_Ms() - np_osdUntil) > 0)
	{
		np_osdUntil = 0;
		if (!np_size) NP_Border(lcd, 0, 180, 176, 28);   /* back to the border (NP31: or the skin) */
		return;
	}
	NP_Rect(lcd, 4, y0, 168, h, 0x0000);
	NP_Rect(lcd, 4, y0, 168, 1, 0x0888); NP_Rect(lcd, 4, y0 + h - 1, 168, 1, 0x0888);
	NP_Rect(lcd, 4, y0, 1, h, 0x0888); NP_Rect(lcd, 171, y0, 1, h, 0x0888);
	if (np_osdKind == 2)
	{
		NP_TextC(lcd, y0 + 5, np_osdText, &mgf_body, 0x0FFF);
		return;
	}
	if (np_osdKind == 0)
	{
		NP_Rect(lcd, 10, y0 + 8, 4, 6, on);
		for (i = 0; i < 6; i++) NP_Rect(lcd, 14 + i, y0 + 7 - i / 2, 1, 8 + (i / 2) * 2, on);
		n = 10; val = np_userVol;
	}
	else
	{
		NP_Rect(lcd, 13, y0 + 8, 6, 6, on);
		NP_Rect(lcd, 15, y0 + 3, 2, 3, on); NP_Rect(lcd, 15, y0 + 16, 2, 3, on);
		NP_Rect(lcd, 8, y0 + 10, 3, 2, on); NP_Rect(lcd, 21, y0 + 10, 3, 2, on);
		n = 5; val = np_bright + 1;
	}
	segW = 138 / n;
	for (i = 0; i < n; i++)
		NP_Rect(lcd, 28 + i * segW, y0 + 5, segW - 2, h - 10, i < val ? on : 0x0333);
}
static void NP_SaveSetting(const char *file, int v)
{
	char p[64];
	FILE *f;
	SDL_snprintf(p, sizeof(p), "%s%s", NP_DIR, file);
	f = fopen(p, "wb");
	if (f) { fprintf(f, "%d", v); fclose(f); }
}
/* NP31: volume and brightness are written to the card 2 s after the last
 * change (NP30: writing on every key press slowed the game and cut the sound) */
static int np_pendVol = 0, np_pendBright = 0;
static unsigned np_pendAt = 0;
static void NP_FlushSettings(void)
{
	if (np_pendVol) { np_pendVol = 0; NP_SaveSetting("VOLUMEN.TXT", np_userVol); }
	if (np_pendBright) { np_pendBright = 0; NP_SaveSetting("BRILLO.TXT", np_bright); }
}
static int NP_LoadSetting(const char *file, int def, int lo, int hi)
{
	char p[64];
	int v = def;
	FILE *f;
	SDL_snprintf(p, sizeof(p), "%s%s", NP_DIR, file);
	f = fopen(p, "rb");
	if (f) { if (fscanf(f, "%d", &v) != 1) v = def; fclose(f); }
	return v < lo ? lo : v > hi ? hi : v;
}

/* NP40: how fast the processor is for us now. It must be the same as at the
 * start: if it goes down, something else is taking the time. */
static NP_NOINL void NP_SpeedNote(const char *when)
{
	unsigned t0 = SDL_GetTicks(), ms;
	NP_Spin(6000000);
	ms = SDL_GetTicks() - t0;
	if (ms) NPL("CPU %s: unos %u MHz para el emulador (%u ms, a los %u s)", when, (24000u + ms / 2) / ms, ms, t0 / 1000);
}

/* ---------------- sound: 8 kHz mono, adaptive cushion (MG25) ---------------- */
extern volatile int np_audRate, np_audOpen, np_audErr, np_audWant, np_audSeq, np_audOpens, np_audErrs, np_audLast, np_audUnder;   /* NP40: np_ngageaudio.cpp */
static int np_audSeen = 0;   /* the opening of the phone's stream the queue belongs to */
static SDL_AudioStream *np_astream = 0;
static int np_devFrames = 512, np_sndTarget = 1024, np_sndCuts = 0;
static unsigned np_sndSafeSince = 0;
static short np_sbuf[NP_RATE / 50 + 64];
static int np_sndFrac = 0;
static NP_NOINL void NP_AudioOpen(void)
{
	SDL_AudioSpec spec, dspec;
	int frames = 0;
	SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
	if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) { NPL("SONIDO: no se pudo iniciar: %s", SDL_GetError()); return; }
	SDL_zero(spec);
	spec.format = SDL_AUDIO_S16;
	spec.channels = 1;
	spec.freq = NP_RATE;
	np_astream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, 0, 0);
	if (!np_astream) { NPL("SONIDO: no se pudo abrir: %s", SDL_GetError()); return; }
	SDL_ResumeAudioStreamDevice(np_astream);
	SDL_zero(dspec);
	if (SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(np_astream), &dspec, &frames) && frames > 0)
		np_devFrames = frames;
	np_sndTarget = np_devFrames * 2;
	{
		unsigned w0 = NP_Ms();
		while (!np_audOpen && NP_Ms() - w0 < 2000) SDL_Delay(20);
		np_audSeen = np_audOpens;
		NPL("SONIDO: %s en %u ms, %d Hz mono, bloques de %d muestras (controlador corregido)", np_audOpen > 0 ? "abierto" : np_audOpen < 0 ? "con error" : "sin respuesta",
			NP_Ms() - w0, NP_RATE, np_devFrames);
	}
}
/* NP40 (as PicoGage 2.5.1): in the background the phone gets its sound back,
 * and a new stream is opened on return */
static NP_NOINL void NP_AudioRelease(void)
{
	if (!np_astream) return;
	np_audWant = 0;
	np_audSeq++;
}
static NP_NOINL void NP_AudioReopen(void)
{
	unsigned w0 = SDL_GetTicks();
	int e0 = np_audErrs;
	if (!np_astream) return;
	np_audOpen = 0;
	np_audWant = 1;
	np_audSeq++;
	while (!np_audOpen && SDL_GetTicks() - w0 < 1500) SDL_Delay(10);
	if (np_audOpen > 0) np_audSeen = np_audOpens;
	NPL("SONIDO: canal del telefono %s en %u ms; aperturas %d, errores %d (ultimo %d), vacios %d",
		np_audOpen > 0 ? "abierto de nuevo" : "ocupado, se sigue intentando", (unsigned)(SDL_GetTicks() - w0), np_audOpens, np_audErrs - e0, np_audLast, np_audUnder);
}
/* one emulated frame of sound; volume applied here */
/* NP42: what the game does with the voice channel (see tlcs900h.c) */
static NP_NOINL void NP_VoiceReport(void)
{
#if NP_DIAG
	static int lines = 0;
	unsigned i;
	for (i = 0; i < np_sndEvN && lines < 150; i++, lines++)
	{
		if (np_sndEv[i].what == 1) NPL("VOZ: empieza, desde %06X", np_sndEv[i].pc);
		else NPL("VOZ: %02X=%02X desde %06X", np_sndEv[i].what, np_sndEv[i].data, np_sndEv[i].pc);
	}
	if (np_sndEvLost) NPL("VOZ: %u cambios mas", np_sndEvLost);
	np_sndEvN = np_sndEvLost = 0;
	for (i = 0; i < (unsigned)np_vcN; i++)
	{
		const unsigned char *p = get_address(np_vcCode[i] - 48);
		char hex[150];
		int j, k = 0;
		if (!p) continue;
		for (j = 0; j < 64; j++) k += SDL_snprintf(hex + k, sizeof(hex) - k, j == 48 ? "|%02X" : "%02X", p[j]);
		NPL("VOZ: %s %06X: %s", i ? "llamada" : "rutina", np_vcCode[i], hex);
	}
#endif
	np_sndEvN = np_sndEvLost = 0;
	np_vcN = 0;
}
static NP_NOINL void NP_AudioFrame(void)
{
	int n, i, queued, gain;
	np_sndFrac += NP_RATE;
	n = np_sndFrac / 60;
	np_sndFrac -= n * 60;
	if (n > (int)(sizeof(np_sbuf) / sizeof(np_sbuf[0]))) n = (int)(sizeof(np_sbuf) / sizeof(np_sbuf[0]));
	sound_update((uint16_t *)np_sbuf, n * 2);
	dac_update((uint16_t *)np_sbuf, n * 2);
	if (!np_astream) return;
	/* NP42: the ear works by ratios: with equal steps level 1 was still loud
	 * (a tenth of the top). Now each step is about 3 to 4 dB */
	{
		static const short vol[11] = { 0, 5, 8, 13, 20, 32, 51, 80, 122, 180, 256 };
		gain = vol[np_userVol];
	}
	for (i = 0; i < n; i++)
	{
		int v = (np_sbuf[i] * gain) >> 8;
		np_sbuf[i] = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
	}
	if (np_audOpens != np_audSeen)
	{
		/* NP40: opened again late, or lost and recovered: what waited is old sound */
		np_audSeen = np_audOpens;
		NPL("SONIDO: canal del telefono recuperado (apertura %d, ultimo error %d)", np_audOpens, np_audLast);
		SDL_ClearAudioStream(np_astream);
		np_sndTarget = np_devFrames * 2;
	}
	queued = SDL_GetAudioStreamQueued(np_astream) / 2;
	if (queued == 0) { np_sndCuts++; np_sndTarget += 128; if (np_sndTarget > NP_RATE / 4) np_sndTarget = NP_RATE / 4; np_sndSafeSince = NP_Ms(); }
	else if (NP_Ms() - np_sndSafeSince > 4000) { np_sndSafeSince = NP_Ms(); if (np_sndTarget > np_devFrames + 256) np_sndTarget -= 32; }
	/* too much already queued (the game ran ahead): drop this frame's sound */
	if (queued > np_sndTarget + NP_RATE / 10) return;
	SDL_PutAudioStreamData(np_astream, np_sbuf, n * 2);
	/* too little: add a bit of silence so the device never runs dry */
	if (queued + n < np_devFrames)
	{
		static const short zero[128];
		SDL_PutAudioStreamData(np_astream, zero, sizeof(zero));
	}
}

/* NP26: while the game is stopped (menu, slow log writing) SDL's sound
 * device would run dry; it is kept fed with silence instead. NP23-NP25 all
 * closed during such a stop. SINRELLENO.TXT turns this off (for testing). */
static int np_noFill = 0;
static unsigned np_fillCount = 0;
static void NP_AudioKeepAlive(void)
{
	static const short zero[128];
	int q, k = 0;
	if (!np_astream || np_noFill) return;
	q = SDL_GetAudioStreamQueued(np_astream) / 2;
	while (q < np_devFrames * 2 && k < 16) { SDL_PutAudioStreamData(np_astream, zero, sizeof(zero)); q += 128; k++; }
	if (k) np_fillCount++;
}

/* ---------------- keys ---------------- */
/* NGPC pad bits: up 0x01, down 0x02, left 0x04, right 0x08, A 0x10, B 0x20, Option 0x40 */
static unsigned char np_pad = 0;
static int np_softL = 0, np_softR = 0, np_quit = 0, np_pen = 0;
static void NP_ChangeVolume(int d)
{
	np_userVol += d;
	if (np_userVol < 0) np_userVol = 0;
	if (np_userVol > 10) np_userVol = 10;
	np_pendVol = 1; np_pendAt = NP_Ms();   /* NP31: saved a moment later, not on every key */
	NP_ShowOsd(0);
}
static void NP_ChangeBright(int d)
{
	np_bright += d;
	if (np_bright < 0) np_bright = 0;
	if (np_bright > 4) np_bright = 4;
	np_pendBright = 1; np_pendAt = NP_Ms();
	NP_BuildPalette();
	NP_ShowOsd(1);
}
static char np_rom[260];
static int np_romSize = 0;
extern int np_frameMode;
static const char *np_step = "inicio";   /* NP18: last step, for the crash report */
int MG_InstallExceptionHandler(void);
void MG_RemoveExceptionHandler(void);
#include "np_menu.inc"   /* NP16: menu, game list, save states */
static int np_menuReq = 0;

/* NP16: the buttons follow Menu > Controls (np_keys); the D-pad centre, the
 * green key and # stay as extra B, A and Option */
static int NP_PadBit(SDL_Keycode k)
{
	static const int bits[7] = { 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40 };
	int i;
	if (!k) return 0;
	for (i = 0; i < 7; i++) if (np_keys[i] == k) return bits[i];
	if (k == SDLK_SELECT || k == SDLK_RETURN) return 0x20;   /* 1.54: the centre goes with 5 (B) */
	if (k == SDLK_CALL) return 0x10;
	if (k == SDLK_HASH) return 0x40;
	return 0;
}
/* ---------------- NP09: photos of consecutive frames ----------------
 * Pencil + 5 saves the next 8 emulated frames (none skipped) as BMP files
 * E:\NGPC\FOTOnn_1.BMP ... _8.BMP, exactly as the emulator drew them, so a
 * picture fault can be told apart from the LCD's own afterimage. */
extern int np_frameMode;
extern int np_z80Double;
static int np_burstLeft = 0, np_burstNo = 0, np_burstShot = 0;
static NP_NOINL void NP_StartBurst(void)
{
	if (np_burstLeft) return;
	np_burstNo++;
	np_burstLeft = 8; np_burstShot = 0;
	NPL("FOTOS: serie %d (modo %s)", np_burstNo, np_frameMode ? "completa" : "linea por linea");
}
static NP_NOINL void NP_SaveShot(const unsigned short *px)
{
	unsigned char *buf, *hd;
	char name[64];
	FILE *f;
	int x, y;
	unsigned size = 54 + 160 * 152 * 3;
	SDL_snprintf(name, sizeof(name), "%sFOTO%02d_%d.BMP", NP_DIR, np_burstNo, np_burstShot + 1);
	/* NP10: the whole file in memory and one write (row by row took ~5 s) */
	buf = (unsigned char *)SDL_malloc(size);
	if (!buf) return;
	hd = buf;
	memset(hd, 0, 54);
	hd[0] = 'B'; hd[1] = 'M';
	hd[2] = size & 255; hd[3] = (size >> 8) & 255; hd[4] = (size >> 16) & 255;
	hd[10] = 54; hd[14] = 40;
	hd[18] = 160; hd[22] = 152; hd[26] = 1; hd[28] = 24;
	for (y = 151; y >= 0; y--)
	{
		const unsigned short *s = px + y * 160;
		unsigned char *row = buf + 54 + (151 - y) * 160 * 3;
		for (x = 0; x < 160; x++)
		{
			unsigned c = s[x];
			row[x * 3 + 0] = (unsigned char)((c & 15) * 17);
			row[x * 3 + 1] = (unsigned char)(((c >> 4) & 15) * 17);
			row[x * 3 + 2] = (unsigned char)(((c >> 8) & 15) * 17);
		}
	}
	f = fopen(name, "wb");
	if (f) { fwrite(buf, 1, size, f); fclose(f); }
	else NPL("FOTOS: no se pudo crear %s", name);
	SDL_free(buf);
}

static int np_benchReq = 0;
static NP_NOINL void NP_PumpEvents(void)
{
	SDL_Event ev;
	np_pen = MG_PenPoll() & 1;
	while (SDL_PollEvent(&ev))
	{
		if (ev.type == SDL_EVENT_QUIT) np_quit = 1;
		else if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP)
		{
			int down = ev.type == SDL_EVENT_KEY_DOWN, bit;
			SDL_Keycode k = ev.key.key;
			if (k == SDLK_SOFTLEFT) np_softL = down;
			if (k == SDLK_SOFTRIGHT) np_softR = down;
			if ((k == SDLK_SOFTLEFT || k == SDLK_SOFTRIGHT) && down && !ev.key.repeat) { np_menuReq = 1; continue; }   /* NP16 */
			/* pencil + arrows: brightness and volume, not sent to the game */
			if (np_pen && (k == SDLK_UP || k == SDLK_DOWN || k == SDLK_LEFT || k == SDLK_RIGHT))
			{
				if (down && !ev.key.repeat)
				{
					if (k == SDLK_UP) NP_ChangeVolume(1);
					else if (k == SDLK_DOWN) NP_ChangeVolume(-1);
					else if (k == SDLK_RIGHT) NP_ChangeBright(1);   /* 1.54: right = brighter */
					else NP_ChangeBright(-1);
				}
				continue;
			}
			/* NP09: pencil + 5 = photos of 8 frames in a row, pencil + 0 = picture mode */
			if (np_pen && (k == SDLK_0 || k == SDLK_1 || k == SDLK_3
#if NP_DIAG
				|| k == SDLK_5 || k == SDLK_7 || k == SDLK_8 || k == SDLK_9
#endif
				))
			{
				if (down && !ev.key.repeat)
				{
					if (k == SDLK_3)
					{
						/* NP15: takes effect the next time the game starts */
						int lang = !NP_LoadSetting("IDIOMA.TXT", 0, 0, 1);
						NP_SaveSetting("IDIOMA.TXT", lang);
						NP_ShowText(lang ? "Idioma: japones (al reiniciar)" : "Idioma: ingles (al reiniciar)");
						NPL("IDIOMA: %s al reiniciar", lang ? "japones" : "ingles");
					}
					else if (k == SDLK_7)
					{
						np_z80Double = !np_z80Double;   /* NP13 */
						NP_SaveSetting("Z80.TXT", np_z80Double);
						NP_ShowText(np_z80Double ? "Z80: doble (como RACE)" : "Z80: velocidad real");
						NPL("Z80: %s", np_z80Double ? "doble (como RACE)" : "velocidad real");
					}
					else if (k == SDLK_1)
					{
						np_fpsShow = !np_fpsShow;   /* NP12 */
						np_fpsDirty = 1;
						NP_SaveSetting("FPS.TXT", np_fpsShow);
					}
					else if (k == SDLK_5) NP_StartBurst();
					else if (k == SDLK_9) np_benchReq = 1;      /* NP37 */
					else if (k == SDLK_8)
					{
						/* NP46: the next size (before: the way of drawing) */
						NP_SetSize((np_size + 1) % 3);
						NP_ShowText(np_size == 0 ? "Original 160x152" : np_size == 1 ? "Ancha 176x167" : "Llena 176x208");
					}
					else
					{
						np_frameMode = !np_frameMode;
						NP_SaveSetting("IMAGEN.TXT", np_frameMode);
						NP_ShowText(np_frameMode ? "Imagen: completa al final" : "Imagen: linea por linea");
						NPL("IMAGEN: modo %s", np_frameMode ? "completa" : "linea por linea");
					}
				}
				continue;
			}
			bit = NP_PadBit(k);
			if (bit)
			{
				if (down) np_pad |= (unsigned char)bit;
				else np_pad &= (unsigned char)~bit;
			}
		}
	}
	ngpInputState = np_pad;
}

/* ---------------- background (MG33) ---------------- */
static unsigned np_bgLast = 0, np_bgCount = 0;
static NP_NOINL void NP_BgCheck(void)
{
	Uint64 w0;
	unsigned now = NP_Ms();
	if (now - np_bgLast < 250) return;
	np_bgLast = now;
	if (MG_Foreground()) return;
	np_bgCount++;
	NP_FlushSettings();
	if (flashSaveNow()) NPL("PARTIDA: cartucho escrito al minimizar");   /* NP38 */
	np_logSync = 1;   /* NP41: the log goes to the card now */
	NPL("FONDO: segundo plano (vez %u, info %d)", np_bgCount, MG_ForegroundInfo());
	if (np_astream) SDL_PauseAudioStreamDevice(np_astream);
	NP_AudioRelease();   /* NP40 */
	MG_PenCapture(0);
	np_pad = 0; ngpInputState = 0; np_softL = np_softR = 0;
	w0 = SDL_GetTicks();
	while (!np_quit)
	{
		SDL_Event ev;
		while (SDL_PollEvent(&ev))
			if (ev.type == SDL_EVENT_QUIT) np_quit = 1;
		if (MG_Foreground()) break;
		SDL_Delay(100);
	}
	MG_PenCapture(1);
	NP_AudioReopen();   /* NP40 */
	if (np_astream) { SDL_ClearAudioStream(np_astream); np_sndTarget = np_devFrames * 2; SDL_ResumeAudioStreamDevice(np_astream); NP_AudioKeepAlive(); }
	np_t0 += SDL_GetTicks() - w0;   /* the time away does not count */
	np_bgLast = NP_Ms();
	{
		unsigned short *lcd = MG_ScreenBase();
		if (lcd) { NP_Border(lcd, 0, 0, 176, 208); MG_ScreenUpdate(); }
	}
	np_fpsDirty = 1;
	np_gapLast = 0;
	np_logSync = 0;
	NPL("FONDO: de vuelta despues de %u ms", (unsigned)(SDL_GetTicks() - w0));
}

/* ---------------- NP05: sampling profiler ----------------
 * A high-priority thread wakes up every system tick and counts which part
 * of the emulator is running at that moment (np_sec, set by the code). Over
 * a few seconds this shows where the time goes, at almost no cost. */
volatile unsigned char np_sec = 0;
static volatile unsigned np_prof[16];
static volatile int np_profStop = 0;
static const char *const np_secName[16] = { "otros", "CPU TLCS-900H", "Z80 (sonido)", "lineas (resto)",
	"temporizadores", "generar sonido", "pasar a pantalla", "esperando",
	"ordenar sprites", "dibujar sprites", "dibujar fondos",
	"memoria especial", "copias LDIR", "interrupciones", "deteccion de espera", "" };   /* NP35: 11-14 */
static NP_NOINL void NP_ProfReport(void)
{
	unsigned c[16], tot = 0;
	int i;
	char line[256];
	size_t n = 0;
	for (i = 0; i < 16; i++) { c[i] = np_prof[i]; np_prof[i] = 0; tot += c[i]; }
	if (!tot) return;
	line[0] = 0;
	for (i = 0; i < 16; i++)
		if (c[i] && n < sizeof(line) - 40) n += (size_t)SDL_snprintf(line + n, sizeof(line) - n, "%s %u%%  ", np_secName[i], c[i] * 100 / tot);
	NPL("  perfil (%u muestras): %s", tot, line);
}

/* NP07: where the game's own code runs. The profiler thread notes the
 * TLCS-900H program counter; here the most frequent ones are listed, and
 * the hottest of the whole run are kept for the summary at the end. */
extern unsigned np_tlcsInstr, np_haltStates, np_haltCount, np_idleStates, np_idleCount;
extern int np_idleOff;
static volatile unsigned np_pcBuf[1024];
static volatile unsigned np_pcIdx = 0;
static unsigned np_pcRead = 0;
#define NP_HOT 48
static unsigned np_hotPc[NP_HOT], np_hotN[NP_HOT], np_hotTotal = 0;
static void NP_HotAdd(unsigned pc, unsigned n)
{
	int i, low = 0;
	for (i = 0; i < NP_HOT; i++)
	{
		if (np_hotN[i] && np_hotPc[i] == pc) { np_hotN[i] += n; return; }
		if (np_hotN[i] < np_hotN[low]) low = i;
	}
	if (np_hotN[low] <= n) { np_hotPc[low] = pc; np_hotN[low] = n; }
}
static NP_NOINL void NP_PcReport(void)
{
	static unsigned v[1024];
	unsigned end = np_pcIdx, n = 0, i, j;
	unsigned topPc[4] = {0, 0, 0, 0}, topN[4] = {0, 0, 0, 0};
	char line[200];
	size_t len = 0;
	if (end - np_pcRead > 1024) np_pcRead = end - 1024;
	while (np_pcRead != end) v[n++] = np_pcBuf[np_pcRead++ & 1023] & 0xFFFFFF;
	if (!n) return;
	for (i = 1; i < n; i++)   /* insertion sort, a few hundred values */
	{
		unsigned x = v[i];
		for (j = i; j > 0 && v[j - 1] > x; j--) v[j] = v[j - 1];
		v[j] = x;
	}
	for (i = 0; i < n; )
	{
		unsigned pc = v[i], c = 0, k;
		while (i < n && v[i] == pc) { i++; c++; }
		NP_HotAdd(pc, c);
		for (k = 0; k < 4; k++)
			if (c > topN[k])
			{
				for (j = 3; j > k; j--) { topN[j] = topN[j - 1]; topPc[j] = topPc[j - 1]; }
				topN[k] = c; topPc[k] = pc;
				break;
			}
	}
	np_hotTotal += n;
	line[0] = 0;
	for (i = 0; i < 4 && topN[i] && len < sizeof(line) - 40; i++)
		len += (size_t)SDL_snprintf(line + len, sizeof(line) - len, "%06X %u%%  ", topPc[i], topN[i] * 100 / n);
	NPL("  pc mas usados (%u muestras): %s", n, line);
	/* NP44: the busiest places of the game's code, 64 bytes each: a wait loop
	 * of several instructions shares its time between them. Each one is
	 * written once, with the code around it (the bar marks its start). */
	{
		static unsigned seen[24], nSeen = 0;
		unsigned from[3], cnt[3], z, k;
		for (z = 0; z < 3; z++)
		{
			unsigned best = 0, at = 0;
			for (i = 0, j = 0; i < n; i++)
			{
				if (i && v[i] == v[i - 1]) continue;
				if (j < i) j = i;
				while (j < n && v[j] - v[i] < 64) j++;
				for (k = 0; k < z; k++) if (v[i] < from[k] + 64 && v[i] + 64 > from[k]) break;
				if (k == z && j - i > best) { best = j - i; at = v[i]; }
			}
			from[z] = at; cnt[z] = best;
			if (!best || best * 100 / n < 10) break;
			NPL("  LUGAR %06X: %u%% del tiempo", at, best * 100 / n);
			for (k = 0; k < nSeen; k++) if (seen[k] == at || (at > seen[k] && at - seen[k] < 32) || (seen[k] > at && seen[k] - at < 32)) break;
			if (k < nSeen || nSeen >= 24) continue;
			seen[nSeen++] = at;
			{
				unsigned char *p = get_address(at - 32);
				char hex[140];
				int part;
				if (p) for (part = 0; part < 2; part++)
				{
					len = 0;
					for (k = 0; k < 64; k++) len += (size_t)SDL_snprintf(hex + len, sizeof(hex) - len, "%s%02X", part == 0 && k == 32 ? "|" : "", p[part * 64 + k]);
					NPL("  CODIGO %06X: %s", at - 32 + (unsigned)part * 64, hex);
				}
			}
		}
	}
}
/* NP12: the same for the Z80 (sound CPU): its addresses are 0x0000-0x0FFF,
 * the shared 4 KB at mainram[0x3000] */
static volatile unsigned np_zBuf[1024];
static volatile unsigned np_zIdx = 0;
static unsigned np_zRead = 0;
static unsigned np_zHotPc[16], np_zHotN[16], np_zHotTotal = 0;
static NP_NOINL void NP_ZReport(void)
{
	static unsigned v[1024];
	unsigned end = np_zIdx, n = 0, i, j, base = Z80.regs.Z80PC_BASE;
	unsigned topPc[3] = {0, 0, 0}, topN[3] = {0, 0, 0};
	char line[120];
	size_t len = 0;
	if (end - np_zRead > 1024) np_zRead = end - 1024;
	while (np_zRead != end) v[n++] = (np_zBuf[np_zRead++ & 1023] - base) & 0xFFFF;
	if (!n) return;
	for (i = 1; i < n; i++)
	{
		unsigned x = v[i];
		for (j = i; j > 0 && v[j - 1] > x; j--) v[j] = v[j - 1];
		v[j] = x;
	}
	for (i = 0; i < n; )
	{
		unsigned pc = v[i], c = 0, k, low = 0;
		while (i < n && v[i] == pc) { i++; c++; }
		for (k = 0; k < 16; k++)
		{
			if (np_zHotN[k] && np_zHotPc[k] == pc) { np_zHotN[k] += c; break; }
			if (np_zHotN[k] < np_zHotN[low]) low = k;
		}
		if (k == 16 && np_zHotN[low] <= c) { np_zHotPc[low] = pc; np_zHotN[low] = c; }
		for (k = 0; k < 3; k++)
			if (c > topN[k])
			{
				for (j = 2; j > k; j--) { topN[j] = topN[j - 1]; topPc[j] = topPc[j - 1]; }
				topN[k] = c; topPc[k] = pc;
				break;
			}
	}
	np_zHotTotal += n;
	line[0] = 0;
	for (i = 0; i < 3 && topN[i] && len < sizeof(line) - 40; i++)
		len += (size_t)SDL_snprintf(line + len, sizeof(line) - len, "%04X %u%%  ", topPc[i], topN[i] * 100 / n);
	NPL("  z80 pc mas usados (%u muestras): %s", n, line);
}
static NP_NOINL void NP_ZSummary(void)
{
	int k;
	for (k = 0; k < 4; k++)
	{
		int i, best = -1;
		char hex[80];
		size_t len = 0;
		unsigned a;
		for (i = 0; i < 16; i++)
			if (np_zHotN[i] && (best < 0 || np_zHotN[i] > np_zHotN[best])) best = i;
		if (best < 0 || !np_zHotTotal) return;
		a = np_zHotPc[best];
		for (i = 0; i < 24; i++)
			len += (size_t)SDL_snprintf(hex + len, sizeof(hex) - len, "%02X%s",
				mainram[0x3000 + ((a - 8 + i) & 0x0FFF)], i == 7 ? "|" : "");
		NPL("Z80 CALIENTE %d: %04X %u%% de %u  [%s]", k + 1, a, np_zHotN[best] * 100 / np_zHotTotal, np_zHotTotal, hex);
		np_zHotN[best] = 0;
	}
}
static NP_NOINL void NP_HotSummary(void)
{
	int k;
	for (k = 0; k < 8; k++)
	{
		int i, best = -1;
		char hex[80];
		size_t len = 0;
		unsigned char *p;
		for (i = 0; i < NP_HOT; i++)
			if (np_hotN[i] && (best < 0 || np_hotN[i] > np_hotN[best])) best = i;
		if (best < 0 || !np_hotTotal) return;
		p = get_address(np_hotPc[best] - 8);
		if (p)
			for (i = 0; i < 24; i++) len += (size_t)SDL_snprintf(hex + len, sizeof(hex) - len, "%02X%s", p[i], i == 7 ? "|" : "");
		NPL("CALIENTE %d: %06X %u%% de %u  [%s]", k + 1, np_hotPc[best], np_hotN[best] * 100 / np_hotTotal, np_hotTotal, p ? hex : "?");
		np_hotN[best] = 0;
	}
}

/* ---------------- frame output ---------------- */
static unsigned np_shown = 0, np_tPresent = 0;
/* NP12: frames-per-second counter in the black band above the picture:
 * frames shown on the screen per second / frames the game ran per second.
 * Pencil + 1 turns it on and off (FPS.TXT keeps the choice). */
static void NP_DrawFps(unsigned short *lcd)
{
	char t[40];
	np_fpsDirty = 0;
	NP_Border(lcd, 0, 4, 176, 20);
	if (!np_fpsShow) return;
	SDL_snprintf(t, sizeof(t), "FPS %u   (game %u)", np_fpsShownVal, np_fpsEmuVal);
	if (np_skin)
	{
		/* NP31: light text with a dark shadow, readable on any skin */
		int x = (176 - NP_TextW(&mgf_body, t)) / 2;
		NP_Text(lcd, x + 1, 9, t, &mgf_body, 0x0000);
		NP_Text(lcd, x, 8, t, &mgf_body, 0x0EEE);
	}
	else NP_TextC(lcd, 8, t, &mgf_body, NP_SCR_DIM);
}
static int np_inForeground = 1;
extern int np_samePic, np_vdpChanged;
extern unsigned np_sameN;
/* NP46: the bigger picture, with the counter or the volume bar in it */
static unsigned short np_ov[176 * 24];
static NP_NOINL void NP_PaintBig(unsigned short *lcd, const unsigned short *src)
{
	static int fw = 0;
	int ox = 0, oy = 0, ow = 0, oh = 0;
	const int top = np_size == 1 ? 20 : 0, force = np_fpsDirty || np_osdUntil;   /* the box changes, or the screen was drawn again */
	if (np_osdUntil)
	{
		NP_DrawOsd(np_ov, 0);
		if (np_osdUntil) { ox = 4; ow = 168; oh = 22; oy = np_size == 1 ? 162 : 180; }
		np_fpsDirty = 1;
	}
	if (!oh && np_fpsShow)
	{
		if (np_fpsDirty)
		{
			char t[24];
			np_fpsDirty = 0;
			SDL_snprintf(t, sizeof(t), "%u/%u", np_fpsShownVal, np_fpsEmuVal);
			fw = NP_TextW(&mgf_body, t) + 6;
			NP_Rect(np_ov, 0, 0, 2 + fw, 16, 0x0000);
			NP_Text(np_ov, 5, 1, t, &mgf_body, 0x0EEE);
		}
		ox = 2; ow = fw; oy = top + 2; oh = 16;
	}
	if (!np_osdUntil) np_fpsDirty = 0;      /* NP49: with the counter off it stayed set, and everything was sent every time */
	np_scale(lcd, src, np_size == 1 ? 167 : 208, np_ov, ox, oy, ow, oh, force);
}
static void NP_SetSize(int n)
{
	unsigned short *lcd = MG_ScreenBase();
	np_size = n;
	NP_SaveSetting("TAMANO.TXT", np_size);
	NPL("TAMANO: %s", np_sizeName[np_size]);
	if (lcd) NP_Border(lcd, 0, 0, 176, 208);
	np_fpsDirty = 1;
}
/* called by RACE at the start of vblank (line 151) */
void graphics_paint(unsigned char render)
{
	unsigned short *lcd;
	const unsigned short *src;
	unsigned t0;
	int y;
	if (!render || !np_inForeground) return;
	np_sec = 6;
	lcd = MG_ScreenBase();
	if (!lcd || !screen) return;
	/* NP48: the screen already shows this very picture */
	if (np_samePic && !np_fpsDirty && !np_osdUntil && !np_burstLeft) { np_shown++; return; }
	t0 = NP_Ms();
	src = (const unsigned short *)screen->pixels;
	if (np_burstLeft)
	{
		NP_SaveShot(src);
		np_burstShot++;
		if (--np_burstLeft == 0)
		{
			NPL("FOTOS: serie %d lista (8 archivos)", np_burstNo);
			NP_ShowText("8 fotos guardadas");
		}
	}
	if (np_size) NP_PaintBig(lcd, src);
	else if (!np_frameDst || !np_frameMode || !np_fastDraw)   /* NP37: otherwise it was drawn there */
		for (y = 0; y < 152; y++)
			memcpy(lcd + (NP_SCR_Y + y) * 176 + NP_SCR_X, src + y * 160, 160 * 2);
	if (!np_size)
	{
		if (np_fpsDirty) NP_DrawFps(lcd);
		NP_DrawOsd(lcd, 182);
	}
	MG_ScreenUpdate();
	np_shown++;
	np_tPresent += NP_Ms() - t0;
}

/* NP37: where this frame's picture goes */
static void NP_SetDraw(int mode)
{
	unsigned short *lcd = MG_ScreenBase();
	np_fastDraw = mode != 0;
	np_framePitch = 176;
	np_frameDst = mode == 2 && !np_size && np_frameMode && lcd && np_inForeground && !np_burstLeft ? lcd + NP_SCR_Y * 176 + NP_SCR_X : 0;
}

/* NP37: pencil + 9: the same 300 frames, from this very moment of the game,
 * with each way of working; then the game goes on where it was. */
static NP_NOINL void NP_Bench(void)
{
	static const struct { char id; signed char draw, z; unsigned char skip; const char *name; } v[6] = {
		{ 'A', 0, 0, 0, "1.53: linea por linea, Z80 entero" }, { 'B', 1, 0, 0, "dibujo nuevo con copia" },
		{ 'C', 2, 0, 0, "dibujo nuevo directo" }, { 'D', 2, 1, 0, "directo + Z80 sin esperas" },
		{ 'E', 0, 0, 1, "sin dibujar, Z80 entero" }, { 'F', 0, 1, 1, "sin dibujar, Z80 sin esperas" } };
	static int count = 0;
	int size = state_get_size(), k, f;
	unsigned char *st = (unsigned char *)malloc(size);
	unsigned base = 0, ref[2] = { 0, 0 };
	SoundChip tone, noise;
	int frac = np_sndFrac;
	extern int sndCycles, ngOverflow, timer0, timer1, timer2, timer3;
	int sv[6];
	if (!st) { NP_ShowText("Sin memoria para la prueba"); return; }
	NPL("  imagen: %s", np_frameMode ? "completa" : "linea por linea");
	count++;
	NPL("PRUEBA %d: 300 cuadros por variante (estado %d bytes)", count, size);
	NP_ShowText("Prueba: espera 30 segundos");
	state_store_mem(st);
	tone = toneChip; noise = noiseChip;
	sv[0] = sndCycles; sv[1] = ngOverflow; sv[2] = timer0; sv[3] = timer1; sv[4] = timer2; sv[5] = timer3;
	for (k = 0; k < 6; k++)
	{
		unsigned t0, ms, h = 2166136261u, z0, z1, i, tSkip, tRun;
		const unsigned *w;
		state_restore_mem(st);
		toneChip = tone; noiseChip = noise;
		sndCycles = sv[0]; ngOverflow = sv[1]; timer0 = sv[2]; timer1 = sv[3]; timer2 = sv[4]; timer3 = sv[5];
		np_sndFrac = frac;
		system_sound_dacClear();
		ngpInputState = 0;
		NP_SetDraw(v[k].draw);
		np_palForce = 1;
		np_zSkip = v[k].z;
		tSkip = np_zSkipT; tRun = np_zRunT; z0 = np_zSteps; z1 = np_zFound;
		t0 = NP_Ms();
		for (f = 0; f < 300; f++)
		{
			int n;
			np_sec = 1;
			tlcs_execute(NP_CPU_FREQ / 60, v[k].skip);
			np_sec = 5;
			np_sndFrac += NP_RATE; n = np_sndFrac / 60; np_sndFrac -= n * 60;
			sound_update((uint16_t *)np_sbuf, n * 2);
			dac_update((uint16_t *)np_sbuf, n * 2);
			for (i = 0; i < (unsigned)n; i++) h = (h ^ (unsigned short)np_sbuf[i]) * 16777619u;
			np_sec = 0;
			if (!(f & 3)) NP_AudioKeepAlive();
		}
		ms = NP_Ms() - t0;
		for (w = (const unsigned *)mainram, i = 0; i < (64 + 32) * 256; i++) h = (h ^ w[i]) * 16777619u;
		{
			/* the last picture, as it is on the screen */
			unsigned p = 2166136261u;
			unsigned short *lcd = MG_ScreenBase();
			int x, y;
			if (lcd && !v[k].skip)
				for (y = 0; y < 152; y++) for (x = 0; x < 160; x++) p = (p ^ lcd[(NP_SCR_Y + y) * 176 + NP_SCR_X + x]) * 16777619u;
			if (k == 0) { ref[0] = h; ref[1] = p; base = ms; }
			tRun = np_zRunT - tRun; tSkip = np_zSkipT - tSkip;
			NPL("  %c %-34s %u.%02u ms por cuadro (%d%%)  sonido y memoria %s, imagen %s; Z80 saltado %u%%, pasos %u, pruebas %u, vuelta %u", v[k].id, v[k].name,
				ms / 300, (ms % 300) / 3, base ? (int)((ms * 100) / base) : 0, h == ref[0] ? "IGUAL" : "DISTINTO",
				v[k].skip ? "-" : p == ref[1] ? "IGUAL" : "DISTINTA", tRun ? (unsigned)((unsigned long long)tSkip * 100 / tRun) : 0, np_zSteps - z0, np_zFound - z1, np_zTurn);
		}
	}
	state_restore_mem(st);
	toneChip = tone; noiseChip = noise;
	sndCycles = sv[0]; ngOverflow = sv[1]; timer0 = sv[2]; timer1 = sv[3]; timer2 = sv[4]; timer3 = sv[5];
	np_sndFrac = frac;
	system_sound_dacClear();
	free(st);
	np_zSkip = 1;
	np_palForce = 1;
	ngpInputState = np_pad;
	NP_SetDraw(np_drawMode);
	{
		char t[48];
		SDL_snprintf(t, sizeof(t), "Prueba %d lista", count);
		NP_ShowText(t);
	}
	NPL("PRUEBA %d: lista", count);
}

/* ---------------- main loop ---------------- */
static int np_done = 0;

/* NP16: memory for the ROM and the picture, once */
static NP_NOINL int NP_Alloc(void)
{
	int total, freeb, maxfree;
	MG_RamInfo(&total, &freeb, &maxfree);
	NPL("RAM: libre %d KB", freeb / 1024);
	mainrom = (unsigned char *)malloc(MAINROM_SIZE_MAX);
	cpurom = (unsigned char *)malloc(256 * 1024);
	screen = (struct ngp_screen *)calloc(1, sizeof(*screen));
	if (screen) screen->pixels = calloc(1, 160 * 152 * 2);
	if (!mainrom || !cpurom || !screen || !screen->pixels)
	{
		NPL("RAM: no hay memoria para la ROM (4 MB)");
		NP_Message(NPT("Falta memoria", "Not enough memory", "Memoria insuficiente", "Memoria insufficiente", "Memoire insuffisante", "Memori tidak cukup"), 0);
		return 0;
	}
	screen->w = 160;
	screen->h = 152;
	neopop_audio_accurate = 0;
	return 1;
}

/* NP16: reads a ROM and starts it (also used by Menu > Change game) */
static NP_NOINL int NP_LoadGame(const char *path)
{
	unsigned size = 0, pos = 0, t0 = NP_Ms();
	void *h;
	NPL("ROM: %s", path);
	/* NP02: read the ROM ourselves with RFile in 64 KB pieces
	   (NP01: fopen/fread took 11 s for a 4 MB ROM) */
	h = MG_RFOpen(path, &size);
	if (!h || size == 0 || size > MAINROM_SIZE_MAX)
	{
		if (h) MG_RFClose(h);
		NPL("ROM: no se pudo abrir (%u bytes)", size);
		NP_Message(NPT("No se pudo leer la ROM", "Cannot read the ROM", "Erro ao ler a ROM", "Errore lettura ROM", "Lecture ROM impossible", "Gagal membaca ROM"), 0);
		SDL_Delay(3000);
		return 0;
	}
	memset(mainrom, 0xFF, MAINROM_SIZE_MAX);
	while (pos < size)
	{
		unsigned n = size - pos > 65536 ? 65536 : size - pos;
		if (MG_RFRead(h, pos, mainrom + pos, n) != (int)n) break;
		pos += n;
	}
	MG_RFClose(h);
	NPL("ROM: %u de %u bytes leidos en %u ms", pos, size, NP_Ms() - t0);
	if (pos != size) { NP_Message(NPT("No se pudo leer la ROM", "Cannot read the ROM", "Erro ao ler a ROM", "Errore lettura ROM", "Lecture ROM impossible", "Gagal membaca ROM"), 0); SDL_Delay(3000); return 0; }
	np_romSize = size;
	/* NP15: system language, read by the games at start (0x6F87) */
	setting_ngp_language = NP_LoadSetting("IDIOMA.TXT", 0, 0, 1);
	NPL("IDIOMA: %s", setting_ngp_language ? "japones" : "ingles");
	if (!handleInputFile(path, mainrom, np_romSize))
	{
		NPL("ROM: RACE no la acepto");
		NP_Message(NPT("No es una ROM de NGP/NGPC", "Not a NGP/NGPC ROM", "Nao e uma ROM de NGP/NGPC", "Non e una ROM NGP/NGPC", "Pas une ROM NGP/NGPC", "Bukan ROM NGP/NGPC"), 0);
		SDL_Delay(3000);
		return 0;
	}
	system_sound_chipreset(NP_RATE);
	NP_BuildPalette();
	{
		const char *file = SDL_strrchr(path, '\\');
		FILE *f = fopen(NP_DIR "JUEGO.TXT", "wb");
		if (f) { fputs(file ? file + 1 : path, f); fclose(f); }
	}
	NPL("ROM: lista (%d bytes, %s)", m_emuInfo.romSize, m_emuInfo.machine == NGPC ? "color" : "blanco y negro");
	return 1;
}

/* NP16: which game to start: the only one, or the list (last one played first) */
static NP_NOINL int NP_ChooseGame(void)
{
	char last[NPM_NAMELEN];
	int i, cur = 0, pick;
	FILE *f;
	npm_listRoms();
	if (npm_nroms <= 0)
	{
		NPL("ROM: no hay .ngc / .ngp en " NP_DIR);
		NP_Message(NPT("No hay juegos", "No games found", "Nenhum jogo", "Nessun gioco", "Aucun jeu", "Tidak ada game"), NPT("Copia archivos .ngc en E:\\NGPC", "Copy .ngc files to E:\\NGPC", "Copie os .ngc em E:\\NGPC", "Copia file .ngc in E:\\NGPC", "Copiez des .ngc dans E:\\NGPC", "Salin file .ngc ke E:\\NGPC"));
		SDL_Delay(4000);
		return 0;
	}
	last[0] = 0;
	f = fopen(NP_DIR "JUEGO.TXT", "rb");
	if (f) { size_t n = fread(last, 1, sizeof(last) - 1, f); last[n] = 0; fclose(f); }
	for (i = 0; i < npm_nroms; i++) if (!SDL_strcasecmp(npm_roms[i], last)) cur = i;
	if (npm_nroms == 1) pick = 0;
	else pick = npm_selectGame(cur, 1);
	if (pick < 0) { NPL("JUEGOS: salir desde la lista"); return 0; }
	SDL_snprintf(np_rom, sizeof(np_rom), "%s%s", NP_DIR, npm_roms[pick]);
	npm_loading();
	return 1;
}

static void NP_Run(void)
{
	/* NP04: frame times in whole milliseconds plus thirds (16 2/3 ms):
	   NP03's double arithmetic gave nonsense on the N-Gage (the waits were
	   ~115 ms per frame instead of a few) */
	unsigned next, nextFrac = 0;
	unsigned frames = 0, skipped = 0, tCore = 0, tSnd = 0, lastRep;
	unsigned fpsT0 = 0, fpsFrames = 0, fpsShown = 0;   /* NP12 */
	/* NP02: where every millisecond of a frame goes, per 5 s window */
	unsigned rFrames = 0, rShown = 0, rCoreDraw = 0, rDraw = 0, rCoreSkip = 0, rSkip = 0;
	unsigned rSnd = 0, rPump = 0, rBg = 0, rDelayAsk = 0, rDelayGot = 0, rDelays = 0, rPresent = 0;
	int skipRun = 0;
	unsigned short *lcd;

	np_lang = NP_LoadSetting("MENU_IDIOMA.TXT", 0, 0, 5);
	npm_loadKeys();
	/* NP27: the crash handler (NP18-NP26) is no longer installed: it never wrote anything */
	if (!NP_Alloc()) return;
	npm_intro();   /* 1.55 */
	if (np_quit || !NP_ChooseGame() || !NP_LoadGame(np_rom))
		return;
	np_userVol = NP_LoadSetting("VOLUMEN.TXT", 8, 0, 10);   /* NP42: 8 of the new curve */
	np_bright = NP_LoadSetting("BRILLO.TXT", 1, 0, 4);
	NP_BuildPalette();
	{
		FILE *f = fopen(NP_DIR "SINSONIDO.TXT", "rb");
		if (f)
		{
			fclose(f);
			/* NP04: SDL hung on exit (NP03) when its sound part was never started */
			SDL_InitSubSystem(SDL_INIT_AUDIO);
			NPL("SONIDO: apagado (existe SINSONIDO.TXT)");
		}
		else NP_AudioOpen();
	}
	{
		FILE *f = fopen(NP_DIR "SINRELLENO.TXT", "rb");
		if (f) { fclose(f); np_noFill = 1; }
		NPD("SONIDO: silencio en las pausas %s", np_noFill ? "APAGADO (existe SINRELLENO.TXT)" : "activo");
	}
	{
		FILE *f = fopen(NP_DIR "SINSALTO.TXT", "rb");
		if (f) { fclose(f); np_idleOff = 1; }
		NPD("BUCLES DE ESPERA: %s", np_idleOff ? "sin saltar (existe SINSALTO.TXT)" : "se saltan");
		{
			extern int np_planeOld;   /* NP34 */
			FILE *g = fopen(NP_DIR "PLANOS_VIEJO.TXT", "rb");
			if (g) { fclose(g); np_planeOld = 1; }
			NPD("FONDOS: %s", np_planeOld ? "forma vieja (existe PLANOS_VIEJO.TXT)" : "rapidos (NP34)");
		}
		{
			extern int np_blockOld;   /* NP35 */
			FILE *g = fopen(NP_DIR "BLOQUES_VIEJO.TXT", "rb");
			if (g) { fclose(g); np_blockOld = 1; }
			NPD("COPIAS LDIR: %s", np_blockOld ? "forma vieja (existe BLOQUES_VIEJO.TXT)" : "rapidas (NP35)");
		}
		np_size = NP_LoadSetting("TAMANO.TXT", 2, 0, 2);        /* 1.56: the whole screen */
		NPL("TAMANO: %s", np_sizeName[np_size]);
#if NP_DIAG
		{
			/* NP50: the busiest functions of the CPU core must be together and in this order */
			extern int ldRIL(void), decodeD8(void), ldRrW(void), decodeB8(void), mirrr(void);
			unsigned a = (unsigned)ldRIL, b = (unsigned)decodeD8, c = (unsigned)ldRrW, d = (unsigned)decodeB8, e = (unsigned)mirrr;
			NPL("CPU: orden %s (%06X %06X %06X %06X, fuera %06X)", b - a < 0x1000 && c - a < 0x4000 && d - a < 0x6000 && e < a ? "bien" : "MAL", a, b, c, d, e);
		}
#endif
		np_frameMode = NP_LoadSetting("IMAGEN.TXT", 0, 0, 1);   /* 1.54: line by line is exact and now fast */
		np_fpsShow = NP_LoadSetting("FPS.TXT", 1, 0, 1);
		np_z80Double = NP_LoadSetting("Z80.TXT", 0, 0, 1);
		NPD("Z80: %s", np_z80Double ? "doble (como RACE)" : "velocidad real");   /* NP10: whole picture by default */
		NPL("IMAGEN: modo %s", np_frameMode ? "completa" : "linea por linea");
	}
	NP_LoadSkinChoice();   /* NP31 */
	lcd = MG_ScreenBase();
	if (lcd) { NP_Border(lcd, 0, 0, 176, 208); MG_ScreenUpdate(); }
	np_fpsDirty = 1;
	np_lazy = 1;
	/* NP29: the first 10 s are no longer logged frame by frame */
#if NP_DIAG
	{
		int r = MG_ProfStart(&np_sec, np_prof, &np_profStop, (volatile unsigned *)&gen_regsPC, np_pcBuf, &np_pcIdx,
			(volatile unsigned *)&Z80.regs.Z80PC, np_zBuf, &np_zIdx);
		NPL("PERFIL: hilo de muestreo %s (%d)", r == 0 ? "activo" : "no se pudo crear", r);
	}
#endif
	next = NP_Ms();
	lastRep = NP_Ms();
	while (!np_quit)
	{
		unsigned now, t0, t1;
		int skip = 0;
		t0 = NP_Ms();
		NP_PumpEvents();
		if (np_benchReq || np_menuReq)
		{
			if (np_benchReq) { np_benchReq = 0; NP_Bench(); }   /* NP37 */
			else
			{
			np_menuReq = 0;
			NP_FlushSettings();
			if (flashSaveNow()) NPL("PARTIDA: cartucho escrito al abrir el menu");   /* NP38 */
			NP_Menu();
			}
			np_step = "juego";
			if (np_quit) break;
			np_logSync = 0;   /* NP29: no frame-by-frame log after the menu */
			np_gapLast = 0;
			next = NP_Ms(); nextFrac = 0;
			/* NP31: the menu time does not count in the speed figures (NP30
			 * showed "122 emulated/s"), and the sound starts again with its
			 * normal delay */
			{
				int i;
				for (i = 0; i < 16; i++) np_prof[i] = 0;
				np_pcRead = np_pcIdx; np_zRead = np_zIdx;
			}
			np_tlcsInstr = np_haltStates = np_haltCount = np_idleStates = np_idleCount = 0; { extern unsigned np_blockElems; np_blockElems = 0; }
			lastRep = NP_Ms(); rFrames = 0; rShown = np_shown;
			rCoreDraw = rDraw = rCoreSkip = rSkip = rSnd = rPump = rBg = rDelayAsk = rDelayGot = rDelays = rPresent = 0;
			fpsT0 = 0;
			if (np_astream) SDL_ClearAudioStream(np_astream);
			np_sndTarget = np_devFrames * 2;
			continue;
		}
		t1 = NP_Ms(); rPump += t1 - t0;
		if (np_gapLast && t1 - np_gapLast > np_gapMax && t1 > np_gapLast) np_gapMax = t1 - np_gapLast;
		np_gapLast = t1;
		NP_BgCheck();
		now = NP_Ms(); rBg += now - t1;
		if (now < lastRep) lastRep = now;   /* the clock was moved back after a background pause */
		if ((int)(now - next) > 200 || (int)(next - now) > 200) { next = now; nextFrac = 0; }   /* far off: start again */
		/* behind time: emulate this frame without drawing it (at most 3 in a row) */
		if ((int)(now - next) > 16 && skipRun < 3 && !np_burstLeft) skip = 1;
		/* NP33: many games show special moves and effects only every other
		 * frame (the real LCD blends them). Drawing 1 frame out of 4 always
		 * landed on the same half, so those effects vanished. The gap
		 * between shown frames is kept odd, so even and odd frames take
		 * turns on the screen. */
		else if (skipRun > 0 && (skipRun & 1) && skipRun < 5 && !np_burstLeft) skip = 1;
		if (skip) { skipRun++; skipped++; }
		else skipRun = 0;
		t0 = NP_Ms();
		{
			unsigned p0 = np_tPresent;
			NP_SetDraw(np_drawMode);   /* NP37 */
			np_sec = 1;
			rtc_tick_frame();
			tlcs_execute(NP_CPU_FREQ / 60, skip);
			np_sec = 0;
			t1 = NP_Ms();
			rPresent += np_tPresent - p0;
			if (skip) { rCoreSkip += t1 - t0 - (np_tPresent - p0); rSkip++; }
			else { rCoreDraw += t1 - t0 - (np_tPresent - p0); rDraw++; }
			tCore += t1 - t0;
		}
		t0 = NP_Ms();
		np_sec = 5;
		NP_AudioFrame();
		np_sec = 0;
		t1 = NP_Ms(); tSnd += t1 - t0; rSnd += t1 - t0;
		frames++; rFrames++;
		next += 16; nextFrac += 2;
		if (nextFrac >= 3) { next++; nextFrac -= 3; }
		now = NP_Ms();
		/* NP48: the phone's clock moves in steps of 15.6 ms and a sleep ends
		 * with one of them: asking for 3 ms could cost 15, and a heavy scene
		 * then ran late and lost pictures. Now the game may be up to a frame
		 * ahead, and it only sleeps when it is more than that. */
		if ((int)(next - now) > 16)
		{
			unsigned ask = next - now - 15;
			np_sec = 7;
			SDL_Delay(ask);
			np_sec = 0;
			rDelays++; rDelayAsk += ask; rDelayGot += NP_Ms() - now;
		}
		if (np_sndEvN) NP_VoiceReport();   /* NP42 */
		if (flashSaveTick()) { NPL("PARTIDA: cartucho escrito en la tarjeta (%u bytes cambiados hasta ahora)", np_flashWrites); NP_AudioKeepAlive(); next = NP_Ms(); nextFrac = 0; }   /* NP38 */
		if ((frames & 255) == 0) MG_KeepAwake();
		/* 1.54: volume and brightness are not written while playing (the card
		 * takes up to half a second): the menu, the background and the exit do it */
		/* NP12: fps counter, once a second */
		now = NP_Ms();
		if (!fpsT0 || now < fpsT0) { fpsT0 = now; fpsFrames = frames; fpsShown = np_shown; }
		else if (now - fpsT0 >= 1000)
		{
			unsigned el = now - fpsT0;
			np_fpsEmuVal = ((frames - fpsFrames) * 1000 + el / 2) / el;
			np_fpsShownVal = ((np_shown - fpsShown) * 1000 + el / 2) / el;
			if (np_fpsEmuVal > 60) np_fpsEmuVal = 60;
			if (np_fpsShownVal > 60) np_fpsShownVal = 60;
			np_fpsDirty = 1;
			fpsT0 = now; fpsFrames = frames; fpsShown = np_shown;
		}
		if (NP_Ms() - lastRep >= (NP_DIAG ? 15000u : 60000u) && np_logHeld < NP_LOGBUF - 4000)   /* NP41: every 15 s, and never a write while playing */
		{
			unsigned el = NP_Ms() - lastRep;
#if NP_DIAG
			unsigned known = rCoreDraw + rCoreSkip + rPresent + rSnd + rPump + rBg + rDelayGot;
#endif
			NPL("VELOCIDAD: %u emulados/s, %u mostrados/s en %u ms", rFrames * 1000 / el, (np_shown - rShown) * 1000 / el, el);
#if NP_DIAG
			NPL("  nucleo: %u ms en %u cuadros dibujados (%u por cuadro), %u ms en %u sin dibujar (%u por cuadro)",
				rCoreDraw, rDraw, rDraw ? rCoreDraw / rDraw : 0, rCoreSkip, rSkip, rSkip ? rCoreSkip / rSkip : 0);
			NPL("  pantalla %u ms, sonido %u ms, teclas %u ms, fondo %u ms, esperas %u veces (pedidas %u ms, reales %u ms), resto %d ms",
				rPresent, rSnd, rPump, rBg, rDelays, rDelayAsk, rDelayGot, (int)el - (int)known);
			{ static unsigned r0 = 0; NPL("  imagenes iguales a la anterior: %u de %u mostradas", np_sameN - r0, np_shown - rShown); r0 = np_sameN; }
			if (np_size) NPL("  lineas enviadas a la pantalla: %u%%", np_linesAll ? np_linesSent / (np_linesAll / 100 + 1) : 0);
			np_linesSent = np_linesAll = 0;
			NPL("  tamano: %s, %u.%02u ms por imagen mostrada", np_sizeName[np_size], np_shown > rShown ? rPresent / (np_shown - rShown) : 0, np_shown > rShown ? rPresent * 100 / (np_shown - rShown) % 100 : 0);
			NPL("  sonido: %u cortes, colchon %d, rellenos %u", np_sndCuts, np_sndTarget, np_fillCount);
			NP_ProfReport();
			NP_PcReport();
			NP_ZReport();
			{
				unsigned long long st = (unsigned long long)rFrames * (NP_CPU_FREQ / 60);
				extern unsigned np_blockElems;
				NPL("  cpu: %u instrucciones por cuadro (%u elementos copiados por LDIR); saltado: HALT %u veces (%u%%), bucle de espera %u veces (%u%% del tiempo emulado)",
					rFrames ? np_tlcsInstr / rFrames : 0, rFrames ? np_blockElems / rFrames : 0, np_haltCount,
					st ? (unsigned)(((unsigned long long)np_haltStates * 100) / st) : 0, np_idleCount,
					st ? (unsigned)(((unsigned long long)np_idleStates * 100) / st) : 0);
			}
			NPL("  dibujo: %s; Z80: saltado %u%%, %u pruebas de %u, vuelta de %u instrucciones", np_drawName[np_drawMode],
				np_zRunT ? (unsigned)((unsigned long long)np_zSkipT * 100 / np_zRunT) : 0, np_zFound, np_zSteps, np_zTurn);
			if (np_bandFrames)
				NPL("  imagen: %s, %u.%u tramos por cuadro", np_frameMode ? "completa" : "linea por linea", np_bandSum / np_bandFrames, np_bandSum * 10 / np_bandFrames % 10);
			else NPL("  imagen: %s", np_frameMode ? "completa" : "linea por linea");
			NPL("  voz: %u muestras a %d Hz (%u por DMA), vacios %u; paron mas largo %u ms", np_dacCount, 6144000 / (np_dacPer > 0 ? np_dacPer : 768), np_dacByDma, np_dacDry, np_gapMax);
#endif
			np_dacCount = np_dacByDma = np_dacDry = np_gapMax = 0;
			np_bandSum = np_bandFrames = 0;
			np_zSkipT = np_zRunT = np_zSteps = np_zFound = 0;
			np_tlcsInstr = np_haltStates = np_haltCount = np_idleStates = np_idleCount = 0; { extern unsigned np_blockElems; np_blockElems = 0; }
			lastRep = NP_Ms(); rFrames = 0; rShown = np_shown;
			rCoreDraw = rDraw = rCoreSkip = rSkip = rSnd = rPump = rBg = rDelayAsk = rDelayGot = rDelays = rPresent = 0;
		}
	}
	np_profStop = 1;
	NP_FlushSettings();
	np_lazy = 0;
	np_step = "salir: resumen";
	NPL("SALIR: fin del bucle");
	NPL("RESUMEN: %u cuadros emulados, %u mostrados, %u sin dibujar", frames, np_shown, skipped);
	NPL("RESUMEN: nucleo %u ms, sonido %u ms, pantalla %u ms (en %u ms)", tCore, tSnd, np_tPresent, NP_Ms());
	NPL("RESUMEN: sonido %u cortes; segundo plano %u veces; canal: aperturas %d, errores %d, vacios %d", np_sndCuts, np_bgCount, np_audOpens, np_audErrs, np_audUnder);
#if NP_DIAG
	NP_SpeedNote("al salir");
	NP_HotSummary();
	NP_ZSummary();
#endif
	np_step = "salir: pantalla";
	npm_exitScreen();
	np_step = "salir: guardar cartucho";
	NPL("SALIR: guardando el cartucho");
	flashShutdown();   /* writes the game save (.ngf) if it changed */
	np_step = "salir: listo";
	NPL("FIN: partida guardada si hacia falta");
}

SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[])
{
	(void)appstate; (void)argc; (void)argv;
	np_t0 = SDL_GetTicks();
	MG_MakeDir();
	NPL("PocketGage " NP_VERSION " - Neo Geo Pocket para N-Gage QD, nucleo RACE");
	if (!SDL_Init(SDL_INIT_VIDEO))
		NPL("SDL_Init fallo: %s", SDL_GetError());
	{
		SDL_Window *w = 0;
		SDL_Renderer *r = 0;
		if (!SDL_CreateWindowAndRenderer(NP_NAME, 176, 208, 0, &w, &r))
			NPL("ventana: %s", SDL_GetError());
	}
	NPL("pantalla directa=%s, lapiz=%d", MG_ScreenBase() ? "SI" : "NO", MG_PenInit());
#ifdef __VERSION__
	NPL("compilador C: %s", __VERSION__);
#if NP_DIAG
	{
		/* NP33: processor speed, roughly: a loop of 4 cycles per turn
		 * (subs 1 + taken branch 3 on the ARM920T) */
		unsigned t0 = SDL_GetTicks(), ms;
		NP_Spin(12000000);
		ms = SDL_GetTicks() - t0;
		if (ms) NPL("CPU: unos %u MHz (%u ms para 48 millones de ciclos)", (48000u + ms / 2) / ms, ms);
	}
#endif
#endif
	np_lang = NP_LoadSetting("MENU_IDIOMA.TXT", 0, 0, 5);
	npm_splash();   /* 1.55: npm_intro keeps it on the screen */
	return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event)
{
	(void)appstate;
	if (event->type == SDL_EVENT_QUIT) return SDL_APP_SUCCESS;
	return SDL_APP_CONTINUE;
}

/* NP17: the emulator runs on a stack of its own (128 KB from the heap).
 * The program's own stack is only 8 KB on the N-Gage, and the menu's text
 * screens went past it (KERN-EXEC 3 on opening Credits, NP16). The same
 * switch as Metal Gear Solid Mobile (mg3_call_on_stack). */
#define NP_STACK_SIZE (128 * 1024)
#define NP_STACK_FILL 0x5AA5C33Cu
static unsigned NP_StackUsed(void)
{
	unsigned i;
	if (!np_stackLo) return 0;
	for (i = 0; i < NP_STACK_SIZE / 4 && np_stackLo[i] == NP_STACK_FILL; i++) ;
	return NP_STACK_SIZE - i * 4;
}
#ifdef __arm__
__asm__(
	"	.text\n"
	"	.align 2\n"
	"	.arm\n"
	"	.global np_call_on_stack\n"
	"np_call_on_stack:\n"
	"	stmfd sp!, {r4-r11, lr}\n"
	"	mov r4, sp\n"
	"	mov sp, r1\n"
	"	mov lr, pc\n"
	"	bx r0\n"
	"	mov sp, r4\n"
	"	ldmfd sp!, {r4-r11, lr}\n"
	"	bx lr\n");
int np_call_on_stack(void (*fn)(void), void *stackTop);
#else
static int np_call_on_stack(void (*fn)(void), void *stackTop) { (void)stackTop; fn(); return 0; }
#endif

/* NP24: fills the free part of the normal stack below this point with a
 * pattern; later, the first changed word shows the deepest point reached */
static void __attribute__((noinline)) NP_PaintStack(unsigned bytes)
{
	volatile unsigned here = 0;
	unsigned *hi = (unsigned *)(((unsigned)&here - 512) & ~3u);
	unsigned *lo = hi - bytes / 4, *p;
	for (p = lo; p < hi; p++) *p = 0x5AA5C33Cu;
	np_wmLo = lo; np_wmHi = hi;
	(void)here;
}

SDL_AppResult SDL_AppIterate(void *appstate)
{
	(void)appstate;
	if (np_done) return SDL_APP_SUCCESS;
	{
		/* NP22: the normal stack again (the crash report only works there);
		 * the own 128 KB stack only if E:\\NGPC\\PILAPROPIA.TXT exists */
		unsigned *stk = 0;
		{
			FILE *f = fopen(NP_DIR "PILAPROPIA.TXT", "rb");
			if (f) { fclose(f); stk = (unsigned *)malloc(NP_STACK_SIZE); }
		}
		np_stackLo = stk;
		if (stk)
		{
			unsigned i, used = 0;
			for (i = 0; i < NP_STACK_SIZE / 4; i++) stk[i] = NP_STACK_FILL;
			NPL("PILA: propia de %u KB", NP_STACK_SIZE / 1024);
			np_call_on_stack(NP_Run, (char *)stk + NP_STACK_SIZE);
			for (i = 0; i < NP_STACK_SIZE / 4 && stk[i] == NP_STACK_FILL; i++) ;
			used = NP_STACK_SIZE - i * 4;
			NPL("PILA: usados %u bytes de %u", used, NP_STACK_SIZE);
			MG_RemoveExceptionHandler();
			free(stk);
		}
		else
		{
			NP_Run();   /* NP27: normal stack, not painted or measured any more */
		}
	}
	np_done = 1;
	NPL("FIN: volviendo a SDL");
	if (np_astream) { SDL_DestroyAudioStream(np_astream); np_astream = 0; NPL("FIN: sonido cerrado"); }
	/* 1.54: SDL's own sound driver took 3 s to close, and the exit screen was
	 * seen meanwhile; the corrected one closes at once. The same 3.7 s as
	 * 1.53, once everything is saved and closed. */
	if (np_exitAt) while (SDL_GetTicks() - np_exitAt < 3700) SDL_Delay(50);
	return SDL_APP_SUCCESS;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result)
{
	(void)appstate;
	MG_PenCapture(0);
	NPL("salida (%d)", (int)result);
	if (np_log) { fclose(np_log); np_log = 0; }
}

/* NP18: crash report (installed at the start of NP_Run). The kernel calls
 * it on the thread that faulted; it logs where the menu was and the words on
 * the stack that look like return addresses in our code, next to the
 * addresses of some known functions, to find the place afterwards. */
struct np_anchor { const char *name; unsigned addr; };
static int NP_LoadGame(const char *path);
void NP_OnException(int type, unsigned *stackHere)
{
	/* NP22: a table of known functions; every word on the stack that points
	 * into the program is printed as "nearest function + offset" */
	static int busy = 0;
	struct np_anchor an[] = {
		{ "NP_Run", (unsigned)NP_Run }, { "NP_Menu", (unsigned)NP_Menu }, { "npm_textview", (unsigned)npm_textview },
		{ "npm_confirm", (unsigned)npm_confirm }, { "npm_loadState", (unsigned)npm_loadState }, { "npm_saveState", (unsigned)npm_saveState },
		{ "npm_wrap", (unsigned)npm_wrap }, { "npm_draw", (unsigned)npm_draw }, { "npm_key", (unsigned)npm_key },
		{ "npm_frame", (unsigned)npm_frame }, { "npm_row", (unsigned)npm_row }, { "NP_PumpEvents", (unsigned)NP_PumpEvents },
		{ "NP_AudioFrame", (unsigned)NP_AudioFrame }, { "graphics_paint", (unsigned)graphics_paint }, { "NPL", (unsigned)NPL },
		{ "NP_LoadGame", (unsigned)NP_LoadGame }, { "tlcs_execute", (unsigned)tlcs_execute }, { "Z80_Execute", (unsigned)Z80_Execute },
		{ "DrZ80Run", (unsigned)DrZ80Run }, { "ngpSoundExecute", (unsigned)ngpSoundExecute }, { "myGraphicsBlitLine", (unsigned)myGraphicsBlitLine },
		{ "sound_update", (unsigned)sound_update }, { "dac_update", (unsigned)dac_update }, { "state_restore_mem", (unsigned)state_restore_mem },
		{ "flashShutdown", (unsigned)flashShutdown }, { "mainemuinit", (unsigned)mainemuinit }, { "MG_ScreenUpdate", (unsigned)MG_ScreenUpdate },
		{ "MG_PenPoll", (unsigned)MG_PenPoll }, { "SDL_PollEvent", (unsigned)SDL_PollEvent }, { "SDL_PutAudioStreamData", (unsigned)SDL_PutAudioStreamData },
		{ "SDL_GetAudioStreamQueued", (unsigned)SDL_GetAudioStreamQueued }, { "SDL_Delay", (unsigned)SDL_Delay }, { "SDL_snprintf", (unsigned)SDL_snprintf },
		{ "memcpy", (unsigned)memcpy }, { "memset", (unsigned)memset }, { "fflush", (unsigned)fflush }, { "malloc", (unsigned)malloc }
	};
	const int nan = (int)(sizeof(an) / sizeof(an[0]));
	unsigned lo, hi, i;
	int n = 0, k;
	if (busy) return;
	busy = 1;
	np_inExc = 1;
	np_lazy = 0;
	np_logSync = 1;
	lo = hi = an[0].addr;
	for (k = 1; k < nan; k++) { if (an[k].addr < lo) lo = an[k].addr; if (an[k].addr > hi) hi = an[k].addr; }
	lo = lo > 0x40000 ? lo - 0x40000 : 0; hi += 0x40000;
	NPL("FALLO: excepcion %d (9 = acceso invalido, 6 = instruccion invalida), paso: %s, pila %08x", type, np_step, (unsigned)stackHere);
	NPL("FALLO: programa entre %08x y %08x", lo, hi);
	for (i = 0; i < 2048 && n < 32; i++)
	{
		unsigned v = stackHere[i];
		int best = -1;
		if (v < lo || v >= hi) continue;
		for (k = 0; k < nan; k++)
			if (an[k].addr <= v && (best < 0 || an[k].addr > an[best].addr)) best = k;
		NPL("FALLO: pila +%04x: %08x = %s+%x", i * 4, v, best >= 0 ? an[best].name : "?", best >= 0 ? v - an[best].addr : 0);
		n++;
	}
	NPL("FALLO: fin del informe");
	MG_RemoveExceptionHandler();
	busy = 0;
}
