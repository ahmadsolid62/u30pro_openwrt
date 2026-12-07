/* Six native 240x240 circular-screen mini-games for U30 Pro (216 px round viewport):
 * 2048, Full-Screen Neon Snake, Crescent-HUD Tetris, Dome Breakout, Minesweeper, and Flappy Bird.
 * Zero heap allocation, 60 fps SDF XRGB8888 rendering directly on Cv, unified Pause/Game-Over modals. */
#ifndef U30PRO_UI_GAMES_H
#define U30PRO_UI_GAMES_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum { GM_DOWN = 0, GM_MOVE = 1, GM_UP = 2 };

enum {
	GAME_NONE = 0,
	GAME_2048,
	GAME_SNAKE,
	GAME_TETRIS,
	GAME_BREAKOUT,
	GAME_MINES,
	GAME_FLAPPY,
	NGAMES_MAX
};
#define NGAMES (NGAMES_MAX - 1)

#ifdef UI_HOST
#define GAME_SCORE_DIR UI_RUN
#define GAME_SCORE_PATH UI_RUN "/game-scores.kv"
#define GAME_SCORE_TMP UI_RUN "/game-scores.kv.new"
#else
#define GAME_SCORE_DIR "/etc/u30pro"
#define GAME_SCORE_PATH "/etc/u30pro/game-scores.kv"
#define GAME_SCORE_TMP "/etc/u30pro/game-scores.kv.new"
#endif

static int game_active = GAME_NONE;
static int game_best[NGAMES_MAX];
static int game_scores_loaded;
static long game_last_ms;

static const char *const game_names[NGAMES_MAX] = {
	"", "2048", "贪吃蛇", "俄罗斯方块", "打砖块", "扫雷", "像素鸟"
};
static const char *const game_keys[NGAMES_MAX] = {
	"", "2048", "snake", "tetris", "breakout", "mines", "flappy"
};
static const uint32_t game_accent[NGAMES_MAX] = {
	0, 0xFBBF24, 0x38D0FF, 0xA78BFA, 0xFF7AC8, 0xF87171, 0x4ADE80
};

/* ------------------------------------------------------------------ helpers */
static uint32_t gm_rng(uint32_t *s)
{
	uint32_t x = *s ? *s : 0xA531C72Du;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*s = x;
	return x;
}

