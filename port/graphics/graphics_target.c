/* port/graphics/graphics_target.c: the pixels of the device's colour
   targets and the frame that is presented. The headless device does the
   clear in the target's own memory, so the memory the game locks holds what
   a working device would show for a clear and the game's own writes; the
   drawing backend (graphics_vulkan.c, off by default) does the clear on an
   image of its own instead, and this file keeps that image and the memory
   in step: the image's pixels come to the memory before the game reads or
   writes it, and the memory's pixels go to the image before the backend
   works on it again and when the frame is presented. With
   HALO2_PORT_FRAME_FILE naming a file, presented frames are written to it
   as a picture, from the backend's image when the backend is on and from
   the device's memory when it is not, so the two can be compared byte for
   byte. With HALO2_PORT_GRAPHICS_CHECK the two are kept side by side in
   one run: the clear is done both ways, and every presented frame's image
   is compared with the memory (graphics_vulkan.c).

   What the game's code shows:
   - The clear covers the viewport: function_14b60 calls function_14ac0
     first when the picture is letterboxed (g_485607), which sets the
     viewport to the whole 640 x 480, clears, and sets the saved viewport
     back before the caller's own clear. Every caller passes no rectangles
     (count 0, a null pointer).
   - The flag word: function_14b60 builds it from the game's own flags:
     its bit 0 gives 0xf0 (the colour), its bits 1 to 4 give 0x10, 0x20,
     0x40 and 0x80 (one colour channel each), its bits 5 and 6 give 1 and
     2 (depth and stencil, cleared to the depth and stencil arguments).
     The word is the graphics unit's clear word; the public register
     descriptions of that unit give the channels as red 0x10, green 0x20,
     blue 0x40 and alpha 0x80.
   - The colour is a 32-bit word with alpha in the top byte, then red,
     green and blue (the game clears a normal map's target to 0x8080ff,
     the flat normal: x and y a half, z one), and a 32-bit frame buffer
     pixel is the same word (function_13d80 writes one word a pixel,
     function_13f10 copies frame buffer rows into 32-bit bitmaps).
   - The back buffer is linear, 32 bits a pixel, and the game makes its
     own headers over the frame buffers' memory (function_14600: the back
     buffer's words over the depth buffer's data as a colour target), so a
     target is known by where its data is, not by its header. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics.h"

struct port_target_counts port_target_counts;

/* ---- targets ---- */

/* the linear 32-bit colour formats: 0x12 and 0x1e, the linear twins of
   the game's bitmap formats 11 and 10 in g_450768 (function_12490 asks
   for the back buffer in 6, whose twin is 0x12; function_14600's views of
   the frame buffers carry 0x12; function_13f10 reads frame buffer rows
   into bitmaps of formats 10 and 11) */
static int port_target_format(DWORD format)
{
	return format == 0x12 || format == 0x1e;
}

int port_target_describe(struct D3DPixelContainer const *surface, struct port_target *out)
{
	struct port_level level;
	DWORD format;
	if (!surface || !surface->Size || !surface->Data)
		return 0;
	format = (surface->Format >> 8) & 0xff;
	if (!port_target_format(format) || !port_container_level(surface, 0, 0, &level))
		return 0;
	if (level.pitch < level.width * 4 || (level.pitch & 3) ||
		!port_video_contains(surface->Data, (size_t)level.pitch * level.height))
		return 0;
	out->physical = surface->Data;
	out->bits = (BYTE *)port_video_pointer(surface->Data);
	out->width = level.width;
	out->height = level.height;
	out->pitch = level.pitch;
	out->format = format;
	return 1;
}

/* ---- the clear ---- */

/* the bytes of a pixel each colour flag covers (see the top of the file) */
static DWORD port_clear_mask(DWORD flags)
{
	return ((flags & 0x10) ? 0x00ff0000u : 0) | ((flags & 0x20) ? 0x0000ff00u : 0) |
		((flags & 0x40) ? 0x000000ffu : 0) | ((flags & 0x80) ? 0xff000000u : 0);
}

/* the software clear: the masked bytes of every pixel of the rectangle */
static void port_software_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height,
	DWORD mask, D3DCOLOR color)
{
	DWORD row, column;
	for (row = 0; row < height; row++)
	{
		DWORD *pixels = (DWORD *)(target->bits + (size_t)(y + row) * target->pitch) + x;
		if (mask == 0xffffffffu)
			for (column = 0; column < width; column++)
				pixels[column] = color;
		else
			for (column = 0; column < width; column++)
				pixels[column] = (pixels[column] & ~mask) | (color & mask);
	}
}

