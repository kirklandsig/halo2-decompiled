/* port/graphics/graphics_resources.c creates, registers, locks, tests, describes and releases
   textures (flat, cube and volume), palettes and surfaces.

   Start with port_resource_new and port_D3DResource_Release to see who owns the memory.
   The game sees a header. A resource the device creates can own video memory
   (graphics_memory.c). A surface for a texture level shares the texture's memory
   and holds a reference to the texture. The game also builds headers for its own memory.

   The comments above the calls explain what their callers rely on. */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_plan.h"   /* port_size_bits */
#include "graphics_second.h"
#include "graphics_target.h"

/* ---- the headers the device creates ---- */

#define PORT_RESOURCE_MAGIC 0x50475258u

static struct port_resource *port_resources;
static pthread_mutex_t port_resource_lock = PTHREAD_MUTEX_INITIALIZER;

struct port_resource *port_resource_lookup(void const *header)
{
	struct port_resource *r, *found = NULL;
	header = port_calls_header_of(header);
	if (!header)
		return NULL;
	pthread_mutex_lock(&port_resource_lock);
	for (r = port_resources; r; r = r->next)
		if ((void const *)r == header)
		{
			found = r;
			break;
		}
	pthread_mutex_unlock(&port_resource_lock);
	return found && found->magic == PORT_RESOURCE_MAGIC ? found : NULL;
}

struct port_resource *port_resource_new(DWORD type, size_t bytes)
{
	struct port_resource *r = calloc(1, sizeof(*r));
	if (!r)
		return NULL;
	if (bytes)
	{
		r->memory = port_video_alloc(bytes, PORT_VIDEO_PAGE);
		if (!r->memory)
		{
			free(r);
			return NULL;
		}
		r->header.resource.Data = port_video_physical(r->memory);
	}
	r->header.resource.Common = type | PORT_COMMON_CREATED | 1;
	r->magic = PORT_RESOURCE_MAGIC;
	pthread_mutex_lock(&port_resource_lock);
	r->next = port_resources;
	port_resources = r;
	pthread_mutex_unlock(&port_resource_lock);
	return r;
}

void port_resource_free(struct port_resource *resource)
{
	struct port_resource **link;
	if (!resource)
		return;
	/* A software draw still queued (graphics_queue.c) may read or write this
	   memory, and port_video_alloc fills a block it gives out again with
	   zeros, so every queued draw is drawn first. All of the device's memory
	   that is given back comes through here. The header needs nothing more:
	   a queued draw keeps places in memory, never a header, and one that a
	   stage still has set does not come here (port_D3DResource_Release) */
	port_raster_wait(PORT_STEP_FREE);
	pthread_mutex_lock(&port_resource_lock);
	for (link = &port_resources; *link; link = &(*link)->next)
		if (*link == resource)
		{
			*link = resource->next;
			break;
		}
	pthread_mutex_unlock(&port_resource_lock);
	/* the device reads the render target's header at the next clear: a
	   surface that goes while it is the target is the target no longer */
	if ((void *)port_graphics.render_target == (void *)resource)
		port_graphics.render_target = NULL;
	if ((void *)port_graphics.depth_target == (void *)resource)
		port_graphics.depth_target = NULL;
	/* an image the drawing backend keeps over this memory goes with it */
	port_target_forget(resource->memory);
	port_video_free(resource->memory);
	resource->magic = 0;
	free(resource);
}

/* a place in a container's data as the game reads it (the cached view); NULL with no data */
static BYTE *port_container_bits(struct D3DPixelContainer const *container, DWORD offset)
{
	if (!container || !container->Data)
		return NULL;
	return (BYTE *)port_video_pointer(container->Data) + offset;
}

/* ---- creating ---- */

