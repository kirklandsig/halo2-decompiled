// @flags /O2 /Ob1 /Gr
/* The render targets are textures that the renderer draws into and reads again, such as the shadow map,
   the copy of the screen and the reflection of the sky. This file keeps their table, allocates and releases
   their memory and gives out their headers and sizes. Start at render_targets_initialize, at the end. */

#include "physical_memory_bounds.h"
#include "timed_effect.h"
#include "base_definitions.h"
#include <xtl.h>
#include "texture_cache_bitmaps.h"
#include "bitmap_layout.h"
#include "cutscene_state.h"
#include "hs_game_evaluators.h"

#include "render_targets.h"

s_render_target g_render_targets[k_render_target_count];

/* A row of pixels takes a multiple of 64 of them, with four bytes a pixel. */
#define k_target_row_alignment_mask 63
#define RENDER_TARGET_ROW_PIXELS(width) (((width) + k_target_row_alignment_mask) & ~k_target_row_alignment_mask)
#define k_target_bytes_per_pixel 4

/* The packed size stores width in the low 12 bits, height in the next 12 and pitch in the top byte.
   Each field holds one less than its value. Pitch counts 64-byte units per row. */
#define k_target_pitch_unit_bytes 64
#define k_target_height_shift 12
#define k_target_pitch_shift 24

enum
{
	k_render_target_busy_checks = 100000,
	k_render_target_failure_count_limit = 10,
};

bool render_target_create(long index, long kind, long width, long height, bool is_depth, bool linear, long mipmap_count, void *data);

// Tries to create a permanent linear color or depth target and returns true even if allocation fails.
// Takes memory from the top of physical memory. With memory available, an occupied entry or one
// pending release gives false.
// @retail 0x1db10
bool render_target_create_permanent(long index, long width, long height, long unused, bool is_depth)
{
	// The unused read and the parameter addresses follow the original code.
	(void)&index;
	(void)&width;
	(void)&is_depth;
	long const *unused_reference = &unused;
	long ignored = *unused_reference;
	(void)ignored;
	long allocator_index = g_physical_memory_stages.heap_depth;
	long allocation_top = g_physical_memory_stages.stage_tops[allocator_index];
	long size = ((RENDER_TARGET_ROW_PIXELS(width) * height * k_target_bytes_per_pixel) + (k_physical_page_size - 1)) & ~(k_physical_page_size - 1);
	long address = allocation_top - size;
	void *data = 0;
	if (address >= g_physical_memory_stages.stage_bottoms[allocator_index])
	{
		g_physical_memory_stages.stage_tops[allocator_index] = address;
		data = (void *)address;
		if (data)
		{
			data = (void *)(address | k_physical_address_flag);
			if (data)
				XPhysicalProtect(data, size, PAGE_READWRITE | PAGE_WRITECOMBINE);
		}
	}
	return render_target_create(index, _render_target_memory_own, width, height, is_depth, true, 1, data);
}

// Empties the entry of a temporary target and gives its memory back to the texture cache, which calls this
// to reclaim it. Waits for the graphics chip by checking the texture and its levels a limited number of times,
// then returns the memory even if the chip is still busy.
// @retail 0x1db90
void __stdcall render_target_release(void *unused, long index)
{
	(void)&unused;
	(void)&index;
	s_render_target *entry = &g_render_targets[index];
	if (entry->data)
	{
		// After the lookup, index counts busy checks. The inclusive test allows one more than the limit.
		// The texture and each level begin with a device resource header.
		index = 0;
		bool busy;
		do
		{
			busy = D3DResource_IsBusy((D3DResource *)&entry->texture_header) != 0;
			if (!busy)
			{
				for (long i = 0; i < entry->level_surface_count; ++i)
				{
					if (D3DResource_IsBusy((D3DResource *)&entry->level_surfaces[i]))
					{
						busy = true;
						break;
					}
				}
			}
			++index;
		} while (index <= k_render_target_busy_checks && busy);
		texture_cache_take_back_block((long)entry->data);
		entry->width = 0;
		entry->height = 0;
		entry->data = 0;
		entry->is_pending_release = 0;
		entry->allocation_kind = _render_target_memory_none;
	}
}

// Returns the target that holds the copy of the screen, or NONE if there is none. The second screen copy goes first.
// @retail 0x25960
long render_target_get_screen_copy(void)
{
	long result = NONE;
	if (g_render_targets[_render_target_second_screen_copy].data &&
		!g_render_targets[_render_target_second_screen_copy].is_pending_release)
		return _render_target_second_screen_copy;
	if (g_render_targets[_render_target_screen_copy].data && !g_render_targets[_render_target_screen_copy].is_pending_release)
		result = _render_target_screen_copy;
	return result;
}

