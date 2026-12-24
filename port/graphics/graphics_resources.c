/* port/graphics/graphics_resources.c: the headless device's resources:
   creating textures (flat, cube, volume) and palettes, the headers the
   game builds itself (registering data, the palette header), references
   and release, the busy tests, the locks, a texture level's surface, a
   surface's description, and the pixel finder the game's read-backs use.

   A resource the game locks is real memory of the size its header
   describes, in the device's video memory (graphics_memory.c), kept
   until the game releases it. Each call says above it what its callers
   rely on. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "graphics.h"

/* the cached view of a container's data plus an offset */
static BYTE *port_container_bits(struct D3DPixelContainer const *container, DWORD offset)
{
	if (!container || !container->Data)
		return NULL;
	return (BYTE *)port_video_pointer(container->Data) + offset;
}

/* ---- creating ---- */

/* D3DDevice_CreateTexture2(width, height, depth, levels, usage, format,
   type): texture_create_2d (flat: depth 1), texture_build_cubemap (cube: width
   = height = the edge) and texture_build_volume (volume) pass the levels the
   bitmap has (levels + 1), a usage word from g_texture_usage_flags_table and a device format
   from g_texture_hardware_format_table (row 0 swizzled, row 1 linear), and test the result for
   null; then the game locks level 0 (placeholder_textures_create fills g_placeholder_flat_texture,
   g_placeholder_volume_texture and g_placeholder_cube_texture), takes level 0's surface (small_render_targets_create) and
   releases each with D3DResource_Release (small_render_targets_dispose). So: a header
   of the game's texture form (the common word 0x1040001 its inlined
   creation writes, the format word as texture_cache_bitmap_build_texture
   builds it: log2 sizes for a swizzled format; a linear one is
   (format << 8) | 0x10029 with the size word, as texture_cache_level_build_texture builds
   it) and memory for every face and level. A linear texture has one
   level. Null for a size that is not a power of two where the format word
   needs one, or no memory. */
PORT_GFX_EXPORT(D3DDevice_CreateTexture2, "_D3DDevice_CreateTexture2@28");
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
		DWORD log_width = 0, log_height = 0, log_depth = 0, most = 1;
		while ((1u << log_width) < width)
			log_width++;
		while ((1u << log_height) < height)
			log_height++;
		while ((1u << log_depth) < depth)
			log_depth++;
		if ((1u << log_width) != width || (1u << log_height) != height || (1u << log_depth) != depth ||
			log_width > 15 || log_height > 15 || log_depth > 15)
			return NULL;
		/* no more levels than the largest side gives */
		while ((1u << (most - 1)) < (width > height ? width : height))
			most++;
		if (levels == 0 || levels > most)
			levels = most;
		if (levels > 15)
			levels = 15;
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

/* D3DDevice_CreatePalette2(size): device_palette_new passes g_device_palette_size_table[index]
   (3, 2, 1 or 0) and tests the result for null; palette_create_from_colors then locks
   it and copies g_palette_color_count_table[index] colours (32, 64, 128 or 256: 256 >> size)
   into it, and the game sets it on the four stages (render_device_initialize). So:
   a palette header (0xc bytes) and its colours, zero-filled. */
PORT_GFX_EXPORT(D3DDevice_CreatePalette2, "_D3DDevice_CreatePalette2@4");
struct D3DPalette *WINAPI port_D3DDevice_CreatePalette2(D3DPALETTESIZE size)
{
	struct port_resource *r;
	if (size > 3)
		return NULL;
	r = port_resource_new(PORT_COMMON_TYPE_PALETTE, (256u >> size) * sizeof(D3DCOLOR));
	return r ? (struct D3DPalette *)&r->header.resource : NULL;
}

/* XGSetPaletteHeader(size, palette, data): lightmap_palettes_load fills
   g_palette_cache_storage.palettes's 32 headers (0xc bytes each) over the palettes in the map's
   tag data, passing D3DPALETTE_256 and the colours' address with bit 31
   cleared; lightmap_palette_get_color then reads the colours at data | 0x80000000.
   So: the common word of a palette with one reference (0x30001, the
   header lightmap_palettes_load's build writes), the data word as given, the
   lock word 0. */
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