/* D3DDevice_CreateTexture2 returns a texture header with memory for every face and level.
   It returns NULL if the dimensions or format do not fit, the layout gives no bytes
   or allocation fails. A swizzled texture stores nearby texels together by interleaving coordinate bits.
   Its dimensions must be powers of two.
   A linear texture has one level.

   texture_create_2d passes depth 1. texture_build_cubemap passes the edge length
   for both width and height. texture_build_volume creates a volume. All three pass
   the bitmap's level count (levels + 1), a usage word from g_texture_usage_flags_table
   and a device format from g_texture_hardware_format_table (row 0 swizzled, row 1 linear).
   They test the result for NULL.

   The common word is 0x1040001, as in the game's inline creation code.
   texture_cache_bitmap_build_texture stores the base-2 logarithms of the dimensions
   in the format word. For a linear texture, texture_cache_level_build_texture uses
   (format << 8) | 0x10029 and a separate size word.

   placeholder_textures_create locks level 0 to fill g_placeholder_flat_texture,
   g_placeholder_volume_texture and g_placeholder_cube_texture.
   small_render_targets_create takes the surface of level 0.
   small_render_targets_dispose releases the surfaces and textures with D3DResource_Release. */
PORT_GFX_CALL(D3DDevice_CreateTexture2);
struct D3DTexture *WINAPI port_D3DDevice_CreateTexture2(UINT width, UINT height, UINT depth, UINT levels, DWORD usage,
	D3DFORMAT format, port_d3dresourcetype type)
{
	struct D3DPixelContainer shape;
	struct port_resource *r;
	DWORD bytes;
	(void)usage;
	if (width == 0 || height == 0 || width > 4096 || height > 4096 || format > 0xff)
		return NULL;
	if (depth == 0 || type != D3DRTYPE_VOLUMETEXTURE)
		depth = 1;
	memset(&shape, 0, sizeof(shape));
	if (port_format_linear(format))
	{
		DWORD pitch = (width * (DWORD)port_format_bits(format) / 8 + 63) & ~63u;
		shape.Format = (format << 8) | 0x10029;
		shape.Size = port_linear_size_word(width, height, pitch);
	}
	else
	{
		DWORD const log_width = port_size_bits(width), log_height = port_size_bits(height), log_depth = port_size_bits(depth);
		DWORD const most = 1 + (log_width > log_height ? log_width : log_height);
		if (log_depth > 15 || (1u << log_width) != width || (1u << log_height) != height || (1u << log_depth) != depth)
			return NULL;
		if (levels == 0 || levels > most)
			levels = most;
		shape.Format = PORT_FORMAT_BASE | (type == D3DRTYPE_CUBETEXTURE ? PORT_FORMAT_CUBEMAP : 0) |
			((type == D3DRTYPE_VOLUMETEXTURE ? 3u : 2u) << 4) | (format << 8) | (levels << 16) |
			(log_width << 20) | (log_height << 24) | (log_depth << 28);
	}
	bytes = port_container_bytes(&shape);
	if (!bytes)
		return NULL;
	r = port_resource_new(PORT_COMMON_TYPE_TEXTURE, bytes);
	if (!r)
		return NULL;
	r->header.container.Format = shape.Format;
	r->header.container.Size = shape.Size;
	return (struct D3DTexture *)&r->header.container;
}

/* D3DDevice_CreatePalette2 returns a palette with a 0xc-byte header and
   space for 256 >> size colors, initially zero. It returns NULL if size
   exceeds 3 or allocation fails.
   device_palette_new passes g_device_palette_size_table[index] (3, 2, 1 or 0)
   and checks for NULL. palette_create_from_colors locks the palette and copies
   g_palette_color_count_table[index] colors (32, 64, 128 or 256) into it.
   render_device_initialize sets the palette on all four stages. */
PORT_GFX_CALL(D3DDevice_CreatePalette2);
struct D3DPalette *WINAPI port_D3DDevice_CreatePalette2(D3DPALETTESIZE size)
{
	struct port_resource *r;
	if (size > 3)
		return NULL;
	r = port_resource_new(PORT_COMMON_TYPE_PALETTE, (PORT_PALETTE_ENTRIES >> size) * sizeof(D3DCOLOR));
	return r ? (struct D3DPalette *)&r->header.resource : NULL;
}

