/* port/speed/host/stand_ins.c: in place of the rest of the port, for a host test
   of the software drawing alone. port/speed/test.py links it into each such
   test. It has what the drawing reads of the device and asks of the runtime, as
   little of it as a test can do with. All of it is weak, so a test that needs
   more of a function defines its own. */

#define _GNU_SOURCE
#include <stddef.h>
#include <string.h>
#include <sys/mman.h>

#include "../../graphics/graphics.h"
#include "../../runtime/host_faults.h"
#include "../../runtime/host_memory.h"

#define ALONE __attribute__((weak))

ALONE DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];
ALONE DWORD D3D__TextureState[PORT_TEXTURE_STAGES][32];
ALONE struct port_graphics_state port_graphics;
ALONE struct port_target_counts port_target_counts;
ALONE unsigned long port_memory_epoch = 1;

/* (a test keeps no file in the folder of the port's data) */
int port_root_folder(char *folder, size_t size);
ALONE int port_root_folder(char *folder, size_t size)
{
	(void)folder;
	(void)size;
	return -1;
}

ALONE unsigned long port_visibility_serial(void)
{
	return 0;
}

ALONE void port_graphics_note(char const *text)
{
	(void)text;
}

ALONE void *port_video_pointer(DWORD physical)
{
	(void)physical;
	return NULL;
}

ALONE int port_format_bits(DWORD format)
{
	(void)format;
	return 32;
}

ALONE int port_format_linear(DWORD format)
{
	(void)format;
	return 0;
}

/* Describe the only level of a test texture. For face 0 and level 0,
   fill in OUT and return 1. For any other face or level, return 0
   and leave OUT unchanged.
   A nonzero Size stores width and height in 12 bits each and pitch in
   units of 64 bytes in the top 8 bits. Each field holds one less than
   its value. With Size zero, bits 20 through 23 and 24 through 27 of
   Format give the powers of two for width and height. */
ALONE int port_container_level(struct D3DPixelContainer const *container, DWORD face, UINT level, struct port_level *out)
{
	DWORD const bits = (DWORD)port_format_bits((container->Format >> 8) & 0xff);
	if (face || level)
		return 0;
	memset(out, 0, sizeof(*out));
	out->width = container->Size ? (container->Size & 0xfff) + 1 : 1u << ((container->Format >> 20) & 15);
	out->height = container->Size ? ((container->Size >> 12) & 0xfff) + 1 : 1u << ((container->Format >> 24) & 15);
	out->depth = 1;
	out->pitch = container->Size ? ((container->Size >> 24) + 1) * 64 : out->width * bits / 8;
	out->slice = out->size = out->pitch * out->height;
	return 1;
}

ALONE struct port_resource *port_resource_lookup(void const *header)
{
	(void)header;
	return NULL;
}

ALONE int port_depth_describe(struct D3DPixelContainer const *surface, struct port_target *out)
{
	(void)surface;
	(void)out;
	return 0;
}

ALONE int PORT_HOST_CALL port_host_fault_stack(void)
{
	return 0;
}

ALONE void *PORT_HOST_CALL port_host_code_memory(size_t length, const char *name)
{
	void *memory = mmap(NULL, length, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	(void)name;
	return memory == MAP_FAILED ? NULL : memory;
}

ALONE int PORT_HOST_CALL port_host_code_memory_free(void *address)
{
	(void)address;
	return 0;
}