// Returns the texture header of a render target, or null if it lacks memory or is pending release.
// @retail 0x1dcc0
void *render_target_get_texture(long index)
{
	s_render_target *entry = &g_render_targets[index];
	void *result = 0;
	if (entry->data != 0 && !entry->is_pending_release)
	{
		result = &entry->texture_header;
	}
	return result;
}

// Returns the surface of the first level of a render target, or null if unavailable or pending release.
// @retail 0x1dcf0
void *render_target_get_surface(long index)
{
	s_render_target *entry = &g_render_targets[index];
	void *result = 0;
	if (entry->data != 0 && !entry->is_pending_release && entry->level_surface_count > 0)
	{
		result = &entry->level_surfaces;
	}
	return result;
}

// Returns the surface of the given level of a render target, or null if unavailable or pending release.
// @retail 0x1dd20
void *render_target_get_level_surface(long index, long level)
{
	s_render_target *entry = &g_render_targets[index];
	void *result = 0;
	if (entry->data != 0 && !entry->is_pending_release && level >= 0 && level < entry->level_surface_count)
	{
		result = &entry->level_surfaces[level];
	}
	return result;
}

// Writes the target's width and height in pixels and returns true if it supplies a size.
// Without memory or while pending release, the frame buffer and the two textures over the depth buffer get the
// screen size. Other unavailable targets get zero for both dimensions and return false.
// @retail 0x1dd60
bool render_target_get_size(long index, long *width, long *height)
{
	s_render_target *entry = &g_render_targets[index];
	bool result;
	if (entry->data != 0 && !entry->is_pending_release)
	{
		*width = entry->width;
		*height = entry->height;
		result = true;
	}
	else if (index == _render_target_frame_buffer || index == _render_target_depth_as_color || index == _render_target_depth_as_swapped_color)
	{
		*width = k_screen_width;
		*height = k_screen_height;
		result = true;
	}
	else
	{
		*width = 0;
		*height = 0;
		result = false;
	}
	return result;
}

// Updates a target's width and height in pixels. Only linear targets store packed dimensions and pitch in the texture
// and first surface headers. Other targets get zero in both fields.
// @retail 0x1ddd0
void render_target_set_size(long index, dword width, dword height)
{
	s_render_target *entry = &g_render_targets[index];
	long pitch_in_64_byte_units = width * sizeof(dword) / k_target_pitch_unit_bytes;
	long packed_size = ((pitch_in_64_byte_units - 1) << k_target_pitch_shift) | ((height - 1) << k_target_height_shift) | (width - 1);
	packed_size = entry->is_linear ? packed_size : 0;
	entry->width = width;
	entry->height = height;
	entry->texture_header[_resource_header_size] = packed_size;
	entry->level_surfaces[0][_resource_header_size] = packed_size;
}

// Tells whether a render target has memory and is not about to be released.
// @retail 0x1de20
bool render_target_is_available(long index)
{
	s_render_target *entry = &g_render_targets[index];
	bool result = false;
	if (entry->data != 0 && !entry->is_pending_release)
	{
		result = true;
	}
	return result;
}

/* Counts creation attempts that get no memory, up to k_render_target_failure_count_limit.
   Only the limit check and increment read it. */
long g_render_target_failed_create_count;

// Sets up a render target and returns true if it creates the target or receives no memory.
// With memory supplied, an occupied entry or one pending release gives false. Without memory,
// it counts the failure up to a limit and leaves the entry untouched.
// The texture gets the requested mipmap count, but only levels up to the surface limit get surface headers.
// @retail 0x1df20
bool render_target_create(long index, long kind, long width, long height, bool is_depth, bool linear, long mipmap_count, void *data)
{
	bool result = true;
	if (data)
	{
		s_render_target *entry = &g_render_targets[index];
		if (entry->data || entry->is_pending_release)
			result = false;
		else
		{
			entry->allocation_kind = kind;
			long offset = 0;
			entry->width = width;
			entry->height = height;
			entry->data = data;
			entry->allocation_offset = 0;
			entry->level_surface_count = mipmap_count < 0 ? 0 :
				mipmap_count > k_render_target_level_limit ? k_render_target_level_limit : mipmap_count;
			entry->level_byte_count = 0;
			entry->texture_header[_resource_header_data] = 0;
			entry->texture_header[_resource_header_lock] = 0;
			entry->is_linear = linear;
			entry->texture_header[_resource_header_common] = k_texture_header_common;
			long pitch_in_64_byte_units = width * sizeof(dword) / k_target_pitch_unit_bytes;
			long packed = ((pitch_in_64_byte_units - 1) << k_target_pitch_shift) | ((height - 1) << k_target_height_shift) | (width - 1);
			entry->texture_header[_resource_header_size] = linear ? packed : 0;
			entry->texture_header[_resource_header_format] = texture_pack_format(linear, is_depth, mipmap_count, width, height);
			// The device registers the texture header. Then up to k_render_target_level_limit levels, starting
			// with the first, get surfaces in the same memory. Each surface adds one reference to the texture.
			D3DResource_Register((D3DResource *)entry->texture_header, data);
			for (long i = 0; i < entry->level_surface_count; ++i)
			{
				long bytes = (RENDER_TARGET_ROW_PIXELS(width) * height * k_target_bytes_per_pixel) >> (i * 2);
				entry->level_surfaces[i][_resource_header_common] = k_surface_header_common;
				entry->level_surfaces[i][_resource_header_data] = entry->texture_header[_resource_header_data] + offset;
				entry->level_surfaces[i][_resource_header_lock] = entry->texture_header[_resource_header_lock];
				entry->level_surfaces[i][_resource_header_size] = entry->texture_header[_resource_header_size];
				entry->level_surfaces[i][_resource_header_format] = texture_pack_format(linear, is_depth, 1, width >> i, height >> i);
				entry->level_surfaces[i][_resource_header_parent] = (long)entry->texture_header;
				++entry->texture_header[_resource_header_common];
				offset += bytes;
				entry->level_byte_count += bytes;
			}
		}
	}
	else if (g_render_target_failed_create_count < k_render_target_failure_count_limit)
		++g_render_target_failed_create_count;
	return result;
}