/* XGSetPaletteHeader(size, palette, data) initializes an unlocked palette header with one reference
   (Common = 0x30001) and the data address as given. lightmap_palettes_load fills up to 32 headers
   of 0xc bytes each in g_lightmap_device_palettes.palettes. The colors stay in the lightmap tag.
   The loader passes D3DPALETTE_256 and the colors' address with bit 31 clear.
   lightmap_palette_get_color reads them at data | 0x80000000. */
void __stdcall port_XGSetPaletteHeader(D3DPALETTESIZE size, IDirect3DPalette8 *palette, UINT data)
{
	(void)size;
	if (!palette)
		return;
	palette->Common = PORT_COMMON_TYPE_PALETTE | 1;
	palette->Data = data;
	palette->Lock = 0;
}

/* ---- registering the game's own data ---- */

/* D3DResource_Register stores the physical address of data in the resource's data word.
   render_target_create builds a texture header at offset 4 in an entry and
   clears its data word. It registers the entry's memory with an address
   from the game's physical map ORed with 0x80000000. It then reads the
   data word back and adds each element's offset to it. */
PORT_GFX_CALL(D3DResource_Register);
void WINAPI port_D3DResource_Register(struct D3DResource *resource, void *data)
{
	if (resource)
		resource->Data = port_video_physical(data);
}

/* D3DTexture_Register stores the physical address of data in the texture's data word.
   texture_cache_level_build_texture clears that word, fills in the format
   and size, and registers the level's address in the texture cache's physical memory. */
PORT_GFX_CALL(D3DTexture_Register);
void WINAPI port_D3DTexture_Register(struct D3DTexture *texture, void *data)
{
	port_D3DResource_Register((struct D3DResource *)texture, data);
}

/* ---- references ---- */

/* whether a header is one of the device's frame buffers (the device keeps
   their memory however many times the game releases them) */
static int port_is_frame_buffer(struct port_resource const *r)
{
	return r && (r == port_graphics.back_buffer || r == port_graphics.front_buffer || r == port_graphics.depth_buffer);
}

/* whether a texture stage still has the header set (a texture, or a palette) */
static int port_is_set(void const *header)
{
	int stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if ((void const *)port_graphics.textures[stage] == header ||
			(void const *)port_graphics.palettes[stage] == header)
			return 1;
	return 0;
}

/* Return 1 if nothing but references can still hold resource R: it is no frame buffer, and no stage has HEADER set. The caller
   looks at the references first. HEADER is the game's own address of the resource, which is what a stage holds, while R may be
   what port_resource_lookup found for it. */
static inline __attribute__((always_inline)) int port_resource_can_free(struct port_resource const *r, void const *header)
{
	return !port_is_frame_buffer(r) && !port_is_set(header);
}

/* D3DResource_Release drops one reference if any remain. At zero references it frees
   a resource the device creates unless it is a frame buffer or a stage still uses it.
   A surface for a texture level also releases its parent texture. A header the game
   builds itself only loses the reference.

   The console's device keeps a texture or palette while a stage uses it.
   port_resource_unset frees it once the last stage lets it go and no references remain.
   Draws read the header until then. texture_stages_apply sets a texture only when its
   address changes, so a new texture must never get the address of one still set.

   small_render_targets_dispose releases the surfaces before their two render textures.
   placeholder_textures_dispose and bitmap_release_texture_and_memory release textures too.
   frame_buffers_release, back_buffer_swap and screen_overlay_draw release frame buffers.
   decals_free_vertex_memory releases a header the game builds, g_decal_vertex_buffer. */
PORT_GFX_CALL(D3DResource_Release);
void WINAPI port_D3DResource_Release(struct D3DResource *resource)
{
	struct port_resource *r;
	DWORD count;
	if (!resource)
		return;
	count = resource->Common & PORT_COMMON_REFCOUNT_MASK;
	if (count)
		resource->Common = (resource->Common & ~PORT_COMMON_REFCOUNT_MASK) | (count - 1);
	if (count > 1)
		return;
	r = port_resource_lookup(resource);
	if (!r || !port_resource_can_free(r, resource))
		return;
	if (r->parent)
		port_D3DResource_Release((struct D3DResource *)r->parent);
	port_resource_free(r);
}

