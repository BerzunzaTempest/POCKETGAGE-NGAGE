/* ======================================================================
 * NP16: menu, game list, save states, help and credits.
 * Same layout as GPFCE for N-Gage (title bar, list, footer with the keys),
 * in the purple of NGP.emu. Included by np_main.c (uses its helpers).
 * Text is UTF-8 in this file; the fonts hold the Latin-1 letters.
 * ====================================================================== */
#include "np_menu_font.h"

/* colours 0x0RGB */
#define NPM_BG     0x0102
#define NPM_HEAD   0x0315
#define NPM_LINE   0x095D
#define NPM_TEXT   0x0EEE
#define NPM_VALUE  0x0C9F
#define NPM_SEL    0x063A
#define NPM_FOOT   0x0213
#define NPM_HINT   0x0A9B
#define NPM_NOTE   0x0FD4
#define NPM_ROWH   13
#define NPM_TOP    21
#define NPM_ROWS   13

/* v1.53: six menu languages, as in GPFCE */
#define NP_NLANG 6
static int np_lang = 0;   /* 0 Español, 1 English, 2 Português, 3 Italiano, 4 Français, 5 Indonesia */
static const char * const np_langName[NP_NLANG] = { "Español", "English", "Português", "Italiano", "Français", "Indonesia" };
static NP_NOINL const char *NP_T6(const char *es, const char *en, const char *pt, const char *it, const char *fr, const char *id)
{
	switch (np_lang) { case 1: return en; case 2: return pt; case 3: return it; case 4: return fr; case 5: return id; default: return es; }
}
#define NPT(es, en, pt, it, fr, id) NP_T6(es, en, pt, it, fr, id)

/* ---------------- text ---------------- */
static unsigned int npm_next(const unsigned char **ps)
{
	const unsigned char *s = *ps;
	unsigned int c = *s++;
	if ((c == 0xC2 || c == 0xC3) && *s >= 0x80 && *s < 0xC0) { c = ((c & 3u) << 6) | (*s & 0x3Fu); ++s; }
	*ps = s;
	return c;
}
static int npm_textw(const MgFont *f, const char *str)
{
	const unsigned char *s = (const unsigned char *)str;
	int w = 0;
	while (*s) { unsigned int c = npm_next(&s); if (f->off[c] == 0xFFFF) c = '?'; w += f->adv[c]; }
	return w;
}
/* y = top of the line; stops before x + maxw (0 = no limit) */
static int npm_draw(unsigned short *base, int x, int y, const char *str, const MgFont *f, unsigned short col, int maxw)
{
	const unsigned char *s = (const unsigned char *)str;
	int x0 = x;
	unsigned int fr = (col >> 8) & 15u, fg = (col >> 4) & 15u, fb = col & 15u;
	while (*s)
	{
		unsigned int c = npm_next(&s);
		const unsigned char *b;
		int w, gx, gy, i = 0;
		if (f->off[c] == 0xFFFF) c = '?';
		if (maxw > 0 && (x - x0) + f->adv[c] > maxw) break;
		w = f->w[c]; b = f->bits + f->off[c];
		for (gy = 0; gy < f->h; gy++)
		{
			int py = y + gy;
			for (gx = 0; gx < w; gx++, i++)
			{
				unsigned int a = (b[i >> 1] >> ((i & 1) * 4)) & 15u;
				int px = x + f->xo[c] + gx;
				if (a && px >= 0 && px < 176 && py >= 0 && py < 208)
				{
					unsigned short *p = base + py * 176 + px;
					if (a == 15) *p = col;
					else
					{
						unsigned int o = *p, r = (o >> 8) & 15u, g = (o >> 4) & 15u, bl = o & 15u;
						r = (r * (15u - a) + fr * a + 7u) / 15u; g = (g * (15u - a) + fg * a + 7u) / 15u; bl = (bl * (15u - a) + fb * a + 7u) / 15u;
						*p = (unsigned short)((r << 8) | (g << 4) | bl);
					}
				}
			}
		}
		x += f->adv[c];
	}
	return x - x0;
}
static void npm_draw_c(unsigned short *base, int y, const char *s, const MgFont *f, unsigned short col)
{
	npm_draw(base, (176 - npm_textw(f, s)) / 2, y, s, f, col, 0);
}
static void npm_draw_r(unsigned short *base, int xr, int y, const char *s, const MgFont *f, unsigned short col)
{
	npm_draw(base, xr - npm_textw(f, s), y, s, f, col, 0);
}
static void npm_rect(unsigned short *base, int x0, int y0, int x1, int y1, unsigned short col)
{
	NP_Rect(base, x0, y0, x1 - x0, y1 - y0, col);
}
/* shortens a text to maxw pixels, ending with "..." */
static NP_NOINL void npm_fit(const char *in, const MgFont *f, int maxw, char *out, size_t n)
{
	size_t len;
	SDL_strlcpy(out, in, n);
	if (npm_textw(f, out) <= maxw) return;
	len = SDL_strlen(out);
	while (len > 0)
	{
		char t[160];
		out[--len] = 0;
		SDL_snprintf(t, sizeof(t), "%s...", out);
		if (npm_textw(f, t) <= maxw) { SDL_strlcpy(out, t, n); return; }
	}
}

/* ---------------- frame, rows, dialogs ---------------- */
static NP_NOINL void npm_frame(unsigned short *base, const char *title, const char *foot, const char *right, unsigned short footcol)
{
	npm_rect(base, 0, 0, 176, 208, NPM_BG);
	npm_rect(base, 0, 0, 176, 18, NPM_HEAD);
	npm_rect(base, 0, 18, 176, 19, NPM_LINE);
	npm_draw_c(base, 1, title, &npf_title, 0x0FFF);
	npm_rect(base, 0, 193, 176, 208, NPM_FOOT);
	if (foot) npm_draw(base, 5, 194, foot, &npf_body, footcol, right ? 130 : 166);
	if (right) npm_draw_r(base, 171, 194, right, &npf_body, NPM_HINT);
}
static void npm_row(unsigned short *base, int i, int sel, const char *label, const char *value, unsigned short valcol)
{
	int y = NPM_TOP + i * NPM_ROWH;
	if (sel) npm_rect(base, 2, y, 174, y + NPM_ROWH, NPM_SEL);
	npm_draw(base, 8, y - 1, label, &npf_body, sel ? 0x0FFF : NPM_TEXT, value ? 110 : 160);
	if (value) npm_draw_r(base, 168, y - 1, value, &npf_body, sel ? 0x0EDF : valcol);
}
static NP_NOINL void npm_scrollbar(unsigned short *base, int top, int vis, int n)
{
	int h, y;
	if (n <= vis) return;
	h = (vis * 168) / n; y = NPM_TOP + (top * 168) / n;
	npm_rect(base, 173, NPM_TOP, 175, NPM_TOP + 168, 0x0213);
	npm_rect(base, 173, y, 175, y + h, 0x086B);
}
/* darkens what is on the screen (behind a question box) */
static NP_NOINL void npm_dim(unsigned short *base)
{
	int i;
	for (i = 0; i < 176 * 208; i++)
	{
		unsigned int o = base[i];
		base[i] = (unsigned short)((((o >> 8) & 15u) / 3u << 8) | (((o >> 4) & 15u) / 3u << 4) | ((o & 15u) / 3u));
	}
}

