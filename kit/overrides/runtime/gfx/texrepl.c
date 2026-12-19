/*
 * texrepl.c (local, 2026-12-14): texture export and import ("custom textures", texture packs), compatible with Vita3K.
 *
 *   textures/export/<TITLE ID>/<HASH>.png   what the game's textures look like (settings "export_textures" = 1)
 *   textures/import/<TITLE ID>/...<HASH>.png|.dds   drawn instead of the game's texture of that hash ("custom_textures" = 1)
 *
 * <HASH> is Vita3K's: hash_texture_nostride (vita3k/renderer/src/texture/cache.cpp), the texture's block-aligned width,
 * height, gamma flag and component swizzle with XXH3-64 of the bytes of its first level that hold pixels (and of its
 * palette), as 16 upper-case hex digits. The base folder is RECOMP_TEXTURES (default "textures", beside the host), the title
 * RECOMP_TITLE. A PNG holds what Vita3K's export writes: the texture's components as the game samples them (the swizzle
 * applied: 4, or 3 when the swizzle makes alpha 1; 1 or 2 raw for those formats), a gamma texture's colour converted to
 * linear (^2.2); a DDS holds RGBA8/BGRA8 or BC1-5/BC7, its own mips, sRGB or not by its format.
 *
 * The hash functions are a translation of Vita3K's (GPL-2.0-or-later, Copyright (C) Vita3K team); this project is GPL-2.
 */
#include <ctype.h>
#include <dirent.h>
#include <strings.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "texrepl.h"
#include "rt.h"
#define XXH_INLINE_ALL
#define XXH_STATIC_LINKING_ONLY
#include "third_party/xxhash/xxhash.h"

int settings_int(const char *key, int def);
/* stb (implemented in runtime/media/jpeg.c, no stdio) */
unsigned char *stbi_load_from_memory(const unsigned char *buf, int len, int *x, int *y, int *comp, int req_comp);
void stbi_image_free(void *p);
typedef void stbi_write_func(void *context, void *data, int size);
int stbi_write_png_to_func(stbi_write_func *func, void *context, int w, int h, int comp, const void *data, int stride_in_bytes);