/* Frees a stage's old device-created texture or palette if its reference count is zero,
   it is not a frame buffer and no stage still uses it. */
void port_resource_unset(void *header)
{
	struct port_resource *r = header ? port_resource_lookup(header) : NULL;
	if (r && !(r->header.resource.Common & PORT_COMMON_REFCOUNT_MASK) && port_resource_can_free(r, header))
		port_resource_free(r);
}

/* ---- the busy tests, and the waits before the game writes ---- */

/* where the game's own physical memory begins (graphics_core.h): a data word below it is no resource's */
#define PORT_PHYSICAL_START 0x61000u

/* Counts of the busy tests for the notes beside a frame file, by what each
   test marked as possibly changed. The epoch is a count that moves on when
   any of the game's texture memory may have changed (graphics_target.h). */
enum
{
	PORT_BUSY_OWN_MEMORY,   /* busy tests of a texture or a surface, which mark its own memory alone */
	PORT_BUSY_MARKED,       /* the kept textures that these marked */
	PORT_BUSY_VERTICES,     /* busy tests of a header of type 0, which move the whole epoch */
	PORT_BUSY_OTHER,        /* and of any other: another type, a header with no size or out of the memory */
	PORT_BUSY_COUNTS
};
static unsigned long long port_busy_marks[PORT_BUSY_COUNTS];

/* port_resource_wait waits through the last queued draw that uses the memory
   given by DATA and BYTES. Later draws may stay queued. An empty range or
   one outside physical memory makes it wait for every queued draw.

   A rectangle lock covers the whole texture, including every face and level.
   On the software path a busy test of a geometry cache block asks for
   its first page. That page suffices because a queued draw already has
   its triangles and reads no vertex memory. The range and mode rules
   still apply.

   HALO2_PORT_RESOURCE_WAITS selects the wait. Unset or 1 uses the range.
   0 waits for every queued draw. With check, the device waits for the range,
   takes a checksum, waits for all remaining draws and checks the memory again.
   A change means a draw left out of the first wait wrote to the memory.
   The device counts these changes and reports the first one.
   HALO2_PORT_RASTER_QUEUE=check detects draws that read the memory late. */
static int port_resource_waits_mode = -1;   /* -1 not read yet, 0, 1, 2 the check */
enum { PORT_WAITS_MADE, PORT_WAITS_COMPARED, PORT_WAITS_DIFFERENT, PORT_WAITS_COUNTS };
static unsigned long port_resource_waits[PORT_WAITS_COUNTS];

static void port_resource_wait(int step, DWORD data, DWORD bytes)
{
	BYTE const *at;
	uint64_t before;
	if (port_resource_waits_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_RESOURCE_WAITS");
		port_resource_waits_mode = v && !strcmp(v, "0") ? 0 : v && !strcmp(v, "check") ? 2 : 1;
	}
	if (!port_resource_waits_mode || !bytes || data < PORT_PHYSICAL_START ||
		(unsigned long long)data + bytes > PORT_VIDEO_PHYSICAL_END)
	{
		port_raster_wait(step);
		return;
	}
	at = (BYTE const *)port_video_pointer(data);
	port_resource_waits[PORT_WAITS_MADE]++;
	port_stop_begin();
	port_raster_wait_memory(at, bytes);
	port_stop_end();
	if (port_resource_waits_mode != 2)
		return;
	before = port_hash64(PORT_HASH64, at, bytes);
	port_raster_wait(PORT_STEP_CHECK);
	port_resource_waits[PORT_WAITS_COMPARED]++;
	if (before != port_hash64(PORT_HASH64, at, bytes) && !port_resource_waits[PORT_WAITS_DIFFERENT]++)
		port_graphics_note("graphics: a draw left queued by a wait for some memory alone wrote that memory");
}

