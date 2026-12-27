/* port/graphics/graphics_shapes.h: preparing shaders and pipelines before the first draw that needs them.
   A shape is the set of draw states that determines the shader and pipeline. Shapes come from a level's
   materials (graphics_level.c), the game's own passes (graphics_own.c) and earlier runs (graphics_shapes.c).
   graphics_code.c keeps the driver's pipeline cache between runs. */
#ifndef PORT_GRAPHICS_SHAPES_H
#define PORT_GRAPHICS_SHAPES_H

#include "graphics_core.h"

/* ---- a level's shapes (graphics_level.c) ---- */

/* Keep each saved stage the size of the table the game sees (graphics_push.h). */
#define PORT_TEXTURE_STATE_COUNT (sizeof(D3D__TextureState[0]) / sizeof(D3D__TextureState[0][0]))

/* the device's states that a pass is set in, kept and put back */
struct port_level_saved
{
	DWORD render[PORT_RENDER_STATE_COUNT], stages[PORT_TEXTURE_STAGES][PORT_TEXTURE_STATE_COUNT];
	struct D3DBaseTexture *textures[PORT_TEXTURE_STAGES];
	D3DPIXELSHADERDEF program;
	int has_program;
};
void port_level_save(struct port_level_saved *saved);
void port_level_restore(struct port_level_saved const *saved);
/* 0: no level is there, 1: the one of the call before, 2: a new one */
int port_level_arrived(void);
/* whether the level there is the menus' */
int port_level_menus(void);
struct port_level_counts
{
	/* Materials and passes found, distinct passes kept, calls to the pass callback (including trails),
	   and entries dropped when the table fills. */
	unsigned long materials, passes, different, told, over;
};
void port_level_counts_of(struct port_level_counts *out);

/* ---- the list kept from run to run (graphics_shapes.c) ---- */

/* whether a list is wanted at all (HALO2_PORT_SHAPES is not 0) */
int port_shapes_wanted(void);
/* Read records of size bytes and open the file for appending. Keep up to room distinct records,
   favoring the most recent runs. Discard excess records from the file. Return the number kept, or 0 if none. */
int port_shapes_open(size_t size, int room);
/* Return record i from the last open, counting from zero, or NULL for an invalid index.
   Newest runs come first, in order of use within each run. The pointer stays valid
   until port_shapes_close or the next port_shapes_open. Appends leave this list unchanged. */
void const *port_shapes_at(int i);
/* Append a record to the file for this run. The caller supplies each record only on its first use. */
void port_shapes_add(void const *record);
void port_shapes_close(void);

/* ---- the driver's finished code, kept from start to start (graphics_code.c) ---- */

/* the card and the driver it is for, as the interface gives them */
struct port_code_card
{
	uint32_t vendor, device, driver;
	uint8_t mark[16];                    /* the driver's pipeline cache identifier */
};
/* the driver's own head of its bytes: its length, its version (1), the
   card's maker and number, the driver's mark */
#define PORT_CODE_DRIVER_HEAD 32
#define PORT_CODE_FILE "driver-code.bin"
#if defined(__APPLE__) && !defined(PORT_CODE_BYTES)
/* MoltenVK caches the Metal source of each shader. A level can exceed 32 MB, and MoltenVK
   returns nothing if the buffer cannot hold the whole cache. */
#define PORT_CODE_BYTES (256u << 20)
#endif
#ifndef PORT_CODE_BYTES                  /* (a test's build has less) */
#define PORT_CODE_BYTES (32u << 20)      /* the most of the driver's bytes kept in the file */
#endif
#define PORT_CODE_FOLDER "driver-code"
#define PORT_CODE_FOLDER_MOST "256M"     /* size limit in the form Mesa expects */
/* whether the port may use the driver's cache (HALO2_PORT_DRIVER_CODE is not 0) */
int port_code_wanted(void);
/* Set Mesa's cache folder and size before opening the loader.
   Do nothing on Windows, when the driver cache is disabled or when the player
   sets a cache option. The folder must have an absolute path and be usable. */
void port_code_folder(void);
/* Check that the cache fits the file, has a matching driver header and contains data after the header. */
int port_code_whole(struct port_code_card const *card, void const *bytes, size_t size);
/* Return the saved cache bytes for this card and driver and set *size to their length.
   The caller frees the bytes. On failure return NULL and set *size to zero.
   Delete invalid or mismatched files. Keep the file if allocation fails. */
void *port_code_read(struct port_code_card const *card, size_t *size);
/* Replace the cache file with these bytes. Return 0 on failure and leave the old file in place. */
int port_code_write(struct port_code_card const *card, void const *bytes, size_t size);
/* Try to delete the cache file so the next run starts with an empty cache.
   Leave the file alone if caching is disabled or its path is unavailable. */
void port_code_forget(void);

#endif