/* ---------------- keys inside the menu ---------------- */
#define NPM_K_NONE  0
#define NPM_K_UP    1
#define NPM_K_DOWN  2
#define NPM_K_LEFT  3
#define NPM_K_RIGHT 4
#define NPM_K_OK    5
#define NPM_K_BACK  6
#define NPM_K_QUIT  7
static int npm_redraw = 0;      /* set when the screen must be painted again (back from background) */
static SDL_Keycode npm_lastKey = 0;
static int npm_class(SDL_Keycode k)
{
	switch (k)
	{
	case SDLK_UP: return NPM_K_UP;
	case SDLK_DOWN: return NPM_K_DOWN;
	case SDLK_LEFT: return NPM_K_LEFT;
	case SDLK_RIGHT: return NPM_K_RIGHT;
	case SDLK_5: case SDLK_SELECT: case SDLK_RETURN: return NPM_K_OK;
	case SDLK_SOFTLEFT: case SDLK_SOFTRIGHT: case SDLK_BACKSPACE: return NPM_K_BACK;
	default: return NPM_K_NONE;
	}
}
/* waits up to ms for a key; also pauses while the emulator is in the background */
static NP_NOINL int npm_key(int ms)
{
	unsigned t0 = NP_Ms();
	for (;;)
	{
		SDL_Event ev;
		NP_AudioKeepAlive();   /* NP26 */
		while (SDL_PollEvent(&ev))
		{
			if (ev.type == SDL_EVENT_QUIT) { np_quit = 1; return NPM_K_QUIT; }
			if (ev.type == SDL_EVENT_KEY_DOWN)
			{
				int c = npm_class(ev.key.key);
				if (ev.key.repeat && c != NPM_K_UP && c != NPM_K_DOWN) continue;
				npm_lastKey = ev.key.key;
				return c ? c : NPM_K_NONE + 100;   /* any other key */
			}
		}
		if (!MG_Foreground())
		{
			unsigned w0 = SDL_GetTicks();
			if (np_astream) SDL_PauseAudioStreamDevice(np_astream);
			NP_AudioRelease();   /* NP41 */
			MG_PenCapture(0);
			while (!MG_Foreground() && !np_quit)
			{
				while (SDL_PollEvent(&ev)) if (ev.type == SDL_EVENT_QUIT) np_quit = 1;
				SDL_Delay(100);
			}
			MG_PenCapture(1);
			NP_AudioReopen();   /* NP41 */
			if (np_astream) { SDL_ClearAudioStream(np_astream); SDL_ResumeAudioStreamDevice(np_astream); NP_AudioKeepAlive(); }
			np_t0 += SDL_GetTicks() - w0;
			npm_redraw = 1;
			if (np_quit) return NPM_K_QUIT;
			return NPM_K_NONE;
		}
		if ((int)(NP_Ms() - t0) >= ms) return NPM_K_NONE;
		SDL_Delay(20);
	}
}

/* question box over the current screen: 1 = yes (5), 0 = no (side keys) */
static NP_NOINL int npm_confirm(const char *title, const char *l1, const char *l2)
{
	unsigned short *base = MG_ScreenBase();
	/* NP19: the copy of the screen lives on the heap (73 KB), not in static
	 * memory: the crashes of NP16-NP18 came and went with the big static
	 * buffers of the menu */
	static unsigned short *save = 0;
	const size_t sz = 176 * 208 * sizeof(unsigned short);
	np_step = "pregunta: inicio";
	NPD("MENU: pregunta");
	if (!base) return 0;
	if (!save) save = (unsigned short *)SDL_malloc(sz);
	if (save) memcpy(save, base, sz);
	for (;;)
	{
		int k;
		np_step = "pregunta: dibujar";
		if (save) { memcpy(base, save, sz); npm_dim(base); }
		npm_rect(base, 6, 66, 170, 140, NPM_BG);
		npm_rect(base, 6, 66, 170, 84, NPM_HEAD);
		npm_rect(base, 6, 84, 170, 85, NPM_LINE);
		npm_rect(base, 6, 66, 7, 140, NPM_LINE); npm_rect(base, 169, 66, 170, 140, NPM_LINE);
		npm_rect(base, 6, 139, 170, 140, NPM_LINE);
		npm_draw_c(base, 67, title, &npf_title, 0x0FFF);
		if (l1) npm_draw_c(base, 90, l1, &npf_body, NPM_TEXT);
		if (l2) npm_draw_c(base, 104, l2, &npf_body, NPM_TEXT);
		npm_draw_c(base, 122, NPT("5 sí  ·  Lateral: no", "5 yes  ·  Side: no", "5 sim  ·  Lateral: não", "5 sì  ·  Lato: no", "5 oui  ·  Côté : non", "5 ya  ·  Samping: tidak"), &npf_body, NPM_NOTE);
		MG_ScreenUpdate();
		npm_redraw = 0;
		np_step = "pregunta: esperar tecla";
		do k = npm_key(1000); while (k == NPM_K_NONE && !npm_redraw);
		NPD("MENU: pregunta tecla %d", k);
		if (k == NPM_K_OK) { if (save) memcpy(base, save, sz); return 1; }
		if (k == NPM_K_BACK || k == NPM_K_QUIT) { if (save) memcpy(base, save, sz); return 0; }
	}
}

/* a full screen with one centred line (loading, exiting) */
static NP_NOINL void npm_message(const char *s)
{
	unsigned short *base = MG_ScreenBase();
	if (!base) return;
	npm_rect(base, 0, 0, 176, 208, NPM_BG);
	npm_draw_c(base, 96, s, &npf_title, 0x0FFF);
	MG_ScreenUpdate();
}

/* ---------------- scrolling text (help, credits) ----------------
 * Paragraphs are wrapped to the screen width here; '#' starts a heading. */
#define NPM_WRAP_MAX 160
static char (*npm_wrapBuf)[48] = 0;      /* NP19: heap, NPM_WRAP_MAX lines */
static NP_NOINL int npm_wrap(const char * const *src, int n)
{
	int out = 0, i;
	if (!npm_wrapBuf) npm_wrapBuf = (char (*)[48])SDL_malloc(NPM_WRAP_MAX * 48);
	if (!npm_wrapBuf) return 0;
	for (i = 0; i < n && out < NPM_WRAP_MAX; i++)
	{
		const char *s = src[i];
		char line[48];
		line[0] = 0;
		if (s[0] == '#' || !s[0]) { SDL_strlcpy(npm_wrapBuf[out++], s, 48); continue; }
		while (*s && out < NPM_WRAP_MAX)
		{
			char word[48], t[100];
			size_t wl = 0;
			while (*s == ' ') s++;
			if (!*s) break;
			while (s[wl] && s[wl] != ' ' && wl < 46) wl++;
			memcpy(word, s, wl); word[wl] = 0;
			s += wl;
			SDL_snprintf(t, sizeof(t), "%s%s%s", line, line[0] ? " " : "", word);
			if (line[0] && npm_textw(&npf_body, t) > 160)
			{
				SDL_strlcpy(npm_wrapBuf[out++], line, 48);
				SDL_strlcpy(line, word, sizeof(line));
			}
			else SDL_strlcpy(line, t, sizeof(line));
		}
		if (line[0] && out < NPM_WRAP_MAX) SDL_strlcpy(npm_wrapBuf[out++], line, 48);
	}
	return out;
}
static NP_NOINL void npm_textview(const char *title, const char * const *src, int nsrc)
{
	unsigned short *base = MG_ScreenBase();
	int n, top = 0, i;
	np_step = "texto: inicio";
	NPD("MENU: texto (%d parrafos)", nsrc);
	if (!base) return;
	np_step = "texto: partir lineas";
	n = npm_wrap(src, nsrc);
	NPD("MENU: texto en %d lineas", n);
	for (;;)
	{
		int k;
		np_step = "texto: marco";
		npm_frame(base, title, n > NPM_ROWS ? NPT("Arriba/abajo · 5: volver", "Up/down · 5: back", "Cima/baixo · 5: voltar", "Su/giù · 5: indietro", "Haut/bas · 5 : retour", "Atas/bawah · 5: kembali") : NPT("5: volver", "5: back", "5: voltar", "5: indietro", "5 : retour", "5: kembali"), NULL, NPM_HINT);
		np_step = "texto: lineas";
		for (i = 0; i < NPM_ROWS && top + i < n; i++)
		{
			const char *s = npm_wrapBuf[top + i];
			int head = s[0] == '#';
			npm_draw(base, 8, NPM_TOP + i * NPM_ROWH - 1, head ? s + 1 : s, &npf_body, head ? NPM_VALUE : NPM_TEXT, 162);
		}
		np_step = "texto: barra";
		npm_scrollbar(base, top, NPM_ROWS, n);
		np_step = "texto: mostrar";
		MG_ScreenUpdate();
		npm_redraw = 0;
		np_step = "texto: esperar tecla";
		do k = npm_key(1000); while (k == NPM_K_NONE && !npm_redraw);
		NPD("MENU: texto tecla %d", k);
		if (k == NPM_K_UP && top > 0) top--;
		else if (k == NPM_K_DOWN && top + NPM_ROWS < n) top++;
		else if (k == NPM_K_OK || k == NPM_K_BACK || k == NPM_K_QUIT) return;
	}
}

