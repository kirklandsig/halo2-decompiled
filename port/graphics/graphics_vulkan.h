/* port/graphics/graphics_vulkan.h: the Vulkan backend as the rest of the device calls it (graphics_vulkan.c
   and vulkan/). It is off unless HALO2_PORT_GRAPHICS is "vulkan" and the PC has a card for it. */
#ifndef PORT_GRAPHICS_VULKAN_H
#define PORT_GRAPHICS_VULKAN_H

#include "graphics_target.h"

/* what the processor puts into a depth buffer for a word: a clear's
   value, and a floating-point buffer's copy from the memory */
float port_vulkan_depth_fraction(DWORD depth, int float_depth);
/* The other kind of depth, for draws tested on w in the lighter way: one over
   the word (1 for the word 0, and 0 for the largest, which stands for all that
   lies farther: the sky does). A triangle's 1/w goes evenly across the screen,
   so the card works it out itself and tests it before the shader; a float
   holds it as finely as the word far off, and more finely near. The nearer is
   then the larger, and the compare functions are turned round. Either kind is
   PORT_DEPTH_STEP over the other */
float port_vulkan_depth_over(DWORD depth);
/* a floating-point depth buffer's fraction back to its word: the nearest
   (0 for less than nothing and for no number, the largest from 1 on) */
DWORD port_vulkan_depth_word(float fraction);
/* the host device's name once the backend is on */
char const *port_vulkan_device_name(void);
/* clears a rectangle of the target's image to a colour (every channel);
   1 when the backend did it, 2 when it did and the caller is to do the
   same clear in the memory too (the check), 0 when it is off or failed */
int port_vulkan_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, D3DCOLOR color);
/* clears a rectangle of the depth and stencil image: aspects 1 the depth,
   2 the stencil (the other is kept), to the parts of a depth word; the
   results as port_vulkan_clear's */
int port_vulkan_clear_depth(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height,
	DWORD aspects, DWORD word);
/* whether the backend keeps the depth buffer as a floating-point depth
   (the host device has no 24-bit one), for the notes */
char const *port_vulkan_depth_format_name(void);
/* the game (or the device's own software path) is about to read or write
   the memory at this physical address: when an image covers it and holds
   newer pixels they are copied to the memory first, and the memory counts
   as newer from here on (with the check the memory is never behind, and
   what the game writes is found by comparing) */
void port_vulkan_memory_access(DWORD physical, int why);
/* the same for BYTES from the address on (a texture with all its faces
   and levels, a container, a target): every image over any of them, not
   the one over the first byte alone. written: the memory counts as newer
   than each from here on; not written (a texture read): an image stays as
   new as the memory, so the next draw into it needs no copy back */
void port_vulkan_memory_range(DWORD physical, DWORD bytes, int why, int written);
/* brings the target's image up to date with the memory when the memory is
   newer, and gives the host device the recorded commands. With the check it
   waits for them and compares the image with the memory, byte for byte. 0
   when there is no image or a step failed */
int port_vulkan_settle(struct port_target const *target);
/* brings the target's image up to date with the memory (what the game or
   the software path wrote there since) and waits for the host device, with
   no comparison; 0 when there is no image or a step failed */
int port_vulkan_sync(struct port_target const *target);
/* the image's pixels as the backend holds them (width * 4 bytes a row);
   0 when there is no image */
int port_vulkan_read(struct port_target const *target, unsigned char *pixels);
/* with the check, every image the backend keeps of a swizzled
   target is brought up to date with the memory and compared with it
   (unswizzled), at a presented frame */
void port_vulkan_check_swizzled(void);
/* drops the image over this physical address, or every image */
void port_vulkan_forget(DWORD physical);
void port_vulkan_forget_all(void);
/* the game handed the memory from this physical address on, length bytes
   (the runtime's page-protection call says so, port/runtime/host_memory.h):
   every image over any of it goes, its pixels not copied back; the
   images dropped. The backend gives the runtime this call itself when it
   comes on; a plain call for the tests. */
unsigned port_vulkan_handed_on(DWORD physical, DWORD length);
/* the presents whose commands went to the card without a wait, the command buffers waited for
   (their fence) before they were recorded into again or for the window's frame, and the frames
   handed to the window from its copies; the first none with the check */
void port_vulkan_submit_counts(unsigned long counts[3]);
/* the memory compared with the backend's kept copies on the drawing
   thread: the textures' compares at a draw and the bytes they handed to
   memcmp; the targets' compares of their memory with the copy kept when
   the two were last in step (port_vk_upload_changes: at the target's use
   and at the present), of them the depth buffer's (compared whole), of
   them with a change found, and their bytes handed to memcmp */
void port_vulkan_memory_compare_counts(unsigned long long counts[6]);
/* the shapes' and the pipelines' lookups at a draw, the
   entries passed by their key's hash, and the keys compared whole */
void port_vulkan_lookup_counts(unsigned long long counts[3]);
/* the kept textures whose kept copy's memory (from the first byte of level 0 to
   past the last level of the last face) or palette lies over the memory from
   bits for bytes: each compared again at its next draw
   (port_memory_changes_of); how many */