void port_target_clear(DWORD flags, D3DCOLOR color)
{
	struct port_target target;
	D3DVIEWPORT8 const *viewport = &port_graphics.viewport;
	DWORD mask = port_clear_mask(flags);
	DWORD x0, y0, x1, y1;
	if (!mask || !port_target_describe((struct D3DPixelContainer const *)port_graphics.render_target, &target))
	{
		/* depth and stencil alone, or a target the device cannot work on
		   (a 16-bit or swizzled render texture): counted */
		port_target_counts.uncleared++;
		return;
	}
	/* the viewport, kept inside the target */
	x0 = viewport->X < target.width ? viewport->X : target.width;
	y0 = viewport->Y < target.height ? viewport->Y : target.height;
	x1 = viewport->Width < target.width - x0 ? x0 + viewport->Width : target.width;
	y1 = viewport->Height < target.height - y0 ? y0 + viewport->Height : target.height;
	if (mask == 0xffffffffu && port_vulkan_on())
	{
		int done = port_vulkan_clear(&target, x0, y0, x1 - x0, y1 - y0, color);
		if (done)
			port_target_counts.backend_clears++;
		if (done == 1)
			return;
		/* 2: the check keeps the headless device's memory alongside, so
		   the clear is done there as well; 0: the backend is off */
	}
	/* in memory: the headless device, and a clear of some channels only
	   (the backend's clear writes all four); with the backend on, the
	   image's pixels come to the memory first and go back afterwards */
	else if (port_vulkan_on())
		port_vulkan_memory_access(target.physical);
	port_software_clear(&target, x0, y0, x1 - x0, y1 - y0, mask, color);
	port_target_counts.software_clears++;
}

/* ---- the game's own reads and writes ---- */

void port_target_memory_access(struct D3DPixelContainer const *container)
{
	if (container && container->Data && port_vulkan_on())
		port_vulkan_memory_access(container->Data);
}

void port_target_forget(void const *memory)
{
	if (memory && port_vulkan_on())
		port_vulkan_forget(port_video_physical(memory));
}

void port_target_forget_all(void)
{
	if (port_vulkan_on())
		port_vulkan_forget_all();
}

/* ---- the frame ---- */

static int port_back_buffer_target(struct port_target *out)
{
	return port_graphics.exists && port_graphics.back_buffer &&
		port_target_describe(&port_graphics.back_buffer->header.container, out);
}

char const *port_backend_name(void)
{
	static char name[320];
	if (!port_vulkan_on())
		return "headless";
	snprintf(name, sizeof(name), port_vulkan_checking() ? "vulkan, checked against the device's memory: %s" : "vulkan: %s",
		port_vulkan_device_name());
	return name;
}

unsigned port_backend_read_back_buffer(unsigned char *pixels, unsigned room)
{
	struct port_target target;
	DWORD row;
	size_t bytes;
	if (!pixels || !port_back_buffer_target(&target))
		return 0;
	bytes = (size_t)target.width * target.height * 4;
	if (room < bytes)
		return 0;
	if (port_vulkan_on() && port_vulkan_read(&target, pixels))
		return (unsigned)bytes;
	for (row = 0; row < target.height; row++)
		memcpy(pixels + (size_t)row * target.width * 4, target.bits + (size_t)row * target.pitch, target.width * 4);
	return (unsigned)bytes;
}

void port_backend_counts(unsigned long counts[8])
{
	counts[6] = port_target_counts.frames_checked;
	counts[7] = port_target_counts.frames_different;
	counts[0] = port_target_counts.software_clears;
	counts[1] = port_target_counts.backend_clears;
	counts[2] = port_target_counts.uncleared;
	counts[3] = port_target_counts.uploads;
	counts[4] = port_target_counts.downloads;
	counts[5] = port_target_counts.frames_written;
}

/* the frame file: HALO2_PORT_FRAME_FILE names it. With
   HALO2_PORT_FRAME_NUMBER (1 for the first frame presented since the
   program started) that frame alone is written; without it the first
   frame is written and then the newest one at most once a second. The
   file is a 32-bit bitmap picture (the common BMP form: a 54-byte header,
   then the rows from the bottom one up, four bytes a pixel: blue, green,
   red and the pixel's fourth byte), so it holds every byte of the frame
   in the order the frame buffer has them. It is written under a
   temporary name and renamed, so a reader never sees half a file. Beside
   it, under the same name with ".txt" added, go the backend's name, the
   frame's number and size and the target layer's counts at that moment
   (what a run's frames did: clears by where they were done, copies,
   frames checked). */
static void port_put32(unsigned char *at, DWORD value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
	at[2] = (unsigned char)(value >> 16);
	at[3] = (unsigned char)(value >> 24);
}

