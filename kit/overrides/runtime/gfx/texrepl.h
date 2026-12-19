/* texrepl.h (local, 2026-12-14): texture export and import ("custom textures"), named and laid out as Vita3K's, so a
 * Vita3K texture pack works here and a dump from here works there. See texrepl.c. */
#ifndef RECOMP_TEXREPL_H
#define RECOMP_TEXREPL_H
#include <stddef.h>
#include <stdint.h>
#include "gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the settings ("custom_textures" 0/1, "export_textures" 0 off / 1 png), read on the render thread at the first call;
 * texrepl_request_reload (any thread: the menu, F9) has the next texrepl_poll read them again, list the folders again
 * and bump the generation, so every texture is uploaded once more (gfx_gpu.c get_texture) */
void texrepl_request_reload(void);
void texrepl_poll(void);                 /* the render thread, before textures are looked up */
unsigned texrepl_gen(void);
int texrepl_import_on(void);
int texrepl_export_on(void);
int texrepl_active(void);                /* import or export */
void texrepl_counts(unsigned *available, unsigned *exported, unsigned *replaced);   /* for the menu (approximate across threads) */
void texrepl_folders(char *import_dir, char *export_dir, size_t n);

/* Vita3K's hash_texture_nostride (renderer/src/texture/cache.cpp) for t's first level; 0: not hashed (YUV, no data) */
uint64_t texrepl_hash(const GfxTexture *t);

/* export t (not a cube) as Vita3K's PNG export writes it, from its level 0 decoded as gfx_decode_texture_rgba8 does
 * (t->width x t->height RGBA8, the swizzle applied, gamma bytes as stored); once per hash */
void texrepl_export(const GfxTexture *t, uint64_t hash, const uint8_t *rgba);

enum { TR_RGBA8, TR_BC1, TR_BC2, TR_BC3, TR_BC4, TR_BC5, TR_BC7 };
typedef struct {
	uint32_t w, h, levels;
	int kind;          /* TR_* */
	int gpu_srgb;      /* create the GPU texture in the format's sRGB variant (the file is sRGB, the game doesn't decode it) */
	int no_decode;     /* the file holds linear values for a texture the game marks sRGB: the shader mustn't decode it */
	uint8_t *data;     /* level l at data + off[l], size[l] bytes (RGBA8 rows tight; BC blocks) */
	size_t off[16], size[16];
	void *owner;
} TexReplImage;
/* the import file for hash (if listed), decoded for upload in place of t's own pixels. 1: *out filled */
int texrepl_load(const GfxTexture *t, uint64_t hash, TexReplImage *out);
void texrepl_free(TexReplImage *im);
void texrepl_note_replaced(void);

#ifdef __cplusplus
}
#endif
#endif