/* D3DResource_Register(resource, data): render_target_create builds a texture
   header at an entry's +4, clears its data word, registers the entry's
   memory (an address from the game's physical map, | 0x80000000), then
   reads the data word back and adds each element's offset to it. So the
   data word becomes the memory's physical address. */
PORT_GFX_EXPORT(D3DResource_Register, "_D3DResource_Register@8");
void WINAPI port_D3DResource_Register(struct D3DResource *resource, void *data)
{
	if (resource)
		resource->Data = port_video_physical(data);
}

/* D3DTexture_Register(texture, data): texture_cache_level_build_texture clears a texture
   header's data word, fills its format and size and registers the level's
   address in the texture cache's physical memory: the same as above. */
PORT_GFX_EXPORT(D3DTexture_Register, "_D3DTexture_Register@8");
void WINAPI port_D3DTexture_Register(struct D3DTexture *texture, void *data)
{
	if (texture)
		texture->Data = port_video_physical(data);
}

/* ---- references ---- */

/* whether a header is one of the device's frame buffers (the device keeps
   their memory however many times the game releases them) */
static int port_is_frame_buffer(struct port_resource const *r)
{
	return r && (r == port_graphics.back_buffer || r == port_graphics.front_buffer || r == port_graphics.depth_buffer);
}

/* lane 7's round 348: whether a texture stage still has the header set (a
   texture, or a palette) */
static int port_is_set(void const *header)
{
	int stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if ((void const *)port_graphics.textures[stage] == header ||
			(void const *)port_graphics.palettes[stage] == header)
			return 1;
	return 0;
}

/* D3DResource_Release(resource): the game releases what it created
   (small_render_targets_dispose: the four render textures and their level surfaces, a
   surface before its texture; placeholder_textures_dispose; bitmap_release_texture_and_memory's
   bitmaps), what it got (frame_buffers_release, back_buffer_swap, screen_overlay_draw:
   frame buffers) and one header it built itself (decals_free_vertex_memory's
   g_decal_vertex_buffer); it never
   reads the result. One reference less; a resource the device created
   goes away with its last (a level's surface releases its texture); a
   header the game built itself only loses the reference. Lane 7's round
   348: a texture or a palette a stage still has set goes only when the
   stage is given another (port_resource_unset below), as the console's
   device keeps what is set on it. The draws read the stage's header until
   then; and the game sets a texture only where its address differs from
   the last one's (texture_stages_apply), so a new texture must not get the
   address of one still set. */
PORT_GFX_EXPORT(D3DResource_Release, "_D3DResource_Release@4");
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
	if (!r || port_is_frame_buffer(r) || port_is_set(resource))
		return;
	if (r->parent)
		port_D3DResource_Release((struct D3DResource *)r->parent);
	port_resource_free(r);
}

/* lane 7's round 348: a stage was given another texture or palette
   (graphics_state.c, which declares this itself): the one it had goes now
   where the game has released its last reference and no stage has it */
void port_resource_unset(void *header);
void port_resource_unset(void *header)
{
	struct port_resource *r = header ? port_resource_lookup(header) : NULL;
	if (r && !(r->header.resource.Common & PORT_COMMON_REFCOUNT_MASK) && !port_is_frame_buffer(r) && !port_is_set(header))
		port_resource_free(r);
}

/* round 362: HALO2_PORT_VULKAN_BUSY_OWN: unset or 1, a busy test of a
   texture or a surface marks that resource's own memory alone
   (port_busy_memory); 2, the geometry cache's vertex words' headers too
   (their first page); 0, every busy test moves the whole memory's epoch,
   as before round 362. -1 not read yet */
static int port_busy_own = -1;
/* round 362, for the notes: busy tests of a texture or a surface that
   marked its own memory, the kept textures all marks marked, busy tests
   of a header of type 0 that moved the whole epoch, busy tests of any
   other kind that did (another type, a header with no size or out of the
   memory, or every test with the switch at 0), and busy tests of a
   header of type 0 that marked its first page alone (the switch at 2) */
static unsigned long long port_busy_marks[5];

