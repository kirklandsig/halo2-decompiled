/* port/graphics/graphics_shapes.h: the shapes made ahead of their first draw: a level's, worked out from its
   materials (graphics_level.c), the game's own passes' (graphics_own.c), those kept from run to
   run (graphics_shapes.c), and the driver's finished code (graphics_code.c). */
#ifndef PORT_GRAPHICS_SHAPES_H
#define PORT_GRAPHICS_SHAPES_H

#include "graphics_core.h"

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
/* 0 no level is there, 1 the one of the call before, 2 a new one */
int port_level_arrived(void);
/* whether the level there is the menus' */
int port_level_menus(void);
struct port_level_counts
{
	unsigned long materials, passes, different, told, over;
};
void port_level_counts_of(struct port_level_counts *out);
/* (graphics_shapes.c) the list's file. Opened for records of size bytes, at
   most room of them read: how many (0 with no list); a record read, those the
   last run used first; one this run uses for the first time; closed
   (port_shapes_end_file: no more added) */
int port_shapes_open(size_t size, int room);
/* whether a list is wanted at all (HALO2_PORT_SHAPES is not 0) */
int port_shapes_wanted(void);
void const *port_shapes_at(int i);
void port_shapes_add(void const *record);
void port_shapes_end_file(void);
void port_shapes_close(void);
/* graphics_code.c: the driver's finished code, kept from start to start. The
   card and driver it is for, as the interface gives them */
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
/* MoltenVK's cache holds each shader's Metal source: a level's shapes come past 32 MB, and a buffer too small for
   all of it gets nothing at all, so the file stopped growing there and was then forgotten */
#define PORT_CODE_BYTES (256u << 20)
#endif
#ifndef PORT_CODE_BYTES                  /* (a test's build has less) */
#define PORT_CODE_BYTES (32u << 20)      /* the most of the driver's bytes kept in the file */
#endif
#define PORT_CODE_FOLDER "driver-code"
#define PORT_CODE_FOLDER_MOST "256M"     /* and of its own folder, as the driver takes it */
/* whether any is kept at all (HALO2_PORT_DRIVER_CODE is not 0) */
int port_code_wanted(void);
/* the driver's own folder in the port's: called before the loader is opened */
void port_code_folder(void);
int port_code_whole(struct port_code_card const *card, void const *bytes, size_t size);
void *port_code_read(struct port_code_card const *card, size_t *size);
int port_code_write(struct port_code_card const *card, void const *bytes, size_t size);
void port_code_forget(void);

#endif
