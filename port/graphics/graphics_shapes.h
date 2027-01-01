/* port/graphics/graphics_shapes.h: preparing shaders and pipelines before the first draw that needs them.
   A shape is the set of draw states that determines the shader and pipeline. Shapes come from a level's
   materials (graphics_level.c), the game's own passes (graphics_own.c) and earlier runs (graphics_shapes.c).
   graphics_code.c keeps the driver's pipeline cache between runs.
   This header also gives the width of the texture state table and the device state saved while visiting passes. */
#ifndef PORT_GRAPHICS_SHAPES_H
#define PORT_GRAPHICS_SHAPES_H

#include "graphics_core.h"

/* ---- device state shared by level passes and the game's own passes ---- */

/* The number of states that one texture stage has in D3D__TextureState, the table the game
   sees (graphics_push.h). */
#define PORT_TEXTURE_STATE_COUNT (sizeof(D3D__TextureState[0]) / sizeof(D3D__TextureState[0][0]))

/* The device's render states, texture stage states, textures and pixel program.
   port_device_save keeps them before port_level_passes or port_own_passes sets the device
   for each pass. port_device_restore puts them back. */
struct port_device_saved
{
	DWORD render[PORT_RENDER_STATE_COUNT], stages[PORT_TEXTURE_STAGES][PORT_TEXTURE_STATE_COUNT];
	struct D3DBaseTexture *textures[PORT_TEXTURE_STAGES];
	D3DPIXELSHADERDEF program;
	int has_program;
};
void port_device_save(struct port_device_saved *saved);
void port_device_restore(struct port_device_saved const *saved);

/* ---- a level's shapes (graphics_level.c) ---- */

/* Check the game's tag table, level section and scenario pointers.
   Return 0 if any is null, 1 if all three match the previous call and 2 otherwise. */
int port_level_arrived(void);
/* whether the level there is the menus' */
int port_level_menus(void);
struct port_level_counts
{
	/* Materials and passes found, distinct passes kept, calls to the callback that
	   port_level_passes is given (graphics_test_calls.h, trails included),
	   and entries dropped when the table fills. */
	unsigned long materials, passes, different, told, over;
};
void port_level_counts_of(struct port_level_counts *out);

/* ---- the list kept from run to run (graphics_shapes.c) ---- */

/* whether a list is wanted at all (HALO2_PORT_SHAPES is not 0) */
int port_shapes_wanted(void);
/* Read records of size bytes and try to open the file for appends.
   Keep up to room distinct records, favoring the most recent runs.
   Discard excess records from the file when the rewrite succeeds.
   Return the number available through port_shapes_at, or 0 if none.
   A new file can accept appends even when the count is zero.
   If reopening fails, the records already read remain available. */
int port_shapes_open(size_t size, int room);
/* Return record i from the last open, counting from zero, or NULL for an invalid index.
   Newest runs come first, in file order within each run. The pointer stays valid
   until port_shapes_close or the next port_shapes_open. Appends leave this list unchanged. */
void const *port_shapes_at(int i);
/* Append a record to the file for this run. The caller skips hashes it remembers.
   Once its hash table fills, it can supply the same record again. */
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
   sets Mesa's cache directory, size limit or disable flag.
   The folder must have an absolute path and be usable. */
void port_code_folder(void);
/* Return 1 if the cache bytes fit the file limit, begin with a driver header that matches
   the card and hold data after that header. Return 0 if not. */
int port_code_whole(struct port_code_card const *card, void const *bytes, size_t size);
/* Return the saved cache bytes for this card and driver and set *size to their length.
   The caller frees the bytes. On failure return NULL and set *size to zero.
   Delete invalid or mismatched files. Keep the file on a read error or if allocation fails. */
void *port_code_read(struct port_code_card const *card, size_t *size);
/* Name the work file for one process. Return zero if the name does not fit. */
int port_cache_path(char *out, size_t room, char const *path);
/* Replace the cache file with these bytes. Return 0 on failure and leave the old file in place. */
int port_code_write(struct port_code_card const *card, void const *bytes, size_t size);
/* Try to delete the saved pipeline cache file.
   Leave the file alone if caching is disabled or its path is unavailable. */
void port_code_forget(void);

#endif
