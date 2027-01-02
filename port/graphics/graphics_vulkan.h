/* port/graphics/graphics_vulkan.h: the Vulkan backend as the rest of the device calls it (graphics_vulkan.c
   and vulkan/). It needs a Vulkan device and HALO2_PORT_GRAPHICS set to "vulkan", the default on Android.

   graphics_test_calls.h declares the calls to begin with: port_vulkan_on, which checks the setting and
   tries to start the requested backend at its first call, port_vulkan_checking and port_vulkan_end.

   The words used below. The check is HALO2_PORT_GRAPHICS_CHECK: the software path draws everything in the memory
   too, and the two are compared. An image is parked while another target is over its memory: it holds no pixels
   then. Carried bytes are pixels in a buffer of the backend that are newer than the memory
   (vulkan/carried_ranges.h). docs/words.md explains swizzled and the lighter way. */
#ifndef PORT_GRAPHICS_VULKAN_H
#define PORT_GRAPHICS_VULKAN_H

#include "graphics_target.h"

/* Returns the depth fraction for a clear or a copy from memory.
   Pass the depth in the low 24 bits. For a packed depth and stencil
   word, shift it right by eight first. A floating-point buffer uses
   depth divided by 2^24. A fixed-point buffer uses depth divided by
   the largest 24-bit depth, rounded to a float. */
float port_vulkan_depth_fraction(DWORD depth, int float_depth);
/* Returns the reciprocal depth for draws that test w in the lighter way.
   Zero maps to 1. The largest word maps to 0 and stands for everything
   farther away, including the sky. Between these endpoints, dividing
   PORT_DEPTH_STEP by the floating-point depth fraction gives the reciprocal
   depth, and vice versa.
   A triangle's 1/w varies evenly across the screen, so the card can compute
   and test it before the shader runs. A float gives more precision up close but can
   map adjacent depth words to the same value far away. Nearer depths are larger, so the
   comparison functions reverse direction. */
float port_vulkan_depth_over(DWORD depth);
/* a floating-point depth buffer's fraction back to its word: the nearest
   (0 for less than nothing and for NaN, the largest from 1 on) */
DWORD port_vulkan_depth_word(float fraction);
/* the host device's name once the backend is on */
char const *port_vulkan_device_name(void);
/* clears a rectangle of the target's image to a color (every channel);
   1 when the backend did it, 2 when it did and the caller is to do the
   same clear in the memory too (the check), 0 when it is off or failed */
int port_vulkan_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, D3DCOLOR color);
/* clears a rectangle of the depth and stencil image: aspects 1 the depth,
   2 the stencil (the other is kept), to the parts of a depth word; the
   results as port_vulkan_clear's */
int port_vulkan_clear_depth(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height,
	DWORD aspects, DWORD word);
/* the backend's depth and stencil format, or why there is none, for the notes */
char const *port_vulkan_depth_format_name(void);
/* the game (or the device's own software path) is about to read or write
   the memory at this physical address: when an image covers it and holds
   newer pixels they are copied to the memory first, and the memory counts
   as newer from here on (with the check the memory is never behind, and
   what the game writes is found by comparing). why is the PORT_DOWNLOAD_
   value (graphics_target.h) that names what asked, for the notes */
void port_vulkan_memory_access(DWORD physical, int why);
/* Copies newer pixels and carried bytes back to memory for the range
   of bytes starting at physical. This covers every active image that
   overlaps the range, including later faces and levels of a texture.
   The range can also cover a container or a target.
   Set written if the caller may write. Outside check mode, memory then
   counts as newer than each affected image. With the check on, the
   backend finds changes by comparison. A texture read leaves each memory_newer
   flag unchanged. An image already in step needs no upload on its
   next draw. */
void port_vulkan_memory_range(DWORD physical, DWORD bytes, int why, int written);
/* Updates the target's image from newer pixels in memory and submits
   the recorded commands. Returns 0 if the image is missing or the
   update, submission or required wait fails. Otherwise returns 1.
   With the check on, it waits and tries to compare the image with
   memory byte for byte. The comparison does not affect the result. */
int port_vulkan_settle(struct port_target const *target);
/* brings the target's image up to date with the memory (what the game or
   the software path wrote there since) and waits for the host device, with
   no comparison; 0 when there is no image or a step failed */
int port_vulkan_sync(struct port_target const *target);
/* Copies the image as the backend holds it into pixels, width * 4 bytes
   per row. Call port_vulkan_sync first to include changes from memory.
   Returns 1 on success or 0 if the image is missing or the copy fails. */