// Tries to create a temporary render target and returns true even if the texture cache loan fails.
// The cache can reclaim the memory. With memory available, an occupied entry or one pending release
// gives false. The unused frame modes select _texture_loan_wait_long, the others _texture_loan_wait_shortly.
// @retail 0x1dc40
bool render_target_create_temporary(long index, long width, long height)
{
	(void)&width;
	(void)&height;
	long size = RENDER_TARGET_ROW_PIXELS(width) * height * k_target_bytes_per_pixel;
	long is_unused_mode = g_frame_parameters.mode >= k_first_unused_frame_mode &&
		g_frame_parameters.mode <= k_last_unused_frame_mode;
	void *data = (void *)texture_cache_borrow_memory_with_timeout((long)((byte)is_unused_mode != 0) + (long)_texture_loan_wait_shortly,
		size, index, 0, (long)render_target_release);
	if (data)
		XPhysicalProtect(data, size, PAGE_READWRITE | PAGE_WRITECOMBINE);
	return render_target_create(index, _render_target_memory_borrowed, width, height, false, true, 1, data);
}

// Frees the targets that are pending release once the graphics chip is done with them. Then allocates the target
// for the screen copy during cutscenes or object camera use and marks it for release otherwise.
// The picture itself gets there later, through render_target_copy_screen or render_target_copy.
// @retail 0x1de50
void render_targets_update(void)
{
	for (long index = 0; index < k_render_target_count; ++index)
	{
		s_render_target *entry = &g_render_targets[index];
		if (entry->is_pending_release)
		{
			if (!entry->data || D3DResource_IsBusy((D3DResource *)entry->texture_header))
				continue;
			long i;
			for (i = 0; i < entry->level_surface_count; ++i)
			{
				if (D3DResource_IsBusy((D3DResource *)entry->level_surfaces[i]))
					goto entry_in_use;
			}
			texture_cache_take_back_block((long)entry->data);
		}
		else if (entry->data)
			continue;
		entry->width = 0;
		entry->height = 0;
		entry->data = 0;
		entry->is_pending_release = 0;
		entry->allocation_kind = _render_target_memory_none;
	entry_in_use:;
	}

	// Cutscenes and object cameras reserve space for a copy of the screen.
	bool needed = false;
	if (g_cutscene_globals && g_cutscene_globals->is_playing)
		needed = true;
	else if (g_object_camera[k_object_camera_index_slot] != NONE && g_object_camera[k_object_camera_index_slot] != 0)
		needed = true;
	if (!needed)
	{
		if (g_render_targets[_render_target_screen_copy].data && !g_render_targets[_render_target_screen_copy].is_pending_release)
			g_render_targets[_render_target_screen_copy].is_pending_release = 1;
	}
	else if (!g_render_targets[_render_target_screen_copy].data)
		render_target_create_temporary(_render_target_screen_copy, k_screen_width, k_screen_height);
}

// Hands out the next piece of a render target's memory, for a smaller target to lie in.
PRIVATE __forceinline void *allocate_entry_bytes(long index, long size)
{
	void *result = (byte *)g_render_targets[index].data + g_render_targets[index].allocation_offset;
	g_render_targets[index].allocation_offset += size;
	return result;
}

/* Allocation sizes in bytes. Rows round up to a multiple of 64 pixels, so a 160-pixel row takes 192. */
enum
{
	k_object_shadow_bytes = k_object_shadow_map_size * k_object_shadow_map_size * k_target_bytes_per_pixel,
	k_quarter_size_bytes = 192 * 120 * k_target_bytes_per_pixel,
	k_half_size_bytes = 320 * 240 * k_target_bytes_per_pixel,
	k_reflection_bytes = 512 * 256 * k_target_bytes_per_pixel,
};