static int port_frame_write(char const *path, unsigned char const *pixels, DWORD width, DWORD height)
{
	unsigned char header[54];
	char temporary[1024];
	DWORD bytes = width * height * 4, row;
	FILE *file;
	int ok;
	if (snprintf(temporary, sizeof(temporary), "%s.tmp", path) >= (int)sizeof(temporary))
		return 0;
	file = fopen(temporary, "wb");
	if (!file)
		return 0;
	memset(header, 0, sizeof(header));
	header[0] = 'B';
	header[1] = 'M';
	port_put32(header + 2, 54 + bytes);    /* the file's size */
	port_put32(header + 10, 54);           /* where the pixels start */
	port_put32(header + 14, 40);           /* the size of the picture's own header */
	port_put32(header + 18, width);
	port_put32(header + 22, height);       /* positive: the bottom row first */
	header[26] = 1;                        /* one plane */
	header[28] = 32;                       /* bits a pixel; no compression */
	port_put32(header + 34, bytes);
	ok = fwrite(header, 1, sizeof(header), file) == sizeof(header);
	for (row = height; ok && row-- > 0;)
		ok = fwrite(pixels + (size_t)row * width * 4, 1, width * 4, file) == width * 4;
	if (fclose(file) != 0)
		ok = 0;
	if (ok && rename(temporary, path) != 0)
		ok = 0;
	if (!ok)
		remove(temporary);
	return ok;
}

static void port_frame_notes(char const *path, struct port_target const *target)
{
	char name[1024], temporary[1040];
	FILE *file;
	if (snprintf(name, sizeof(name), "%s.txt", path) >= (int)sizeof(name))
		return;
	snprintf(temporary, sizeof(temporary), "%s.tmp", name);
	file = fopen(temporary, "w");
	if (!file)
		return;
	fprintf(file, "backend\t%s\n", port_backend_name());
	fprintf(file, "frame\t%lu\n", port_graphics.swaps + 1);
	fprintf(file, "size\t%lu x %lu\n", (unsigned long)target->width, (unsigned long)target->height);
	fprintf(file, "clears in memory\t%lu\n", port_target_counts.software_clears);
	fprintf(file, "clears by the drawing backend\t%lu\n", port_target_counts.backend_clears);
	fprintf(file, "clears not drawn (depth and stencil alone, or a target not worked on)\t%lu\n",
		port_target_counts.uncleared);
	fprintf(file, "copies of the memory to the backend's image\t%lu\n", port_target_counts.uploads);
	fprintf(file, "copies of the backend's image to the memory\t%lu\n", port_target_counts.downloads);
	fprintf(file, "frame files written\t%lu\n", port_target_counts.frames_written);
	fprintf(file, "frames checked against the memory\t%lu\n", port_target_counts.frames_checked);
	fprintf(file, "frames that differed\t%lu\n", port_target_counts.frames_different);
	if (fclose(file) != 0 || rename(temporary, name) != 0)
		remove(temporary);
}

static void port_frame_file(struct port_target const *target)
{
	static int asked = -1;
	static char const *path;
	static unsigned long number;
	static struct timespec written;
	static int any;
	struct timespec now;
	unsigned char *pixels;
	size_t bytes = (size_t)target->width * target->height * 4;
	if (asked < 0)
	{
		char const *value = getenv("HALO2_PORT_FRAME_NUMBER");
		path = getenv("HALO2_PORT_FRAME_FILE");
		asked = path && *path;
		number = value ? strtoul(value, NULL, 10) : 0;
	}
	if (!asked)
		return;
	/* this frame's number: the frames presented before it, and itself */
	if (number)
	{
		if (port_graphics.swaps + 1 != number)
			return;
	}
	else
	{
		clock_gettime(CLOCK_MONOTONIC, &now);
		if (any && (now.tv_sec - written.tv_sec) * 1000000000LL + (now.tv_nsec - written.tv_nsec) < 1000000000LL)
			return;
		written = now;
	}
	pixels = malloc(bytes);
	if (!pixels)
		return;
	if (port_backend_read_back_buffer(pixels, (unsigned)bytes) == bytes &&
		port_frame_write(path, pixels, target->width, target->height))
	{
		any = 1;
		port_target_counts.frames_written++;
		port_frame_notes(path, target);
	}
	else
		port_graphics_note("graphics: the frame file could not be written");
	free(pixels);
}

void port_target_present(void)
{
	struct port_target target;
	if (!port_back_buffer_target(&target))
		return;
	/* the frame is the back buffer as the game left it: what the game
	   wrote into the memory since the backend last worked on its image
	   goes to the image now */
	if (port_vulkan_on())
		port_vulkan_settle(&target);
	port_frame_file(&target);
}
