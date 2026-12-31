/* NP46: the 160x152 picture made bigger for the 176x208 screen.
 * Across, one dot is added every ten (160 -> 176). Down, 15 lines (167, the
 * right shape) or 56 (208, the whole screen). What is added is the mix of
 * its two neighbours. Two dots at a time, whole words only: no
 * multiplications and no tables. */
typedef unsigned int u32;
typedef unsigned short u16;
#define MIX(a, b) (((a) & (b)) + ((((a) ^ (b)) >> 1) & 0x07770777u))

#ifdef __arm__
/* NP48: the three loops in ARM code. The screen memory takes a group of words
 * (stmia) much better than words one by one: the write buffer has room for 16
 * words but only for 4 separate addresses. The C code below is the same. */
void sc_lineA(u32 *d, const u32 *s, u32 mask);
void sc_mixA(u32 *d, const u32 *a, const u32 *b, u32 mask);
void sc_copyA(u32 *d, const u32 *s);
u32 sc_hashA(const u32 *s);
__asm__(
"	.text\n	.align 2\n"
"	.global sc_lineA\n"
"sc_lineA:\n"
"	stmfd sp!, {r4-r11, lr}\n"
"	mov r3, #8\n"
"1:	ldmia r1!, {r4-r8}\n"
"	ldr r12, [r1], #4\n"
"	eor lr, r6, r6, ror #16\n"
"	and lr, lr, r2\n"
"	and r9, r6, r6, ror #16\n"
"	add lr, r9, lr, lsr #1\n"
"	mov r9, r8, lsr #16\n"
"	orr r9, r9, r12, lsl #16\n"
"	mov r10, r7, lsr #16\n"
"	orr r8, r10, r8, lsl #16\n"
"	mov r10, r6, lsr #16\n"
"	orr r7, r10, r7, lsl #16\n"
"	mov r6, r6, lsl #16\n"
"	mov r6, r6, lsr #16\n"
"	orr r6, r6, lr, lsl #16\n"
"	stmia r0!, {r4-r9}\n"
"	ldmia r1!, {r5-r8}\n"
"	mov r4, r12, lsr #16\n"
"	orr r4, r4, r5, lsl #16\n"
"	mov r5, r5, lsr #16\n"
"	orr r5, r5, r6, lsl #16\n"
"	eor lr, r6, r6, ror #16\n"
"	and lr, lr, r2\n"
"	and r9, r6, r6, ror #16\n"
"	add lr, r9, lr, lsr #1\n"
"	mov lr, lr, lsl #16\n"
"	mov r6, r6, lsr #16\n"
"	mov r6, r6, lsl #16\n"
"	orr r6, r6, lr, lsr #16\n"
"	stmia r0!, {r4-r8}\n"
"	subs r3, r3, #1\n"
"	bne 1b\n"
"	ldmfd sp!, {r4-r11, pc}\n"
"	.global sc_hashA\n"
"sc_hashA:\n"
"	stmfd sp!, {r4-r10, lr}\n"
"	mov r1, r0\n"
"	mov r0, #1\n"
"	mov r12, #10\n"
"1:	ldmia r1!, {r3-r10}\n"
"	add r0, r3, r0, ror #5\n"
"	add r0, r4, r0, ror #5\n"
"	add r0, r5, r0, ror #5\n"
"	add r0, r6, r0, ror #5\n"
"	add r0, r7, r0, ror #5\n"
"	add r0, r8, r0, ror #5\n"
"	add r0, r9, r0, ror #5\n"
"	add r0, r10, r0, ror #5\n"
"	subs r12, r12, #1\n"
"	bne 1b\n"
"	ldmfd sp!, {r4-r10, pc}\n"
"	.global sc_mixA\n"
"sc_mixA:\n"
"	stmfd sp!, {r4-r11, lr}\n"
"	mov r12, #22\n"
"1:	ldmia r1!, {r4-r7}\n"
"	ldmia r2!, {r8-r11}\n"
"	and lr, r4, r8\n	eor r4, r4, r8\n	and r4, r4, r3\n	add r4, lr, r4, lsr #1\n"
"	and lr, r5, r9\n	eor r5, r5, r9\n	and r5, r5, r3\n	add r5, lr, r5, lsr #1\n"
"	and lr, r6, r10\n	eor r6, r6, r10\n	and r6, r6, r3\n	add r6, lr, r6, lsr #1\n"
"	and lr, r7, r11\n	eor r7, r7, r11\n	and r7, r7, r3\n	add r7, lr, r7, lsr #1\n"
"	stmia r0!, {r4-r7}\n"
"	subs r12, r12, #1\n"
"	bne 1b\n"
"	ldmfd sp!, {r4-r11, pc}\n"
"	.global sc_copyA\n"
"sc_copyA:\n"
"	stmfd sp!, {r4-r10, lr}\n"
"	mov r12, #11\n"
"1:	ldmia r1!, {r3-r10}\n"
"	subs r12, r12, #1\n"
"	stmia r0!, {r3-r10}\n"
"	bne 1b\n"
"	ldmfd sp!, {r4-r10, pc}\n"
);
#endif