/* Creates the targets that stay for the whole game and returns true if every creation call returns true.
   Stops at the first false result and returns false. An allocation failure can still give true.
   The offscreen target, the shadow map and the exposure curve have memory of their own. The first two share
   theirs with the other targets. It is handed out from its start again several times, so targets lie over
   each other and cannot be used at the same time.
   In the calls of render_target_create the two bools are is_depth and linear, and the number after them is the
   count of levels. In those of render_target_create_permanent the last number is unused and the bool is is_depth. */
// @retail 0x1d770
bool render_targets_initialize()
{
	bool success;
	void *data;
	success = (render_target_create_permanent(_render_target_offscreen, k_screen_width, k_screen_height, 1, false)) &&
		(render_target_create(_render_target_half_size_first, _render_target_memory_shared,
			320, 240, false, true, 1, allocate_entry_bytes(_render_target_offscreen, k_half_size_bytes))) &&
		(render_target_create(_render_target_half_size_second, _render_target_memory_shared,
			320, 240, false, true, 1, allocate_entry_bytes(_render_target_offscreen, k_half_size_bytes))) &&

		(render_target_create_permanent(_render_target_shadow_map, k_shadow_map_size, k_shadow_map_size, 1, true)) &&
		(render_target_create(_render_target_object_shadow, _render_target_memory_shared,
			k_object_shadow_map_size, k_object_shadow_map_size, false, true, 1,
			allocate_entry_bytes(_render_target_shadow_map, k_object_shadow_bytes))) &&
		(render_target_create(_render_target_object_shadow_blur, _render_target_memory_shared,
			k_object_shadow_map_size, k_object_shadow_map_size, false, true, 1,
			allocate_entry_bytes(_render_target_shadow_map, k_object_shadow_bytes))) &&
		(render_target_create(_render_target_shadow_shared_128, _render_target_memory_shared,
			k_object_shadow_map_size, k_object_shadow_map_size, false, true, 1,
			allocate_entry_bytes(_render_target_shadow_map, k_object_shadow_bytes))) &&

		// The two quarter-size targets and fog sheets reuse the shadow map from its start.
		(g_render_targets[_render_target_shadow_map].allocation_offset = k_quarter_size_bytes,
			render_target_create(_render_target_quarter_size_first, _render_target_memory_shared,
				160, 120, false, true, 1, g_render_targets[_render_target_shadow_map].data)) &&
		(render_target_create(_render_target_quarter_size_second, _render_target_memory_shared,
			160, 120, false, true, 1, allocate_entry_bytes(_render_target_shadow_map, k_quarter_size_bytes))) &&
		(render_target_create(_render_target_fog_sheets, _render_target_memory_shared,
			320, 240, false, true, 1, allocate_entry_bytes(_render_target_shadow_map, k_half_size_bytes))) &&

		// The shader texture and the pair of water textures also start at the base of the shadow map.
		(render_target_create(_render_target_shader_texture, _render_target_memory_shared,
			256, 256, false, false, 3, g_render_targets[_render_target_shadow_map].data)) &&
		(g_render_targets[_render_target_shadow_map].allocation_offset = k_reflection_bytes,
			render_target_create(_render_target_sky_reflection, _render_target_memory_shared,
				512, 256, false, false, 1, g_render_targets[_render_target_shadow_map].data)) &&
		(render_target_create(_render_target_water_refraction, _render_target_memory_shared,
			512, 256, false, false, 1, allocate_entry_bytes(_render_target_shadow_map, k_reflection_bytes)));
	g_render_targets[_render_target_shadow_map].allocation_offset = 0;
	if (!success)
		goto failure;
	data = allocate_entry_bytes(_render_target_shadow_map, k_half_size_bytes);
	if (!render_target_create(_render_target_filter_first, _render_target_memory_shared, 320, 240, false, true, 1, data))
		goto failure;
	data = allocate_entry_bytes(_render_target_shadow_map, k_half_size_bytes);
	if (!render_target_create(_render_target_filter_second, _render_target_memory_shared, 320, 240, false, true, 1, data))
		goto failure;
	data = allocate_entry_bytes(_render_target_shadow_map, k_half_size_bytes);
	if (!render_target_create(_render_target_filter_third, _render_target_memory_shared, 320, 240, false, true, 1, data))
		goto failure;
	if (!render_target_create(_render_target_current_frame, _render_target_memory_shared,
		320, 240, false, true, 1, g_render_targets[_render_target_offscreen].data))
		goto failure;
	if (render_target_create_permanent(_render_target_exposure_curve, 64, 64, 0, false))
		return true;
failure:
	return false;
}