/* ---- formats (Vita3K gxm/src/textures.cpp: bits_per_pixel, get_block_size, get_num_components) */
static uint32_t base_bpp(uint32_t b) {
	switch (b) {
	case 0x00000000u: case 0x01000000u: return 8;
	case 0x02000000u: case 0x03000000u: case 0x04000000u: case 0x05000000u: case 0x06000000u: case 0x07000000u: case 0x08000000u:
	case 0x09000000u: case 0x0A000000u: case 0x0B000000u: return 16;
	case 0x0C000000u: case 0x0D000000u: case 0x0E000000u: case 0x0F000000u: case 0x10000000u: case 0x11000000u: case 0x12000000u:
	case 0x13000000u: case 0x14000000u: case 0x15000000u: case 0x17000000u: case 0x18000000u: case 0x19000000u: case 0x1A000000u:
	case 0x9A000000u: return 32;
	case 0x1B000000u: case 0x1C000000u: case 0x1D000000u: case 0x1E000000u: case 0x1F000000u: return 64;
	case 0x80000000u: case 0x82000000u: return 2;
	case 0x81000000u: case 0x83000000u: case 0x84000000u: return 4;
	case 0x85000000u: case 0x88000000u: case 0x89000000u: return 4;
	case 0x86000000u: case 0x87000000u: case 0x8A000000u: case 0x8B000000u: return 8;
	case 0x90000000u: case 0x91000000u: return 12;
	case 0x92000000u: return 16;
	case 0x94000000u: return 4;
	case 0x95000000u: return 8;
	case 0x98000000u: case 0x99000000u: return 24;
	default: return 1;
	}
}
static void block_size(uint32_t b, uint32_t *bw, uint32_t *bh) {
	*bw = *bh = 1;
	if ((b >= 0x85000000u && b <= 0x8B000000u) || b == 0x81000000u || b == 0x83000000u || b == 0x84000000u || b == 0x94000000u) { *bw = 4; *bh = 4; }
	else if (b == 0x80000000u || b == 0x82000000u) { *bw = 8; *bh = 4; }
	else if (b == 0x92000000u) { *bw = 2; *bh = 1; }
	else if (b == 0x90000000u || b == 0x91000000u) { *bw = 2; *bh = 2; }
}
static int num_comp(uint32_t b) {
	switch (b) {
	case 0x00000000u: case 0x01000000u: case 0x09000000u: case 0x0A000000u: case 0x0B000000u: case 0x17000000u: case 0x18000000u:
	case 0x12000000u: case 0x13000000u: case 0x88000000u: case 0x89000000u: case 0x15000000u: return 1;
	case 0x07000000u: case 0x08000000u: case 0x0F000000u: case 0x10000000u: case 0x11000000u: case 0x1F000000u: case 0x1E000000u:
	case 0x8A000000u: case 0x8B000000u: return 2;
	case 0x98000000u: case 0x99000000u: case 0x1A000000u: case 0x19000000u: case 0x05000000u: case 0x06000000u: case 0x14000000u:
	case 0x90000000u: case 0x91000000u: case 0x92000000u: case 0x84000000u: return 3;
	default: return 4;
	}
}
static int png_allowed(uint32_t b) {   /* (Vita3K allowed_png_textures) */
	switch (b) {
	case 0x01000000u: case 0x06000000u: case 0x08000000u: case 0x0A000000u: case 0x0D000000u: case 0x10000000u: case 0x14000000u:
	case 0x18000000u: case 0x19000000u: case 0x1A000000u: case 0x1D000000u: case 0x0E000000u: case 0x90000000u: case 0x91000000u:
	case 0x92000000u: case 0x99000000u: case 0x9A000000u: case 0x04000000u: case 0x89000000u: case 0x8B000000u: return 0;
	default: return 1;
	}
}
static inline uint32_t align_up(uint32_t v, uint32_t a) { return (v + a - 1) / a * a; }
static inline uint32_t align_down(uint32_t v, uint32_t a) { return v / a * a; }
static inline uint32_t next_pow2(uint32_t v) { uint32_t p = 1; while (p < v) p <<= 1; return p; }
/* the SWIZZLE1 modes (gfx_soft.c apply_swizzle): where the one component lands (-1) or the constant there */
static const float swz1[8][4] = {{-1, 0, 0, 1}, {-1, 0, 0, 0}, {-1, 1, 1, 1}, {-1, -1, -1, -1}, {-1, -1, -1, 0}, {-1, -1, -1, 1}, {0, 0, 0, -1}, {1, 1, 1, -1}};