void port_resource_wait_counts(unsigned long counts[3])
{
	memcpy(counts, port_resource_waits, sizeof(port_resource_waits));
}

/* Waits for queued work and marks the memory the game may change.
   The game asks before it writes over
   or frees the tested resource's memory. render_target_release and render_targets_update test an
   entry's texture and level surfaces before freeing its data (render_target_release limits the
   number of tries), and texture_cache_block_delete lets the texture cache's block go once
   texture_cache_entry_busy says no. Most busy tests write nothing at all because the memory pools ask
   every block at each allocation which can go. A texture or surface with a known range in video memory
   (the common word's type, graphics_core.h) marks the kept textures over its own memory alone
   (port_memory_changes_of). The range covers every face and level at the device's layout
   (port_container_bytes), widened to whole pages, as the caches' blocks are.

   The geometry cache asks about its blocks' vertex words through headers of type 0
   (fixup_group_is_busy), which give their start but no size. On the software path the wait can
   cover just the first page. Since the device cannot tell which memory the game may change,
   it advances the memory epoch (graphics_target.h). The Vulkan backend then compares each
   cached texture with its memory the next time it draws with it. The same rule applies to
   any other header without a known range in video memory. */
static void port_busy_memory(struct D3DResource const *resource)
{
	DWORD const within = PORT_VIDEO_PAGE - 1;   /* an address's bits within its page */
	DWORD type = resource ? resource->Common & PORT_COMMON_TYPE_MASK : 0, bytes = 0;
	unsigned long long low, high;
	if (resource && resource->Data >= PORT_PHYSICAL_START && (type == PORT_COMMON_TYPE_TEXTURE || type == PORT_COMMON_TYPE_SURFACE))
		bytes = port_container_bytes((struct D3DPixelContainer const *)resource);
	low = bytes ? resource->Data & ~within : 0;
	high = bytes ? ((unsigned long long)resource->Data + bytes + within) & ~(unsigned long long)within : 0;
	if (!bytes || high > PORT_VIDEO_PHYSICAL_END)
	{
		/* Wait for every queued draw when the memory range is unknown.
		   For a geometry cache block on the software path, ask
		   port_resource_wait for just the first page. Queued draws
		   already have their triangles and read no vertex memory. */
		if (resource && type == 0 && !port_vulkan_on())
			port_resource_wait(PORT_STEP_BUSY_VERTEX, resource->Data & ~within, PORT_VIDEO_PAGE);
		else
			port_raster_wait(resource && type == 0 ? PORT_STEP_BUSY_VERTEX : PORT_STEP_BUSY);
		port_busy_marks[resource && type == 0 ? PORT_BUSY_VERTICES : PORT_BUSY_OTHER]++;
		port_memory_changes();
		return;
	}
	/* a texture's or a surface's own memory: wait through the last queued draw or clear
	   that reads or writes it */
	port_stop_begin();
	port_raster_wait_memory(port_video_pointer((DWORD)low), (size_t)(high - low));
	port_stop_end();
	port_busy_marks[PORT_BUSY_OWN_MEMORY]++;
	port_busy_marks[PORT_BUSY_MARKED] += port_memory_changes_of(port_video_pointer((DWORD)low), (size_t)(high - low));
}

void port_busy_counts(unsigned long long counts[4])
{
	int i;
	for (i = 0; i < PORT_BUSY_COUNTS; i++)
		counts[i] = port_busy_marks[i];
}

/* D3DResource_IsBusy waits for the resource's memory and always returns FALSE.
   The game treats a nonzero result as busy (greater than zero in the member form).
   render_target_release and render_targets_update test an entry's headers before
   reusing its memory. texture_cache_entry_busy tests a resident entry with a read task. */
PORT_GFX_CALL(D3DResource_IsBusy);
BOOL WINAPI port_D3DResource_IsBusy(struct D3DResource *resource)
{
	/* the game may write the tested resource's memory now */
	port_busy_memory(resource);
	return FALSE;
}