/* round 370 (lane 2's proposal of its round 254): a lock, and a busy test
   of the geometry cache's vertex memory, wait for that memory's queued
   draws alone. They were what still waited for every queued draw on the
   software path (the notes' line of waits by step: in 1,067 s of map C
   368 locks and 230 busy tests found draws queued, 48.6 and 49.5 s of the
   device's thread; the other steps together 0.9 s). The caller writes the
   memory it named and no other, so the draws that neither read nor write
   it may stay queued: DATA and BYTES are a lock's whole texture (every
   face and level), or a vertex block's first page. A queued draw reads no
   vertex memory at all (its triangles were made before it was queued), so
   for a vertex block the page alone is asked about, as with
   HALO2_PORT_VULKAN_BUSY_OWN=2.

   HALO2_PORT_RESOURCE_WAITS: unset or 1, this; 0, every queued draw, as
   before; check, this, and then every queued draw too, the memory read
   before and after that second wait: a byte that changed was written by a
   draw the first wait left out (counted and noted; a draw that reads the
   memory late is what HALO2_PORT_RASTER_QUEUE=check finds). -1 not read
   yet */
static int port_resource_waits_mode = -1;
/* waits for the memory alone, and with the check those compared and
   those that differed */
static unsigned long port_resource_waits[3];

static unsigned long long port_resource_bytes_hash(BYTE const *at, size_t bytes)
{
	unsigned long long hash = 14695981039346656037ull;
	size_t i;
	DWORD word;
	for (i = 0; i + 4 <= bytes; i += 4)
	{
		memcpy(&word, at + i, 4);
		hash = (hash ^ word) * 1099511628211ull;
	}
	for (; i < bytes; i++)
		hash = (hash ^ at[i]) * 1099511628211ull;
	return hash;
}

static void port_resource_wait(int step, DWORD data, DWORD bytes)
{
	BYTE const *at;
	unsigned long long before;
	if (port_resource_waits_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_RESOURCE_WAITS");
		port_resource_waits_mode = v && !strcmp(v, "0") ? 0 : v && !strcmp(v, "check") ? 2 : 1;
	}
	if (!port_resource_waits_mode || !bytes || data < 0x61000u ||
		(unsigned long long)data + bytes > PORT_VIDEO_PHYSICAL_END)
	{
		port_raster_wait(step);
		return;
	}
	at = (BYTE const *)port_video_pointer(data);
	port_resource_waits[0]++;
	port_stop_begin();
	port_raster_wait_memory(at, bytes);
	port_stop_end();
	if (port_resource_waits_mode != 2)
		return;
	before = port_resource_bytes_hash(at, bytes);
	port_raster_wait(PORT_STEP_CHECK);
	port_resource_waits[1]++;
	if (before != port_resource_bytes_hash(at, bytes) && !port_resource_waits[2]++)
		port_graphics_note("graphics: a draw left queued by a wait for some memory alone wrote that memory");
}

void port_resource_wait_counts(unsigned long counts[3])
{
	memcpy(counts, port_resource_waits, sizeof(port_resource_waits));
}

/* round 362: what a busy test that answers not busy lets the game write.
   The game asks before it writes over or frees the tested resource's
   memory: render_target_release and render_targets_update free an entry's data (its
   header's and its levels' memory, all within it) once none of its
   headers is busy, and texture_cache_block_delete lets the texture
   cache's block go (the texture's memory) once texture_cache_entry_busy
   says no. Most busy tests write nothing at all: physical_memory_allocator_reserve asks
   every block of the pool at each allocation which can go, and
   physical_memory_used_pages asks again, so on map C 95.7% of the
   epoch's moves were busy tests (round 361). So a texture or a surface
   (the common word's type, graphics.h) marks the kept textures over its
   own memory alone (graphics.h's port_memory_changes_of): its header's
   every face and level at the device's layout (port_container_bytes,
   which holds a game header's levels laid with nothing between too, and
   a cube map's faces rounded to 128 bytes, port_face_bytes), widened to
   whole 4096-byte pages (the page_shift 0xc the texture and geometry
   caches give physical_memory_new: a block is whole pages).

   The geometry cache asks about its blocks' vertex words through headers
   of type 0 (fixup_group_has_resource: the common word is the trailer's
   count, 1), which give their start but no size, and frees the block
   (geometry_cache_block_on_freed) once none is busy. By default such a test moves the
   whole epoch, as before, and so does any other kind of header (a
   palette, a header with no size). With the switch at 2 it marks the
   kept textures over its first page alone: the geometry cache's memory
   is a region of its own for the map (g_geometry_cache_memory, geometry_cache_memory_initialize), from
   which no texture is drawn, and a texture whose memory goes back to the
   memory's pools goes through its own busy test first (the texture
   cache's blocks through texture_cache_block_delete, an entry's data
   through render_target_release), whose mark stays on it until its next
   compare. */
