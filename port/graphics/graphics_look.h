/* After a look-key press, log the draws and triangles covering the center
   pixel of one full frame to stderr, including offscreen draws they sample.
   Only the device thread uses these calls. */
#ifndef PORT_GRAPHICS_LOOK_H
#define PORT_GRAPHICS_LOOK_H

#include "graphics_target.h"

/* Nonzero while recording a frame. */
extern int port_look_active;

/* While active, port_target_dispatch passes each draw here before either
   rasterizer runs. rectangle gives left, top, right and bottom, with right
   and bottom excluded. mask selects the color bytes to write. */
void port_look_draw(struct port_target const *target, struct port_triangle_list const *list,
	DWORD const rectangle[4], DWORD mask, struct port_pixel_state const *pixel);

/* At present, finish the active report and start the next requested frame.
   presses counts all look-key presses. drawn means the device drew the
   frame without losing it. */
void port_look_present(unsigned presses, int drawn);

/* The C host sees the game's table as bytes. test_look_targets.py checks
   these slots and sizes against e_render_target and s_render_target. */
enum
{
	LOOK_SCREEN_COPY = 18,
	LOOK_SECOND_SCREEN_COPY = 20,
	LOOK_SKY_REFLECTION = 21,
	LOOK_WATER_REFRACTION = 22,
	LOOK_TARGET_COUNT = 39,
	LOOK_TARGET_SIZE = 0x98,
	LOOK_TEXTURE_HEADER = 4
};

/* Shader words shared by the report and its host test. */
enum { LOOK_VERTEX_CONTROL_WORD = 3, LOOK_LAST_INSTRUCTION = 1 };
enum { LOOK_UNIQUE_C0 = 0x1000, LOOK_UNIQUE_C1 = 0x10000 };

#endif