/* ---- Vita3K's hash_texture_nostride */
static void hash_arbitrary_swizzled(const uint8_t *data, uint32_t width, uint32_t height, uint32_t tw, uint32_t th, uint32_t size, XXH3_state_t *st) {
	if (width >= tw && height >= th) { XXH3_64bits_update(st, data, size); return; }
	const uint32_t bw = tw / 2, bh = th / 2, bs = size / 4;
	hash_arbitrary_swizzled(data, width, height, bw, bh, bs, st);
	if (height > bh) hash_arbitrary_swizzled(data + bs, width, height - bh, bw, bh, bs, st);
	if (width > bw) hash_arbitrary_swizzled(data + 2 * bs, width - bw, height, bw, bh, bs, st);
	if (height > bh && width > bw) hash_arbitrary_swizzled(data + 3 * bs, width - bw, height - bh, bw, bh, bs, st);
}
static void hash_unaligned_tiled(const uint8_t *data, uint32_t width, uint32_t height, uint32_t block_width, uint32_t block_height, uint32_t bpp, XXH3_state_t *st) {
	(void)block_width;
	const uint32_t tile_mask = 0x1F, wd = align_down(width, 32), hd = align_down(height, 32);
	const uint32_t tile_block_lines = 32 / block_height, total_line_size = (32 * block_height * bpp) / 8;
	if (width == wd) {
		const uint32_t n = (width * hd * bpp) / 8;
		XXH3_64bits_update(st, data, n); data += n;
	} else {
		const uint32_t block_lines = hd / 32, filled = (wd * 32 * bpp) / 8, end_used = ((width & tile_mask) * block_height * bpp) / 8;
		for (uint32_t bl = 0; bl < block_lines; bl++) {
			XXH3_64bits_update(st, data, filled); data += filled;
			for (uint32_t tbl = 0; tbl < tile_block_lines; tbl++) { XXH3_64bits_update(st, data, end_used); data += total_line_size; }
		}
	}
	if (height == hd) return;
	const uint32_t tile_size = (32 * 32 * bpp) / 8, used_tile = (32 * (height & tile_mask) * bpp) / 8, ntx = wd / 32;
	for (uint32_t tx = 0; tx < ntx; tx++) { XXH3_64bits_update(st, data, used_tile); data += tile_size; }
	if (width == wd) return;
	const uint32_t end_used = ((width & tile_mask) * block_height * bpp) / 8, lines = (height & tile_mask) / block_height;
	for (uint32_t l = 0; l < lines; l++) { XXH3_64bits_update(st, data, end_used); data += total_line_size; }
}
uint64_t texrepl_hash(const GfxTexture *t) {
	if (!t || !t->data) return 0;
	const uint32_t base = t->format & 0x9f000000u;
	if (base == 0x90000000u || base == 0x91000000u || base == 0x92000000u) return 0;   /* YUV: not exported or replaced */
	uint32_t bw, bh; block_size(base, &bw, &bh);
	uint32_t width = align_up(t->width, bw), height = align_up(t->height, bh);
	uint64_t hash = (uint64_t)(uint32_t)(width << 16) | height | (uint64_t)(GFX_TEX_GAMMA(t->format) != 0) << 32 | (uint64_t)((t->format >> 12) & 7) << 33;
	if (base == 0x94000000u) { if (t->palette) hash ^= XXH3_64bits(G(t->palette), 16 * 4); bw = 2; bh = 1; }
	else if (base == 0x95000000u) { if (t->palette) hash ^= XXH3_64bits(G(t->palette), 256 * 4); }
	const uint32_t bpp = base_bpp(base);
	const int layout = (t->u_mode >> 4) & 3;   /* 0 linear (strided when format bits 0-11 hold a stride), 1 swizzled, 2 tiled, 3 cube */
	int no_stride = 1; uint32_t stride_px = width;
	if (layout == 0) {
		const uint32_t sp = t->format & 0xfffu;
		stride_px = sp ? sp : align_up(width, 8);
		no_stride = stride_px == width;
	} else if (layout == 1 || layout == 3) no_stride = (width & (width - 1)) == 0 && (height & (height - 1)) == 0;
	else if (layout == 2) { stride_px = align_up(width, 32); no_stride = (width & 0x1F) == 0 && (height & 0x1F) == 0; }
	const uint8_t *data = G(t->data);
	if (no_stride) return hash ^ XXH3_64bits(data, (size_t)width * height * bpp / 8);
	XXH3_state_t st; XXH3_INITSTATE(&st); XXH3_64bits_reset(&st);
	if (layout == 0) {
		const uint32_t bstride = (stride_px * bh * bpp) / 8, bwidth = (width * bh * bpp) / 8, ny = height / bh;
		for (uint32_t y = 0; y < ny; y++) { XXH3_64bits_update(&st, data, bwidth); data += bstride; }
		return hash ^ XXH3_64bits_digest(&st);
	}
	if (layout == 2) { hash_unaligned_tiled(data, width, height, bw, bh, bpp, &st); return hash ^ XXH3_64bits_digest(&st); }
	const uint32_t tw = next_pow2(width), th = next_pow2(height);
	hash_arbitrary_swizzled(data, width, height, tw, th, (uint32_t)(((uint64_t)tw * th * bpp) / 8), &st);
	return hash ^ XXH3_64bits_digest(&st);
}

/* ---- the folders and their lists */
typedef struct { uint64_t h; char *path; uint8_t dds, used; } Avail;
static Avail *av; static size_t nav, cav;            /* open addressing, cav a power of two (0: empty) */
static uint64_t *exp_set; static size_t nexp, cexp;
static char import_dir[1024], export_dir[1024];
static int imp_on, exp_on, inited;
static volatile int reload_req;
static unsigned gen, n_replaced;