int port_vulkan_read(struct port_target const *target, unsigned char *pixels);
/* with the check, every active image of a swizzled
   target is brought up to date with the memory and compared with it
   (unswizzled), at a presented frame */
void port_vulkan_check_swizzled(void);
/* drops all images over this physical address, or every image, with their carried bytes */
void port_vulkan_forget(DWORD physical);
void port_vulkan_forget_all(void);
/* Drops every image that overlaps the length bytes from physical, without
   copying pixels back. It also drops carried bytes in that range. The game has given that memory to a
   new user (the runtime's page-protection call says so, port/runtime/host_memory.h).
   Returns the number dropped. Parked images go too but are not counted.
   The runtime calls it through port_vk_memory_handed_on, even with the backend
   off. The tests call it directly. */
unsigned port_vulkan_handed_on(DWORD physical, DWORD length);
/* the presents whose commands went to the card without a wait (including frames left out),
   the waits for command buffers' fences, and the frames handed to the window from its copies or directly */
void port_vulkan_submit_counts(unsigned long counts[3]);
/* Reports how often the drawing thread compares memory with saved copies.
   counts[0] counts texture comparisons at a draw.
   counts[1] counts texture bytes passed to memcmp.
   counts[2] counts color and depth target comparisons.
   counts[3] counts just the depth comparisons. Each covers the whole buffer.
   counts[4] counts color and depth comparisons that find a change.
   counts[5] counts color and depth bytes passed to memcmp.
   At target use and at present, port_vk_upload_changes compares memory
   with its saved copy if the check is on and no full upload is due.
   Checked draws update that copy from software
   memory even if the backend's image differs. */
void port_vulkan_memory_compare_counts(unsigned long long counts[6]);
/* Marks cached textures for another comparison at their next draw
   (port_memory_changes_of). Returns the number newly marked.
   A texture qualifies if its palette or any part of its saved range
   overlaps the bytes starting at bits. The saved range runs from the
   first byte of level 0 through the last level of the last face. */
unsigned port_vulkan_memory_marked(void const *bits, size_t bytes);
/* Writes triangle records starting at corners for host/wide_test.c.
   Each record takes PORT_PIXEL_TRIANGLE_FLOATS floats. first_float
   gives the offset of corners in floats from the start of this part
   of the ring buffer. The writer stores offsets relative to that start.
   If triangles is NULL, places gives the three vertex numbers for each
   triangle. With wide set to 0, the function always uses port_vk_record_one.
   counts[0] counts triangles with a stage whose triangle level exceeds 0.25.
   counts[1] counts triangles written by port_vk_record_wide.
   counts[2] counts triangles written by port_vk_record_one.
   counts[3] is the mask of active texture stages.
   counts[4] marks the stages whose planes a triangle uses when its
   coordinates are weighted by 1/w. */
void port_vulkan_record_test(struct port_pixel_state const *pixel, int wide, struct port_triangle const *triangles,
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count, float *corners, size_t first_float,
	unsigned long counts[5]);
/* Writes a draw's triangles for lighter shading and compares each with
   the full calculation of its corners (host/wide_test.c).
   A vertex can be written twice, once for triangles whose three w values
   match and once for triangles whose w values differ.
   The USED vertices must already have x and y on the rasterizer's grid.
   corners has room for three corners a triangle. numbers has room for three
   numbers a triangle, which name its corners there. A triangle with a
   vertex that cannot be shared is left out of both.
   Returns how many triangles it compared, even if none reused a vertex,
   or -1 for a difference or where there is no memory. */
long port_vulkan_light_test(struct port_pixel_state const *pixel, struct port_vertex_out const *vertices, unsigned used,
	unsigned const (*places)[3], unsigned count, float *corners, uint32_t *numbers);
/* Decodes one face of a texture level into out. Returns 1 on success.
   Supply the format's channel divisors. With fours set to 0, allow
   four bytes per texel. Otherwise allow 16 bytes per texel for the
   texel itself and its neighbors to the right, below and diagonally
   below right. Neighbors wrap at the edges.
   On failure try floats or, for lighter shading, rounded bytes.
   host/decode_test.c also uses this call. */
int port_vulkan_texture_level(struct port_sampler const *s, DWORD level, DWORD face, float const divisors[4],
	int fours, BYTE *out);
/* port_vulkan_clear_kind counts a clear of some channels that is about to be
   done in the memory, if the image's newer pixels must come back for it. mask
   covers the color word's bytes the clear writes.
   port_vulkan_back_kinds_text writes the copies back, counted by kind, into
   text for the notes, or "none" */