/* D3DResource_BlockUntilNotBusy waits for every queued draw and advances
   the memory epoch. The texture cache calls it before releasing an entry. */
PORT_GFX_CALL(D3DResource_BlockUntilNotBusy);
void WINAPI port_D3DResource_BlockUntilNotBusy(struct D3DResource *resource)
{
	(void)resource;
	port_raster_wait(PORT_STEP_BLOCK);
	port_memory_changes();
}

/* D3D::BlockOnResource(resource) waits for every queued draw and advances the memory epoch.
   screen_overlay_draw calls it before writing to the back buffer. */
void __stdcall port_BlockOnResource(struct D3DResource *resource)
{
	port_D3DResource_BlockUntilNotBusy(resource);
}

/* ---- locks ---- */

/* Gives a lock's caller the address and pitch of a container's face and
   level. First it waits for the queued draws on the container's memory and
   moves the memory epoch on. A missing level gives a NULL address and a
   pitch of 0. A container with no data gives a NULL address.
   The rectangle (left, top, right, bottom words) moves the address to its
   corner. Every caller passes none. */
static void port_lock(struct D3DPixelContainer const *container, DWORD face, UINT level, D3DLOCKED_RECT *locked,
	void const *rectangle)
{
	struct port_level l;
	/* the game reads or writes the bits after a lock, so the queued draws on
	   the container's memory are drawn first */
	port_resource_wait(PORT_STEP_LOCK, container ? container->Data : 0, container ? port_container_bytes(container) : 0);
	port_memory_changes();
	if (!locked)
		return;
	locked->pBits = PORT_STORE(NULL);
	locked->Pitch = 0;
	if (!port_container_level(container, face, level, &l))
		return;
	/* a colour target the drawing backend drew on gets its pixels first */
	port_target_memory_access(container, PORT_DOWNLOAD_LOCK);
	locked->pBits = PORT_STORE(port_container_bits(container, l.offset));
	locked->Pitch = (int)l.pitch;
	if (rectangle && locked->pBits)
	{
		LONG const *corner = (LONG const *)rectangle;
		locked->pBits = PORT_STORE(PORT_LOAD(BYTE *, locked->pBits) + corner[1] * (long)l.pitch +
			corner[0] * (port_format_bits((container->Format >> 8) & 0xff) / 8));
	}
}

/* D3DTexture_LockRect gives the caller a pointer to the level's pixels and
   the row pitch in bytes. placeholder_textures_create writes level 0 of
   g_placeholder_flat_texture in texture order. exposure_curve_build also
   writes in texture order. bitmap_lock_pixels returns the pointer and pitch
   to its caller. */
PORT_GFX_CALL(D3DTexture_LockRect);
void WINAPI port_D3DTexture_LockRect(struct D3DTexture *texture, UINT level, D3DLOCKED_RECT *locked,
	void const *rectangle, DWORD flags)
{
	(void)flags;
	port_lock((struct D3DPixelContainer const *)texture, 0, level, locked, rectangle);
}

/* D3DTexture_UnlockRect moves the memory epoch on, as the game may have
   written the texture. The other unlocks do the same. There is nothing to
   write back, because the memory a lock gives is the texture's own. */
PORT_GFX_CALL(D3DTexture_UnlockRect);
void WINAPI port_D3DTexture_UnlockRect(struct D3DTexture *texture, UINT level)
{
	(void)texture;
	(void)level;
	/* what the game wrote is in the memory (graphics_target.h) */
	port_memory_changes();
}

/* D3DCubeTexture_LockRect gives the caller a pointer to the pixels and the
   row pitch in bytes for one face and level. placeholder_textures_create
   locks and fills level 0 of all six faces of g_placeholder_cube_texture. */
PORT_GFX_CALL(D3DCubeTexture_LockRect);
void WINAPI port_D3DCubeTexture_LockRect(struct D3DCubeTexture *texture, D3DCUBEMAP_FACES face, UINT level,
	D3DLOCKED_RECT *locked, void const *rectangle, DWORD flags)
{
	(void)flags;
	port_lock((struct D3DPixelContainer const *)texture, face, level, locked, rectangle);
}