static void av_clear(void) { for (size_t i = 0; i < cav; i++) free(av[i].path); free(av); av = 0; nav = cav = 0; }
static Avail *av_find(uint64_t h) {
	if (!cav) return 0;
	for (size_t i = (size_t)(h * 0x9E3779B97F4A7C15ull) & (cav - 1);; i = (i + 1) & (cav - 1)) { if (!av[i].used) return 0; if (av[i].h == h) return &av[i]; }
}
static void av_put(uint64_t h, const char *path, int dds) {
	if ((nav + 1) * 2 > cav) {
		Avail *old = av; size_t oc = cav; cav = cav ? cav * 2 : 1024; av = calloc(cav, sizeof *av); nav = 0;
		for (size_t i = 0; i < oc; i++) if (old[i].used) { Avail *p = &av[(size_t)(old[i].h * 0x9E3779B97F4A7C15ull) & (cav - 1)]; while (p->used) p = (p + 1 == av + cav) ? av : p + 1; *p = old[i]; nav++; }
		free(old);
	}
	Avail *e = av_find(h);
	if (e) { if (dds && !e->dds) { free(e->path); e->path = strdup(path); e->dds = 1; } return; }   /* (both: the DDS, as Vita3K's list keeps the last seen; a DDS carries mips) */
	Avail *p = &av[(size_t)(h * 0x9E3779B97F4A7C15ull) & (cav - 1)]; while (p->used) p = (p + 1 == av + cav) ? av : p + 1;
	p->h = h; p->path = strdup(path); p->dds = (uint8_t)dds; p->used = 1; nav++;
}
static int exp_has(uint64_t h) {
	if (!cexp) return 0;
	for (size_t i = (size_t)(h * 0x9E3779B97F4A7C15ull) & (cexp - 1);; i = (i + 1) & (cexp - 1)) { if (!exp_set[i]) return 0; if (exp_set[i] == h) return 1; }
}
static void exp_add(uint64_t h) {
	if (!h || exp_has(h)) return;
	if ((nexp + 1) * 2 > cexp) {
		uint64_t *old = exp_set; size_t oc = cexp; cexp = cexp ? cexp * 2 : 1024; exp_set = calloc(cexp, 8); nexp = 0;
		for (size_t i = 0; i < oc; i++) if (old[i]) { size_t j = (size_t)(old[i] * 0x9E3779B97F4A7C15ull) & (cexp - 1); while (exp_set[j]) j = (j + 1) & (cexp - 1); exp_set[j] = old[i]; nexp++; }
		free(old);
	}
	size_t j = (size_t)(h * 0x9E3779B97F4A7C15ull) & (cexp - 1); while (exp_set[j]) j = (j + 1) & (cexp - 1); exp_set[j] = h; nexp++;
}
static void mkdirs(const char *path) {
	char b[1024]; snprintf(b, sizeof b, "%s", path);
	for (char *p = b + 1; *p; p++) if (*p == '/' || *p == '\\') { char c = *p; *p = 0; mkdir(b, 0755); *p = c; }
	mkdir(b, 0755);
}
static int name_hash(const char *name, uint64_t *h, int *dds) {   /* "<hex>.png" / "<hex>.dds" (Vita3K reads the leading hex) */
	char *end; unsigned long long v = strtoull(name, &end, 16);
	if (end == name || *end != '.') return 0;
	const char *ext = end + 1;
	if (!strcasecmp(ext, "png")) *dds = 0; else if (!strcasecmp(ext, "dds")) *dds = 1; else return 0;
	*h = (uint64_t)v; return 1;
}
static void scan(const char *dir, int import, int depth) {
	DIR *d = opendir(dir); if (!d) return;
	struct dirent *de;
	while ((de = readdir(d))) {
		if (de->d_name[0] == '.') continue;
		char p[1024]; snprintf(p, sizeof p, "%s/%s", dir, de->d_name);
		struct stat st; if (stat(p, &st)) continue;
		if (S_ISDIR(st.st_mode)) { if (depth < 8) scan(p, import, depth + 1); continue; }
		uint64_t h; int dds; if (!name_hash(de->d_name, &h, &dds)) continue;
		if (import) av_put(h, p, dds); else exp_add(h);
	}
	closedir(d);
}
static void refresh(void) {
	const char *base = getenv("RECOMP_TEXTURES"), *title = getenv("RECOMP_TITLE");
	if (!base || !*base) base = "textures";
	if (!title || !*title) title = "UNKNOWN";
	snprintf(import_dir, sizeof import_dir, "%s/import/%s", base, title);
	snprintf(export_dir, sizeof export_dir, "%s/export/%s", base, title);
	imp_on = settings_int("custom_textures", 0) != 0;
	exp_on = settings_int("export_textures", 0) != 0;
	av_clear(); free(exp_set); exp_set = 0; nexp = cexp = 0;
	if (imp_on || exp_on) { mkdirs(import_dir); mkdirs(export_dir); }
	if (imp_on) scan(import_dir, 1, 0);
	if (exp_on) scan(export_dir, 0, 0);
	fprintf(stderr, "    textures: custom %s (%zu in %s), export %s (%zu already in %s)\n", imp_on ? "on" : "off", nav, import_dir, exp_on ? "png" : "off", nexp, export_dir);
}
void texrepl_request_reload(void) { __atomic_store_n(&reload_req, 1, __ATOMIC_RELEASE); }
void texrepl_poll(void) {
	if (!inited) { inited = 1; refresh(); return; }
	if (__atomic_exchange_n(&reload_req, 0, __ATOMIC_ACQ_REL)) { refresh(); __atomic_add_fetch(&gen, 1, __ATOMIC_RELEASE); n_replaced = 0; }
}
unsigned texrepl_gen(void) { return __atomic_load_n(&gen, __ATOMIC_ACQUIRE); }
int texrepl_import_on(void) { return imp_on; }
int texrepl_export_on(void) { return exp_on; }
int texrepl_active(void) { return imp_on || exp_on; }
void texrepl_counts(unsigned *available, unsigned *exported, unsigned *replaced) { *available = (unsigned)nav; *exported = (unsigned)nexp; *replaced = n_replaced; }
void texrepl_folders(char *i, char *e, size_t n) {
	if (!import_dir[0]) { const char *base = getenv("RECOMP_TEXTURES"), *title = getenv("RECOMP_TITLE"); if (!base || !*base) base = "textures"; if (!title || !*title) title = "UNKNOWN";
		snprintf(i, n, "%s/import/%s", base, title); snprintf(e, n, "%s/export/%s", base, title); return; }
	snprintf(i, n, "%s", import_dir); snprintf(e, n, "%s", export_dir);
}
void texrepl_note_replaced(void) { n_replaced++; }