void port_vulkan_clear_kind(DWORD physical, DWORD mask);
void port_vulkan_back_kinds_text(char *text, size_t room);
/* a clear of some channels (mask: the color word's bytes it
   writes) drawn on the target's image: 0 not done, 1 done, 2 done with the
   check (the memory is cleared too); and how many were done so */
int port_vulkan_clear_some(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color);
unsigned long port_vulkan_clear_some_done(void);
/* Updates the back buffer's image from newer pixels in memory and
   submits the frame's commands without waiting. With the check on,
   it waits and tries to compare the image with memory as port_vulkan_settle does.
   Returns 1 if the image exists and the update, submission and any
   required wait succeed. Otherwise returns 0. The comparison does
   not affect the result.
   With copy_frame set, it also tries to record a copy to host memory
   for the window with the frame's commands. It sets *copied to 1 if
   it records the copy and to 0 otherwise. */
int port_vulkan_present(struct port_target const *target, int copy_frame, unsigned long frame, int *copied);
/* the commands recorded so far go to the host device without a
   wait, at the present of a frame left out. 1 when commands were given */
int port_vulkan_give(void);
/* the window's next frame among those copied after frame
   `after`: the newest before frame `now` (this present's), its commands
   waited for if need be; else this present's own if its commands are
   known to have finished (this present's is never waited for here).
   1 with its pixels (width * 4 bytes a row), size, format and number; each
   frame is handed once, in order, and any older one left is dropped.
   The pixels stay until port_vulkan_window_shown, which follows each 1:
   the program's end on another thread waits for it */
int port_vulkan_window_frame(unsigned long now, unsigned long after, unsigned char const **pixels, DWORD *width,
	DWORD *height, DWORD *format, unsigned long *frame);
void port_vulkan_window_shown(void);
/* Draws triangles through the Vulkan pixel stage (vulkan/pixel_draw.h),
   within [x0, x1) by [y0, y1). mask covers the color word's bytes the
   draw may write.
   The shader reads textures from host images and constants from a
   uniform buffer. The pipeline controls blending and the depth and
   stencil tests on the target and depth images.
   Returns 0 if Vulkan leaves the draw to software. Before drawing in
   memory, call port_vulkan_memory_range for each texture read, including
   all its faces and levels, with written set to 0. Call it with written
   set to 1 for the target and any depth or stencil buffer in use.
   Returns 1 if Vulkan draws the triangles. Returns 2 if Vulkan draws
   them and the check also requires the same draw in memory. Call
   port_vulkan_software_drew after that software draw.
   A negative result means Vulkan drew only the first -result triangles.
   Check those if requested and draw the rest in software. */
int port_vulkan_pixel_draw(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel);
/* the same draw from its vertices, USED of them, and its triangles' places in
   them (port_assemble_named) */
int port_vulkan_pixel_draw_places(struct port_target const *target, struct port_vertex_out const *vertices, unsigned used,
	unsigned const (*places)[3], unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask,
	struct port_pixel_state const *pixel);
/* the draws made through a stipple pattern with a hole */
unsigned long port_vulkan_stipple_draws(void);
/* the driver's pipeline cache, which a file keeps from run to run
   (vulkan/driver_code.h): the bytes the open device's cache began with, those
   written last, how often they were written */
void port_vulkan_code_counts(unsigned long counts[3]);
/* Starts preparing shapes from a new level's materials when enabled
   (vulkan/level_shapes.h). The device calls this at clears on the game
   thread. Three pointers tell whether a new level has arrived. The game
   limits the wait for priority shapes. Remaining shapes can finish while
   the game runs or at their first draw. */
void port_vulkan_level(void);
/* Returns 1 while the game shows a film (graphics_present.c). */
int port_film_on_screen(void);
/* Set at a game-thread present during a film.
   port_vk_level_beside clears it during level preparation. */
extern int port_film_came_last;
/* the check: the software path drew the same draw in memory, within the
   rectangle (and on the depth buffer's memory): the kept copies follow,
   so what was drawn is not taken for the game's own writes */
void port_vulkan_software_drew(struct port_target const *target, DWORD x0, DWORD y0, DWORD x1, DWORD y1,
	struct port_pixel_state const *pixel);
/* the backend reads the queries of the test with this serial, waiting for
   the host device if it must (vulkan/queries.h, nothing when it is off
   or has none). What is finished is read first, then the test's last
   submission is waited for, or all commands if still recording the test */
void port_vulkan_queries_settle(unsigned long serial);
/* the same for the queries of the commands the host device has
   finished by now, with no wait */
void port_vulkan_queries_look(void);
/* whether there are copies for the window or the frame file
   (port_vulkan_present) and all are finished */
int port_vulkan_window_ready(void);

#endif