unsigned port_vulkan_memory_marked(void const *bits, size_t bytes);
/* for the host test (host/wide_test.c): a draw of this state's triangles into
   corners, PORT_PIXEL_TRIANGLE_FLOATS each, the first of them the buffer's
   float number first_float, from triangles written out or (NULL) from their
   places among vertices; wide 0: each one number at a time. counts: the
   triangles past level 0, written wide, one number at a time, then the mask
   of the stages on and of those whose planes a triangle weighed through 1/w
   takes */
void port_vulkan_record_test(struct port_pixel_state const *pixel, int wide, struct port_triangle const *triangles,
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count, float *corners, size_t first_float,
	unsigned long counts[5]);
/* The lighter corners from vertices already on the step (host/wide_test.c).
   1 the same bits as the full rule, -1 different, 0 the full rule needed. */
int port_vulkan_light_test(struct port_pixel_state const *pixel, struct port_vertex_out const *vertices,
	unsigned const place[3]);
/* One face of a byte image or an image of fours, also for host/decode_test.c.
   Pack selects the pixel stage's readers. On failure the image needs floats. */
int port_vulkan_texture_level(struct port_sampler const *s, DWORD level, DWORD face, float const divisors[4],
	int fours, BYTE *out);
/* a clear of some channels about to be done in the memory
   (counted by kind), and the copies back by kind as the notes' text */
void port_vulkan_clear_kind(DWORD physical, DWORD mask);
void port_vulkan_back_kinds_text(char *text, size_t room);
/* a clear of some channels (mask: the colour word's bytes it
   writes) drawn on the target's image: 0 not done, 1 done, 2 done with the
   check (the memory is cleared too); and how many were done so */
int port_vulkan_clear_some(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color);
unsigned long port_vulkan_clear_some_done(void);
/* the present's part of the backend: the memory's newer pixels to the back
   buffer's image, with window set a copy of the image into a buffer of host
   memory for the window recorded with the frame's commands (*copied 1 when it
   was), and the commands given to the host device without a wait (with the
   check: waited for, and the image compared with the memory, as
   port_vulkan_settle); 1 when there is an image */
int port_vulkan_present(struct port_target const *target, int window, unsigned long frame, int *copied);
/* the commands recorded so far go to the host device without a
   wait, at the present of a frame left out; 1 when there were any; and how
   many such presents had some */
int port_vulkan_give(void);
/* the window's next frame among those copied after frame
   `after`: the newest before frame `now` (this present's), its commands
   waited for if need be; else this present's own if its commands were
   waited for at the present (this present's is never waited for here).
   1 with its pixels (width * 4 bytes a row), size, format and number; each
   frame is handed once, in order, and any older one left is dropped.
   The pixels stay until port_vulkan_window_shown, which follows each 1:
   the program's end on another thread waits for it */
int port_vulkan_window_frame(unsigned long now, unsigned long after, unsigned char const **pixels, DWORD *width,
	DWORD *height, DWORD *format, unsigned long *frame);
void port_vulkan_window_shown(void);
/* makes the draw's pixel stage into a host shader and pipeline once per
   shape (graphics_vulkan.c); 1 when the host device took it */
int port_vulkan_pixel_shader(struct port_pixel_state const *state);
/* a draw through the pixel stage by the drawing backend (graphics_vulkan.c):
   its shader, its textures as host images, the blend, depth and stencil
   tests as the pipeline's state, its constants in a uniform buffer; on the
   target's image and the depth buffer's. 0 when the backend did not draw
   it (the caller draws it in memory, after port_vulkan_memory_range on
   the target and the depth buffer), 1 when it did, 2 when it did and the
   check wants the same draw in memory too (then port_vulkan_software_drew
   after it) */
int port_vulkan_pixel_draw(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel);
/* the same draw from its vertices and its triangles' places in
   them (port_assemble_places) */
int port_vulkan_pixel_draw_places(struct port_target const *target, struct port_vertex_out const *vertices,
	unsigned const (*places)[3], unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask,
	struct port_pixel_state const *pixel);
/* the draws made through a stipple pattern with a hole */
unsigned long port_vulkan_stipple_draws(void);
/* the driver's code: the bytes this run began with, those written last, how
   often */
void port_vulkan_code_counts(unsigned long counts[3]);
/* a level's shapes worked out from the materials the game has
   loaded for it and made before its first frame (graphics_vulkan.c). The
   device calls it at a clear; it looks at three pointers
   unless a level has just come */
void port_vulkan_level(void);
/* the check: the software path drew the same draw in memory, within the
   rectangle (and on the depth buffer's memory): the kept copies follow,
   so what was drawn is not taken for the game's own writes */
void port_vulkan_software_drew(struct port_target const *target, DWORD x0, DWORD y0, DWORD x1, DWORD y1,
	struct port_pixel_state const *pixel);
/* the backend reads the queries of the test with this serial, waiting for
   the host device if it must (graphics_vulkan.c; nothing when it is off
   or has none). What is finished is read first, then only the
   test's own commands are waited for */
void port_vulkan_queries_settle(unsigned long serial);
/* the same for the queries of the commands the host device has
   finished by now, with no wait */
void port_vulkan_queries_look(void);
/* whether a frame's copy for the window or the frame file
   (port_vulkan_present) is there to take without a wait */
int port_vulkan_window_ready(void);

#endif