/* ---- export: Vita3K's PNG (replacement.cpp export_texture_impl) */
static uint8_t to_linear(uint8_t v) { return (uint8_t)lroundf(powf(v / 255.0f, 2.2f) * 255.0f); }
static uint8_t to_srgb(uint8_t v) { return (uint8_t)lroundf(powf(v / 255.0f, 1.0f / 2.2f) * 255.0f); }
static void file_write(void *ctx, void *data, int size) { fwrite(data, 1, (size_t)size, (FILE *)ctx); }
void texrepl_export(const GfxTexture *t, uint64_t hash, const uint8_t *rgba) {
	if (!exp_on || !hash || exp_has(hash)) return;
	const uint32_t base = t->format & 0x9f000000u, sw = (t->format >> 12) & 7, w = t->width, h = t->height, n = w * h;
	exp_add(hash);   /* (once, whether or not it can be written) */
	if (!png_allowed(base) || !w || !h) return;
	int nc = num_comp(base);
	if (nc == 4 && (sw & 4)) nc = 3;   /* the swizzle makes alpha 1: an RGB file */
	uint8_t *px = malloc((size_t)n * (nc < 1 ? 1 : nc)); if (!px) return;
	int ch1 = 0; for (int i = 0; i < 4; i++) if (swz1[sw][i] < 0) { ch1 = i; break; }
	for (uint32_t i = 0; i < n; i++) {
		const uint8_t *s = rgba + 4 * (size_t)i; uint8_t *d = px + (size_t)nc * i;
		if (nc == 1) d[0] = s[ch1];
		else for (int c = 0; c < nc; c++) d[c] = s[c];
	}
	if (GFX_TEX_GAMMA(t->format) && nc >= 3) for (uint32_t i = 0; i < n; i++) for (int c = 0; c < 3; c++) px[(size_t)nc * i + c] = to_linear(px[(size_t)nc * i + c]);
	char path[1200]; snprintf(path, sizeof path, "%s/%016llX.png", export_dir, (unsigned long long)hash);
	FILE *f = fopen(path, "wb");
	if (f) { stbi_write_png_to_func(file_write, f, (int)w, (int)h, nc, px, (int)(w * nc)); fclose(f); }
	else { static int said; if (said++ < 3) fprintf(stderr, "    textures: can't write %s (%s)\n", path, strerror(errno)); }
	free(px);
}