PORT_GFX_CALL(D3DCubeTexture_UnlockRect);
void WINAPI port_D3DCubeTexture_UnlockRect(struct D3DCubeTexture *texture, D3DCUBEMAP_FACES face, UINT level)
{
	(void)texture;
	(void)face;
	(void)level;
	port_memory_changes();
}

/* D3DVolumeTexture_LockBox gives the caller a pointer to the level's pixels.
   The platform header's box contains only the pointer word, so the call
   writes only that word. placeholder_textures_create locks level 0 of
   g_placeholder_volume_texture and fills it in memory order from that pointer alone. */
PORT_GFX_CALL(D3DVolumeTexture_LockBox);
void WINAPI port_D3DVolumeTexture_LockBox(struct D3DVolumeTexture *texture, UINT level, D3DLOCKED_BOX *locked,
	void const *box, DWORD flags)
{
	struct port_level l;
	(void)box;
	(void)flags;
	port_raster_wait(PORT_STEP_LOCK);
	port_memory_changes();
	if (!locked)
		return;
	locked->pBits = PORT_STORE(NULL);
	if (port_container_level((struct D3DPixelContainer const *)texture, 0, level, &l))
		locked->pBits = PORT_STORE(port_container_bits((struct D3DPixelContainer const *)texture, l.offset));
}

PORT_GFX_CALL(D3DVolumeTexture_UnlockBox);
void WINAPI port_D3DVolumeTexture_UnlockBox(struct D3DVolumeTexture *texture, UINT level)
{
	(void)texture;
	(void)level;
	port_memory_changes();
}

/* D3DPalette_Lock2 returns a pointer to the palette's colors, or NULL if
   the palette or its data is missing. If the pointer is valid,
   palette_create_from_colors copies g_palette_color_count_table[index] colors there. */
PORT_GFX_CALL(D3DPalette_Lock2);
D3DCOLOR *WINAPI port_D3DPalette_Lock2(struct D3DPalette *palette, DWORD flags)
{
	(void)flags;
	/* a queued draw may still read the colours */
	port_raster_wait(PORT_STEP_PALETTE);
	port_memory_changes();
	if (!palette || !palette->Data)
		return NULL;
	return (D3DCOLOR *)port_video_pointer(palette->Data);
}

PORT_GFX_CALL(D3DPalette_Unlock);
void WINAPI port_D3DPalette_Unlock(struct D3DPalette *palette)
{
	(void)palette;
	port_memory_changes();
}

/* ---- surfaces ---- */

/* D3DTexture_GetSurfaceLevel2 returns a surface that shares the level's memory
   and holds a reference to its parent texture. Its header takes 0x18 bytes.
   It returns NULL if the level is missing or allocation fails.

   small_render_targets_create takes level 0 of its two 64 x 64 render textures
   for the surfaces in g_surface_resource_pairs and checks each result for NULL.
   small_render_targets_dispose releases the surfaces before the textures. */
PORT_GFX_CALL(D3DTexture_GetSurfaceLevel2);
struct D3DSurface *WINAPI port_D3DTexture_GetSurfaceLevel2(struct D3DTexture *texture, UINT level)
{
	struct D3DPixelContainer *container = (struct D3DPixelContainer *)texture;
	struct port_level l;
	struct port_resource *r;
	DWORD format;
	if (!container || !port_container_level(container, 0, level, &l))
		return NULL;
	r = port_resource_new(PORT_COMMON_TYPE_SURFACE, 0);
	if (!r)
		return NULL;
	format = (container->Format >> 8) & 0xff;
	r->header.surface.Data = container->Data + l.offset;
	if (container->Size)
	{
		r->header.surface.Format = container->Format;
		r->header.surface.Size = container->Size;
	}
	else
	{
		DWORD const log_width = port_size_bits(l.width), log_height = port_size_bits(l.height);
		r->header.surface.Format = PORT_FORMAT_BASE | (2u << 4) | (format << 8) | (1u << 16) | (log_width << 20) |
			(log_height << 24);
		r->header.surface.Size = 0;
	}
	r->header.surface.Parent = PORT_STORE(texture);
	r->parent = container;
	container->Common++;
	return &r->header.surface;
}

