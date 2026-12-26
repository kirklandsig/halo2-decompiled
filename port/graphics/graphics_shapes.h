/* port/graphics/graphics_shapes.h: the shapes made ahead of their first draw: a level's, worked out from its
   materials (graphics_level.c), the game's own passes' (graphics_own.c), those kept from run to run
   (graphics_shapes.c), and the driver's finished code (graphics_code.c). */
#ifndef PORT_GRAPHICS_SHAPES_H
#define PORT_GRAPHICS_SHAPES_H

#include "graphics_core.h"

/* ---- a level's shapes (graphics_level.c) ---- */

/* the device's states that a pass is set in, kept and put back */
struct port_level_saved
{
	DWORD render[PORT_RENDER_STATE_COUNT], stages[PORT_TEXTURE_STAGES][32];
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
	unsigned long materials, passes, different, told, over;
};
void port_level_counts_of(struct port_level_counts *out);

/* ---- the list kept from run to run (graphics_shapes.c) ---- */

/* whether a list is wanted at all (HALO2_PORT_SHAPES is not 0) */
int port_shapes_wanted(void);
/* the list read, of records of so many bytes, and opened to add to: how many it has, at most room of them, those used
   last; 0 with no list or an empty one */
int port_shapes_open(size_t size, int room);
/* a record read, from 0 on: the last run's first, in the order it used them */
void const *port_shapes_at(int i);
/* a record this run uses, given once, the first time */
void port_shapes_add(void const *record);
void port_shapes_close(void);

/* ---- the driver's finished code, kept from start to start (graphics_code.c) ---- */

/* the card and the driver it is for, as the interface gives them */
struct port_code_card
{
	uint32_t vendor, device, driver;
	uint8_t mark[16];                    /* the driver's own, another one with each of its versions */
};
/* the driver's own head of its bytes: its length, its version (1), the
   card's maker and number, the driver's mark */
#define PORT_CODE_DRIVER_HEAD 32
#define PORT_CODE_FILE "driver-code.bin"
#if defined(__APPLE__) && !defined(PORT_CODE_BYTES)
/* MoltenVK's cache holds each shader's Metal source: a level's shapes come past 32 MB, and a buffer too small for all of
   it gets nothing at all */
#define PORT_CODE_BYTES (256u << 20)
#endif
#ifndef PORT_CODE_BYTES                  /* (a test's build has less) */
#define PORT_CODE_BYTES (32u << 20)      /* the most of the driver's bytes kept in the file */
#endif
#define PORT_CODE_FOLDER "driver-code"
#define PORT_CODE_FOLDER_MOST "256M"     /* the most the driver keeps in that folder, in the driver's own way to say it */
/* whether any is kept at all (HALO2_PORT_DRIVER_CODE is not 0) */
int port_code_wanted(void);
/* the driver's own folder in the port's named to it: called before the loader is opened */
void port_code_folder(void);
/* whether bytes begin as this card's driver's do, and are no more than the file takes */
int port_code_whole(struct port_code_card const *card, void const *bytes, size_t size);
/* the bytes kept for this card and driver, the caller's to free; NULL with none */
void *port_code_read(struct port_code_card const *card, size_t *size);
/* these in place of those kept; 0 where the old ones stay */
int port_code_write(struct port_code_card const *card, void const *bytes, size_t size);
/* the file goes */
void port_code_forget(void);

#endif