static void port_busy_memory(struct D3DResource const *resource)
{
	DWORD type = resource ? resource->Common & PORT_COMMON_TYPE_MASK : 0, bytes = 0;
	unsigned long long low, high;
	if (port_busy_own < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_BUSY_OWN");
		port_busy_own = v && v[0] == '0' && !v[1] ? 0 : v && v[0] == '2' && !v[1] ? 2 : 1;
	}
	if (port_busy_own && resource && resource->Data >= 0x61000u)
	{
		if (type == PORT_COMMON_TYPE_TEXTURE || type == PORT_COMMON_TYPE_SURFACE)
			bytes = port_container_bytes((struct D3DPixelContainer const *)resource);
		else if (type == 0 && port_busy_own == 2)
			bytes = 1;
	}
	low = bytes ? (unsigned long long)(resource->Data & ~0xfffu) : 0;
	high = bytes ? ((unsigned long long)resource->Data + bytes + 0xfffu) & ~0xfffull : 0;
	if (!bytes || high > PORT_VIDEO_PHYSICAL_END)
	{
		/* (lane 2's round 250: the wait is here now) finished with
		   everything means every queued draw drawn; round 370: but for
		   the geometry cache's blocks on the software path alone
		   (port_resource_wait) */
		if (resource && type == 0 && !port_vulkan_on())
			port_resource_wait(PORT_STEP_BUSY_VERTEX, resource->Data & ~0xfffu, 0x1000);
		else
			port_raster_wait(resource && type == 0 ? PORT_STEP_BUSY_VERTEX : PORT_STEP_BUSY);
		port_busy_marks[port_busy_own && resource && type == 0 ? 2 : 3]++;
		port_memory_changes();
		return;
	}
	/* lane 2's round 250: a texture's or a surface's own memory: only the
	   queued draws and clears that read or write it are waited for */
	port_stop_begin();
	port_raster_wait_memory(port_video_pointer((DWORD)low), (size_t)(high - low));
	port_stop_end();
	port_busy_marks[type == 0 ? 4 : 0]++;
	port_busy_marks[1] += port_memory_changes_of(port_video_pointer((DWORD)low), (size_t)(high - low));
}

void port_busy_counts(unsigned long long counts[5])
{
	int i;
	for (i = 0; i < 5; i++)
		counts[i] = port_busy_marks[i];
}

/* D3DResource_IsBusy(resource): render_target_release and render_targets_update wait
   while an entry's headers are busy before they reuse its memory, and the
   texture cache (texture_cache_entry_busy) frees a resident entry only when it
   is not; they test the result for nonzero (or > 0 through the member
   form). The device has finished with everything: FALSE. */
PORT_GFX_EXPORT(D3DResource_IsBusy, "_D3DResource_IsBusy@4");
BOOL WINAPI port_D3DResource_IsBusy(struct D3DResource *resource)
{
	/* round 354: finished with everything means every queued draw drawn
	   (lane 2's round 250: port_busy_memory waits, for the tested
	   resource's own memory alone where it is a texture or a surface) */
	/* round 357: the game may write the memory now (graphics.h); round
	   362: the tested resource's own memory where it is a texture or a
	   surface (port_busy_memory) */
	port_busy_memory(resource);
	return FALSE;
}

/* D3DResource_BlockUntilNotBusy(resource): the texture cache waits on an
   entry before it overwrites it; returns at once. */
PORT_GFX_EXPORT(D3DResource_BlockUntilNotBusy, "_D3DResource_BlockUntilNotBusy@4");
void WINAPI port_D3DResource_BlockUntilNotBusy(struct D3DResource *resource)
{
	(void)resource;
	port_raster_wait(PORT_STEP_BLOCK);
	port_memory_changes();   /* round 357 (graphics.h) */
}

/* D3D::BlockOnResource(resource): screen_overlay_draw waits on the back buffer
   before it reads it; returns at once. */
void __stdcall port_BlockOnResource(struct D3DResource *resource)
{
	(void)resource;
	port_raster_wait(PORT_STEP_BLOCK);
	port_memory_changes();   /* round 357 (graphics.h) */
}