/* ---- import */
static uint8_t *read_file(const char *path, size_t *n) {
	FILE *f = fopen(path, "rb"); if (!f) return 0;
	fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
	uint8_t *b = sz > 0 ? malloc((size_t)sz) : 0;
	if (b && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); b = 0; }
	fclose(f); *n = b ? (size_t)sz : 0; return b;
}
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
#define FOURCC(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)
static int load_dds(const GfxTexture *t, const char *path, TexReplImage *out) {
	size_t n; uint8_t *f = read_file(path, &n);
	if (!f || n < 128 || rd32(f) != FOURCC('D', 'D', 'S', ' ')) { free(f); return 0; }
	const uint8_t *h = f + 4;
	const uint32_t flags = rd32(h + 4), height = rd32(h + 8), width = rd32(h + 12), mips = (flags & 0x20000) ? rd32(h + 24) : 1;
	const uint32_t pff = rd32(h + 76), fourcc = rd32(h + 80), bits = rd32(h + 84), rm = rd32(h + 88), am = rd32(h + 100), caps2 = rd32(h + 108);
	size_t off = 128; int kind = -1, srgb = 0, bgra = 0, noalpha = 0;
	if (caps2 & 0x200) { fprintf(stderr, "    textures: %s is a cube map (not supported)\n", path); free(f); return 0; }
	if ((pff & 4) && fourcc == FOURCC('D', 'X', '1', '0')) {
		if (n < 148) { free(f); return 0; }
		const uint32_t dx = rd32(f + 128); off = 148;
		switch (dx) {
		case 28: kind = TR_RGBA8; break; case 29: kind = TR_RGBA8; srgb = 1; break;
		case 87: kind = TR_RGBA8; bgra = 1; break; case 91: kind = TR_RGBA8; bgra = 1; srgb = 1; break; case 88: kind = TR_RGBA8; bgra = 1; noalpha = 1; break;
		case 71: kind = TR_BC1; break; case 72: kind = TR_BC1; srgb = 1; break;
		case 74: kind = TR_BC2; break; case 75: kind = TR_BC2; srgb = 1; break;
		case 77: kind = TR_BC3; break; case 78: kind = TR_BC3; srgb = 1; break;
		case 80: kind = TR_BC4; break; case 83: kind = TR_BC5; break;
		case 98: kind = TR_BC7; break; case 99: kind = TR_BC7; srgb = 1; break;
		default: fprintf(stderr, "    textures: %s: DXGI format %u not supported\n", path, dx); free(f); return 0;
		}
	} else if (pff & 4) {
		if (fourcc == FOURCC('D', 'X', 'T', '1')) kind = TR_BC1; else if (fourcc == FOURCC('D', 'X', 'T', '3') || fourcc == FOURCC('D', 'X', 'T', '2')) kind = TR_BC2;
		else if (fourcc == FOURCC('D', 'X', 'T', '5') || fourcc == FOURCC('D', 'X', 'T', '4')) kind = TR_BC3;
		else if (fourcc == FOURCC('A', 'T', 'I', '1') || fourcc == FOURCC('B', 'C', '4', 'U')) kind = TR_BC4;
		else if (fourcc == FOURCC('A', 'T', 'I', '2') || fourcc == FOURCC('B', 'C', '5', 'U')) kind = TR_BC5;
	} else if ((pff & 0x40) && bits == 32) { kind = TR_RGBA8; bgra = rm == 0x00ff0000u; noalpha = !(pff & 1) || !am; }
	if (kind < 0) { fprintf(stderr, "    textures: %s: pixel format not supported\n", path); free(f); return 0; }
	/* the texture's components: a 1- or 2-component texture only takes BC4 / BC5 in its plain placement, a 4-component one any other */
	const uint32_t base = t->format & 0x9f000000u, sw = (t->format >> 12) & 7; const int nc = num_comp(base);
	if ((kind == TR_BC4) != (nc == 1) || (kind == TR_BC5) != (nc == 2) || (nc == 1 && sw != 0)) { fprintf(stderr, "    textures: %s: its format doesn't fit a %d-component texture\n", path, nc); free(f); return 0; }
	const uint32_t bb = kind == TR_RGBA8 ? 0 : (kind == TR_BC1 || kind == TR_BC4) ? 8 : 16;
	uint32_t lw = width, lh = height, nl = mips ? mips : 1; if (nl > 16) nl = 16;
	size_t pos = off; uint32_t l = 0;
	for (; l < nl; l++) {
		size_t sz = bb ? (size_t)((lw + 3) / 4) * ((lh + 3) / 4) * bb : (size_t)lw * lh * 4;
		if (pos + sz > n) break;
		out->off[l] = pos; out->size[l] = sz; pos += sz;
		lw = lw > 1 ? lw / 2 : 1; lh = lh > 1 ? lh / 2 : 1;
	}
	if (!l || !width || !height) { free(f); return 0; }
	const int gamma = GFX_TEX_GAMMA(t->format) != 0;
	if (kind == TR_RGBA8) for (uint32_t k = 0; k < l; k++) {
		uint8_t *p = f + out->off[k];
		for (size_t i = 0; i < out->size[k]; i += 4) {
			if (bgra) { uint8_t c = p[i]; p[i] = p[i + 2]; p[i + 2] = c; }
			if (noalpha || (nc == 4 && (sw & 4))) p[i + 3] = 255;
			if (gamma && !srgb) for (int c = 0; c < 3; c++) p[i + c] = to_srgb(p[i + c]);   /* (linear values: the shader decodes the game's sRGB) */
		}
	}
	out->w = width; out->h = height; out->levels = l; out->kind = kind; out->data = f; out->owner = f;
	out->gpu_srgb = srgb && !gamma;                        /* the game reads it as plain colour: the GPU decodes the file's sRGB */
	out->no_decode = kind != TR_RGBA8 && gamma && !srgb;   /* compressed linear values: the shader leaves them as they are */
	return 1;
}
static int load_png(const GfxTexture *t, const char *path, TexReplImage *out) {
	size_t n; uint8_t *f = read_file(path, &n); if (!f) return 0;
	const uint32_t base = t->format & 0x9f000000u, sw = (t->format >> 12) & 7; int nc = num_comp(base);
	int w, h, comp; const int want = nc >= 3 ? 4 : nc;
	uint8_t *px = stbi_load_from_memory(f, (int)n, &w, &h, &comp, want); free(f);
	if (!px) { fprintf(stderr, "    textures: %s: can't decode\n", path); return 0; }
	if (nc >= 3 && comp <= 2) { fprintf(stderr, "    textures: %s has %d channels, the texture %d\n", path, comp, nc); stbi_image_free(px); return 0; }
	uint8_t *rgba = malloc((size_t)w * h * 4); if (!rgba) { stbi_image_free(px); return 0; }
	const int gamma = GFX_TEX_GAMMA(t->format) != 0;
	for (size_t i = 0; i < (size_t)w * h; i++) {
		uint8_t *d = rgba + 4 * i;
		if (want == 4) { const uint8_t *s = px + 4 * i; d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = (sw & 4) || nc == 3 ? 255 : s[3];
			if (gamma) for (int c = 0; c < 3; c++) d[c] = to_srgb(d[c]); }
		else if (want == 1) { const uint8_t v = px[i]; for (int c = 0; c < 4; c++) d[c] = swz1[sw][c] < 0 ? v : (uint8_t)(swz1[sw][c] * 255); }
		else { const uint8_t *s = px + 2 * i; d[0] = s[0]; d[1] = s[1]; d[2] = 0; d[3] = 255; }
	}
	stbi_image_free(px);
	out->w = (uint32_t)w; out->h = (uint32_t)h; out->levels = 1; out->kind = TR_RGBA8; out->gpu_srgb = 0; out->no_decode = 0;
	out->data = rgba; out->owner = rgba; out->off[0] = 0; out->size[0] = (size_t)w * h * 4;
	return 1;
}
int texrepl_load(const GfxTexture *t, uint64_t hash, TexReplImage *out) {
	memset(out, 0, sizeof *out);
	if (!imp_on || !hash) return 0;
	Avail *a = av_find(hash); if (!a) return 0;
	const int ok = a->dds ? load_dds(t, a->path, out) : load_png(t, a->path, out);
	if (!ok) { free(a->path); a->path = strdup(""); a->h = ~hash; }   /* (once: it leaves the list until the next reload, as in Vita3K) */
	return ok;
}
void texrepl_free(TexReplImage *im) { if (im && im->owner) free(im->owner); if (im) im->owner = im->data = 0; }