#define NPM_N(a) ((int)(sizeof(a) / sizeof((a)[0])))
static const char * const npm_help_es[] = {
	"#Juegos",
	"Copia tus juegos en E:\\NGPC\\",
	"Sirven los archivos .NGC, .NGP y .NPC. Los .ZIP, .7Z o .RAR no funcionan: descomprímelos antes de copiarlos.",
	"",
	"#Menú",
	"Teclas laterales: abrir y cerrar el menú.",
	"Salir: Menú > Salir.",
	"",
	"#Botones de fábrica",
	"A: 4 (o la tecla verde)",
	"B: 5 (o el centro de la cruz)",
	"Option: 0 (o #)",
	"Option es el botón Option de la consola: según el juego pausa o abre sus opciones; en muchos juegos no hace nada durante la partida.",
	"Cambiar botones: Menú > Controles.",
	"",
	"#Volumen y brillo",
	"Edit (lápiz) + Arriba/Abajo: volumen.",
	"Edit (lápiz) + Izquierda/Derecha: brillo.",
	"(mantén pulsada la tecla Edit)",
	"",
	"#Progreso del cartucho",
	"Los juegos guardan solos en E:\\NGPC\\ (archivo .ngf) al salir o al cambiar de juego.",
	"",
	"#Partidas guardadas",
	"Se guardan en E:\\NGPC\\ (una por juego y ranura).",
	"",
	"#Pantalla",
	"Imagen Por líneas (la normal): dibuja como la consola.",
	"Imagen Completa: dibuja cada cuadro de una vez, un poco más rápida; algunos juegos se ven mal.",
	"Tamaño 176x208 (el normal): llena la pantalla. 176x167: conserva la forma. 160x152: el de la consola.",
	"",
	"#Idioma del juego",
	"Inglés o japonés. Se aplica al reiniciar el juego. Las traducciones al español suelen necesitar inglés.",
	"",
	"#Skins",
	"Imágenes BMP de 176x208 en E:\\NGPC\\SKINS\\. El juego ocupa el centro: 160x152 desde x=8, y=28.",
	"Elige una en Pantalla > Skin.",
	"La skin se ve completa con el tamaño 160x152; con 176x208 no se ve."
};
static const char * const npm_help_en[] = {
	"#Games",
	"Copy your games to E:\\NGPC\\",
	".NGC, .NGP and .NPC files work. .ZIP, .7Z or .RAR files don't: extract them before copying them.",
	"",
	"#Menu",
	"Side keys: open and close the menu.",
	"Exit: Menu > Exit.",
	"",
	"#Default buttons",
	"A: 4 (or the green key)",
	"B: 5 (or the D-pad centre)",
	"Option: 0 (or #)",
	"Option is the console's Option button: depending on the game it pauses or opens its options; in many games it does nothing during play.",
	"Change buttons: Menu > Controls.",
	"",
	"#Volume and brightness",
	"Edit (pencil) + Up/Down: volume.",
	"Edit (pencil) + Left/Right: brightness.",
	"(hold the Edit key down)",
	"",
	"#Cartridge progress",
	"Games save by themselves in E:\\NGPC\\ (.ngf file) on exit or when changing games.",
	"",
	"#Saved states",
	"Saved in E:\\NGPC\\ (one per game and slot).",
	"",
	"#Display",
	"Picture By lines (default): draws like the console.",
	"Picture Whole: draws each frame at once, a little faster; some games look wrong.",
	"Size 176x208 (default): fills the screen. 176x167: keeps the shape. 160x152: the console's own.",
	"",
	"#Game language",
	"English or Japanese. Applied when the game restarts. Fan translations usually need English.",
	"",
	"#Skins",
	"176x208 BMP pictures in E:\\NGPC\\SKINS\\. The game uses the middle: 160x152 from x=8, y=28.",
	"Choose one in Display > Skin.",
	"The skin is fully visible with size 160x152; with 176x208 it is not seen."
};
static const char * const npm_help_pt[] = {
	"#Jogos",
	"Copie seus jogos para E:\\NGPC\\",
	"Funcionam arquivos .NGC, .NGP e .NPC. Arquivos .ZIP, .7Z ou .RAR não funcionam: descompacte-os antes de copiar.",
	"",
	"#Menu",
	"Teclas laterais: abrir e fechar o menu.",
	"Sair: Menu > Sair.",
	"",
	"#Botões padrão",
	"A: 4 (ou a tecla verde)",
	"B: 5 (ou o centro do direcional)",
	"Option: 0 (ou #)",
	"Option é o botão Option do console: conforme o jogo, pausa ou abre as opções; em muitos jogos não faz nada durante a partida.",
	"Mudar botões: Menu > Controles.",
	"",
	"#Volume e brilho",
	"Edit (lápis) + Cima/Baixo: volume.",
	"Edit (lápis) + Esquerda/Direita: brilho.",
	"(mantenha a tecla Edit pressionada)",
	"",
	"#Progresso do cartucho",
	"Os jogos salvam sozinhos em E:\\NGPC\\ (arquivo .ngf) ao sair ou ao trocar de jogo.",
	"",
	"#Jogos salvos",
	"Ficam em E:\\NGPC\\ (um por jogo e espaço).",
	"",
	"#Tela",
	"Imagem Por linhas (padrão): desenha como o console.",
	"Imagem Completa: desenha cada quadro de uma vez, um pouco mais rápida; alguns jogos aparecem errados.",
	"Tamanho 176x208 (padrão): preenche a tela. 176x167: mantém a proporção. 160x152: o do console.",
	"",
	"#Idioma do jogo",
	"Inglês ou japonês. Aplica-se ao reiniciar o jogo. Traduções de fãs costumam precisar do inglês.",
	"",
	"#Skins",
	"Imagens BMP de 176x208 em E:\\NGPC\\SKINS\\. O jogo ocupa o centro: 160x152 a partir de x=8, y=28.",
	"Escolha uma em Tela > Skin.",
	"A skin aparece inteira com o tamanho 160x152; com 176x208 não aparece."
};
static const char * const npm_help_it[] = {
	"#Giochi",
	"Copia i tuoi giochi in E:\\NGPC\\",
	"Funzionano i file .NGC, .NGP e .NPC. I file .ZIP, .7Z o .RAR no: estraili prima di copiarli.",
	"",
	"#Menu",
	"Tasti laterali: aprono e chiudono il menu.",
	"Uscire: Menu > Esci.",
	"",
	"#Pulsanti predefiniti",
	"A: 4 (o il tasto verde)",
	"B: 5 (o il centro della croce)",
	"Option: 0 (o #)",
	"Option è il pulsante Option della console: a seconda del gioco mette in pausa o apre le opzioni; in molti giochi non fa nulla durante la partita.",
	"Cambiare pulsanti: Menu > Comandi.",
	"",
	"#Volume e luminosità",
	"Edit (matita) + Su/Giù: volume.",
	"Edit (matita) + Sinistra/Destra: luminosità.",
	"(tieni premuto il tasto Edit)",
	"",
	"#Progressi della cartuccia",
	"I giochi salvano da soli in E:\\NGPC\\ (file .ngf) all'uscita o quando cambi gioco.",
	"",
	"#Partite salvate",
	"Si trovano in E:\\NGPC\\ (una per gioco e slot).",
	"",
	"#Schermo",
	"Immagine Per righe (normale): disegna come la console.",
	"Immagine Completa: disegna ogni fotogramma in una volta, un po' più veloce; alcuni giochi si vedono male.",
	"Dimensione 176x208 (normale): riempie lo schermo. 176x167: mantiene le proporzioni. 160x152: quella della console.",
	"",
	"#Lingua del gioco",
	"Inglese o giapponese. Vale al riavvio del gioco. Le traduzioni dei fan di solito richiedono l'inglese.",
	"",
	"#Skin",
	"Immagini BMP 176x208 in E:\\NGPC\\SKINS\\. Il gioco occupa il centro: 160x152 da x=8, y=28.",
	"Scegline una in Schermo > Skin.",
	"La skin si vede intera con la dimensione 160x152; con 176x208 non si vede."
};
static const char * const npm_help_fr[] = {
	"#Jeux",
	"Copiez vos jeux dans E:\\NGPC\\",
	"Les fichiers .NGC, .NGP et .NPC fonctionnent. Les .ZIP, .7Z ou .RAR non: décompressez-les avant de les copier.",
	"",
	"#Menu",
	"Touches latérales: ouvrir et fermer le menu.",
	"Quitter: Menu > Quitter.",
	"",
	"#Boutons par défaut",
	"A: 4 (ou la touche verte)",
	"B: 5 (ou le centre de la croix)",
	"Option: 0 (ou #)",
	"Option est le bouton Option de la console: selon le jeu, il met en pause ou ouvre les options; dans beaucoup de jeux, il ne fait rien pendant la partie.",
	"Changer les boutons: Menu > Commandes.",
	"",
	"#Volume et luminosité",
	"Edit (crayon) + Haut/Bas: volume.",
	"Edit (crayon) + Gauche/Droite: luminosité.",
	"(maintenez la touche Edit enfoncée)",
	"",
	"#Progression du jeu",
	"Les jeux sauvegardent seuls dans E:\\NGPC\\ (fichier .ngf) en quittant ou en changeant de jeu.",
	"",
	"#Parties sauvegardées",
	"Elles sont dans E:\\NGPC\\ (une par jeu et emplacement).",
	"",
	"#Écran",
	"Image Par lignes (par défaut) : dessine comme la console.",
	"Image Complète : dessine chaque image d'un coup, un peu plus rapide ; certains jeux s'affichent mal.",
	"Taille 176x208 (par défaut) : remplit l'écran. 176x167 : garde les proportions. 160x152 : celle de la console.",
	"",
	"#Langue du jeu",
	"Anglais ou japonais. S'applique au redémarrage du jeu. Les traductions de fans demandent souvent l'anglais.",
	"",
	"#Skins",
	"Images BMP 176x208 dans E:\\NGPC\\SKINS\\. Le jeu occupe le centre: 160x152 depuis x=8, y=28.",
	"Choisissez-en une dans Écran > Skin.",
	"Le skin est entièrement visible en taille 160x152 ; en 176x208 il ne se voit pas."
};
static const char * const npm_help_id[] = {
	"#Game",
	"Salin game kamu ke E:\\NGPC\\",
	"File .NGC, .NGP dan .NPC bisa dipakai. File .ZIP, .7Z atau .RAR tidak: ekstrak dulu sebelum disalin.",
	"",
	"#Menu",
	"Tombol samping: membuka dan menutup menu.",
	"Keluar: Menu > Keluar.",
	"",
	"#Tombol bawaan",
	"A: 4 (atau tombol hijau)",
	"B: 5 (atau tengah D-pad)",
	"Option: 0 (atau #)",
	"Option adalah tombol Option konsol: tergantung game, untuk jeda atau membuka opsi; di banyak game tidak berfungsi saat bermain.",
	"Ganti tombol: Menu > Kontrol.",
	"",
	"#Volume dan kecerahan",
	"Edit (pensil) + Atas/Bawah: volume.",
	"Edit (pensil) + Kiri/Kanan: kecerahan.",
	"(tahan tombol Edit)",
	"",
	"#Progres cartridge",
	"Game menyimpan sendiri di E:\\NGPC\\ (file .ngf) saat keluar atau ganti game.",
	"",
	"#Simpanan game",
	"Disimpan di E:\\NGPC\\ (satu per game dan slot).",
	"",
	"#Layar",
	"Gambar Per baris (bawaan): menggambar seperti konsol.",
	"Gambar Penuh: menggambar setiap frame sekaligus, sedikit lebih cepat; beberapa game tampil salah.",
	"Ukuran 176x208 (bawaan): memenuhi layar. 176x167: menjaga proporsi. 160x152: ukuran konsol.",
	"",
	"#Bahasa game",
	"Inggris atau Jepang. Berlaku setelah game di-reset. Terjemahan buatan fan biasanya butuh bahasa Inggris.",
	"",
	"#Skin",
	"Gambar BMP 176x208 di E:\\NGPC\\SKINS\\. Game memakai bagian tengah: 160x152 dari x=8, y=28.",
	"Pilih satu di Layar > Skin.",
	"Skin terlihat utuh pada ukuran 160x152; pada 176x208 tidak terlihat."
};
static const char * const npm_cred[] = {
	"#" NP_NAME " " NP_VERSION,
	"Neo Geo Pocket and Neo Geo Pocket Color emulator for the N-Gage (S60v1).",
	"Modified version of RACE!, ported by",
	"Berzunza_Tempest",
	"",
	"#N-Gage SDK and SDL3",
	"Thanks to the N-Gage SDK, ngage-toolchain and the SDL3 N-Gage port by:",
	"Michael Fitzmayer (mupfdev)",
	"Anonymous Maarten (madebr)",
	"and the N-Gage Discord community.",
	"",
	"Based on RACE! (libretro core)",
	"",
	"#- Credits -",
	"Judge_: MHE, the base of RACE!",
	"Flavor: GP2X port and project lead",
	"Thor: sound, optimizations, GP32 port",
	"Reesy: DrZ80 (ARM Z80 core)",
	"NeoPop_uk: NeoPop",
	"Akop Karapetyan: PSP port",
	"theelf: PSP version",
	"The libretro team: RACE core",
	"",
	"#License",
	"GNU General Public License, version 2."
};