/* ---- locks ---- */

/* a lock's bits and pitch for a container's face and level; the
   rectangle (left, top, right, bottom words) moves the bits to its
   corner; every caller passes none */
static void port_lock(struct D3DPixelContainer const *container, DWORD face, UINT level, D3DLOCKED_RECT *locked,
	void const *rectangle)
{
	struct port_level l;
	/* round 354: the game reads or writes the bits after a lock: every
	   queued software draw is drawn first; round 370: every one that reads
	   or writes the container's memory (port_resource_wait) */
	port_resource_wait(PORT_STEP_LOCK, container ? container->Data : 0, container ? port_container_bytes(container) : 0);
	port_memory_changes();   /* round 357 (graphics.h) */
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

/* D3DTexture_LockRect(texture, level, locked, rectangle, flags):
   placeholder_textures_create (g_placeholder_flat_texture, level 0), bitmap_lock_pixels (flags from its
   caller) and exposure_curve_build write rows at the bits, pitch apart; only the
   bits and the pitch are read. */
PORT_GFX_EXPORT(D3DTexture_LockRect, "_D3DTexture_LockRect@20");
void WINAPI port_D3DTexture_LockRect(struct D3DTexture *texture, UINT level, D3DLOCKED_RECT *locked,
	void const *rectangle, DWORD flags)
{
	(void)flags;
	port_lock((struct D3DPixelContainer const *)texture, 0, level, locked, rectangle);
}

/* the unlocks: nothing to write back (the memory is the texture's) */
PORT_GFX_EXPORT(D3DTexture_UnlockRect, "_D3DTexture_UnlockRect@8");
void WINAPI port_D3DTexture_UnlockRect(struct D3DTexture *texture, UINT level)
{
	(void)texture;
	(void)level;
	/* round 357: what the game wrote is in the memory (graphics.h) */
	port_memory_changes();
}

/* D3DCubeTexture_LockRect(texture, face, level, locked, rectangle, flags):
   placeholder_textures_create locks level 0 of each of g_placeholder_cube_texture's six faces and fills
   it; bits and pitch as above, per face. */
PORT_GFX_EXPORT(D3DCubeTexture_LockRect, "_D3DCubeTexture_LockRect@24");
void WINAPI port_D3DCubeTexture_LockRect(struct D3DCubeTexture *texture, D3DCUBEMAP_FACES face, UINT level,
	D3DLOCKED_RECT *locked, void const *rectangle, DWORD flags)
{
	(void)flags;
	port_lock((struct D3DPixelContainer const *)texture, face, level, locked, rectangle);
}

PORT_GFX_EXPORT(D3DCubeTexture_UnlockRect, "_D3DCubeTexture_UnlockRect@12");
void WINAPI port_D3DCubeTexture_UnlockRect(struct D3DCubeTexture *texture, D3DCUBEMAP_FACES face, UINT level)
{
	(void)texture;
	(void)face;
	(void)level;
	port_memory_changes();   /* round 357 (graphics.h) */
}

/* D3DVolumeTexture_LockBox(texture, level, locked, box, flags):
   placeholder_textures_create locks level 0 of g_placeholder_volume_texture and fills it slice by slice
   from the bits alone (the platform header's box is the bits word only,
   so only that word is written). */
PORT_GFX_EXPORT(D3DVolumeTexture_LockBox, "_D3DVolumeTexture_LockBox@20");
void WINAPI port_D3DVolumeTexture_LockBox(struct D3DVolumeTexture *texture, UINT level, D3DLOCKED_BOX *locked,
	void const *box, DWORD flags)
{
	struct port_level l;
	(void)box;
	(void)flags;
	port_raster_wait(PORT_STEP_LOCK);
	port_memory_changes();   /* round 357 (graphics.h) */
	if (!locked)
		return;
	locked->pBits = PORT_STORE(NULL);
	if (port_container_level((struct D3DPixelContainer const *)texture, 0, level, &l))
		locked->pBits = PORT_STORE(port_container_bits((struct D3DPixelContainer const *)texture, l.offset));
}

PORT_GFX_EXPORT(D3DVolumeTexture_UnlockBox, "_D3DVolumeTexture_UnlockBox@8");
void WINAPI port_D3DVolumeTexture_UnlockBox(struct D3DVolumeTexture *texture, UINT level)
{
	(void)texture;
	(void)level;
	port_memory_changes();   /* round 357 (graphics.h) */
}

/* D3DPalette_Lock2(palette, flags): palette_create_from_colors copies
   g_palette_color_count_table[index] colours to the pointer it returns when it is not null. */
PORT_GFX_EXPORT(D3DPalette_Lock2, "_D3DPalette_Lock2@8");
D3DCOLOR *WINAPI port_D3DPalette_Lock2(struct D3DPalette *palette, DWORD flags)
{
	(void)flags;
	/* round 354: a queued draw may still read the colours */
	port_raster_wait(PORT_STEP_PALETTE);
	port_memory_changes();   /* round 357 (graphics.h) */
	if (!palette || !palette->Data)
		return NULL;
	return (D3DCOLOR *)port_video_pointer(palette->Data);
}

PORT_GFX_EXPORT(D3DPalette_Unlock, "_D3DPalette_Unlock@4");
void WINAPI port_D3DPalette_Unlock(struct D3DPalette *palette)
{
	(void)palette;
	port_memory_changes();   /* round 357 (graphics.h) */
}

/* ---- surfaces ---- */

/* D3DTexture_GetSurfaceLevel2(texture, level): small_render_targets_create takes level
   0 of its two 64 x 64 render textures (g_surface_resource_pairs.pairs[0].surface, g_surface_resource_pairs.pairs[1].surface), tests each
   for null and releases them before the textures (small_render_targets_dispose). So:
   a surface header (0x18 bytes) over the level's memory, with the
   texture as its parent, holding a reference on the texture. */
PORT_GFX_EXPORT(D3DTexture_GetSurfaceLevel2, "_D3DTexture_GetSurfaceLevel2@8");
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
		DWORD log_width = 0, log_height = 0;
		while ((1u << log_width) < l.width)
			log_width++;
		while ((1u << log_height) < l.height)
			log_height++;
		r->header.surface.Format = PORT_FORMAT_BASE | (2u << 4) | (format << 8) | (1u << 16) | (log_width << 20) |
			(log_height << 24);
		r->header.surface.Size = 0;
	}
	r->header.surface.Parent = PORT_STORE(texture);
	r->parent = container;
	container->Common++;
	return &r->header.surface;
}