/* 160 dots -> 176; both aligned to 4 */
static __attribute__((noinline)) void sc_line(u32 *d, const u32 *s)
{
	int n = 8;
	do
	{
		u32 a = s[0], b = s[1], c = s[2], e = s[3], f = s[4], m;
		d[0] = a; d[1] = b;
		a = s[5]; b = s[6];
		m = MIX(c & 0xFFFFu, c >> 16);
		d[2] = (c & 0xFFFFu) | (m << 16);
		d[3] = (c >> 16) | (e << 16);
		d[4] = (e >> 16) | (f << 16);
		d[5] = (f >> 16) | (a << 16);
		c = s[7]; e = s[8]; f = s[9];
		d[6] = (a >> 16) | (b << 16);
		d[7] = (b >> 16) | (c << 16);
		m = MIX(c & 0xFFFFu, c >> 16);
		d[8] = m | (c & 0xFFFF0000u);
		d[9] = e; d[10] = f;
		s += 10; d += 11;
	} while (--n);
}
static __attribute__((noinline)) void sc_mix(u32 *d, const u32 *a, const u32 *b)
{
#ifdef __arm__
	sc_mixA(d, a, b, 0x0EEE0EEEu);
#else
	int n = 22;
	do
	{
		u32 p = a[0], q = b[0], r = a[1], t = b[1];
		d[0] = MIX(p, q); d[1] = MIX(r, t);
		p = a[2]; q = b[2]; r = a[3]; t = b[3];
		d[2] = MIX(p, q); d[3] = MIX(r, t);
		a += 4; b += 4; d += 4;
	} while (--n);
#endif
}
static __attribute__((noinline)) void sc_copy(u32 *d, const u32 *s)
{
#ifdef __arm__
	sc_copyA(d, s);
#else
	int n = 11;
	do
	{
		u32 a = s[0], b = s[1], c = s[2], e = s[3];
		d[0] = a; d[1] = b; d[2] = c; d[3] = e;
		a = s[4]; b = s[5]; c = s[6]; e = s[7];
		d[4] = a; d[5] = b; d[6] = c; d[7] = e;
		s += 8; d += 8;
	} while (--n);
#endif
}
/* a number that stands for the 80 words of a line (each one enters turned by
 * a different amount, so that moved or exchanged dots give another number) */
static u32 sc_hash(const u32 *s)
{
#ifdef __arm__
	return sc_hashA(s);
#else
	u32 h = 1;
	int n;
	for (n = 0; n < 80; n++) h = s[n] + ((h >> 5) | (h << 27));
	return h;
#endif
}
static u32 sc_buf[3][88];
static int sc_has[2];                 /* which line is in sc_buf[0] and [1] */
static u32 sc_old[152];               /* the numbers of the lines on the screen */
static int sc_oldOk = 0, sc_rest = 0;
unsigned np_linesSent = 0, np_linesAll = 0;
static const u32 *sc_get(const u16 *src, int y)
{
	u32 *b = sc_buf[y & 1];
	const u32 *s = (const u32 *)(src + y * 160);
	if (sc_has[y & 1] == y) return b;
	sc_has[y & 1] = y;
#ifdef __arm__
	sc_lineA(b, s, 0x0EEE0EEEu);
#else
	sc_line(b, s);
#endif
	return b;
}
/* a box over the picture (counter, volume): drawn beforehand in ov (176 dots
 * per line) and put on each line before it goes to the screen, so that it
 * never blinks. oh = 0: none.
 * NP49: only the lines that are not already on the screen are sent; sending is
 * slow and in many scenes the background stands still. When most lines change
 * (scrolling) the comparison rests for 8 pictures. force: send everything (the
 * box or the screen around has changed). */
void np_scale(u16 *lcd, const u16 *src, int lines, const u16 *ov, int ox, int oy, int ow, int oh, int force)
{
	const int add = lines - 152;
	int y, acc = 0, out = (208 - lines) / 2, prev = 1, cmp = 0, same = 0;
	if (force) sc_oldOk = 0;
	else if (sc_rest > 0) { sc_rest--; sc_oldOk = 0; }
	else cmp = 1;
	sc_has[0] = sc_has[1] = -1;
	np_linesAll += 152;
	for (y = 0; y < 152; y++)
	{
		int k = 1, chg = 1;
		if (cmp)
		{
			u32 h = sc_hash((const u32 *)(src + y * 160));
			if (sc_oldOk && h == sc_old[y]) { chg = 0; same++; }
			sc_old[y] = h;
		}
		np_linesSent += chg;
		acc += add;
		if (acc >= 152) { acc -= 152; k = 0; }           /* a line between the last one and this one */
		for (; k < 2; k++, out++)
		{
			u32 *d = (u32 *)(lcd + out * 176);
			int box;
			const u32 *line;
			if (k ? !chg : !(prev || chg)) continue;
			box = oh && out >= oy && out < oy + oh;
			if (k) line = sc_get(src, y);
			else
			{
				const u32 *a = sc_get(src, y - 1), *b = sc_get(src, y);
				if (!box) { sc_mix(d, a, b); continue; }
				sc_mix(sc_buf[2], a, b); line = sc_buf[2];
			}
			if (box)
			{
				u32 t[88];
				int x;
				const u16 *o = ov + (out - oy) * 176;
				for (x = 0; x < 88; x++) t[x] = line[x];
				for (x = ox; x < ox + ow; x++) ((u16 *)t)[x] = o[x];
				sc_copy(d, t);
			}
			else sc_copy(d, line);
		}
		prev = chg;
	}
	if (cmp)
	{
		if (sc_oldOk && same < 38) sc_rest = 8;
		sc_oldOk = 1;
	}
}