/* D3DSurface_GetDesc gives the surface's format, width, height and size in bytes.
   For uncompressed pixels the size excludes row padding. For compressed
   pixels it is the size of the level. A missing surface or level leaves
   the description zeroed.

   bitmap_from_surface reads the format, width and height. It gives up if
   bitmap_format_from_surface_format does not know the format.
   back_buffer_swap checks the size against width * height * 4 before
   reading a frame buffer. screen_overlay_draw reads the size.
   surface_select_with_viewport sets the viewport to the width and height. */
PORT_GFX_CALL(D3DSurface_GetDesc);
void WINAPI port_D3DSurface_GetDesc(struct D3DSurface *surface, D3DSURFACE_DESC *description)
{
	struct port_level l;
	if (!description)
		return;
	memset(description, 0, sizeof(*description));
	if (!surface || !port_container_level((struct D3DPixelContainer const *)surface, 0, 0, &l))
		return;
	description->Format = (surface->Format >> 8) & 0xff;
	description->Width = l.width;
	description->Height = l.height;
	/* the bytes of the pixels (a frame buffer's rows are width * 4 long
	   whatever their pitch: back_buffer_swap's test) */
	description->Size = port_format_compressed(description->Format) ? l.size :
		l.width * l.height * (UINT)port_format_bits(description->Format) / 8;
}

/* D3DSurface_LockRect gives the caller a pointer to the surface's pixels
   and the row pitch in bytes. bitmap_from_surface keeps the pointer
   (D3DLOCK_NOOVERWRITE) as the bitmap's pixels. back_buffer_swap reads
   rows at bits | 0xf0000000, one pitch apart. */
PORT_GFX_CALL(D3DSurface_LockRect);
void WINAPI port_D3DSurface_LockRect(struct D3DSurface *surface, D3DLOCKED_RECT *locked, void const *rectangle,
	DWORD flags)
{
	(void)flags;
	port_lock((struct D3DPixelContainer const *)surface, 0, 0, locked, rectangle);
}

PORT_GFX_CALL(D3DSurface_UnlockRect);
void WINAPI port_D3DSurface_UnlockRect(struct D3DSurface *surface)
{
	(void)surface;
	port_memory_changes();
}

/* D3D::PixelJar::FindSurfaceWithinTexture gives the pixel address, pitch, dimensions and slice size
   for a texture face and level. A missing level gives null bits and zero sizes. Missing data gives null bits.

   Both callers pass face 0 and level 0. screen_overlay_draw ORs 0xf0000000 into the back buffer's
   pixel address. exposure_histogram_read_back passes the game's histogram texture header from
   g_render_targets and uses pitch / 4 as the row stride in pixels. The memory reflects device writes
   so far, including the clear. The game's writes there become part of the frame (graphics_target.c). */
void __stdcall port_FindSurfaceWithinTexture(struct D3DPixelContainer *container, DWORD face, UINT level,
	PORT_ADDRESS(BYTE *) *bits, DWORD *pitch, DWORD *width, DWORD *height, DWORD *slice)
{
	struct port_level l;
	int known = port_container_level(container, face, level, &l);
	/* a colour target the drawing backend drew on gets its pixels first
	   (screen_overlay_draw writes into the back buffer through these bits) */
	if (known)
		port_target_memory_access(container, PORT_DOWNLOAD_FIND);
	if (bits)
		*bits = PORT_STORE(known ? port_container_bits(container, l.offset) : NULL);
	if (pitch)
		*pitch = known ? l.pitch : 0;
	if (width)
		*width = known ? l.width : 0;
	if (height)
		*height = known ? l.height : 0;
	if (slice)
		*slice = known ? l.slice : 0;
}