/* D3DSurface_GetDesc(surface, description): bitmap_from_surface reads the
   format, width and height (and gives up when bitmap_format_from_surface_format does not
   know the format), back_buffer_swap compares the byte size with width *
   height * 4 before it reads a frame buffer, screen_overlay_draw reads the
   size, and surface_select_with_viewport sets the viewport to the width and height. */
PORT_GFX_EXPORT(D3DSurface_GetDesc, "_D3DSurface_GetDesc@8");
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

/* D3DSurface_LockRect(surface, locked, rectangle, flags): bitmap_from_surface
   keeps the bits (D3DLOCK_NOOVERWRITE) as a bitmap's pixels;
   back_buffer_swap reads rows at bits | 0xf0000000, pitch apart. */
PORT_GFX_EXPORT(D3DSurface_LockRect, "_D3DSurface_LockRect@16");
void WINAPI port_D3DSurface_LockRect(struct D3DSurface *surface, D3DLOCKED_RECT *locked, void const *rectangle,
	DWORD flags)
{
	(void)flags;
	port_lock((struct D3DPixelContainer const *)surface, 0, 0, locked, rectangle);
}

PORT_GFX_EXPORT(D3DSurface_UnlockRect, "_D3DSurface_UnlockRect@4");
void WINAPI port_D3DSurface_UnlockRect(struct D3DSurface *surface)
{
	(void)surface;
	port_memory_changes();   /* round 357 (graphics.h) */
}

/* D3D::PixelJar::FindSurfaceWithinTexture(container, face, level, bits,
   pitch, width, height, slice): screen_overlay_draw (the back buffer) and
   exposure_histogram_read_back (the histogram texture, a header of the game's own in
   g_render_targets) pass face 0 and level 0 and read the bits (screen_overlay_draw
   ORs 0xf0000000 into them), the pitch (exposure_histogram_read_back reads pitch / 4
   pixels a row) and the width and height. A container with no data gives
   null bits and zero sizes. The memory holds what the device has put in
   the target so far (the clear), and what the game writes there is part
   of the frame (graphics_target.c). */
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