/* ---------------- key names (Controls) ---------------- */
static SDL_Keycode np_keys[7];          /* up, down, left, right, A, B, Option */
static const SDL_Keycode np_keysDef[7] = { SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT, SDLK_4, SDLK_5, SDLK_0 };   /* 1.54: A on 4 and B on 5, side by side as on the console */
static const char *npm_keyName(SDL_Keycode k, char *buf, size_t n)
{
	if (k >= SDLK_0 && k <= SDLK_9) { SDL_snprintf(buf, n, NPT("Tecla %c", "Key %c", "Tecla %c", "Tasto %c", "Touche %c", "Tombol %c"), (char)k); return buf; }
	switch (k)
	{
	case SDLK_UP: return NPT("Cruz arriba", "D-pad up", "Direc. cima", "Croce su", "Croix haut", "D-pad atas");
	case SDLK_DOWN: return NPT("Cruz abajo", "D-pad down", "Direc. baixo", "Croce giù", "Croix bas", "D-pad bawah");
	case SDLK_LEFT: return NPT("Cruz izq.", "D-pad left", "Direc. esq.", "Croce sin.", "Croix gauche", "D-pad kiri");
	case SDLK_RIGHT: return NPT("Cruz der.", "D-pad right", "Direc. dir.", "Croce des.", "Croix droite", "D-pad kanan");
	case SDLK_ASTERISK: return NPT("Tecla *", "Key *", "Tecla *", "Tasto *", "Touche *", "Tombol *");
	case SDLK_HASH: return NPT("Tecla #", "Key #", "Tecla #", "Tasto #", "Touche #", "Tombol #");
	case SDLK_SELECT: case SDLK_RETURN: return NPT("Centro", "Centre", "Centro", "Centro", "Centre", "Tengah");
	case SDLK_CALL: return NPT("Tecla verde", "Green key", "Tecla verde", "Tasto verde", "Touche verte", "Tombol hijau");
	case SDLK_ENDCALL: return NPT("Tecla roja", "Red key", "Tecla vermelha", "Tasto rosso", "Touche rouge", "Tombol merah");
	case SDLK_BACKSPACE: return NPT("Tecla C", "C key", "Tecla C", "Tasto C", "Touche C", "Tombol C");
	case 0: return NPT("Ninguna", "None", "Nenhuma", "Nessuna", "Aucune", "Tidak ada");
	default: SDL_snprintf(buf, n, "%d", (int)k); return buf;
	}
}
static NP_NOINL void npm_saveKeys(void)
{
	char p[64], t[96];
	FILE *f;
	SDL_snprintf(p, sizeof(p), "%sTECLAS.TXT", NP_DIR);
	SDL_snprintf(t, sizeof(t), "%d,%d,%d,%d,%d,%d,%d", (int)np_keys[0], (int)np_keys[1], (int)np_keys[2],
		(int)np_keys[3], (int)np_keys[4], (int)np_keys[5], (int)np_keys[6]);
	f = fopen(p, "wb");
	if (f) { fputs(t, f); fclose(f); }
}
static NP_NOINL void npm_loadKeys(void)
{
	char p[64];
	FILE *f;
	int v[7], i;
	memcpy(np_keys, np_keysDef, sizeof(np_keys));
	SDL_snprintf(p, sizeof(p), "%sTECLAS.TXT", NP_DIR);
	f = fopen(p, "rb");
	if (!f) return;
	if (fscanf(f, "%d,%d,%d,%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) == 7)
		for (i = 0; i < 7; i++) np_keys[i] = (SDL_Keycode)v[i];
	fclose(f);
}

static NP_NOINL void npm_controls(void)
{
	unsigned short *base = MG_ScreenBase();
	static const char *const es[7] = { "Arriba", "Abajo", "Izquierda", "Derecha", "A", "B", "Option" };
	static const char *const en[7] = { "Up", "Down", "Left", "Right", "A", "B", "Option" };
	static const char *const pt[7] = { "Cima", "Baixo", "Esquerda", "Direita", "A", "B", "Option" };
	static const char *const it[7] = { "Su", "Giù", "Sinistra", "Destra", "A", "B", "Option" };
	static const char *const fr[7] = { "Haut", "Bas", "Gauche", "Droite", "A", "B", "Option" };
	static const char *const id[7] = { "Atas", "Bawah", "Kiri", "Kanan", "A", "B", "Option" };
	int sel = 0, waiting = 0, i;
	if (!base) return;
	for (;;)
	{
		int k;
		char nb[24];
		npm_frame(base, NPT("Controles", "Controls", "Controles", "Comandi", "Commandes", "Kontrol"),
			waiting ? NPT("Pulsa la tecla nueva", "Press the new key", "Aperte a nova tecla", "Premi il nuovo tasto", "Appuyez sur une touche", "Tekan tombol baru") : NPT("5 cambiar · Lateral: volver", "5 change · Side: back", "5 mudar · Lateral: voltar", "5 cambia · Lato: indietro", "5 changer · Côté : retour", "5 ubah · Samping: kembali"),
			NULL, waiting ? NPM_NOTE : NPM_HINT);
		for (i = 0; i < 7; i++)
			npm_row(base, i, sel == i, NP_T6(es[i], en[i], pt[i], it[i], fr[i], id[i]), (waiting && sel == i) ? "..." : npm_keyName(np_keys[i], nb, sizeof(nb)), NPM_VALUE);
		npm_row(base, 7, sel == 7, NPT("Restablecer", "Defaults", "Restaurar", "Ripristina", "Par défaut", "Bawaan"), NULL, 0);
		npm_row(base, 8, sel == 8, NPT("Volver", "Back", "Voltar", "Indietro", "Retour", "Kembali"), NULL, 0);
		MG_ScreenUpdate();
		npm_redraw = 0;
		do k = npm_key(1000); while (k == NPM_K_NONE && !npm_redraw);
		if (k == NPM_K_QUIT) return;
		if (waiting)
		{
			if (k == NPM_K_BACK) { waiting = 0; continue; }
			if (k == NPM_K_NONE) continue;
			np_keys[sel] = npm_lastKey;
			for (i = 0; i < 7; i++)   /* one key does one thing: take it off the other button */
				if (i != sel && np_keys[i] == npm_lastKey) np_keys[i] = 0;
			npm_saveKeys();
			NPL("CONTROLES: %s = %d", en[sel], (int)npm_lastKey);
			waiting = 0;
			continue;
		}
		if (k == NPM_K_UP) sel = sel > 0 ? sel - 1 : 8;
		else if (k == NPM_K_DOWN) sel = sel < 8 ? sel + 1 : 0;
		else if (k == NPM_K_BACK) return;
		else if (k == NPM_K_OK)
		{
			if (sel < 7) waiting = 1;
			else if (sel == 7) { memcpy(np_keys, np_keysDef, sizeof(np_keys)); npm_saveKeys(); NPL("CONTROLES: de fabrica"); }
			else return;
		}
	}
}

/* ---------------- display options ---------------- */
/* NP31: skins found in E:\NGPC\SKINS\ */
#define NPM_MAXSKINS 40
#define NPM_SKINLEN 64
int MG_ListExt(const char *dir, const char *ext, char *names, int max, int len);
static NP_NOINL void npm_display(void)
{
	unsigned short *base = MG_ScreenBase();
	int sel = 0, nsk, cur = 0, i;
	char (*sk)[NPM_SKINLEN];
	if (!base) return;
	sk = (char (*)[NPM_SKINLEN])SDL_malloc(NPM_MAXSKINS * NPM_SKINLEN);
	nsk = sk ? MG_ListExt(NP_DIR "SKINS\\", ".bmp", &sk[0][0], NPM_MAXSKINS, NPM_SKINLEN) : 0;
	for (i = 0; i < nsk; i++) if (!SDL_strcasecmp(sk[i], np_skinName)) cur = i + 1;
	NPL("SKIN: %d en %sSKINS\\", nsk, NP_DIR);
	for (;;)
	{
		int k;
		char b[16], sn[40];
		/* 1.56: the whole screen leaves no border for the skin */
		const int hid = sel == 3 && np_size == 2;
		npm_frame(base, NPT("Pantalla", "Display", "Tela", "Schermo", "Écran", "Layar"), hid ? NPT("Se ve en tamaño 160x152", "Shown at size 160x152", "Aparece em 160x152", "Si vede a 160x152", "Visible en 160x152", "Tampil di 160x152") : NPT("5 cambiar · Lateral: volver", "5 change · Side: back", "5 mudar · Lateral: voltar", "5 cambia · Lato: indietro", "5 changer · Côté : retour", "5 ubah · Samping: kembali"), NULL, hid ? NPM_NOTE : NPM_HINT);
		npm_row(base, 0, sel == 0, NPT("Imagen", "Picture", "Imagem", "Immagine", "Image", "Gambar"), np_frameMode ? NPT("Completa", "Whole", "Completa", "Completa", "Complète", "Penuh") : NPT("Por líneas", "By lines", "Por linhas", "Per righe", "Par lignes", "Per baris"), NPM_VALUE);
		npm_row(base, 1, sel == 1, NPT("Contador FPS", "FPS counter", "Contador FPS", "Contatore FPS", "Compteur FPS", "Penghitung FPS"), np_fpsShow ? NPT("Sí", "Yes", "Sim", "Sì", "Oui", "Ya") : NP_T6("No", "No", "Não", "No", "Non", "Tidak"), NPM_VALUE);
		SDL_snprintf(b, sizeof(b), "%d", np_bright + 1);
		npm_row(base, 2, sel == 2, NPT("Brillo", "Brightness", "Brilho", "Luminosità", "Luminosité", "Kecerahan"), b, NPM_VALUE);
		if (cur)
		{
			char *dot;
			SDL_strlcpy(sn, sk[cur - 1], sizeof(sn));
			dot = SDL_strrchr(sn, '.');
			if (dot) *dot = 0;
		}
		else SDL_strlcpy(sn, nsk ? NPT("Ninguna", "None", "Nenhuma", "Nessuna", "Aucune", "Tidak ada") : NPT("Ninguna (no hay)", "None (no files)", "Nenhuma (não há)", "Nessuna (assenti)", "Aucune (absente)", "Tidak ada"), sizeof(sn));
		npm_row(base, 3, sel == 3, "Skin", sn, NPM_VALUE);
		npm_row(base, 4, sel == 4, NPT("Tamaño", "Size", "Tamanho", "Dimensione", "Taille", "Ukuran"), np_size == 0 ? "160x152" : np_size == 1 ? "176x167" : "176x208", NPM_VALUE);
		npm_row(base, 5, sel == 5, NPT("Volver", "Back", "Voltar", "Indietro", "Retour", "Kembali"), NULL, 0);
		MG_ScreenUpdate();
		npm_redraw = 0;
		do k = npm_key(1000); while (k == NPM_K_NONE && !npm_redraw);
		if (k == NPM_K_QUIT || k == NPM_K_BACK) break;
		if (k == NPM_K_UP) sel = sel > 0 ? sel - 1 : 5;
		else if (k == NPM_K_DOWN) sel = sel < 5 ? sel + 1 : 0;
		else if (k == NPM_K_OK || k == NPM_K_LEFT || k == NPM_K_RIGHT)
		{
			int d = k == NPM_K_LEFT ? -1 : 1;
			if (sel == 0) { np_frameMode = !np_frameMode; NP_SaveSetting("IMAGEN.TXT", np_frameMode); NPL("IMAGEN: modo %s", np_frameMode ? "completa" : "linea por linea"); }
			else if (sel == 1) { np_fpsShow = !np_fpsShow; NP_SaveSetting("FPS.TXT", np_fpsShow); }
			else if (sel == 4) { np_size = (np_size + d + 3) % 3; NP_SaveSetting("TAMANO.TXT", np_size); NPL("TAMANO: %s", np_sizeName[np_size]); }
			else if (sel == 2)
			{
				np_bright = (np_bright + d + 5) % 5;
				NP_SaveSetting("BRILLO.TXT", np_bright);
				NP_BuildPalette();
			}
			else if (sel == 3)
			{
				int tries = nsk + 1;
				/* next / previous file; one that cannot be read is skipped */
				while (tries-- > 0)
				{
					cur = (cur + d + nsk + 1) % (nsk + 1);
					if (NP_LoadSkin(cur ? sk[cur - 1] : "")) break;
				}
				NP_SaveSkinChoice();
			}
			else if (k == NPM_K_OK) break;
		}
	}
	if (sk) SDL_free(sk);
}

/* ---------------- game list ---------------- */
#define NPM_MAXROMS 200
#define NPM_NAMELEN 128
static char (*npm_roms)[NPM_NAMELEN] = 0;   /* NP19: heap, NPM_MAXROMS names */
static int npm_nroms = 0;
int MG_ListRoms(const char *dir, char *names, int max, int len);
static NP_NOINL void npm_listRoms(void)
{
	if (!npm_roms) npm_roms = (char (*)[NPM_NAMELEN])SDL_malloc(NPM_MAXROMS * NPM_NAMELEN);
	npm_nroms = npm_roms ? MG_ListRoms(NP_DIR, &npm_roms[0][0], NPM_MAXROMS, NPM_NAMELEN) : 0;
	NPL("JUEGOS: %d en " NP_DIR, npm_nroms);
}
/* the file name without its extension, for the list */
static void npm_shortName(const char *file, char *out, size_t n)
{
	char *dot;
	SDL_strlcpy(out, file, n);
	dot = SDL_strrchr(out, '.');
	if (dot) *dot = 0;
}
/* returns the chosen index, -1 if the side key was pressed */
static NP_NOINL int npm_selectGame(int cur, int atStart)
{
	unsigned short *base = MG_ScreenBase();
	int sel = cur >= 0 && cur < npm_nroms ? cur : 0, top = 0, i;
	if (!base || npm_nroms <= 0) return -1;
	for (;;)
	{
		int k;
		char right[16];
		if (sel < top) top = sel;
		if (sel >= top + NPM_ROWS) top = sel - NPM_ROWS + 1;
		SDL_snprintf(right, sizeof(right), "%d/%d", sel + 1, npm_nroms);
		npm_frame(base, NPT("Elegir juego", "Choose game", "Escolher jogo", "Scegli gioco", "Choisir un jeu", "Pilih game"),
			atStart ? NPT("5 jugar · Lateral: salir", "5 play · Side: exit", "5 jogar · Lateral: sair", "5 gioca · Lato: esci", "5 jouer · Côté : quitter", "5 main · Sisi: keluar") : NPT("5 jugar · Lateral: volver", "5 play · Side: back", "5 jogar · Lateral: voltar", "5 gioca · Lato: indietro", "5 jouer · Côté : retour", "5 main · Sisi: kembali"),
			right, NPM_HINT);
		for (i = 0; i < NPM_ROWS && top + i < npm_nroms; i++)
		{
			char nm[NPM_NAMELEN], fit[NPM_NAMELEN];
			int y = NPM_TOP + i * NPM_ROWH;
			npm_shortName(npm_roms[top + i], nm, sizeof(nm));
			npm_fit(nm, &npf_body, 160, fit, sizeof(fit));
			if (top + i == sel) npm_rect(base, 2, y, 172, y + NPM_ROWH, NPM_SEL);
			npm_draw(base, 6, y - 1, fit, &npf_body, top + i == sel ? 0x0FFF : NPM_TEXT, 164);
		}
		npm_scrollbar(base, top, NPM_ROWS, npm_nroms);
		MG_ScreenUpdate();
		npm_redraw = 0;
		do k = npm_key(1000); while (k == NPM_K_NONE && !npm_redraw);
		if (k == NPM_K_QUIT || k == NPM_K_BACK) return -1;
		if (k == NPM_K_UP) sel = sel > 0 ? sel - 1 : npm_nroms - 1;
		else if (k == NPM_K_DOWN) sel = sel < npm_nroms - 1 ? sel + 1 : 0;
		else if (k == NPM_K_LEFT) sel = sel >= NPM_ROWS ? sel - NPM_ROWS : 0;
		else if (k == NPM_K_RIGHT) sel = sel + NPM_ROWS < npm_nroms ? sel + NPM_ROWS : npm_nroms - 1;
		else if (k == NPM_K_OK) return sel;
	}
}

/* ---------------- save states ----------------
 * E:\NGPC\<game>.st1 ... .st5: "NPST", format 1, size, then RACE's state */
static int np_slot = 1;
static NP_NOINL void npm_statePath(int slot, char *out, size_t n)
{
	const char *file = SDL_strrchr(np_rom, '\\');
	char nm[NPM_NAMELEN];
	npm_shortName(file ? file + 1 : np_rom, nm, sizeof(nm));
	SDL_snprintf(out, n, "%s%s.st%d", NP_DIR, nm, slot);
}
static NP_NOINL int npm_slotUsed(int slot)
{
	char p[260];
	FILE *f;
	npm_statePath(slot, p, sizeof(p));
	f = fopen(p, "rb");
	if (!f) return 0;
	fclose(f);
	return 1;
}
static NP_NOINL int npm_saveState(int slot)
{
	char p[260];
	int size = state_get_size(), ok = 0;
	unsigned char *buf = (unsigned char *)SDL_malloc((size_t)size + 12);
	FILE *f;
	if (!buf) return 0;
	memcpy(buf, "NPST", 4);
	buf[4] = 1; buf[5] = 0; buf[6] = 0; buf[7] = 0;
	buf[8] = size & 255; buf[9] = (size >> 8) & 255; buf[10] = (size >> 16) & 255; buf[11] = (size >> 24) & 255;
	state_store_mem(buf + 12);
	npm_statePath(slot, p, sizeof(p));
	f = fopen(p, "wb");
	if (f)
	{
		ok = fwrite(buf, 1, (size_t)size + 12, f) == (size_t)size + 12;
		if (fclose(f) != 0) ok = 0;
	}
	SDL_free(buf);
	NPL("PARTIDA: guardar ranura %d %s (%s)", slot, ok ? "ok" : "FALLO", p);
	return ok;
}
static NP_NOINL int npm_loadState(int slot)
{
	char p[260];
	int size = state_get_size(), ok = 0;
	unsigned char *buf = (unsigned char *)SDL_malloc((size_t)size + 12);
	FILE *f;
	NPL("PARTIDA: cargar ranura %d, %d bytes, memoria %s", slot, size, buf ? "si" : "no");
	if (!buf) return 0;
	npm_statePath(slot, p, sizeof(p));
	f = fopen(p, "rb");
	if (f)
	{
		size_t got = fread(buf, 1, (size_t)size + 12, f);
		fclose(f);
		NPL("PARTIDA: leidos %u bytes, cabecera %c%c%c%c v%d tam %d", (unsigned)got, buf[0], buf[1], buf[2], buf[3], buf[4],
			buf[8] | (buf[9] << 8) | (buf[10] << 16) | (buf[11] << 24));
		if (got == (size_t)size + 12 && !memcmp(buf, "NPST", 4) && buf[4] == 1
			&& (buf[8] | (buf[9] << 8) | (buf[10] << 16) | (buf[11] << 24)) == size)
		{
			np_step = "partida: restaurar";
			NPL("PARTIDA: restaurando");
			ok = state_restore_mem(buf + 12);
			NPL("PARTIDA: restaurado (%d)", ok);
		}
	}
	else NPL("PARTIDA: no se pudo abrir el archivo");
	SDL_free(buf);
	NPL("PARTIDA: cargar ranura %d %s", slot, ok ? "ok" : "FALLO");
	return ok;
}

/* ---------------- main menu ---------------- */
#define NPM_M_CONT   0
#define NPM_M_SAVE   1
#define NPM_M_LOAD   2
#define NPM_M_GAME   3
#define NPM_M_DISP   4
#define NPM_M_VOL    5
#define NPM_M_CTRL   6
#define NPM_M_LANG   7
#define NPM_M_GLANG  8
#define NPM_M_HELP   9
#define NPM_M_CRED   10
#define NPM_M_RESET  11
#define NPM_M_EXIT   12
#define NPM_M_N      13
static int NP_LoadGame(const char *path);   /* np_main.c */
static int npm_sel = 0;
/* 1 = the game must be loaded again from np_rom (game changed) */
static NP_NOINL int npm_changeGame(void)
{
	int cur = 0, i, pick;
	const char *file = SDL_strrchr(np_rom, '\\');
	file = file ? file + 1 : np_rom;
	npm_listRoms();
	for (i = 0; i < npm_nroms; i++) if (!SDL_strcasecmp(npm_roms[i], file)) cur = i;
	pick = npm_selectGame(cur, 0);
	if (pick < 0 || !SDL_strcasecmp(npm_roms[pick], file)) return 0;
	SDL_snprintf(np_rom, sizeof(np_rom), "%s%s", NP_DIR, npm_roms[pick]);
	return 1;
}

/* returns when the game goes on (or np_quit is set) */
static NP_NOINL void NP_Menu(void)
{
	unsigned short *base = MG_ScreenBase();
	const char *note = 0;
	unsigned noteUntil = 0;
	int used = -1;
	int lazy = np_lazy;
	if (!base) return;
	np_lazy = 0;   /* NP17: every line reaches the log file while the menu is open */
	np_logSync = 1;   /* NP21: and stays there even if the program is killed */
	NPL("MENU: abierto");
#if NP_DIAG
	NP_SpeedNote("en el menu");   /* NP40 */
#endif
	/* NP23: the sound device is no longer paused here (the crashes in the
	 * menu started with this pause); the game simply stops sending sound,
	 * and SDL plays silence until the game goes on */
	np_pad = 0; ngpInputState = 0;
	while (!np_quit)
	{
		int k, i;
		char sv[40], vb[16];
		if (used < 0) used = npm_slotUsed(np_slot);
		if (note && (int)(NP_Ms() - noteUntil) > 0) note = 0;
		np_step = "menu: dibujar";
		npm_frame(base, NPT("Opciones", "Options", "Opções", "Opzioni", "Options", "Opsi"), note ? note : NPT("5 elegir · Lateral: cerrar", "5 select · Side: close", "5 escolher · Lateral: fechar", "5 scegli · Lato: chiudi", "5 choisir · Côté : fermer", "5 pilih · Samping: tutup"), NULL, note ? NPM_NOTE : NPM_HINT);
		SDL_snprintf(sv, sizeof(sv), "%d (%s)", np_slot, used ? NPT("usada", "used", "usado", "usato", "utilisé", "terisi") : NPT("vacía", "empty", "vazio", "vuoto", "vide", "kosong"));
		SDL_snprintf(vb, sizeof(vb), "%d", np_userVol);
		for (i = 0; i < NPM_M_N; i++)
		{
			const char *l = "", *v = NULL;
			switch (i)
			{
			case NPM_M_CONT: l = NPT("Continuar", "Continue", "Continuar", "Continua", "Continuer", "Lanjutkan"); break;
			case NPM_M_SAVE: l = NPT("Guardar partida", "Save state", "Salvar jogo", "Salva partita", "Sauvegarder", "Simpan game"); v = sv; break;
			case NPM_M_LOAD: l = NPT("Cargar partida", "Load state", "Carregar jogo", "Carica partita", "Charger", "Muat game"); v = sv; break;
			case NPM_M_GAME: l = NPT("Cambiar juego", "Change game", "Trocar jogo", "Cambia gioco", "Changer de jeu", "Ganti game"); v = ">"; break;
			case NPM_M_DISP: l = NPT("Pantalla", "Display", "Tela", "Schermo", "Écran", "Layar"); v = ">"; break;
			case NPM_M_VOL: l = NPT("Volumen", "Volume", "Volume", "Volume", "Volume", "Volume"); v = vb; break;
			case NPM_M_CTRL: l = NPT("Controles", "Controls", "Controles", "Comandi", "Commandes", "Kontrol"); v = ">"; break;
			case NPM_M_LANG: l = NPT("Idioma", "Language", "Idioma", "Lingua", "Langue", "Bahasa"); v = np_langName[np_lang]; break;
			case NPM_M_GLANG: l = NPT("Idioma del juego", "Game language", "Idioma do jogo", "Lingua del gioco", "Langue du jeu", "Bahasa game"); v = setting_ngp_language ? NPT("Japonés", "Japanese", "Japonês", "Giapponese", "Japonais", "Jepang") : NPT("Inglés", "English", "Inglês", "Inglese", "Anglais", "Inggris"); break;
			case NPM_M_HELP: l = NPT("Ayuda", "Help", "Ajuda", "Aiuto", "Aide", "Bantuan"); v = ">"; break;
			case NPM_M_CRED: l = NPT("Créditos", "Credits", "Créditos", "Crediti", "Crédits", "Kredit"); v = ">"; break;
			case NPM_M_RESET: l = NPT("Reiniciar", "Reset", "Reiniciar", "Riavvia", "Redémarrer", "Mulai ulang"); break;
			case NPM_M_EXIT: l = NPT("Salir", "Exit", "Sair", "Esci", "Quitter", "Keluar"); break;
			}
			npm_row(base, i, i == npm_sel, l, v, NPM_VALUE);
		}
		np_step = "menu: mostrar";
		MG_ScreenUpdate();
		npm_redraw = 0;
		np_step = "menu: esperar tecla";
		do k = npm_key(note ? 300 : 1000); while (k == NPM_K_NONE && !npm_redraw && !note);
		if (k != NPM_K_NONE) NPD("MENU: tecla %d en fila %d", k, npm_sel);
		np_step = "menu: tecla";
		if (k == NPM_K_QUIT) break;
		if (k == NPM_K_BACK) break;
		if (k == NPM_K_UP) { npm_sel = npm_sel > 0 ? npm_sel - 1 : NPM_M_N - 1; continue; }
		if (k == NPM_K_DOWN) { npm_sel = npm_sel < NPM_M_N - 1 ? npm_sel + 1 : 0; continue; }
		if (k == NPM_K_LEFT || k == NPM_K_RIGHT)
		{
			int d = k == NPM_K_LEFT ? -1 : 1;
			if (npm_sel == NPM_M_SAVE || npm_sel == NPM_M_LOAD) { np_slot = (np_slot - 1 + d + 5) % 5 + 1; used = -1; }
			else if (npm_sel == NPM_M_VOL)
			{
				np_userVol += d;
				if (np_userVol < 0) np_userVol = 0;
				if (np_userVol > 10) np_userVol = 10;
				NP_SaveSetting("VOLUMEN.TXT", np_userVol);
			}
			else if (npm_sel == NPM_M_LANG) { np_lang = (np_lang + d + NP_NLANG) % NP_NLANG; NP_SaveSetting("MENU_IDIOMA.TXT", np_lang); }
			else if (npm_sel == NPM_M_GLANG) { setting_ngp_language = !setting_ngp_language; NP_SaveSetting("IDIOMA.TXT", setting_ngp_language); note = NPT("Se aplica al reiniciar", "Applied on reset", "Aplica-se ao reiniciar", "Vale al riavvio", "Appliqué au redémarrage", "Berlaku setelah reset"); noteUntil = NP_Ms() + 2500; }
			continue;
		}
		if (k != NPM_K_OK) continue;
		NPD("MENU: opcion %d", npm_sel);
		np_step = "menu: opcion";
		switch (npm_sel)
		{
		case NPM_M_CONT: goto close;
		case NPM_M_SAVE:
			if (used && !npm_confirm(NPT("¿Sobrescribir partida?", "Overwrite state?", "Sobrescrever?", "Sovrascrivere?", "Écraser ?", "Timpa simpanan?"),
				NPT("Esta ranura ya tiene", "This slot already has", "Este espaço já tem", "Questo slot ha già", "Cet emplacement a déjà", "Slot ini sudah berisi"), NPT("una partida guardada.", "a saved state.", "um jogo salvo.", "una partita salvata.", "une partie sauvegardée.", "simpanan game."))) break;
			{
				static char msg[48];
				int ok = npm_saveState(np_slot);
				SDL_snprintf(msg, sizeof(msg), ok ? NPT("Guardado en la ranura %d", "Saved in slot %d", "Salvo no espaço %d", "Salvato nello slot %d", "Sauvegardé (empl. %d)", "Disimpan di slot %d") : NPT("No se pudo guardar", "Could not save", "Erro ao salvar", "Salvataggio fallito", "Échec de sauvegarde", "Gagal menyimpan"), np_slot);
				note = msg; noteUntil = NP_Ms() + 2500; used = -1;
			}
			break;
		case NPM_M_LOAD:
			if (!used)
			{
				static char msg[48];
				SDL_snprintf(msg, sizeof(msg), NPT("La ranura %d está vacía", "Slot %d is empty", "O espaço %d está vazio", "Lo slot %d è vuoto", "Emplacement %d vide", "Slot %d kosong"), np_slot);
				note = msg; noteUntil = NP_Ms() + 2500;
				break;
			}
			if (!npm_confirm(NPT("¿Cargar partida?", "Load state?", "Carregar jogo?", "Caricare partita?", "Charger la partie ?", "Muat simpanan?"), NPT("Se perderá el avance", "Unsaved progress", "O progresso não salvo", "I progressi non salvati", "Progrès non sauvegardé", "Progres yang belum"), NPT("que no hayas guardado.", "will be lost.", "será perdido.", "andranno persi.", "sera perdu.", "disimpan akan hilang."))) break;
			if (npm_loadState(np_slot)) goto close;
			note = NPT("No se pudo cargar", "Could not load", "Erro ao carregar", "Caricamento fallito", "Échec du chargement", "Gagal memuat"); noteUntil = NP_Ms() + 2500;
			break;
		case NPM_M_GAME:
			if (npm_changeGame())
			{
				npm_loading();
				flashShutdown();
				if (!NP_LoadGame(np_rom)) { np_quit = 1; break; }
				used = -1;
				goto close;
			}
			break;
		case NPM_M_DISP: npm_display(); break;
		case NPM_M_CTRL: npm_controls(); break;
		case NPM_M_LANG: np_lang = (np_lang + 1) % NP_NLANG; NP_SaveSetting("MENU_IDIOMA.TXT", np_lang); break;
		case NPM_M_GLANG:
			setting_ngp_language = !setting_ngp_language; NP_SaveSetting("IDIOMA.TXT", setting_ngp_language);
			note = NPT("Se aplica al reiniciar", "Applied on reset", "Aplica-se ao reiniciar", "Vale al riavvio", "Appliqué au redémarrage", "Berlaku setelah reset"); noteUntil = NP_Ms() + 2500;
			break;
		case NPM_M_HELP:
			{
				static const char * const *const help[NP_NLANG] = { npm_help_es, npm_help_en, npm_help_pt, npm_help_it, npm_help_fr, npm_help_id };
				static const int helpN[NP_NLANG] = { NPM_N(npm_help_es), NPM_N(npm_help_en), NPM_N(npm_help_pt), NPM_N(npm_help_it), NPM_N(npm_help_fr), NPM_N(npm_help_id) };
				npm_textview(NPT("Ayuda", "Help", "Ajuda", "Aiuto", "Aide", "Bantuan"), help[np_lang], helpN[np_lang]);
			}
			break;
		case NPM_M_CRED: npm_textview(NPT("Créditos", "Credits", "Créditos", "Crediti", "Crédits", "Kredit"), npm_cred, (int)(sizeof(npm_cred) / sizeof(npm_cred[0]))); break;
		case NPM_M_RESET:
			if (!npm_confirm(NPT("¿Reiniciar el juego?", "Reset the game?", "Reiniciar o jogo?", "Riavviare il gioco?", "Redémarrer le jeu ?", "Mulai ulang game?"), NPT("Se perderá el avance", "Unsaved progress", "O progresso não salvo", "I progressi non salvati", "Progrès non sauvegardé", "Progres yang belum"), NPT("que no hayas guardado.", "will be lost.", "será perdido.", "andranno persi.", "sera perdu.", "disimpan akan hilang."))) break;
			flashShutdown();
			system_sound_chipreset(NP_RATE);
			mainemuinit();
			NP_BuildPalette();   /* NP49: the start-up makes RACE's own colour table (another format): the colours were wrong after a reset */
			NPL("MENU: juego reiniciado (idioma %s)", setting_ngp_language ? "japones" : "ingles");
			goto close;
		case NPM_M_EXIT:
			if (!npm_confirm(NPT("¿Salir del emulador?", "Exit the emulator?", "Sair do emulador?", "Uscire?", "Quitter ?", "Keluar?"), NPT("El avance del cartucho", "Cartridge progress", "O progresso do cartucho", "I progressi della cartuccia", "La progression du jeu", "Progres cartridge"), NPT("se guarda al salir.", "is saved on exit.", "é salvo ao sair.", "si salvano all'uscita.", "est sauvegardée.", "disimpan saat keluar."))) break;
			np_quit = 1;
			break;
		}
	}
close:
	np_step = "menu: cerrar";
	NPL("MENU: cerrando (salir=%d)", np_quit);
	NP_Border(base, 0, 0, 176, 208);   /* NP31: black bands or the skin */
	MG_ScreenUpdate();
	np_fpsDirty = 1;
	np_pad = 0; ngpInputState = 0;
	np_step = "menu: sonido";
	NPL("MENU: cerrado");
	np_logSync = 0;
	np_lazy = lazy;
}

/* ---------------- start and exit screens ---------------- */
/* 1.55: the purple band with thin lines, rows 46 to 115 */
static NP_NOINL void npm_band(unsigned short *base, int y0)
{
	int x;
	npm_rect(base, 0, 0, 176, 208, 0x0000);
	for (x = 0; x < 70; x++)
	{
		unsigned b = 2 + (unsigned)(x < 35 ? x : 69 - x) / 6;   /* soft gradient towards the middle */
		npm_rect(base, 0, y0 + x, 176, y0 + x + 1, (unsigned short)(((b * 3 / 4) << 8) | ((b / 4) << 4) | (b + 1)));
	}
	npm_rect(base, 0, y0, 176, y0 + 2, NPM_LINE);
	npm_rect(base, 0, y0 + 68, 176, y0 + 70, NPM_LINE);
	for (x = 0; x < 176; x += 4) npm_rect(base, x, y0 + 58, x + 2, y0 + 59, 0x063A);   /* a dotted line */
}
/* 1.55: after choosing a game, always the same */
static NP_NOINL void npm_loading(void)
{
	unsigned short *base = MG_ScreenBase();
	int x;
	if (!base) return;
	npm_band(base, 69);
	for (x = 0; x < 176; x += 4) npm_rect(base, x, 80, x + 2, 81, 0x063A);
	npm_draw_c(base, 95, NPT("Cargando...", "Loading...", "Carregando...", "Caricamento...", "Chargement...", "Memuat..."), &npf_title, 0x0FFF);
	MG_ScreenUpdate();
}
static NP_NOINL void npm_splash(void)
{
	unsigned short *base = MG_ScreenBase();
	if (!base) return;
	npm_band(base, 46);
	{
		/* 1.54: a purple band with thin lines behind the name, as in PicoGage
		 * (own lettering, no maker's logo) */
		const MgFont *f = &npf_big;
		int w1 = npm_textw(f, "POCKET"), w2 = npm_textw(f, "GAGE"), y = 60, x;
		if (w1 + w2 > 170) { f = &npf_title; w1 = npm_textw(f, "POCKET"); w2 = npm_textw(f, "GAGE"); y = 66; }
		x = (176 - w1 - w2) / 2;
		npm_draw(base, x, y, "POCKET", f, 0x0FFF, 0);
		npm_draw(base, x + w1, y, "GAGE", f, NPM_VALUE, 0);
		npm_draw_c(base, 86, "Neo Geo Pocket / Color", &npf_body, 0x0DBF);
	}
	npm_draw_c(base, 124, NP_T6("Versión " NP_VERSION, "Version " NP_VERSION, "Versão " NP_VERSION, "Versione " NP_VERSION, "Version " NP_VERSION, "Versi " NP_VERSION), &npf_body, 0x0CCC);
	npm_draw_c(base, 174, NPT("Emulador para N-Gage", "Emulator for N-Gage", "Emulador para N-Gage", "Emulatore per N-Gage", "Émulateur pour N-Gage", "Emulator untuk N-Gage"), &npf_body, 0x0777);
	npm_draw_c(base, 188, NPT("basado en RACE!", "based on RACE!", "baseado no RACE!", "basato su RACE!", "basé sur RACE!", "berbasis RACE!"), &npf_body, 0x0777);
	MG_ScreenUpdate();
}
/* 1.55: the start screen, each time the emulator is opened. It was drawn only
 * once while starting, and the phone's own window or the list of games covered
 * it at once. Now it stays 2.5 s; a key passes it. If something is drawn over
 * it (the lines are looked at), it is drawn again. */
static NP_NOINL void npm_intro(void)
{
	unsigned t0;
	int again = 0;
	npm_splash();
	t0 = NP_Ms();
	npm_redraw = 0;
	while (!np_quit && NP_Ms() - t0 < 2500)
	{
		unsigned short *base = MG_ScreenBase();
		int k = npm_key(100), i, lost = npm_redraw;
		npm_redraw = 0;
		if (k != NPM_K_NONE && NP_Ms() - t0 >= 600) break;   /* not the key that opened the program */
		if (base) for (i = 8; i < 176; i += 32) if (base[46 * 176 + i] != NPM_LINE || base[115 * 176 + i] != NPM_LINE) lost = 1;
		if (lost) { npm_splash(); again++; }
	}
	NPL("INTRO: %u ms, dibujada de nuevo %d veces", NP_Ms() - t0, again);
}
static NP_NOINL void npm_exitScreen(void)
{
	np_exitAt = SDL_GetTicks();
	unsigned short *base = MG_ScreenBase();
	if (!base) return;
	npm_rect(base, 0, 0, 176, 208, NPM_BG);
	npm_draw_c(base, 90, NPT("Saliendo...", "Exiting...", "Saindo...", "Uscita...", "Fermeture...", "Keluar..."), &npf_title, 0x0FFF);
	npm_draw_c(base, 160, NP_NAME " " NP_VERSION, &npf_body, 0x0AAA);
	npm_draw_c(base, 194, "N-Gage port: Berzunza_Tempest", &npf_small, 0x0556);   /* v1.53: small and dim */
	MG_ScreenUpdate();
}