static int gm_in(int x, int y, int rx, int ry, int rw, int rh)
{
	return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void gm_grad_bg(Cv *c, uint32_t top, uint32_t bot)
{
	for (int y = 0; y < SCREEN; y++) {
		uint32_t col = gx_mix(top, bot, (unsigned)(y * 255 / (SCREEN - 1)));
		uint32_t *row = &c->p[y * SCREEN];
		for (int x = 0; x < SCREEN; x++) row[x] = col;
	}
	if (c->g) memset(c->g, 0, sizeof *c->g * SCREEN * SCREEN);
}

static void gm_btn(Cv *c, float x, float y, float w, float h, uint32_t bg, int ba, uint32_t rim, int ra,
                   const UiFont *f, const char *label, uint32_t tc)
{
	float r = h * .5f;
	gx_rrect(c, x, y, w, h, r, bg, ba);
	if (ra > 0) gx_rrect_line(c, x, y, w, h, r, 1.f, rim, ra);
	TXTM(c, f, (int)(x + w * .5f), (int)(y + h * .5f), label, tc);
}

/* Modal overlay (2 or 3 compact buttons inside the 216 px round window).
 * Button hitboxes match gm_modal_hit(). */
static void gm_modal_draw(Cv *c, const char *title, const char *sub,
                          const char *b1, uint32_t c1,
                          const char *b2, uint32_t c2,
                          const char *b3, uint32_t c3)
{
	int three = b3 && b3[0];
	gx_rect(c, 0, 0, SCREEN, SCREEN, 0x000000, 185);
	gx_rrect(c, 44.f, three ? 44.f : 56.f, 152.f, three ? 152.f : 128.f, 20.f, 0x101A2C, 242);
	gx_rrect_line(c, 44.f, three ? 44.f : 56.f, 152.f, three ? 152.f : 128.f, 20.f, 1.2f, C_CARD, 42);
	if (three) {
		TXTC(c, FN16, 120, 68, title, C_TXT);
		if (sub && sub[0]) TXTC(c, FN12, 120, 86, sub, C_DIM);
		gm_btn(c, 60.f, 96.f, 120.f, 28.f, c1, 64, c1, 150, FN14, b1, C_TXT);
		gm_btn(c, 60.f, 130.f, 120.f, 28.f, c2, 42, C_CARD, 50, FN14, b2, C_TXT);
		gm_btn(c, 60.f, 164.f, 120.f, 26.f, c3, 28, C_CARD, 36, FN12, b3, C_DIM);
	} else {
		TXTC(c, FN16, 120, 82, title, C_TXT);
		if (sub && sub[0]) TXTC(c, FN12, 120, 102, sub, C_DIM);
		gm_btn(c, 60.f, 114.f, 120.f, 30.f, c1, 64, c1, 150, FN14, b1, C_TXT);
		gm_btn(c, 60.f, 150.f, 120.f, 26.f, c2, 28, C_CARD, 36, FN12, b2, C_DIM);
	}
}

/* Returns 1/2/3 for modal buttons, 0 otherwise. */
static int gm_modal_hit(int x, int y, int three)
{
	if (three) {
		if (gm_in(x, y, 56, 94, 128, 32)) return 1;
		if (gm_in(x, y, 56, 128, 128, 32)) return 2;
		if (gm_in(x, y, 56, 162, 128, 30)) return 3;
	} else {
		if (gm_in(x, y, 56, 112, 128, 34)) return 1;
		if (gm_in(x, y, 56, 148, 128, 30)) return 2;
	}
	return 0;
}

static void game_scores_load(void)
{
	if (game_scores_loaded) return;
	game_scores_loaded = 1;
	FILE *f = fopen(GAME_SCORE_PATH, "r");
	if (!f) return;
	char line[64];
	while (fgets(line, sizeof line, f)) {
		char *eq = strchr(line, '=');
		if (!eq) continue;
		*eq = 0;
		int v = atoi(eq + 1);
		if (v < 0) continue;
		for (int i = 1; i < NGAMES_MAX; i++)
			if (!strcmp(line, game_keys[i])) game_best[i] = v;
	}
	fclose(f);
}

static void game_scores_save(void)
{
	mkdir(GAME_SCORE_DIR, 0755);
	FILE *f = fopen(GAME_SCORE_TMP, "w");
	if (!f) return;
	for (int i = 1; i < NGAMES_MAX; i++)
		fprintf(f, "%s=%d\n", game_keys[i], game_best[i]);
	fclose(f);
	rename(GAME_SCORE_TMP, GAME_SCORE_PATH);
}

static void game_record_best(int id, int val, int lower_is_better)
{
	if (id <= GAME_NONE || id >= NGAMES_MAX || val <= 0) return;
	int cur = game_best[id];
	int better = lower_is_better ? (cur == 0 || val < cur) : (val > cur);
	if (better) {
		game_best[id] = val;
		game_scores_save();
	}
}

static void game_close(void);

/* ================================================================== 1. 2048 */
typedef struct {
	int val, r0, c0, r1, c1, merged;
} Gm2048Anim;

static struct {
	int state; /* 0=play, 1=paused, 2=won, 3=over */
	int score, won_once;
	uint32_t rng;
	int grid[4][4];
	Gm2048Anim anims[16];
	int nanims;
	float anim_t;
	int spawn_r, spawn_c;
	float spawn_t;
	int down, sx, sy, swiped;
} g2048;

static void g2048_spawn(void)
{
	int er[16], ec[16], n = 0;
	for (int r = 0; r < 4; r++)
		for (int c = 0; c < 4; c++)
			if (!g2048.grid[r][c]) { er[n] = r; ec[n] = c; n++; }
	if (!n) return;
	int k = (int)(gm_rng(&g2048.rng) % (uint32_t)n);
	g2048.grid[er[k]][ec[k]] = (gm_rng(&g2048.rng) % 10u) == 0 ? 4 : 2;
	g2048.spawn_r = er[k];
	g2048.spawn_c = ec[k];
	g2048.spawn_t = 0.f;
}

static int g2048_can_move(void)
{
	for (int r = 0; r < 4; r++)
		for (int c = 0; c < 4; c++) {
			int v = g2048.grid[r][c];
			if (!v) return 1;
			if (c < 3 && v == g2048.grid[r][c + 1]) return 1;
			if (r < 3 && v == g2048.grid[r + 1][c]) return 1;
		}
	return 0;
}

static void g2048_init(void)
{
	memset(&g2048, 0, sizeof g2048);
	g2048.rng = (uint32_t)(g_ms ^ 0x2048BEEFu);
	g2048.anim_t = 1.f;
	g2048.spawn_t = 1.f;
	g2048.spawn_r = g2048.spawn_c = -1;
	g2048_spawn();
	g2048_spawn();
	g2048.spawn_t = 1.f;
}

/* dir: 0=up, 1=right, 2=down, 3=left */
static void g2048_move(int dir)
{
	int moved = 0, ng[4][4];
	memset(ng, 0, sizeof ng);
	g2048.nanims = 0;
	for (int line = 0; line < 4; line++) {
		int vals[4], sr[4], sc[4], cnt = 0;
		for (int i = 0; i < 4; i++) {
			int r = dir == 0 ? i : dir == 2 ? 3 - i : line;
			int c = dir == 3 ? i : dir == 1 ? 3 - i : line;
			if (g2048.grid[r][c]) { vals[cnt] = g2048.grid[r][c]; sr[cnt] = r; sc[cnt] = c; cnt++; }
		}
		int out = 0;
		for (int i = 0; i < cnt; i++) {
			int dr = dir == 0 ? out : dir == 2 ? 3 - out : line;
			int dc = dir == 3 ? out : dir == 1 ? 3 - out : line;
			if (i + 1 < cnt && vals[i] == vals[i + 1]) {
				int nv = vals[i] * 2;
				ng[dr][dc] = nv;
				g2048.score += nv;
				if (nv >= 2048 && !g2048.won_once) { g2048.won_once = 1; g2048.state = 2; }
				if (g2048.nanims < 16)
					g2048.anims[g2048.nanims++] = (Gm2048Anim){ nv, sr[i], sc[i], dr, dc, 1 };
				if (g2048.nanims < 16)
					g2048.anims[g2048.nanims++] = (Gm2048Anim){ vals[i + 1], sr[i + 1], sc[i + 1], dr, dc, 0 };
				moved = 1;
				i++;
			} else {
				ng[dr][dc] = vals[i];
				if (sr[i] != dr || sc[i] != dc) moved = 1;
				if (g2048.nanims < 16)
					g2048.anims[g2048.nanims++] = (Gm2048Anim){ vals[i], sr[i], sc[i], dr, dc, 0 };
			}
			out++;
		}
	}
	if (!moved) { g2048.nanims = 0; return; }
	memcpy(g2048.grid, ng, sizeof ng);
	g2048.anim_t = 0.f;
	game_record_best(GAME_2048, g2048.score, 0);
	g2048_spawn();
	if (g2048.state == 0 && !g2048_can_move()) g2048.state = 3;
}

static void g2048_tile_colors(int v, uint32_t *bg, uint32_t *fg)
{
	switch (v) {
	case 2:    *bg = 0x263854; *fg = 0xF2F6FA; break;
	case 4:    *bg = 0x2D4E70; *fg = 0xF2F6FA; break;
	case 8:    *bg = 0x2070A0; *fg = 0xFFFFFF; break;
	case 16:   *bg = 0x2896C3; *fg = 0xFFFFFF; break;
	case 32:   *bg = 0x38BDF8; *fg = 0x0B1220; break;
	case 64:   *bg = 0x818CF8; *fg = 0xFFFFFF; break;
	case 128:  *bg = 0xA78BFA; *fg = 0x0B1220; break;
	case 256:  *bg = 0xF472B6; *fg = 0xFFFFFF; break;
	case 512:  *bg = 0xFB923C; *fg = 0x0B1220; break;
	case 1024: *bg = 0xF59E0B; *fg = 0x0B1220; break;
	default:   *bg = 0xFACC15; *fg = 0x0B1220; break;
	}
}

static void g2048_draw_tile(Cv *c, float x, float y, float sz, int v)
{
	uint32_t bg, fg;
	char t[12];
	g2048_tile_colors(v, &bg, &fg);
	gx_rrect(c, x, y, sz, sz, 6.f, bg, 255);
	snprintf(t, sizeof t, "%d", v);
	const UiFont *f = v >= 1000 ? FN12 : (v >= 100 ? FN12 : FN14);
	TXTM(c, f, (int)(x + sz * .5f), (int)(y + sz * .5f), t, fg);
}

static void g2048_step(float dt)
{
	if (g2048.anim_t < 1.f) { g2048.anim_t += dt * 9.5f; if (g2048.anim_t > 1.f) g2048.anim_t = 1.f; }
	if (g2048.spawn_t < 1.f) { g2048.spawn_t += dt * 8.f; if (g2048.spawn_t > 1.f) g2048.spawn_t = 1.f; }
}

static void g2048_touch(int type, int x, int y)
{
	if (g2048.state != 0) {
		if (type == GM_UP) {
			int three = g2048.state == 1 || g2048.state == 2;
			int b = gm_modal_hit(x, y, three);
			if (three) {
				if (b == 1) g2048.state = 0;
				else if (b == 2) g2048_init();
				else if (b == 3) game_close();
			} else {
				if (b == 1) g2048_init();
				else if (b == 2) game_close();
			}
		}
		return;
	}
	if (type == GM_DOWN) { g2048.down = 1; g2048.sx = x; g2048.sy = y; g2048.swiped = 0; }
	else if (type == GM_MOVE && g2048.down && !g2048.swiped) {
		int dx = x - g2048.sx, dy = y - g2048.sy;
		if (abs(dx) >= 16 || abs(dy) >= 16) {
			g2048.swiped = 1;
			if (abs(dx) > abs(dy)) g2048_move(dx > 0 ? 1 : 3);
			else g2048_move(dy > 0 ? 2 : 0);
		}
	} else if (type == GM_UP && g2048.down) {
		g2048.down = 0;
		if (!g2048.swiped) {
			if (gm_in(x, y, 58, 194, 58, 28)) g2048_init();
			else if (gm_in(x, y, 124, 194, 58, 28)) game_close();
			else if (y < 46) g2048.state = 1;
		}
	}
}

static void g2048_render(Cv *c)
{
	char b[48];
	gm_grad_bg(c, 0x0D1524, 0x070B14);
	snprintf(b, sizeof b, "得分 %d", g2048.score);
	TXTR(c, FN12, 114, 39, b, TH()->a);
	snprintf(b, sizeof b, "最高 %d", game_best[GAME_2048]);
	TXT(c, FN12, 122, 39, b, C_DIM);

	const float bx = 52.f, by = 52.f, gap = 4.f, cell = 29.f;
	gx_rrect(c, bx, by, 136.f, 136.f, 13.f, 0x121C2E, 235);
	gx_rrect_line(c, bx, by, 136.f, 136.f, 13.f, 1.1f, TH()->a, 64);
	for (int r = 0; r < 4; r++)
		for (int col = 0; col < 4; col++)
			gx_rrect(c, bx + gap + col * (cell + gap), by + gap + r * (cell + gap), cell, cell, 6.f, 0x1C283E, 255);

	if (g2048.anim_t < 1.f && g2048.nanims > 0) {
		float e = ease_out(g2048.anim_t);
		for (int i = 0; i < g2048.nanims; i++) {
			const Gm2048Anim *a = &g2048.anims[i];
			float fr = (float)a->r0 + ((float)a->r1 - (float)a->r0) * e;
			float fc = (float)a->c0 + ((float)a->c1 - (float)a->c0) * e;
			float x = bx + gap + fc * (cell + gap), y = by + gap + fr * (cell + gap);
			g2048_draw_tile(c, x, y, cell, a->val);
		}
	} else {
		for (int r = 0; r < 4; r++)
			for (int col = 0; col < 4; col++) {
				int v = g2048.grid[r][col];
				if (!v) continue;
				float x = bx + gap + col * (cell + gap), y = by + gap + r * (cell + gap);
				float sz = cell;
				if (r == g2048.spawn_r && col == g2048.spawn_c && g2048.spawn_t < 1.f) {
					float sc = 0.45f + 0.55f * ease_out(g2048.spawn_t);
					float d = (cell - cell * sc) * .5f;
					x += d; y += d; sz = cell * sc;
				}
				g2048_draw_tile(c, x, y, sz, v);
			}
	}

	gm_btn(c, 64.f, 196.f, 52.f, 20.f, C_CARD, 24, C_CARD, 36, FN12, "重开", C_TXT);
	gm_btn(c, 124.f, 196.f, 52.f, 20.f, C_CARD, 24, C_CARD, 36, FN12, "退出", C_DIM);

	if (g2048.state == 1) {
		snprintf(b, sizeof b, "当前得分 %d", g2048.score);
		gm_modal_draw(c, "暂停", b, "继续", TH()->a, "重开", C_CARD, "退出", C_CARD);
	} else if (g2048.state == 2) {
		snprintf(b, sizeof b, "达成 2048 · 得分 %d", g2048.score);
		gm_modal_draw(c, "恭喜通关", b, "继续挑战", C_OK, "重开", C_CARD, "退出", C_CARD);
	} else if (g2048.state == 3) {
		snprintf(b, sizeof b, "得分 %d · 最高 %d", g2048.score, game_best[GAME_2048]);
		gm_modal_draw(c, "游戏结束", b, "再来一局", TH()->a, "退出", C_CARD, NULL, 0);
	}
}

/* ================================================================== 2. Full-Screen Snake (NO inner circle border) */
#define SNK_COLS 18
#define SNK_ROWS 18
#define SNK_CELL 12
#define SNK_OX 12
#define SNK_OY 12
#define SNK_MAX (SNK_COLS * SNK_ROWS)
#define SNK_PARTS 24

typedef struct { int on; float x, y, vx, vy, life; uint32_t col; } GmPart;

static struct {
	int state; /* 0=play, 1=paused, 2=over */
	int score, wrap, shield;
	int len, grow, dir, dir_q[2], qn;
	uint8_t sx[SNK_MAX], sy[SNK_MAX];
	int fx, fy;
	int bonus_on, bonus_kind, bx, by; /* 1=gold, 2=shield, 3=slow */
	float bonus_t, slow_t, step_t, elapsed;
	int down, tx0, ty0, swiped;
	uint32_t rng;
	GmPart parts[SNK_PARTS];
} gsnk;

static int snk_cell_ok(int c, int r)
{
	if (c < 0 || c >= SNK_COLS || r < 0 || r >= SNK_ROWS) return 0;
	float cx = (float)(SNK_OX + c * SNK_CELL + SNK_CELL / 2) - 120.f;
	float cy = (float)(SNK_OY + r * SNK_CELL + SNK_CELL / 2) - 120.f;
	if (SNK_OY + r * SNK_CELL + SNK_CELL / 2 < 38) return 0; /* clear compact top HUD */
	return cx * cx + cy * cy <= 102.5f * 102.5f;
}

static int snk_occ(int c, int r)
{
	for (int i = 0; i < gsnk.len; i++) if (gsnk.sx[i] == c && gsnk.sy[i] == r) return 1;
	return 0;
}

static void snk_burst(int c, int r, uint32_t col)
{
	float cx = (float)(SNK_OX + c * SNK_CELL + SNK_CELL / 2);
	float cy = (float)(SNK_OY + r * SNK_CELL + SNK_CELL / 2);
	for (int k = 0; k < 8; k++) {
		for (int i = 0; i < SNK_PARTS; i++) {
			if (!gsnk.parts[i].on) {
				float a = (float)k * GX_PI * .25f + (float)(gm_rng(&gsnk.rng) % 40) * .01f;
				float sp = 28.f + (float)(gm_rng(&gsnk.rng) % 40);
				gsnk.parts[i] = (GmPart){ 1, cx, cy, cosf(a) * sp, sinf(a) * sp, .38f, col };
				break;
			}
		}
	}
}

static void snk_spawn_food(int is_bonus)
{
	uint8_t cand_c[SNK_MAX], cand_r[SNK_MAX];
	int n = 0;
	for (int r = 0; r < SNK_ROWS; r++)
		for (int c = 0; c < SNK_COLS; c++) {
			if (!snk_cell_ok(c, r) || snk_occ(c, r)) continue;
			if (is_bonus && c == gsnk.fx && r == gsnk.fy) continue;
			if (!is_bonus && gsnk.bonus_on && c == gsnk.bx && r == gsnk.by) continue;
			cand_c[n] = (uint8_t)c; cand_r[n] = (uint8_t)r; n++;
		}
	if (!n) return;
	int k = (int)(gm_rng(&gsnk.rng) % (uint32_t)n);
	if (is_bonus) {
		gsnk.bonus_on = 1;
		gsnk.bonus_kind = 1 + (int)(gm_rng(&gsnk.rng) % 3u);
		gsnk.bx = cand_c[k]; gsnk.by = cand_r[k];
		gsnk.bonus_t = 9.0f;
	} else {
		gsnk.fx = cand_c[k]; gsnk.fy = cand_r[k];
	}
}

static void gsnk_init(void)
{
	static int snk_seen;
	int keep_wrap = snk_seen ? gsnk.wrap : 1;
	snk_seen = 1;
	memset(&gsnk, 0, sizeof gsnk);
	gsnk.wrap = keep_wrap; /* default wrap ON for circular screen */
	gsnk.rng = (uint32_t)(g_ms ^ 0x5A11E201u);
	gsnk.len = 4;
	gsnk.dir = 1;
	for (int i = 0; i < 4; i++) { gsnk.sx[i] = (uint8_t)(9 - i); gsnk.sy[i] = 9; }
	snk_spawn_food(0);
}

static void gsnk_queue(int d)
{
	int last = gsnk.qn > 0 ? gsnk.dir_q[gsnk.qn - 1] : gsnk.dir;
	if (d == last || ((d ^ last) == 2)) return;
	if (gsnk.qn < 2) gsnk.dir_q[gsnk.qn++] = d;
}

static void gsnk_step(float dt)
{
	for (int i = 0; i < SNK_PARTS; i++) {
		if (!gsnk.parts[i].on) continue;
		gsnk.parts[i].x += gsnk.parts[i].vx * dt;
		gsnk.parts[i].y += gsnk.parts[i].vy * dt;
		gsnk.parts[i].life -= dt;
		if (gsnk.parts[i].life <= 0.f) gsnk.parts[i].on = 0;
	}
	if (gsnk.state != 0) return;
	gsnk.elapsed += dt;
	if (gsnk.slow_t > 0.f) gsnk.slow_t -= dt;
	if (gsnk.bonus_on) { gsnk.bonus_t -= dt; if (gsnk.bonus_t <= 0.f) gsnk.bonus_on = 0; }

	float base = 0.165f - (float)(gsnk.len - 4) * 0.0022f;
	if (base < 0.088f) base = 0.088f;
	if (gsnk.slow_t > 0.f) base *= 1.45f;
	gsnk.step_t += dt;
	if (gsnk.step_t < base) return;
	gsnk.step_t -= base;

	if (gsnk.qn > 0) {
		gsnk.dir = gsnk.dir_q[0];
		gsnk.dir_q[0] = gsnk.dir_q[1];
		gsnk.qn--;
	}
	static const int dc[4] = { 0, 1, 0, -1 }, dr[4] = { -1, 0, 1, 0 };
	int nc = (int)gsnk.sx[0] + dc[gsnk.dir], nr = (int)gsnk.sy[0] + dr[gsnk.dir];
	if (!snk_cell_ok(nc, nr)) {
		if (gsnk.wrap) {
			/* Wrap smoothly to the opposite playable cell on the same row/col */
			int wc = (int)gsnk.sx[0], wr = (int)gsnk.sy[0];
			while (snk_cell_ok(wc - dc[gsnk.dir], wr - dr[gsnk.dir])) {
				wc -= dc[gsnk.dir]; wr -= dr[gsnk.dir];
			}
			nc = wc; nr = wr;
		} else if (gsnk.shield) {
			gsnk.shield = 0;
			int wc = (int)gsnk.sx[0], wr = (int)gsnk.sy[0];
			while (snk_cell_ok(wc - dc[gsnk.dir], wr - dr[gsnk.dir])) {
				wc -= dc[gsnk.dir]; wr -= dr[gsnk.dir];
			}
			nc = wc; nr = wr;
		} else {
			gsnk.state = 2;
			snk_burst(gsnk.sx[0], gsnk.sy[0], C_BAD);
			return;
		}
	}
	/* Self collision (tail moves out unless growing) */
	int check_len = gsnk.grow > 0 ? gsnk.len : gsnk.len - 1;
	for (int i = 0; i < check_len; i++) {
		if (gsnk.sx[i] == nc && gsnk.sy[i] == nr) {
			if (gsnk.shield) { gsnk.shield = 0; break; }
			gsnk.state = 2;
			snk_burst(nc, nr, C_BAD);
			return;
		}
	}
	if (gsnk.grow > 0 && gsnk.len < SNK_MAX) {
		gsnk.grow--;
		gsnk.len++;
	}
	for (int i = gsnk.len - 1; i > 0; i--) { gsnk.sx[i] = gsnk.sx[i - 1]; gsnk.sy[i] = gsnk.sy[i - 1]; }
	gsnk.sx[0] = (uint8_t)nc; gsnk.sy[0] = (uint8_t)nr;

	if (nc == gsnk.fx && nr == gsnk.fy) {
		gsnk.score += 10;
		gsnk.grow++;
		game_record_best(GAME_SNAKE, gsnk.score, 0);
		snk_burst(nc, nr, 0xFB7185);
		snk_spawn_food(0);
		if (!gsnk.bonus_on && (gm_rng(&gsnk.rng) % 5u) == 0) snk_spawn_food(1);
	}
	if (gsnk.bonus_on && nc == gsnk.bx && nr == gsnk.by) {
		if (gsnk.bonus_kind == 1) gsnk.score += 30;
		else if (gsnk.bonus_kind == 2) gsnk.shield = 1;
		else gsnk.slow_t = 5.0f;
		game_record_best(GAME_SNAKE, gsnk.score, 0);
		snk_burst(nc, nr, 0xFACC15);
		gsnk.bonus_on = 0;
	}
}

static void gsnk_touch(int type, int x, int y)
{
	if (gsnk.state != 0) {
		if (type == GM_UP) {
			int three = gsnk.state == 1;
			int b = gm_modal_hit(x, y, three);
			if (three) {
				if (b == 1) gsnk.state = 0;
				else if (b == 2) gsnk_init();
				else if (b == 3) game_close();
			} else {
				if (b == 1) gsnk_init();
				else if (b == 2) game_close();
			}
		}
		return;
	}
	if (type == GM_DOWN) { gsnk.down = 1; gsnk.tx0 = x; gsnk.ty0 = y; gsnk.swiped = 0; }
	else if (type == GM_MOVE && gsnk.down) {
		int dx = x - gsnk.tx0, dy = y - gsnk.ty0;
		if (abs(dx) >= 14 || abs(dy) >= 14) {
			gsnk.swiped = 1;
			if (abs(dx) > abs(dy)) gsnk_queue(dx > 0 ? 1 : 3);
			else gsnk_queue(dy > 0 ? 2 : 0);
			gsnk.tx0 = x; gsnk.ty0 = y;
		}
	} else if (type == GM_UP && gsnk.down) {
		gsnk.down = 0;
		if (!gsnk.swiped && y <= 40) {
			if (x >= 126) gsnk.wrap = !gsnk.wrap;
			else gsnk.state = 1;
		}
	}
}

static void gsnk_render(Cv *c)
{
	char b[48];
	/* Full-bleed dark neon canvas — NO inner circle ring ("不要圆圈套圆圈") */
	gm_grad_bg(c, 0x07111F, 0x040912);
	for (int x = SNK_OX; x <= SNK_OX + SNK_COLS * SNK_CELL; x += SNK_CELL)
		gx_rect(c, x, 0, 1, SCREEN, 0x16304E, 48);
	for (int y = SNK_OY; y < SCREEN; y += SNK_CELL)
		gx_rect(c, 0, y, SCREEN, 1, 0x16304E, 48);

	/* Dashed wall boundary hugging the circular screen edge (no circle-in-circle ring) */
	{
		uint32_t wcol = gsnk.wrap ? 0x38D0FF : 0xF87171;
		int wa = gsnk.wrap ? 135 : 205;
		for (int r = 0; r < SNK_ROWS; r++) {
			for (int col = 0; col < SNK_COLS; col++) {
				if (!snk_cell_ok(col, r)) continue;
				int x0 = SNK_OX + col * SNK_CELL;
				int y0 = SNK_OY + r * SNK_CELL;
				if (!snk_cell_ok(col, r - 1)) {
					gx_rect(c, x0 + 1, y0, 4, 2, wcol, wa);
					gx_rect(c, x0 + 7, y0, 4, 2, wcol, wa);
				}
				if (!snk_cell_ok(col, r + 1)) {
					gx_rect(c, x0 + 1, y0 + SNK_CELL - 2, 4, 2, wcol, wa);
					gx_rect(c, x0 + 7, y0 + SNK_CELL - 2, 4, 2, wcol, wa);
				}
				if (!snk_cell_ok(col - 1, r)) {
					gx_rect(c, x0, y0 + 1, 2, 4, wcol, wa);
					gx_rect(c, x0, y0 + 7, 2, 4, wcol, wa);
				}
				if (!snk_cell_ok(col + 1, r)) {
					gx_rect(c, x0 + SNK_CELL - 2, y0 + 1, 2, 4, wcol, wa);
					gx_rect(c, x0 + SNK_CELL - 2, y0 + 7, 2, 4, wcol, wa);
				}
			}
		}
	}

	/* Glowing food */
	float pulse = 0.5f + 0.5f * sinf(gsnk.elapsed * 6.5f);
	float fx = (float)(SNK_OX + gsnk.fx * SNK_CELL + SNK_CELL / 2);
	float fy = (float)(SNK_OY + gsnk.fy * SNK_CELL + SNK_CELL / 2);
	gx_circle(c, fx, fy, 6.2f + pulse * 1.4f, 0xF43F5E, 72);
	gx_circle(c, fx, fy, 4.3f, 0xFB7185, 255);
	gx_circle(c, fx - 1.3f, fy - 1.3f, 1.3f, 0xFFFFFF, 190);

	/* Bonus item */
	if (gsnk.bonus_on) {
		float bx = (float)(SNK_OX + gsnk.bx * SNK_CELL + SNK_CELL / 2);
		float by = (float)(SNK_OY + gsnk.by * SNK_CELL + SNK_CELL / 2);
		uint32_t bc = gsnk.bonus_kind == 1 ? 0xFACC15 : (gsnk.bonus_kind == 2 ? 0x38D0FF : 0xA78BFA);
		gx_circle(c, bx, by, 6.5f, bc, 70);
		gx_circle(c, bx, by, 4.2f, bc, 255);
	}

	/* Snake body from tail to head */
	for (int i = gsnk.len - 1; i >= 0; i--) {
		float t = gsnk.len > 1 ? 1.f - (float)i / (float)(gsnk.len - 1) : 1.f;
		uint32_t col = gx_mix(0x16A34A, gsnk.shield ? 0xFACC15 : 0x38D0FF, (unsigned)(t * 255.f));
		float x = (float)(SNK_OX + gsnk.sx[i] * SNK_CELL) + (i == 0 ? 0.5f : 1.f);
		float y = (float)(SNK_OY + gsnk.sy[i] * SNK_CELL) + (i == 0 ? 0.5f : 1.f);
		float sz = i == 0 ? 11.f : 10.f;
		gx_rrect(c, x, y, sz, sz, i == 0 ? 3.8f : 3.0f, col, 255);
	}
	/* Cute eyes on head */
	{
		float hx = (float)(SNK_OX + gsnk.sx[0] * SNK_CELL + 6);
		float hy = (float)(SNK_OY + gsnk.sy[0] * SNK_CELL + 6);
		float ex1 = hx, ey1 = hy, ex2 = hx, ey2 = hy;
		if (gsnk.dir == 0) { ex1 -= 2.4f; ex2 += 2.4f; ey1 = ey2 = hy - 2.2f; }
		else if (gsnk.dir == 2) { ex1 -= 2.4f; ex2 += 2.4f; ey1 = ey2 = hy + 2.2f; }
		else if (gsnk.dir == 1) { ey1 -= 2.4f; ey2 += 2.4f; ex1 = ex2 = hx + 2.2f; }
		else { ey1 -= 2.4f; ey2 += 2.4f; ex1 = ex2 = hx - 2.2f; }
		gx_circle(c, ex1, ey1, 1.3f, 0x09111E, 255);
		gx_circle(c, ex2, ey2, 1.3f, 0x09111E, 255);
	}

	/* Particles */
	for (int i = 0; i < SNK_PARTS; i++) {
		if (!gsnk.parts[i].on) continue;
		int a = (int)(gx_clamp(gsnk.parts[i].life / .38f, 0.f, 1.f) * 255.f);
		gx_circle(c, gsnk.parts[i].x, gsnk.parts[i].y, 2.f, gsnk.parts[i].col, a);
	}

	/* Compact top HUD pill tucked cleanly inside top bezel chord */
	gx_rrect(c, 76.f, 20.f, 88.f, 16.f, 8.f, 0x0A1525, 224);
	gx_rrect_line(c, 76.f, 20.f, 88.f, 16.f, 8.f, 1.f, C_CARD, 44);
	snprintf(b, sizeof b, "分 %d", gsnk.score);
	TXT(c, FN12, 83, 32, b, C_OK);
	TXTR(c, FN12, 157, 32, gsnk.wrap ? "穿墙" : "撞墙", gsnk.wrap ? TH()->a : C_WARN);

	if (gsnk.state == 1) {
		snprintf(b, sizeof b, "得分 %d · 最高 %d", gsnk.score, game_best[GAME_SNAKE]);
		gm_modal_draw(c, "暂停", b, "继续", TH()->a, "重开", C_CARD, "退出", C_CARD);
	} else if (gsnk.state == 2) {
		snprintf(b, sizeof b, "得分 %d · 最高 %d", gsnk.score, game_best[GAME_SNAKE]);
		gm_modal_draw(c, "游戏结束", b, "再来一局", TH()->a, "退出", C_CARD, NULL, 0);
	}
}

/* ================================================================== 3. Crescent-HUD Tetris */
#define TET_COLS 10
#define TET_ROWS 18
#define TET_CELL 9
#define TET_WX 75
#define TET_WY 26

static const uint32_t tet_colors[8] = {
	0, 0x38D0FF, 0xFACC15, 0xA78BFA, 0x4ADE80, 0xF87171, 0x60A5FA, 0xFB923C
};
/* 7 pieces x 4 rotations x 4 cells (x,y in 0..3) */
static const int8_t tet_shapes[7][4][4][2] = {
	{ {{0,1},{1,1},{2,1},{3,1}}, {{2,0},{2,1},{2,2},{2,3}}, {{0,2},{1,2},{2,2},{3,2}}, {{1,0},{1,1},{1,2},{1,3}} }, /* I */
	{ {{1,0},{2,0},{1,1},{2,1}}, {{1,0},{2,0},{1,1},{2,1}}, {{1,0},{2,0},{1,1},{2,1}}, {{1,0},{2,0},{1,1},{2,1}} }, /* O */
	{ {{1,0},{0,1},{1,1},{2,1}}, {{1,0},{1,1},{2,1},{1,2}}, {{0,1},{1,1},{2,1},{1,2}}, {{1,0},{0,1},{1,1},{1,2}} }, /* T */
	{ {{1,0},{2,0},{0,1},{1,1}}, {{1,0},{1,1},{2,1},{2,2}}, {{1,1},{2,1},{0,2},{1,2}}, {{0,0},{0,1},{1,1},{1,2}} }, /* S */
	{ {{0,0},{1,0},{1,1},{2,1}}, {{2,0},{1,1},{2,1},{1,2}}, {{0,1},{1,1},{1,2},{2,2}}, {{1,0},{0,1},{1,1},{0,2}} }, /* Z */
	{ {{0,0},{0,1},{1,1},{2,1}}, {{1,0},{2,0},{1,1},{1,2}}, {{0,1},{1,1},{2,1},{2,2}}, {{1,0},{1,1},{0,2},{1,2}} }, /* J */
	{ {{2,0},{0,1},{1,1},{2,1}}, {{1,0},{1,1},{1,2},{2,2}}, {{0,1},{1,1},{2,1},{0,2}}, {{0,0},{1,0},{1,1},{1,2}} }, /* L */
};

static struct {
	int state; /* 0=play, 1=paused, 2=over */
	int score, level, lines;
	uint8_t board[TET_ROWS][TET_COLS];
	int kind, rot, cx, cy, next_kind;
	int bag[7], bag_pos;
	float fall_t, lock_t, clear_t;
	uint8_t clearing[TET_ROWS];
	int clear_n;
	int held; /* 1=L, 2=R, 3=Soft */
	float das_t, arr_t;
	uint32_t rng;
} gtet;

static int tet_bag_next(void)
{
	if (gtet.bag_pos >= 7) {
		for (int i = 0; i < 7; i++) gtet.bag[i] = i;
		for (int i = 6; i > 0; i--) {
			int j = (int)(gm_rng(&gtet.rng) % (uint32_t)(i + 1));
			int t = gtet.bag[i]; gtet.bag[i] = gtet.bag[j]; gtet.bag[j] = t;
		}
		gtet.bag_pos = 0;
	}
	return gtet.bag[gtet.bag_pos++];
}

static int tet_fits(int k, int rot, int px, int py)
{
	for (int i = 0; i < 4; i++) {
		int x = px + tet_shapes[k][rot][i][0];
		int y = py + tet_shapes[k][rot][i][1];
		if (x < 0 || x >= TET_COLS || y >= TET_ROWS) return 0;
		if (y >= 0 && gtet.board[y][x]) return 0;
	}
	return 1;
}

static void tet_spawn(void)
{
	gtet.kind = gtet.next_kind;
	gtet.next_kind = tet_bag_next();
	gtet.rot = 0;
	gtet.cx = 3;
	gtet.cy = -1;
	gtet.lock_t = 0.f;
	if (!tet_fits(gtet.kind, gtet.rot, gtet.cx, gtet.cy)) {
		gtet.cy = -2;
		if (!tet_fits(gtet.kind, gtet.rot, gtet.cx, gtet.cy)) gtet.state = 2;
	}
}

static void gtet_init(void)
{
	memset(&gtet, 0, sizeof gtet);
	gtet.rng = (uint32_t)(g_ms ^ 0x7E712026u);
	gtet.level = 1;
	gtet.bag_pos = 7;
	gtet.next_kind = tet_bag_next();
	tet_spawn();
}

static void tet_lock(void)
{
	for (int i = 0; i < 4; i++) {
		int x = gtet.cx + tet_shapes[gtet.kind][gtet.rot][i][0];
		int y = gtet.cy + tet_shapes[gtet.kind][gtet.rot][i][1];
		if (y < 0) { gtet.state = 2; return; }
		if (x >= 0 && x < TET_COLS && y < TET_ROWS) gtet.board[y][x] = (uint8_t)(gtet.kind + 1);
	}
	gtet.clear_n = 0;
	for (int r = 0; r < TET_ROWS; r++) {
		int full = 1;
		for (int c = 0; c < TET_COLS; c++) if (!gtet.board[r][c]) { full = 0; break; }
		gtet.clearing[r] = (uint8_t)full;
		if (full) gtet.clear_n++;
	}
	if (gtet.clear_n > 0) gtet.clear_t = 0.16f;
	else tet_spawn();
}

static void tet_try_rotate(void)
{
	int nr = (gtet.rot + 1) & 3;
	static const int kicks[5] = { 0, -1, 1, -2, 2 };
	for (int i = 0; i < 5; i++) {
		if (tet_fits(gtet.kind, nr, gtet.cx + kicks[i], gtet.cy)) {
			gtet.cx += kicks[i]; gtet.rot = nr; gtet.lock_t = 0.f; return;
		}
	}
}

static void tet_hard_drop(void)
{
	int dropped = 0;
	while (tet_fits(gtet.kind, gtet.rot, gtet.cx, gtet.cy + 1)) { gtet.cy++; dropped++; }
	gtet.score += dropped * 2;
	game_record_best(GAME_TETRIS, gtet.score, 0);
	tet_lock();
}

static void gtet_step(float dt)
{
	if (gtet.state != 0) return;
	if (gtet.clear_n > 0) {
		gtet.clear_t -= dt;
		if (gtet.clear_t <= 0.f) {
			static const int pts[5] = { 0, 100, 300, 500, 800 };
			gtet.score += pts[gtet.clear_n > 4 ? 4 : gtet.clear_n] * gtet.level;
			gtet.lines += gtet.clear_n;
			gtet.level = 1 + gtet.lines / 10;
			game_record_best(GAME_TETRIS, gtet.score, 0);
			int dst = TET_ROWS - 1;
			for (int r = TET_ROWS - 1; r >= 0; r--)
				if (!gtet.clearing[r]) {
					if (dst != r) memcpy(gtet.board[dst], gtet.board[r], TET_COLS);
					dst--;
				}
			while (dst >= 0) memset(gtet.board[dst--], 0, TET_COLS);
			gtet.clear_n = 0;
			tet_spawn();
		}
		return;
	}
	if (gtet.held) {
		gtet.das_t += dt;
		if (gtet.das_t >= 0.16f) {
			gtet.arr_t += dt;
			while (gtet.arr_t >= 0.055f) {
				gtet.arr_t -= 0.055f;
				if (gtet.held == 1 && tet_fits(gtet.kind, gtet.rot, gtet.cx - 1, gtet.cy)) gtet.cx--;
				else if (gtet.held == 2 && tet_fits(gtet.kind, gtet.rot, gtet.cx + 1, gtet.cy)) gtet.cx++;
				else if (gtet.held == 3 && tet_fits(gtet.kind, gtet.rot, gtet.cx, gtet.cy + 1)) {
					gtet.cy++; gtet.score++;
				}
			}
		}
	}
	float grav = 0.72f - (float)(gtet.level - 1) * 0.055f;
	if (grav < 0.10f) grav = 0.10f;
	gtet.fall_t += dt;
	if (gtet.fall_t >= grav) {
		gtet.fall_t -= grav;
		if (tet_fits(gtet.kind, gtet.rot, gtet.cx, gtet.cy + 1)) { gtet.cy++; gtet.lock_t = 0.f; }
	}
	if (!tet_fits(gtet.kind, gtet.rot, gtet.cx, gtet.cy + 1)) {
		gtet.lock_t += dt;
		if (gtet.lock_t >= 0.42f) tet_lock();
	}
}

static void gtet_touch(int type, int x, int y)
{
	if (gtet.state != 0) {
		gtet.held = 0;
		if (type == GM_UP) {
			int three = gtet.state == 1;
			int b = gm_modal_hit(x, y, three);
			if (three) {
				if (b == 1) gtet.state = 0;
				else if (b == 2) gtet_init();
				else if (b == 3) game_close();
			} else {
				if (b == 1) gtet_init();
				else if (b == 2) game_close();
			}
		}
		return;
	}
	if (type == GM_DOWN) {
		gtet.held = 0; gtet.das_t = 0.f; gtet.arr_t = 0.f;
		if (gm_in(x, y, 16, 104, 54, 40)) {
			if (tet_fits(gtet.kind, gtet.rot, gtet.cx - 1, gtet.cy)) gtet.cx--;
			gtet.held = 1;
		} else if (gm_in(x, y, 170, 104, 54, 40)) {
			if (tet_fits(gtet.kind, gtet.rot, gtet.cx + 1, gtet.cy)) gtet.cx++;
			gtet.held = 2;
		} else if (gm_in(x, y, 20, 146, 50, 38)) {
			if (tet_fits(gtet.kind, gtet.rot, gtet.cx, gtet.cy + 1)) { gtet.cy++; gtet.score++; }
			gtet.held = 3;
		} else if (gm_in(x, y, 170, 146, 50, 38)) {
			tet_try_rotate();
		} else if (gm_in(x, y, 80, 192, 80, 30)) {
			tet_hard_drop();
		} else if (gm_in(x, y, 75, 14, 90, 52) || gm_in(x, y, 22, 54, 50, 44)) {
			gtet.state = 1;
		}
	} else if (type == GM_UP) {
		gtet.held = 0;
	}
}

static void gtet_render(Cv *c)
{
	char b[48];
	gm_grad_bg(c, 0x0A101E, 0x060A14);

	/* Center well */
	gx_rrect(c, TET_WX - 2.f, TET_WY - 2.f, TET_COLS * TET_CELL + 4.f, TET_ROWS * TET_CELL + 4.f, 6.f, 0x0C1324, 245);
	gx_rrect_line(c, TET_WX - 2.f, TET_WY - 2.f, TET_COLS * TET_CELL + 4.f, TET_ROWS * TET_CELL + 4.f, 6.f, 1.3f, 0xA78BFA, 150);
	for (int r = 0; r < TET_ROWS; r++)
		for (int col = 0; col < TET_COLS; col++) {
			uint8_t v = gtet.board[r][col];
			if (!v) continue;
			uint32_t col32 = gtet.clearing[r] ? 0xFFFFFF : tet_colors[v];
			gx_rrect(c, (float)(TET_WX + col * TET_CELL) + .5f, (float)(TET_WY + r * TET_CELL) + .5f,
			         TET_CELL - 1.f, TET_CELL - 1.f, 1.8f, col32, 255);
		}
	/* Ghost & active piece */
	if (gtet.state == 0 && gtet.clear_n == 0) {
		int gy = gtet.cy;
		while (tet_fits(gtet.kind, gtet.rot, gtet.cx, gy + 1)) gy++;
		uint32_t pc = tet_colors[gtet.kind + 1];
		for (int i = 0; i < 4; i++) {
			int x = gtet.cx + tet_shapes[gtet.kind][gtet.rot][i][0];
			int y = gy + tet_shapes[gtet.kind][gtet.rot][i][1];
			if (y >= 0 && y < TET_ROWS)
				gx_rrect_line(c, (float)(TET_WX + x * TET_CELL) + 1.f, (float)(TET_WY + y * TET_CELL) + 1.f,
				              TET_CELL - 2.f, TET_CELL - 2.f, 1.5f, 1.f, pc, 110);
		}
		for (int i = 0; i < 4; i++) {
			int x = gtet.cx + tet_shapes[gtet.kind][gtet.rot][i][0];
			int y = gtet.cy + tet_shapes[gtet.kind][gtet.rot][i][1];
			if (y >= 0 && y < TET_ROWS)
				gx_rrect(c, (float)(TET_WX + x * TET_CELL) + .5f, (float)(TET_WY + y * TET_CELL) + .5f,
				         TET_CELL - 1.f, TET_CELL - 1.f, 1.8f, pc, 255);
		}
	}

	/* Left crescent: Level, Score, Left, Soft-drop */
	snprintf(b, sizeof b, "LV%d", gtet.level);
	TXTC(c, FN12, 47, 74, b, TH()->a);
	snprintf(b, sizeof b, "%d", gtet.score);
	TXTC(c, FN12, 46, 91, b, C_TXT);

	gx_rrect(c, 22.f, 108.f, 45.f, 34.f, 14.f, C_CARD, gtet.held == 1 ? 56 : 24);
	gx_tri(c, 38.f, 125.f, 49.f, 119.f, 49.f, 131.f, C_TXT, 255);
	gx_rrect(c, 26.f, 148.f, 41.f, 32.f, 14.f, C_CARD, gtet.held == 3 ? 56 : 20);
	gx_tri(c, 46.f, 169.f, 40.f, 160.f, 52.f, 160.f, C_DIM, 255);

	/* Right crescent: NEXT, Right, Rotate */
	gx_rrect(c, 173.f, 62.f, 39.f, 36.f, 10.f, C_CARD, 18);
	TXTC(c, FN12, 192, 74, "下", C_DIM);
	{
		uint32_t nc = tet_colors[gtet.next_kind + 1];
		for (int i = 0; i < 4; i++) {
			float nx = 180.f + (float)tet_shapes[gtet.next_kind][0][i][0] * 6.f;
			float ny = 80.f + (float)tet_shapes[gtet.next_kind][0][i][1] * 6.f;
			gx_rrect(c, nx, ny, 5.f, 5.f, 1.f, nc, 255);
		}
	}
	gx_rrect(c, 173.f, 108.f, 45.f, 34.f, 14.f, C_CARD, gtet.held == 2 ? 56 : 24);
	gx_tri(c, 202.f, 125.f, 191.f, 119.f, 191.f, 131.f, C_TXT, 255);
	gx_rrect(c, 173.f, 148.f, 41.f, 32.f, 14.f, 0xA78BFA, 62);
	gx_arc(c, 193.f, 164.f, 6.f, 2.f, 30.f, 310.f, C_TXT, 255, 1);
	gx_tri(c, 200.f, 161.f, 194.f, 157.f, 197.f, 165.f, C_TXT, 255);

	/* Bottom arc hard drop */
	gm_btn(c, 86.f, 196.f, 68.f, 20.f, TH()->a, 54, TH()->a, 120, FN12, "速降", C_TXT);

	if (gtet.state == 1) {
		snprintf(b, sizeof b, "得分 %d · 消行 %d", gtet.score, gtet.lines);
		gm_modal_draw(c, "暂停", b, "继续", TH()->a, "重开", C_CARD, "退出", C_CARD);
	} else if (gtet.state == 2) {
		snprintf(b, sizeof b, "得分 %d · 最高 %d", gtet.score, game_best[GAME_TETRIS]);
		gm_modal_draw(c, "游戏结束", b, "再来一局", TH()->a, "退出", C_CARD, NULL, 0);
	}
}

/* ================================================================== 4. Dome Breakout (Level Select + Random Mode + Curved Arc Paddle) */
#define BRK_ROWS 6
#define BRK_COLS 10
#define BRK_BALLS 16
#define BRK_PUPS 6
#define BRK_PARTS 28
#define BRK_PAD_R 95.f
#define BRK_WALL_R 100.f
#define BRK_GAP_MIN 132.f
#define BRK_GAP_MAX 228.f
#define BRK_ARC_MIN 128.f
#define BRK_ARC_MAX 232.f

typedef struct { int on; float x, y, vx, vy; } BrkBall;
typedef struct { int on, kind; float x, y, vy; } BrkPup; /* 1=Wide, 2=3X, 3=Fire, 4=Shield */

static const int brk_row_n[BRK_ROWS] = { 6, 8, 10, 10, 10, 8 };
static const uint32_t brk_themes[5][BRK_ROWS] = {
	{ 0xF87171, 0xFB923C, 0xFACC15, 0x4ADE80, 0x38D0FF, 0xA78BFA }, /* Rainbow */
	{ 0x38BDF8, 0x22D3EE, 0x2DD4BF, 0x34D399, 0x60A5FA, 0x818CF8 }, /* Ocean */
	{ 0xFB7185, 0xF472B6, 0xE879F9, 0xC084FC, 0xA78BFA, 0x38D0FF }, /* Cyber */
	{ 0xF59E0B, 0xFB923C, 0xF97316, 0xEF4444, 0xF43F5E, 0xFACC15 }, /* Solar */
	{ 0x4ADE80, 0x22C55E, 0x10B981, 0x14B8A6, 0x06B6D4, 0x38BDF8 }, /* Emerald */
};

static struct {
	int state; /* 0=select, 1=ready, 2=play, 3=paused, 4=over */
	int score, level, lives, random_mode, theme_idx, last_style;
	uint8_t hp[BRK_ROWS][BRK_COLS];
	uint8_t kind[BRK_ROWS][BRK_COLS]; /* 1=norm, 2=armor, 3=bomb */
	float pad_ang, pad_half, wide_t, fire_t, shield_t;
	int dragging;
	BrkBall balls[BRK_BALLS];
	BrkPup pups[BRK_PUPS];
	GmPart parts[BRK_PARTS];
	uint32_t rng;
} gbrk;

static void brk_rect(int r, int col, float *x, float *y, float *w, float *h)
{
	const float bw = 14.5f, bh = 9.f, gx = 1.8f, gy = 2.5f;
	int n = brk_row_n[r];
	float total = (float)n * (bw + gx) - gx;
	*x = 120.f - total * .5f + (float)col * (bw + gx);
	*y = 46.f + (float)r * (bh + gy);
	*w = bw; *h = bh;
}

static void brk_place_ready_ball(void)
{
	float rad = gbrk.pad_ang * GX_PI / 180.f;
	float bx = 120.f + sinf(rad) * (BRK_PAD_R - 8.5f);
	float by = 120.f - cosf(rad) * (BRK_PAD_R - 8.5f);
	/* Launch inward along paddle normal with slight lively offset */
	float vx = -sinf(rad) * 145.f + 22.f;
	float vy = cosf(rad) * 145.f;
	float sp = sqrtf(vx * vx + vy * vy);
	if (sp > 1.f) { vx = vx / sp * 146.f; vy = vy / sp * 146.f; }
	gbrk.balls[0] = (BrkBall){ 1, bx, by, vx, vy };
}

static void brk_reset_ball(void)
{
	memset(gbrk.balls, 0, sizeof gbrk.balls);
	gbrk.pad_ang = 180.f;
	gbrk.pad_half = gbrk.wide_t > 0.f ? 20.f : 13.5f;
	brk_place_ready_ball();
	gbrk.state = 1;
}

static void brk_gen_random(int lv)
{
	gbrk.rng ^= (uint32_t)(g_ms * 2654435761u + (uint32_t)lv * 97u);
	int style = (int)(gm_rng(&gbrk.rng) % 6u);
	if (style == gbrk.last_style) style = (style + 1) % 6;
	gbrk.last_style = style;
	gbrk.theme_idx = (int)(gm_rng(&gbrk.rng) % 5u);
	int placed = 0;
	for (int r = 0; r < BRK_ROWS; r++) {
		int n = brk_row_n[r];
		for (int c = 0; c < (n + 1) / 2; c++) {
			int put = 0;
			int mc = n - 1 - c;
			if (style == 0) put = (gm_rng(&gbrk.rng) % 100u) < 70u; /* symmetric islands */
			else if (style == 1) put = ((r + c) & 1) == 0 || r == 0; /* checkerboard dome */
			else if (style == 2) put = (r == 0 || r == 5 || c == 0 || c == n / 2 - 1); /* fortress frame */
			else if (style == 3) put = abs(r - 2) + abs(c - n / 2) <= 3 || r == 0; /* diamond cluster */
			else if (style == 4) put = (c != 1 && c != n / 2 - 1) || (r == 0 || r == 3); /* vertical pillars */
			else put = (r % 2 == 0) || (gm_rng(&gbrk.rng) % 3u == 0); /* striped waves */
			if (!put) continue;
			uint8_t hp = (r <= 1 && (gm_rng(&gbrk.rng) % 3u == 0)) || (lv >= 4 && (gm_rng(&gbrk.rng) % 5u == 0)) ? 2 : 1;
			uint8_t kd = hp > 1 ? 2 : ((gm_rng(&gbrk.rng) % 11u == 0) ? 3 : 1);
			gbrk.hp[r][c] = gbrk.hp[r][mc] = hp;
			gbrk.kind[r][c] = gbrk.kind[r][mc] = kd;
			placed += (c == mc) ? 1 : 2;
		}
	}
	if (placed < 12) {
		for (int c = 0; c < brk_row_n[2]; c++) { gbrk.hp[2][c] = 1; gbrk.kind[2][c] = 1; }
		for (int c = 0; c < brk_row_n[3]; c++) { gbrk.hp[3][c] = 1; gbrk.kind[3][c] = 1; }
	}
}

static void brk_load_level(int lv, int rnd)
{
	gbrk.level = lv;
	gbrk.random_mode = rnd ? 1 : 0;
	memset(gbrk.hp, 0, sizeof gbrk.hp);
	memset(gbrk.kind, 0, sizeof gbrk.kind);
	memset(gbrk.pups, 0, sizeof gbrk.pups);
	if (gbrk.random_mode || lv > 8) {
		brk_gen_random(lv);
	} else {
		gbrk.theme_idx = (lv - 1) % 5;
		for (int r = 0; r < BRK_ROWS; r++) {
			int n = brk_row_n[r];
			for (int c = 0; c < n; c++) {
				int put = 1;
				uint8_t hp = 1, kd = 1;
				int mid = n / 2;
				switch (lv) {
				case 1: /* Classic Rainbow Dome */
					if (r == 0) { hp = 2; kd = 2; }
					if (r == 3 && (c == 2 || c == n - 3)) kd = 3;
					break;
				case 2: /* Checkerboard */
					if (((r + c) & 1) && r >= 1) put = 0;
					if (r <= 1) { hp = 2; kd = 2; }
					if (r == 4 && (c == 2 || c == n - 3)) kd = 3;
					break;
				case 3: /* Twin Wings */
					if (c == mid || c == mid - 1) put = (r <= 1);
					if (r == 0 || c == 0 || c == n - 1) { hp = 2; kd = 2; }
					if (r == 3 && (c == 1 || c == n - 2)) kd = 3;
					break;
				case 4: /* Reactor Core */
					if (r == 1 && (c == 1 || c == n - 2)) put = 0;
					if (r == 4 && (c == 0 || c == n - 1)) put = 0;
					if ((r == 2 || r == 3) && (c == mid || c == mid - 1)) kd = 3;
					else if (r == 0 || r == 5) { hp = 2; kd = 2; }
					break;
				case 5: /* Diamond Star */
					if (abs(r - 2) + abs(c - mid) > 4 && abs(r - 2) + abs(c - (mid - 1)) > 4) put = 0;
					if (r == 2 && (c == mid || c == mid - 1)) kd = 3;
					else if (r == 0 || r == 5) { hp = 2; kd = 2; }
					break;
				case 6: /* Armored Waves */
					if (r == 2 && (c == 2 || c == n - 3)) put = 0;
					if (r == 4 && (c == 1 || c == n - 2)) put = 0;
					if (r == 0 || r == 2 || r == 5) { hp = 2; kd = 2; }
					if (r == 3 && (c == 3 || c == n - 4)) kd = 3;
					break;
				case 7: /* Bomb Chain */
					if ((r == 1 || r == 3) && ((c & 1) == 0)) kd = 3;
					else if (r == 0 || r == 4) { hp = 2; kd = 2; }
					break;
				default: /* 8: Citadel Boss Dome */
					if (r <= 2 || r == 5) { hp = 2; kd = 2; }
					if (r == 3 && (c == 1 || c == mid || c == mid - 1 || c == n - 2)) kd = 3;
					break;
				}
				if (!put) continue;
				gbrk.hp[r][c] = hp;
				gbrk.kind[r][c] = kd;
			}
		}
	}
	brk_reset_ball();
}

static void gbrk_start(int lv, int rnd)
{
	uint32_t rng = gbrk.rng ? gbrk.rng : (uint32_t)(g_ms ^ 0xB2EA0011u);
	memset(&gbrk, 0, sizeof gbrk);
	gbrk.rng = rng;
	gbrk.lives = 3;
	gbrk.last_style = -1;
	brk_load_level(lv, rnd);
}

static void gbrk_init(void)
{
	memset(&gbrk, 0, sizeof gbrk);
	gbrk.rng = (uint32_t)(g_ms ^ 0xB2EA0011u);
	gbrk.lives = 3;
	gbrk.last_style = -1;
	gbrk.state = 0; /* start on level select + random mode screen */
}

static void brk_burst(float x, float y, uint32_t col)
{
	for (int k = 0; k < 6; k++)
		for (int i = 0; i < BRK_PARTS; i++)
			if (!gbrk.parts[i].on) {
				float a = (float)k * GX_PI / 3.f + (float)(gm_rng(&gbrk.rng) % 50) * .01f;
				float sp = 30.f + (float)(gm_rng(&gbrk.rng) % 50);
				gbrk.parts[i] = (GmPart){ 1, x, y, cosf(a) * sp, sinf(a) * sp, .32f, col };
				break;
			}
}

static void brk_damage(int r, int c)
{
	if (r < 0 || r >= BRK_ROWS || c < 0 || c >= brk_row_n[r] || !gbrk.hp[r][c]) return;
	float bx, by, bw, bh;
	brk_rect(r, c, &bx, &by, &bw, &bh);
	int was_bomb = gbrk.kind[r][c] == 3;
	if (gbrk.fire_t > 0.f) gbrk.hp[r][c] = 0;
	else gbrk.hp[r][c]--;
	if (!gbrk.hp[r][c]) {
		gbrk.score += was_bomb ? 40 : 20;
		game_record_best(GAME_BREAKOUT, gbrk.score, 0);
		brk_burst(bx + bw * .5f, by + bh * .5f, brk_themes[gbrk.theme_idx % 5][r]);
		if ((gm_rng(&gbrk.rng) % 6u) == 0) {
			for (int i = 0; i < BRK_PUPS; i++)
				if (!gbrk.pups[i].on) {
					gbrk.pups[i] = (BrkPup){ 1, 1 + (int)(gm_rng(&gbrk.rng) % 4u), bx + bw * .5f, by + bh * .5f, 68.f };
					break;
				}
		}
		if (was_bomb) {
			gbrk.kind[r][c] = 1;
			for (int dr = -1; dr <= 1; dr++)
				for (int dc = -1; dc <= 1; dc++)
					if (dr || dc) brk_damage(r + dr, c + dc);
		}
	}
}

static float brk_ang_from_xy(float x, float y)
{
	float a = atan2f(x - 120.f, -(y - 120.f)) * 180.f / GX_PI;
	if (a < 0.f) a += 360.f;
	return a;
}

static void brk_update_paddle_from_touch(int x, int y)
{
	float dx = (float)x - 120.f;
	float dy = (float)y - 120.f;
	if (dy < 36.f) dy = 48.f; /* smooth horizontal feel even if finger drifts upward */
	float a = atan2f(dx, -dy) * 180.f / GX_PI;
	if (a < 0.f) a += 360.f;
	/* Slight 1.2x angular gain around 180 deg so thumb effortlessly reaches both wall edges */
	a = 180.f + (a - 180.f) * 1.2f;
	float lo = BRK_ARC_MIN + gbrk.pad_half;
	float hi = BRK_ARC_MAX - gbrk.pad_half;
	gbrk.pad_ang = gx_clamp(a, lo, hi);
}

static void gbrk_step(float dt)
{
	for (int i = 0; i < BRK_PARTS; i++) {
		if (!gbrk.parts[i].on) continue;
		gbrk.parts[i].x += gbrk.parts[i].vx * dt;
		gbrk.parts[i].y += gbrk.parts[i].vy * dt;
		gbrk.parts[i].life -= dt;
		if (gbrk.parts[i].life <= 0.f) gbrk.parts[i].on = 0;
	}
	if (gbrk.state == 1) { brk_place_ready_ball(); return; }
	if (gbrk.state != 2) return;

	if (gbrk.wide_t > 0.f) gbrk.wide_t -= dt;
	if (gbrk.fire_t > 0.f) gbrk.fire_t -= dt;
	if (gbrk.shield_t > 0.f) gbrk.shield_t -= dt;
	gbrk.pad_half = gbrk.wide_t > 0.f ? 20.f : 13.5f;
	gbrk.pad_ang = gx_clamp(gbrk.pad_ang, BRK_ARC_MIN + gbrk.pad_half, BRK_ARC_MAX - gbrk.pad_half);

	/* Power-ups drop toward bottom arc */
	for (int i = 0; i < BRK_PUPS; i++) {
		BrkPup *p = &gbrk.pups[i];
		if (!p->on) continue;
		p->y += p->vy * dt;
		float d = hypotf(p->x - 120.f, p->y - 120.f);
		float pa = brk_ang_from_xy(p->x, p->y);
		if (d > 112.f) { p->on = 0; continue; }
		if (d >= BRK_PAD_R - 8.f && d <= BRK_PAD_R + 8.f && fabsf(pa - gbrk.pad_ang) <= gbrk.pad_half + 5.f) {
			if (p->kind == 1) gbrk.wide_t = 10.f;
			else if (p->kind == 3) gbrk.fire_t = 7.f;
			else if (p->kind == 4) gbrk.shield_t = 12.f;
			else if (p->kind == 2) {
				int src = -1;
				for (int b = 0; b < BRK_BALLS; b++) if (gbrk.balls[b].on) { src = b; break; }
				if (src >= 0) {
					BrkBall base = gbrk.balls[src];
					for (int add = 0; add < 2; add++)
						for (int b = 0; b < BRK_BALLS; b++)
							if (!gbrk.balls[b].on) {
								float ang = add == 0 ? .32f : -.32f;
								float ca = cosf(ang), sa = sinf(ang);
								gbrk.balls[b] = (BrkBall){ 1, base.x, base.y, base.vx * ca - base.vy * sa, base.vx * sa + base.vy * ca };
								break;
							}
				}
			}
			p->on = 0;
		}
	}

	/* Balls with 3 sub-steps for airtight circular dome + curved arc paddle physics */
	int alive = 0;
	for (int i = 0; i < BRK_BALLS; i++) {
		BrkBall *b = &gbrk.balls[i];
		if (!b->on) continue;
		float sub = dt / 3.f;
		for (int s = 0; s < 3 && b->on; s++) {
			b->x += b->vx * sub;
			b->y += b->vy * sub;
			float dx = b->x - 120.f, dy = b->y - 120.f, d = sqrtf(dx * dx + dy * dy);
			float bang = brk_ang_from_xy(b->x, b->y);
			int in_gap = bang > BRK_GAP_MIN && bang < BRK_GAP_MAX;
			float rdot = b->vx * dx + b->vy * dy; /* > 0 moving outward */

			/* Curved arc paddle bounce flush with dome wall (zero radial/angular sneak-gap) */
			if ((rdot > -24.f || b->vy > 0.f) && d >= BRK_PAD_R - 7.5f && d <= BRK_WALL_R + 6.f &&
			    fabsf(bang - gbrk.pad_ang) <= gbrk.pad_half + 3.2f) {
				float hit = gx_clamp((bang - gbrk.pad_ang) / gbrk.pad_half, -1.f, 1.f);
				float spd = sqrtf(b->vx * b->vx + b->vy * b->vy);
				if (spd < 144.f) spd = 144.f;
				if (spd > 188.f) spd = 188.f;
				/* Inward normal at pad_ang is (pad_ang + 180) deg; deflect smoothly by hit angle */
				float out_deg = gbrk.pad_ang + 180.f - hit * 42.f;
				float rad = out_deg * GX_PI / 180.f;
				b->vx = sinf(rad) * spd;
				b->vy = -cosf(rad) * spd;
				float nx = dx / (d > 1e-3f ? d : 1.f), ny = dy / (d > 1e-3f ? d : 1.f);
				b->x = 120.f + nx * (BRK_PAD_R - 8.5f);
				b->y = 120.f + ny * (BRK_PAD_R - 8.5f);
			}
			/* Circular dome wall bounce (upper/side 264 deg, or full 360 deg with shield) */
			else if (d > BRK_WALL_R - 3.f && (!in_gap || gbrk.shield_t > 0.f)) {
				float nx = dx / (d > 1e-3f ? d : 1.f), ny = dy / (d > 1e-3f ? d : 1.f);
				if (rdot > 0.f) {
					float dot = b->vx * nx + b->vy * ny;
					b->vx -= 2.f * dot * nx;
					b->vy -= 2.f * dot * ny;
					if (fabsf(b->vy) < 34.f) b->vy = b->vy < 0.f ? -34.f : 34.f;
				}
				b->x = 120.f + nx * (BRK_WALL_R - 3.4f);
				b->y = 120.f + ny * (BRK_WALL_R - 3.4f);
			}
			/* Dropped out of bottom gap past paddle outer capture radius */
			else if (d > BRK_WALL_R + 7.f && in_gap) {
				b->on = 0; break;
			}

			/* Wall end-cap bumpers at BRK_GAP_MIN / BRK_GAP_MAX to prevent lip skimming */
			if (b->on && d > BRK_WALL_R - 14.f) {
				static const float caps[2] = { BRK_GAP_MIN, BRK_GAP_MAX };
				for (int k = 0; k < 2; k++) {
					float crad = caps[k] * GX_PI / 180.f;
					float cx = 120.f + sinf(crad) * (BRK_WALL_R - 1.f);
					float cy = 120.f - cosf(crad) * (BRK_WALL_R - 1.f);
					float ex = b->x - cx, ey = b->y - cy, ed = sqrtf(ex * ex + ey * ey);
					if (ed < 7.5f && ed > 1e-3f) {
						float enx = ex / ed, eny = ey / ed;
						float edot = b->vx * enx + b->vy * eny;
						if (edot < 0.f) {
							b->vx -= 2.f * edot * enx;
							b->vy -= 2.f * edot * eny;
						}
						/* Gently nudge away from outer lip toward arena center */
						float spd = sqrtf(b->vx * b->vx + b->vy * b->vy);
						if (spd < 144.f) spd = 144.f;
						float ix = (120.f - b->x), iy = (120.f - b->y);
						float id = sqrtf(ix * ix + iy * iy);
						if (id > 1.f) {
							b->vx = b->vx * .75f + (ix / id) * spd * .25f;
							b->vy = b->vy * .75f + (iy / id) * spd * .25f;
							float ns = sqrtf(b->vx * b->vx + b->vy * b->vy);
							if (ns > 1.f) { b->vx = b->vx / ns * spd; b->vy = b->vy / ns * spd; }
						}
						b->x = cx + enx * 7.8f;
						b->y = cy + eny * 7.8f;
					}
				}
			}

			/* Brick collisions */
			for (int r = 0; r < BRK_ROWS; r++) {
				int n = brk_row_n[r];
				for (int col = 0; col < n; col++) {
					if (!gbrk.hp[r][col]) continue;
					float rx, ry, rw, rh;
					brk_rect(r, col, &rx, &ry, &rw, &rh);
					if (b->x + 3.5f > rx && b->x - 3.5f < rx + rw && b->y + 3.5f > ry && b->y - 3.5f < ry + rh) {
						if (gbrk.fire_t <= 0.f) {
							float ox = fminf(b->x + 3.5f - rx, rx + rw - (b->x - 3.5f));
							float oy = fminf(b->y + 3.5f - ry, ry + rh - (b->y - 3.5f));
							if (ox < oy) b->vx = -b->vx; else b->vy = -b->vy;
						}
						brk_damage(r, col);
						goto next_sub;
					}
				}
			}
		next_sub:;
		}
		if (b->on) alive++;
	}
	if (!alive) {
		gbrk.lives--;
		if (gbrk.lives <= 0) gbrk.state = 4;
		else brk_reset_ball();
		return;
	}
	int left = 0;
	for (int r = 0; r < BRK_ROWS; r++)
		for (int c = 0; c < brk_row_n[r]; c++)
			if (gbrk.hp[r][c]) left++;
	if (!left) {
		gbrk.score += 200;
		game_record_best(GAME_BREAKOUT, gbrk.score, 0);
		brk_load_level(gbrk.level + 1, gbrk.random_mode);
	}
}

static void gbrk_touch(int type, int x, int y)
{
	if (gbrk.state == 0) {
		if (type == GM_UP) {
			if (y < 48) { game_close(); return; }
			/* 2x4 stage buttons (x=43..197, y=64..132) */
			for (int i = 0; i < 8; i++) {
				int r = i / 4, c = i % 4;
				int bx = 43 + c * 40, by = 64 + r * 36;
				if (gm_in(x, y, bx, by, 34, 30)) { gbrk_start(i + 1, 0); return; }
			}
			/* Random free mode pill */
			if (gm_in(x, y, 50, 142, 140, 34)) { gbrk_start(1, 1); return; }
		}
		return;
	}
	if (gbrk.state == 3 || gbrk.state == 4) {
		gbrk.dragging = 0;
		if (type == GM_UP) {
			int three = gbrk.state == 3;
			int b = gm_modal_hit(x, y, three);
			if (three) {
				if (b == 1) gbrk.state = 2;
				else if (b == 2) gbrk.state = 0; /* back to stage select */
				else if (b == 3) game_close();
			} else {
				if (b == 1) gbrk_start(gbrk.random_mode ? 1 : gbrk.level, gbrk.random_mode);
				else if (b == 2) gbrk.state = 0;
			}
		}
		return;
	}
	if (type == GM_DOWN) {
		if (y < 40) { gbrk.state = 3; return; }
		gbrk.dragging = 1;
		brk_update_paddle_from_touch(x, y);
		if (gbrk.state == 1) { brk_place_ready_ball(); gbrk.state = 2; }
	} else if (type == GM_MOVE && gbrk.dragging) {
		brk_update_paddle_from_touch(x, y);
	} else if (type == GM_UP) {
		gbrk.dragging = 0;
	}
}

static void gbrk_render(Cv *c)
{
	char b[48];
	gm_grad_bg(c, 0x0A1222, 0x060A12);

	if (gbrk.state == 0) {
		/* Circular Stage Select + Random Free Mode */
		TXTC(c, FN16, 124, 34, "打砖块", C_TXT);
		gx_line(c, 86.f, 24.f, 80.f, 29.f, 2.f, C_DIM, 255);
		gx_line(c, 80.f, 29.f, 86.f, 34.f, 2.f, C_DIM, 255);
		snprintf(b, sizeof b, "最高 %d", game_best[GAME_BREAKOUT]);
		TXTC(c, FN12, 120, 52, b, 0xFACC15);
		for (int i = 0; i < 8; i++) {
			int r = i / 4, col = i % 4;
			float bx = (float)(43 + col * 40), by = (float)(64 + r * 36);
			uint32_t ac = brk_themes[i % 5][r ? 4 : 0];
			gx_rrect(c, bx, by, 34.f, 30.f, 10.f, ac, 34);
			gx_rrect_line(c, bx, by, 34.f, 30.f, 10.f, 1.1f, ac, 150);
			snprintf(b, sizeof b, "%d", i + 1);
			TXTM(c, FN14, (int)(bx + 17.f), (int)(by + 15.f), b, C_TXT);
		}
		gm_btn(c, 52.f, 144.f, 136.f, 32.f, TH()->b, 64, TH()->b, 175, FN14, "随机自由模式", C_TXT);
		TXTC(c, FN12, 120, 196, "选关或随机开局", C_DIM);
		return;
	}

	/* Glowing circular upper dome wall + end-cap bumpers + flush bottom curved paddle rail */
	gx_arc(c, 120.f, 120.f, BRK_WALL_R + 1.5f, 2.2f, -BRK_GAP_MIN, BRK_GAP_MIN, TH()->b, 92, 1);
	{
		float r1 = BRK_GAP_MIN * GX_PI / 180.f, r2 = BRK_GAP_MAX * GX_PI / 180.f;
		gx_circle(c, 120.f + sinf(r1) * (BRK_WALL_R - 1.f), 120.f - cosf(r1) * (BRK_WALL_R - 1.f), 3.6f, TH()->b, 220);
		gx_circle(c, 120.f + sinf(r2) * (BRK_WALL_R - 1.f), 120.f - cosf(r2) * (BRK_WALL_R - 1.f), 3.6f, TH()->b, 220);
	}
	gx_arc(c, 120.f, 120.f, BRK_PAD_R, 2.f, BRK_ARC_MIN, BRK_ARC_MAX, C_CARD, 30, 1);

	/* Top HUD */
	if (gbrk.random_mode) snprintf(b, sizeof b, "自由%d", gbrk.level);
	else snprintf(b, sizeof b, "第%d关", gbrk.level);
	TXTR(c, FN12, 108, 34, b, C_DIM);
	snprintf(b, sizeof b, "%d", gbrk.score);
	TXT(c, FN12, 114, 34, b, 0xFACC15);
	for (int i = 0; i < gbrk.lives && i < 5; i++)
		gx_circle(c, 149.f + (float)i * 7.f, 30.f, 2.4f, 0xF87171, 255);

	/* Dome bricks */
	for (int r = 0; r < BRK_ROWS; r++)
		for (int col = 0; col < brk_row_n[r]; col++) {
			if (!gbrk.hp[r][col]) continue;
			float rx, ry, rw, rh;
			brk_rect(r, col, &rx, &ry, &rw, &rh);
			uint32_t col32 = gbrk.kind[r][col] == 3 ? 0xEF4444 : brk_themes[gbrk.theme_idx % 5][r];
			gx_rrect(c, rx, ry, rw, rh, 2.5f, col32, 255);
			if (gbrk.hp[r][col] > 1) gx_rrect_line(c, rx + .6f, ry + .6f, rw - 1.2f, rh - 1.2f, 2.f, 1.2f, 0xFFFFFF, 190);
			else if (gbrk.kind[r][col] == 3) gx_circle(c, rx + rw * .5f, ry + rh * .5f, 2.2f, 0xFACC15, 255);
		}
	/* Power-ups */
	static const char *const plab[5] = { "", "W", "3X", "F", "S" };
	static const uint32_t pcol[5] = { 0, 0x38D0FF, 0x4ADE80, 0xFB923C, 0xA78BFA };
	for (int i = 0; i < BRK_PUPS; i++) {
		if (!gbrk.pups[i].on) continue;
		gx_rrect(c, gbrk.pups[i].x - 9.f, gbrk.pups[i].y - 5.f, 18.f, 10.f, 5.f, pcol[gbrk.pups[i].kind], 255);
		TXTM(c, FN12, (int)gbrk.pups[i].x, (int)gbrk.pups[i].y, plab[gbrk.pups[i].kind], 0x0B1220);
	}
	/* Balls + ready aim ray */
	if (gbrk.state == 1) {
		float rad = gbrk.pad_ang * GX_PI / 180.f;
		for (int k = 1; k <= 4; k++) {
			float rr = BRK_PAD_R - 14.f - (float)k * 9.f;
			gx_circle(c, 120.f + sinf(rad) * rr, 120.f - cosf(rad) * rr, 1.5f, TH()->a, 170 - k * 25);
		}
	}
	for (int i = 0; i < BRK_BALLS; i++) {
		if (!gbrk.balls[i].on) continue;
		uint32_t glow = gbrk.fire_t > 0.f ? 0xFB923C : TH()->a;
		gx_circle(c, gbrk.balls[i].x, gbrk.balls[i].y, 5.2f, glow, 90);
		gx_circle(c, gbrk.balls[i].x, gbrk.balls[i].y, 3.2f, gbrk.fire_t > 0.f ? 0xFACC15 : 0xFFFFFF, 255);
	}
	/* Particles */
	for (int i = 0; i < BRK_PARTS; i++) {
		if (!gbrk.parts[i].on) continue;
		int a = (int)(gx_clamp(gbrk.parts[i].life / .32f, 0.f, 1.f) * 255.f);
		gx_circle(c, gbrk.parts[i].x, gbrk.parts[i].y, 1.8f, gbrk.parts[i].col, a);
	}
	/* Curved arc launcher paddle hugging the circular bezel! */
	gx_arc(c, 120.f, 120.f, BRK_PAD_R, 8.f, gbrk.pad_ang - gbrk.pad_half, gbrk.pad_ang + gbrk.pad_half, TH()->a, 255, 1);
	gx_arc(c, 120.f, 120.f, BRK_PAD_R - 1.4f, 2.2f, gbrk.pad_ang - gbrk.pad_half + 2.f, gbrk.pad_ang + gbrk.pad_half - 2.f, 0xFFFFFF, 190, 1);
	if (gbrk.shield_t > 0.f)
		gx_arc(c, 120.f, 120.f, BRK_WALL_R + 1.f, 2.5f, BRK_GAP_MIN, BRK_GAP_MAX, C_OK, 200, 1);
	if (gbrk.state == 1)
		TXTC(c, FN12, 120, 154, "沿弧拖动发球", C_DIM);

	if (gbrk.state == 3) {
		snprintf(b, sizeof b, "%s%d · 得分 %d", gbrk.random_mode ? "自由" : "第", gbrk.level, gbrk.score);
		gm_modal_draw(c, "暂停", b, "继续", TH()->a, "返回选关", C_CARD, "退出", C_CARD);
	} else if (gbrk.state == 4) {
		snprintf(b, sizeof b, "得分 %d · 最高 %d", gbrk.score, game_best[GAME_BREAKOUT]);
		gm_modal_draw(c, "游戏结束", b, "再来一局", TH()->a, "返回选关", C_CARD, NULL, 0);
	}
}

/* ================================================================== 5. Minesweeper (Large Touch-Friendly Grid) */
#define MN_MAX 8

static struct {
	int state; /* 0=play, 1=paused, 2=won, 3=lost */
	int diff;  /* 0=6x6(6, 24px), 1=7x7(10, 21px), 2=8x8(14, 19px) */
	int n, total_mines, flag_mode, generated, revealed, flags;
	float elapsed;
	uint8_t mine[MN_MAX][MN_MAX], adj[MN_MAX][MN_MAX], vis[MN_MAX][MN_MAX]; /* vis: 0=hid, 1=rev, 2=flag */
	int boom_r, boom_c;
	int down, pr, pc, long_done;
	float hold_t;
	uint32_t rng;
} gmn;

static void gmn_setup(int diff)
{
	static const int ns[3] = { 6, 7, 8 };
	static const int ms[3] = { 6, 10, 14 };
	memset(&gmn, 0, sizeof gmn);
	gmn.diff = (diff % 3 + 3) % 3;
	gmn.n = ns[gmn.diff];
	gmn.total_mines = ms[gmn.diff];
	gmn.boom_r = gmn.boom_c = -1;
	gmn.pr = gmn.pc = -1;
	gmn.rng = (uint32_t)(g_ms ^ 0x412E5001u);
}

static void gmn_init(void) { gmn_setup(gmn.diff); }

static void gmn_gen(int sr, int sc)
{
	int placed = 0;
	while (placed < gmn.total_mines) {
		int r = (int)(gm_rng(&gmn.rng) % (uint32_t)gmn.n);
		int c = (int)(gm_rng(&gmn.rng) % (uint32_t)gmn.n);
		if (gmn.mine[r][c] || (abs(r - sr) <= 1 && abs(c - sc) <= 1)) continue;
		gmn.mine[r][c] = 1;
		placed++;
	}
	for (int r = 0; r < gmn.n; r++)
		for (int c = 0; c < gmn.n; c++) {
			int cnt = 0;
			for (int dr = -1; dr <= 1; dr++)
				for (int dc = -1; dc <= 1; dc++) {
					int nr = r + dr, nc = c + dc;
					if (nr >= 0 && nr < gmn.n && nc >= 0 && nc < gmn.n && gmn.mine[nr][nc]) cnt++;
				}
			gmn.adj[r][c] = (uint8_t)cnt;
		}
	gmn.generated = 1;
}

static void gmn_reveal(int r, int c)
{
	if (r < 0 || r >= gmn.n || c < 0 || c >= gmn.n || gmn.vis[r][c] != 0) return;
	if (!gmn.generated) gmn_gen(r, c);
	if (gmn.mine[r][c]) {
		gmn.vis[r][c] = 1;
		gmn.boom_r = r; gmn.boom_c = c;
		gmn.state = 3;
		return;
	}
	uint8_t qr[64], qc[64];
	int qh = 0, qt = 0;
	gmn.vis[r][c] = 1; gmn.revealed++;
	qr[qt] = (uint8_t)r; qc[qt] = (uint8_t)c; qt++;
	while (qh < qt) {
		int cr = qr[qh], cc = qc[qh]; qh++;
		if (gmn.adj[cr][cc] != 0) continue;
		for (int dr = -1; dr <= 1; dr++)
			for (int dc = -1; dc <= 1; dc++) {
				int nr = cr + dr, nc = cc + dc;
				if (nr < 0 || nr >= gmn.n || nc < 0 || nc >= gmn.n) continue;
				if (gmn.vis[nr][nc] == 0 && !gmn.mine[nr][nc]) {
					gmn.vis[nr][nc] = 1; gmn.revealed++;
					qr[qt] = (uint8_t)nr; qc[qt] = (uint8_t)nc; qt++;
				}
			}
	}
	if (gmn.revealed >= gmn.n * gmn.n - gmn.total_mines) {
		gmn.state = 2;
		int sec = (int)gmn.elapsed;
		if (sec < 1) sec = 1;
		game_record_best(GAME_MINES, sec, 1);
	}
}

static void gmn_toggle_flag(int r, int c)
{
	if (r < 0 || r >= gmn.n || c < 0 || c >= gmn.n || gmn.vis[r][c] == 1) return;
	if (gmn.vis[r][c] == 2) { gmn.vis[r][c] = 0; gmn.flags--; }
	else { gmn.vis[r][c] = 2; gmn.flags++; }
}

static void gmn_chord(int r, int c)
{
	if (gmn.vis[r][c] != 1 || gmn.adj[r][c] == 0) return;
	int fl = 0;
	for (int dr = -1; dr <= 1; dr++)
		for (int dc = -1; dc <= 1; dc++) {
			int nr = r + dr, nc = c + dc;
			if (nr >= 0 && nr < gmn.n && nc >= 0 && nc < gmn.n && gmn.vis[nr][nc] == 2) fl++;
		}
	if (fl != gmn.adj[r][c]) return;
	for (int dr = -1; dr <= 1; dr++)
		for (int dc = -1; dc <= 1; dc++) {
			int nr = r + dr, nc = c + dc;
			if (nr >= 0 && nr < gmn.n && nc >= 0 && nc < gmn.n && gmn.vis[nr][nc] == 0) gmn_reveal(nr, nc);
		}
}

static void gmn_geom(int *ox, int *oy, int *cell)
{
	/* Inscribed square fits inside 216 px round window (max side ~152 px):
	 * 6x6 -> 24px (144x144), 7x7 -> 21px (147x147), 8x8 -> 19px (152x152) */
	*cell = gmn.n == 6 ? 24 : (gmn.n == 7 ? 21 : 19);
	int side = gmn.n * (*cell);
	*ox = 120 - side / 2;
	*oy = 116 - side / 2;
}

static void gmn_step(float dt)
{
	if (gmn.state != 0) return;
	if (gmn.generated) gmn.elapsed += dt;
	if (gmn.down && !gmn.long_done && gmn.pr >= 0) {
		gmn.hold_t += dt;
		if (gmn.hold_t >= 0.38f) {
			gmn.long_done = 1;
			gmn_toggle_flag(gmn.pr, gmn.pc);
		}
	}
}

static void gmn_touch(int type, int x, int y)
{
	if (gmn.state != 0) {
		gmn.down = 0;
		if (type == GM_UP) {
			int three = gmn.state == 1;
			int b = gm_modal_hit(x, y, three);
			if (three) {
				if (b == 1) gmn.state = 0;
				else if (b == 2) gmn_setup((gmn.diff + 1) % 3);
				else if (b == 3) game_close();
			} else {
				if (b == 1) gmn_init();
				else if (b == 2) game_close();
			}
		}
		return;
	}
	int ox, oy, cell;
	gmn_geom(&ox, &oy, &cell);
	if (type == GM_DOWN) {
		gmn.down = 1; gmn.hold_t = 0.f; gmn.long_done = 0;
		gmn.pr = gmn.pc = -1;
		int col = (x - ox) / cell, row = (y - oy) / cell;
		if (x >= ox && y >= oy && col >= 0 && col < gmn.n && row >= 0 && row < gmn.n) {
			gmn.pr = row; gmn.pc = col;
		}
	} else if (type == GM_UP && gmn.down) {
		gmn.down = 0;
		if (gmn.long_done) return;
		if (y < 38) { gmn.state = 1; return; }
		if (gm_in(x, y, 56, 194, 60, 28)) { gmn.flag_mode = 0; return; }
		if (gm_in(x, y, 124, 194, 60, 28)) { gmn.flag_mode = 1; return; }
		if (gmn.pr >= 0 && gmn.pc >= 0) {
			if (gmn.vis[gmn.pr][gmn.pc] == 1) gmn_chord(gmn.pr, gmn.pc);
			else if (gmn.flag_mode) gmn_toggle_flag(gmn.pr, gmn.pc);
			else gmn_reveal(gmn.pr, gmn.pc);
		}
	}
}

static void gmn_render(Cv *c)
{
	static const uint32_t ncol[9] = {
		0, 0x38D0FF, 0x4ADE80, 0xF87171, 0xA78BFA, 0xFB923C, 0x2DD4BF, 0xF472B6, 0xE2E8F0
	};
	char b[48];
	int ox, oy, cell;
	gmn_geom(&ox, &oy, &cell);
	gm_grad_bg(c, 0x0C1422, 0x070C15);

	int left = gmn.total_mines - gmn.flags;
	snprintf(b, sizeof b, "雷 %02d", left < 0 ? 0 : left);
	TXTR(c, FN12, 114, 33, b, C_BAD);
	int sec = (int)gmn.elapsed;
	snprintf(b, sizeof b, "%02d:%02d", sec / 60, sec % 60);
	TXT(c, FN12, 126, 33, b, C_TXT);

	const UiFont *nf = cell >= 21 ? FN14 : FN12;
	for (int r = 0; r < gmn.n; r++)
		for (int col = 0; col < gmn.n; col++) {
			float x = (float)(ox + col * cell) + 1.f;
			float y = (float)(oy + r * cell) + 1.f;
			float sz = (float)cell - 2.f;
			int v = gmn.vis[r][col];
			int show_mine = gmn.state == 3 && gmn.mine[r][col];
			if (v == 1 || show_mine) {
				uint32_t bg = (r == gmn.boom_r && col == gmn.boom_c) ? 0x7F1D1D : 0x121C2C;
				gx_rrect(c, x, y, sz, sz, 4.f, bg, 255);
				if (gmn.mine[r][col]) {
					float mx = x + sz * .5f, my = y + sz * .5f;
					gx_circle(c, mx, my, sz * .26f, C_BAD, 255);
					gx_line(c, mx - sz * .35f, my, mx + sz * .35f, my, 1.5f, C_BAD, 255);
					gx_line(c, mx, my - sz * .35f, mx, my + sz * .35f, 1.5f, C_BAD, 255);
					gx_circle(c, mx - 1.5f, my - 1.5f, 1.3f, 0xFFFFFF, 220);
				} else if (gmn.adj[r][col] > 0) {
					char num[2] = { (char)('0' + gmn.adj[r][col]), 0 };
					TXTM(c, nf, (int)(x + sz * .5f), (int)(y + sz * .5f), num, ncol[gmn.adj[r][col]]);
				}
			} else if (v == 2) {
				gx_rrect(c, x, y, sz, sz, 4.f, 0x3D2532, 255);
				gx_rrect_line(c, x, y, sz, sz, 4.f, 1.f, C_BAD, 195);
				float fx = x + sz * .5f, fy = y + sz * .5f, fs = sz / 18.f;
				gx_line(c, fx - 2.2f * fs, fy - 4.5f * fs, fx - 2.2f * fs, fy + 4.5f * fs, 1.4f, C_TXT, 255);
				gx_tri(c, fx - 1.6f * fs, fy - 4.5f * fs, fx + 4.4f * fs, fy - 1.5f * fs, fx - 1.6f * fs, fy + 1.2f * fs, C_BAD, 255);
			} else {
				gx_rrect(c, x, y, sz, sz, 4.f, 0x2A3A54, 255);
				gx_rrect_line(c, x, y, sz, sz, 4.f, .9f, 0x526A8E, 145);
			}
		}

	gm_btn(c, 62.f, 197.f, 54.f, 20.f, gmn.flag_mode ? C_CARD : TH()->a, gmn.flag_mode ? 22 : 68,
	       gmn.flag_mode ? C_CARD : TH()->a, gmn.flag_mode ? 34 : 150, FN12, "挖雷", gmn.flag_mode ? C_DIM : C_TXT);
	gm_btn(c, 124.f, 197.f, 54.f, 20.f, gmn.flag_mode ? C_BAD : C_CARD, gmn.flag_mode ? 70 : 22,
	       gmn.flag_mode ? C_BAD : C_CARD, gmn.flag_mode ? 160 : 34, FN12, "插旗", gmn.flag_mode ? C_TXT : C_DIM);

	if (gmn.state == 1) {
		static const char *const dcur[3] = { "当前: 简单 6x6", "当前: 标准 7x7", "当前: 困难 8x8" };
		static const char *const dnxt[3] = { "切换 7x7", "切换 8x8", "切回 6x6" };
		gm_modal_draw(c, "暂停", dcur[gmn.diff], "继续", TH()->a, dnxt[gmn.diff], C_CARD, "退出", C_CARD);
	} else if (gmn.state == 2) {
		snprintf(b, sizeof b, "用时 %d秒 · 最快 %d秒", (int)gmn.elapsed, game_best[GAME_MINES]);
		gm_modal_draw(c, "排雷成功", b, "再来一局", C_OK, "退出", C_CARD, NULL, 0);
	} else if (gmn.state == 3) {
		snprintf(b, sizeof b, "已揭开 %d 格", gmn.revealed);
		gm_modal_draw(c, "踩雷了", b, "再来一局", C_BAD, "退出", C_CARD, NULL, 0);
	}
}

/* ================================================================== 6. Flappy Bird (Authentic Classic Pixel Bird) */
#define FLP_PIPES 3
#define FLP_PARTS 20

typedef struct {
	int on, scored, coin_on;
	float x, gap_y, gap_h, coin_y, phase, amp;
} FlpPipe;

static struct {
	int state; /* 0=ready, 1=play, 2=paused, 3=over */
	int score;
	float by, bvy, wing_t, ground_x, sky_x, elapsed, dead_lock;
	FlpPipe pipes[FLP_PIPES];
	GmPart parts[FLP_PARTS];
	uint32_t rng;
} gflp;

/* Classic 17x12 Flappy Bird pixel-art sprite (K=outline, Y=yellow, L=light yellow,
 * O=orange belly, W=white eye/wing, B=pupil, R=coral-red beak). Drawn crisp 1:1 with 1px steps. */
static void flp_draw_pixel_bird(Cv *c, int cx, int cy, int wing_frame, int dead)
{
	static const char *const sp_mid[12] = {
		"......KKKKKK.....",
		"....KKLLLLKWK....",
		"...KLLYYYYKWWK...",
		".KKKKYYYYKWWBWK..",
		"KWWWWKYYYKWWBWK..",
		"KWLLWKYYYYKWWK...",
		"KWWWWKYYYYKKKKKK.",
		".KKKKYYYYKRRRRRRK",
		"..KYYYYYKRRKKKKK.",
		"...KOOOOOKRRRRRK.",
		"....KKOOOOKKKKK..",
		"......KKKK......."
	};
	static const char *const sp_up[12] = {
		"......KKKKKK.....",
		"....KKLLLLKWK....",
		".KKKKLYYYYKWWK...",
		"KWWWWKYYYKWWBWK..",
		"KWLLWKYYYKWWBWK..",
		".KKKKYYYYYKWWK...",
		"..KYYYYYYYKKKKKK.",
		"..KYYYYYYKRRRRRRK",
		"..KYYYYYKRRKKKKK.",
		"...KOOOOOKRRRRRK.",
		"....KKOOOOKKKKK..",
		"......KKKK......."
	};
	static const char *const sp_dn[12] = {
		"......KKKKKK.....",
		"....KKLLLLKWK....",
		"...KLLYYYYKWWK...",
		"...KYYYYYKWWBWK..",
		"..KYYYYYYKWWBWK..",
		".KKKKYYYYYKWWK...",
		"KWWWWKYYYYKKKKKK.",
		"KWLLWKYYYKRRRRRRK",
		".KKKKYYYKRRKKKKK.",
		"...KOOOOOKRRRRRK.",
		"....KKOOOOKKKKK..",
		"......KKKK......."
	};
	const char *const *sp = wing_frame == 1 ? sp_up : (wing_frame == 2 ? sp_dn : sp_mid);
	/* 17x12 sprite -> ox, oy centered at (cx, cy) */
	int ox = cx - 9, oy = cy - 6;
	for (int r = 0; r < 12; r++) {
		for (int col = 0; col < 17; col++) {
			char ch = sp[r][col];
			if (ch == '.') continue;
			uint32_t col32;
			switch (ch) {
			case 'K': col32 = 0x1A1614; break;
			case 'Y': col32 = dead ? 0xEF4444 : 0xFACC15; break;
			case 'L': col32 = dead ? 0xFCA5A5 : 0xFEF08A; break;
			case 'O': col32 = dead ? 0xB91C1C : 0xEA580C; break;
			case 'W': col32 = 0xFFFFFF; break;
			case 'B': col32 = 0x0F172A; break;
			case 'R': col32 = 0xF94C26; break;
			default:  continue;
			}
			/* Draw slight 1.25x crisp pixel pitch (21x15 px total) by widening every 4th col/row for authentic chunky pixel look */
			int x0 = ox + (col * 5) / 4, x1 = ox + ((col + 1) * 5) / 4;
			int y0 = oy + (r * 5) / 4,   y1 = oy + ((r + 1) * 5) / 4;
			gx_rect(c, x0, y0, x1 - x0, y1 - y0, col32, 255);
		}
	}
}

static void flp_spawn_pipe(FlpPipe *p, float x)
{
	p->on = 1;
	p->scored = 0;
	p->x = x;
	p->gap_h = gflp.score >= 15 ? 48.f : (gflp.score >= 6 ? 53.f : 58.f);
	p->gap_y = 84.f + (float)(gm_rng(&gflp.rng) % 68u);
	p->amp = gflp.score >= 8 ? 10.f : 0.f;
	p->phase = (float)(gm_rng(&gflp.rng) % 628u) * .01f;
	p->coin_on = (gm_rng(&gflp.rng) % 2u) == 0;
	p->coin_y = p->gap_y;
}

static void gflp_init(void)
{
	memset(&gflp, 0, sizeof gflp);
	gflp.rng = (uint32_t)(g_ms ^ 0xF1A99123u);
	gflp.by = 116.f;
	for (int i = 0; i < FLP_PIPES; i++)
		flp_spawn_pipe(&gflp.pipes[i], 235.f + (float)i * 98.f);
}

static void flp_burst(float x, float y, uint32_t col)
{
	for (int k = 0; k < 8; k++)
		for (int i = 0; i < FLP_PARTS; i++)
			if (!gflp.parts[i].on) {
				float a = (float)k * GX_PI * .25f;
				float sp = 24.f + (float)(gm_rng(&gflp.rng) % 42);
				gflp.parts[i] = (GmPart){ 1, x, y, cosf(a) * sp, sinf(a) * sp, .35f, col };
				break;
			}
}

static void gflp_flap(void)
{
	if (gflp.state == 0) gflp.state = 1;
	gflp.bvy = -175.f;
	gflp.wing_t = 0.18f;
	flp_burst(84.f, gflp.by + 3.f, 0xFEF08A);
}

static void gflp_step(float dt)
{
	for (int i = 0; i < FLP_PARTS; i++) {
		if (!gflp.parts[i].on) continue;
		gflp.parts[i].x += gflp.parts[i].vx * dt;
		gflp.parts[i].y += gflp.parts[i].vy * dt;
		gflp.parts[i].life -= dt;
		if (gflp.parts[i].life <= 0.f) gflp.parts[i].on = 0;
	}
	if (gflp.state == 3 && gflp.dead_lock > 0.f) gflp.dead_lock -= dt;
	if (gflp.state == 0) {
		gflp.elapsed += dt;
		gflp.by = 114.f + sinf(gflp.elapsed * 4.5f) * 6.f;
		gflp.ground_x = fmodf(gflp.ground_x + 48.f * dt, 24.f);
		return;
	}
	if (gflp.state != 1) return;

	gflp.elapsed += dt;
	if (gflp.wing_t > 0.f) gflp.wing_t -= dt;
	gflp.bvy += 490.f * dt;
	if (gflp.bvy > 260.f) gflp.bvy = 260.f;
	gflp.by += gflp.bvy * dt;
	gflp.ground_x = fmodf(gflp.ground_x + 74.f * dt, 24.f);
	gflp.sky_x = fmodf(gflp.sky_x + 18.f * dt, 160.f);

	const float bx = 94.f, brx = 8.f, bry = 6.f;
	if (gflp.by + bry >= 194.f || gflp.by - bry <= 18.f) {
		gflp.state = 3; gflp.dead_lock = 0.4f;
		flp_burst(bx, gflp.by, C_BAD);
		return;
	}
	for (int i = 0; i < FLP_PIPES; i++) {
		FlpPipe *p = &gflp.pipes[i];
		p->x -= 74.f * dt;
		float gy = p->gap_y + (p->amp > 0.f ? sinf(gflp.elapsed * 2.2f + p->phase) * p->amp : 0.f);
		if (p->coin_on) {
			float cx = p->x + 14.f, cy = gy;
			if (fabsf(bx - cx) < 13.f && fabsf(gflp.by - cy) < 12.f) {
				p->coin_on = 0;
				gflp.score += 2;
				game_record_best(GAME_FLAPPY, gflp.score, 0);
				flp_burst(cx, cy, 0xFACC15);
			}
		}
		if (!p->scored && p->x + 28.f < bx) {
			p->scored = 1;
			gflp.score++;
			game_record_best(GAME_FLAPPY, gflp.score, 0);
		}
		if (bx + brx > p->x && bx - brx < p->x + 28.f) {
			if (gflp.by - bry < gy - p->gap_h * .5f || gflp.by + bry > gy + p->gap_h * .5f) {
				gflp.state = 3; gflp.dead_lock = 0.4f;
				flp_burst(bx, gflp.by, C_BAD);
				return;
			}
		}
		if (p->x < -36.f) {
			float max_x = 0.f;
			for (int j = 0; j < FLP_PIPES; j++) if (gflp.pipes[j].x > max_x) max_x = gflp.pipes[j].x;
			flp_spawn_pipe(p, max_x + 98.f);
		}
	}
}

static void gflp_touch(int type, int x, int y)
{
	if (gflp.state == 2 || gflp.state == 3) {
		if (type == GM_UP && gflp.dead_lock <= 0.f) {
			int three = gflp.state == 2;
			int b = gm_modal_hit(x, y, three);
			if (three) {
				if (b == 1) gflp.state = 1;
				else if (b == 2) gflp_init();
				else if (b == 3) game_close();
			} else {
				if (b == 1) gflp_init();
				else if (b == 2) game_close();
			}
		}
		return;
	}
	if (type == GM_DOWN) {
		if (y < 42 && x >= 152) { gflp.state = 2; return; }
		gflp_flap();
	}
}

static void gflp_render(Cv *c)
{
	char b[48];
	gm_grad_bg(c, 0x18345C, 0x0B1830);
	/* Scrolling skyline silhouettes */
	static const int bld[6][3] = { {0, 22, 44}, {26, 18, 60}, {50, 26, 36}, {82, 20, 54}, {108, 24, 42}, {136, 20, 58} };
	for (int rep = 0; rep < 3; rep++)
		for (int i = 0; i < 6; i++) {
			int x = rep * 160 + bld[i][0] - (int)gflp.sky_x;
			gx_rect(c, x, 194 - bld[i][2], bld[i][1], bld[i][2], 0x122644, 255);
		}
	/* Neon pipes */
	for (int i = 0; i < FLP_PIPES; i++) {
		const FlpPipe *p = &gflp.pipes[i];
		float gy = p->gap_y + (p->amp > 0.f ? sinf(gflp.elapsed * 2.2f + p->phase) * p->amp : 0.f);
		float top_h = gy - p->gap_h * .5f;
		float bot_y = gy + p->gap_h * .5f;
		if (top_h > 0.f) {
			gx_rrect(c, p->x, -4.f, 28.f, top_h + 4.f, 3.f, 0x22C55E, 255);
			gx_rrect(c, p->x - 3.f, top_h - 9.f, 34.f, 9.f, 3.f, 0x4ADE80, 255);
		}
		if (bot_y < 194.f) {
			gx_rrect(c, p->x, bot_y, 28.f, 196.f - bot_y, 3.f, 0x22C55E, 255);
			gx_rrect(c, p->x - 3.f, bot_y, 34.f, 9.f, 3.f, 0x4ADE80, 255);
		}
		if (p->coin_on) {
			gx_circle(c, p->x + 14.f, gy, 5.2f, 0xFACC15, 255);
			gx_circle(c, p->x + 14.f, gy, 2.5f, 0xFEF08A, 255);
		}
	}
	/* Scrolling ground strip */
	gx_rect(c, 0, 194, SCREEN, SCREEN - 194, 0x142A3E, 255);
	gx_rect(c, 0, 194, SCREEN, 2, TH()->a, 255);
	for (int gx = -(int)gflp.ground_x; gx < SCREEN; gx += 24)
		gx_line(c, (float)gx, 197.f, (float)(gx + 8), 210.f, 2.f, 0x1E3A54, 255);

	/* Particles */
	for (int i = 0; i < FLP_PARTS; i++) {
		if (!gflp.parts[i].on) continue;
		int a = (int)(gx_clamp(gflp.parts[i].life / .35f, 0.f, 1.f) * 255.f);
		gx_circle(c, gflp.parts[i].x, gflp.parts[i].y, 2.f, gflp.parts[i].col, a);
	}
	/* Authentic Classic Pixel-Art Bird */
	{
		int wf = gflp.wing_t > 0.08f ? 1 : (gflp.wing_t > 0.f ? 2 :
		         (gflp.state == 0 ? (((int)(gflp.elapsed * 6.f)) % 3) : 0));
		flp_draw_pixel_bird(c, 94, (int)gflp.by, wf, gflp.state == 3);
	}
	/* Score & subtle prompt */
	snprintf(b, sizeof b, "%d", gflp.score);
	TXTC(c, FB22, 120, 48, b, 0xFFFFFF);
	if (gflp.state == 0) TXTC(c, FN12, 120, 166, "轻点屏幕起飞", C_TXT);

	if (gflp.state == 2) {
		snprintf(b, sizeof b, "得分 %d · 最高 %d", gflp.score, game_best[GAME_FLAPPY]);
		gm_modal_draw(c, "暂停", b, "继续", TH()->a, "重开", C_CARD, "退出", C_CARD);
	} else if (gflp.state == 3) {
		snprintf(b, sizeof b, "得分 %d · 最高 %d", gflp.score, game_best[GAME_FLAPPY]);
		gm_modal_draw(c, "游戏结束", b, "再来一局", C_OK, "退出", C_CARD, NULL, 0);
	}
}

/* ================================================================== Dispatcher & Menu Icons */
static void game_open(int id)
{
	if (id <= GAME_NONE || id >= NGAMES_MAX) return;
	game_scores_load();
	game_active = id;
	game_last_ms = g_ms;
	switch (id) {
	case GAME_2048:     g2048_init(); break;
	case GAME_SNAKE:    gsnk_init(); break;
	case GAME_TETRIS:   gtet_init(); break;
	case GAME_BREAKOUT: gbrk_init(); break;
	case GAME_MINES:    gmn_init(); break;
	case GAME_FLAPPY:   gflp_init(); break;
	default: break;
	}
}

static void game_close(void)
{
	game_active = GAME_NONE;
}

static void game_pause(void)
{
	switch (game_active) {
	case GAME_2048:     if (g2048.state == 0) g2048.state = 1; break;
	case GAME_SNAKE:    if (gsnk.state == 0) gsnk.state = 1; break;
	case GAME_TETRIS:   if (gtet.state == 0) gtet.state = 1; break;
	case GAME_BREAKOUT: if (gbrk.state == 2) gbrk.state = 3; break;
	case GAME_MINES:    if (gmn.state == 0) gmn.state = 1; break;
	case GAME_FLAPPY:   if (gflp.state == 1) gflp.state = 2; break;
	default: break;
	}
}

static void game_key_toggle_pause(void)
{
	switch (game_active) {
	case GAME_2048:     g2048.state = g2048.state == 1 ? 0 : (g2048.state == 0 ? 1 : g2048.state); break;
	case GAME_SNAKE:    gsnk.state = gsnk.state == 1 ? 0 : (gsnk.state == 0 ? 1 : gsnk.state); break;
	case GAME_TETRIS:   gtet.state = gtet.state == 1 ? 0 : (gtet.state == 0 ? 1 : gtet.state); break;
	case GAME_BREAKOUT:
		if (gbrk.state == 0) { game_close(); return; }
		else if (gbrk.state == 4) { gbrk.state = 0; return; }
		else gbrk.state = gbrk.state == 3 ? 2 : 3;
		return;
	case GAME_MINES:    gmn.state = gmn.state == 1 ? 0 : (gmn.state == 0 ? 1 : gmn.state); break;
	case GAME_FLAPPY:   gflp.state = gflp.state == 2 ? 1 : (gflp.state <= 1 ? 2 : gflp.state); break;
	default: break;
	}
	if ((game_active == GAME_2048 && g2048.state == 3) ||
	    (game_active == GAME_SNAKE && gsnk.state == 2) ||
	    (game_active == GAME_TETRIS && gtet.state == 2) ||
	    (game_active == GAME_MINES && gmn.state >= 2) ||
	    (game_active == GAME_FLAPPY && gflp.state == 3))
		game_close();
}

static int game_needs_fast_frames(void)
{
	if (!game_active) return 0;
	switch (game_active) {
	case GAME_2048:     return g2048.anim_t < 1.f || g2048.spawn_t < 1.f;
	case GAME_SNAKE:    return gsnk.state == 0;
	case GAME_TETRIS:   return gtet.state == 0;
	case GAME_BREAKOUT: return gbrk.state == 1 || gbrk.state == 2;
	case GAME_MINES:    return gmn.state == 0 && (gmn.down || gmn.generated);
	case GAME_FLAPPY:   return gflp.state <= 1;
	default:            return 0;
	}
}

static void game_tick(long now)
{
	if (!game_active) return;
	float dt = (float)(now - game_last_ms) * .001f;
	game_last_ms = now;
	if (dt <= 0.f) return;
	if (dt > 0.05f) dt = 0.05f;
	switch (game_active) {
	case GAME_2048:     g2048_step(dt); break;
	case GAME_SNAKE:    gsnk_step(dt); break;
	case GAME_TETRIS:   gtet_step(dt); break;
	case GAME_BREAKOUT: gbrk_step(dt); break;
	case GAME_MINES:    gmn_step(dt); break;
	case GAME_FLAPPY:   gflp_step(dt); break;
	default: break;
	}
}

static void game_touch_event(int type, int x, int y)
{
	switch (game_active) {
	case GAME_2048:     g2048_touch(type, x, y); break;
	case GAME_SNAKE:    gsnk_touch(type, x, y); break;
	case GAME_TETRIS:   gtet_touch(type, x, y); break;
	case GAME_BREAKOUT: gbrk_touch(type, x, y); break;
	case GAME_MINES:    gmn_touch(type, x, y); break;
	case GAME_FLAPPY:   gflp_touch(type, x, y); break;
	default: break;
	}
}

static void game_render(Cv *c)
{
	switch (game_active) {
	case GAME_2048:     g2048_render(c); break;
	case GAME_SNAKE:    gsnk_render(c); break;
	case GAME_TETRIS:   gtet_render(c); break;
	case GAME_BREAKOUT: gbrk_render(c); break;
	case GAME_MINES:    gmn_render(c); break;
	case GAME_FLAPPY:   gflp_render(c); break;
	default: break;
	}
}

/* Crisp mini vector icon for each game row inside the 32 px badge disc */
static void game_row_icon(Cv *c, int id, float cx, float cy, uint32_t col)
{
	switch (id) {
	case GAME_2048:
		gx_rrect(c, cx - 7.f, cy - 7.f, 6.f, 6.f, 1.5f, col, 255);
		gx_rrect(c, cx + 1.f, cy - 7.f, 6.f, 6.f, 1.5f, col, 140);
		gx_rrect(c, cx - 7.f, cy + 1.f, 6.f, 6.f, 1.5f, col, 140);
		gx_rrect(c, cx + 1.f, cy + 1.f, 6.f, 6.f, 1.5f, col, 255);
		break;
	case GAME_SNAKE:
		gx_line(c, cx - 6.f, cy + 4.f, cx - 6.f, cy - 1.f, 3.2f, col, 255);
		gx_line(c, cx - 6.f, cy - 1.f, cx + 2.f, cy - 1.f, 3.2f, col, 255);
		gx_line(c, cx + 2.f, cy - 1.f, cx + 2.f, cy - 5.f, 3.2f, col, 255);
		gx_circle(c, cx + 6.5f, cy + 4.f, 2.2f, 0xFB7185, 255);
		break;
	case GAME_TETRIS:
		gx_rrect(c, cx - 2.5f, cy - 6.f, 5.f, 5.f, 1.f, col, 255);
		gx_rrect(c, cx - 8.f, cy - 0.5f, 5.f, 5.f, 1.f, col, 255);
		gx_rrect(c, cx - 2.5f, cy - 0.5f, 5.f, 5.f, 1.f, col, 255);
		gx_rrect(c, cx + 3.f, cy - 0.5f, 5.f, 5.f, 1.f, col, 255);
		break;
	case GAME_BREAKOUT:
		gx_rrect(c, cx - 7.f, cy - 6.f, 6.f, 3.5f, 1.f, col, 255);
		gx_rrect(c, cx + 1.f, cy - 6.f, 6.f, 3.5f, 1.f, 0xFACC15, 255);
		gx_circle(c, cx + 1.f, cy + 0.5f, 2.f, 0xFFFFFF, 255);
		gx_rrect(c, cx - 6.f, cy + 4.5f, 12.f, 2.8f, 1.4f, 0x38D0FF, 255);
		break;
	case GAME_MINES:
		gx_circle(c, cx, cy, 4.5f, col, 255);
		gx_line(c, cx - 7.f, cy, cx + 7.f, cy, 1.5f, col, 255);
		gx_line(c, cx, cy - 7.f, cx, cy + 7.f, 1.5f, col, 255);
		gx_circle(c, cx - 1.5f, cy - 1.5f, 1.2f, 0xFFFFFF, 220);
		break;
	case GAME_FLAPPY:
		gx_rrect(c, cx - 6.f, cy - 4.f, 11.f, 8.f, 3.f, 0xFACC15, 255);
		gx_rrect(c, cx - 7.f, cy - 1.f, 5.f, 3.5f, 1.5f, 0xFFFFFF, 255);
		gx_rrect(c, cx + 1.f, cy - 3.f, 3.5f, 3.5f, 1.f, 0xFFFFFF, 255);
		gx_rect(c, (int)cx + 3, (int)cy - 2, 2, 2, 0x0F172A, 255);
		gx_rrect(c, cx + 4.f, cy + 0.2f, 4.5f, 3.f, 1.f, 0xF94C26, 255);
		break;
	default:
		break;
	}
}

#endif
