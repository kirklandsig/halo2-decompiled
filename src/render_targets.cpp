// @flags /O2 /Ob1 /Gr
/* The render targets: textures that the renderer draws into and reads again, such as the shadow map (entry
   9), the copy of the screen (18) and the reflection of the sky (21). This file keeps their table, makes
   and releases their memory and gives out their headers and sizes. */

#include "launch_stack_storage.h"
#include "timed_effect.h"
#include "base_definitions.h"
#include <xtl.h>

/* An entry of the table. allocation_kind is 1 for a target with memory of its own, 2 for one inside the
   memory of another target and 3 for one in memory borrowed from the texture cache. sub_header is the
   texture header and elements holds a surface header for each level. allocation_offset counts how much of
   the entry's memory allocate_entry_bytes has handed out. A target that is pending release has its memory
   until the graphics chip is done with it. */
struct s_render_target
{
	byte allocation_kind[4];
	long sub_header[5];
	long elements[4][6];
	long element_count;
	byte level_byte_count[4];
	long width;
	long height;
	void *data;
	byte allocation_offset[8];
	bool is_linear;
	byte is_pending_release;
	byte unknown96[2];
};

s_render_target g_render_targets[39];

void texture_cache_take_back_block(long address);

bool render_target_create(long index, long kind, long width, long height, bool alternate, bool linear, long count, void *data);

// Takes memory from the top of the physical allocator and makes a linear render target in it. alternate makes
// it a target for depth. The odd use of the parameters matches the original's code.
// @retail 0x1db10
bool render_target_create_permanent(long index, long width, long height, long unused, bool alternate)
{
	(void)&index;
	(void)&width;
	(void)&alternate;
	long const *unused_reference = &unused;
	long ignored = *unused_reference;
	(void)ignored;
	long allocator_index = g_physical_memory_stages.heap_depth;
	long allocation_top = g_physical_memory_stages.stage_tops[allocator_index];
	long size = ((((width + 63) & ~63) * height * 4) + 4095) & ~4095;
	long address = allocation_top - size;
	void *data = 0;
	if (address >= g_physical_memory_stages.stage_bottoms[allocator_index])
	{
		g_physical_memory_stages.stage_tops[allocator_index] = address;
		data = (void *)address;
		if (data)
		{
			data = (void *)(address | 0x80000000);
			if (data)
				XPhysicalProtect(data, size, PAGE_READWRITE | PAGE_WRITECOMBINE);
		}
	}
	return render_target_create(index, 1, width, height, alternate, true, 1, data);
}

// The texture cache calls this to reclaim a temporary target. It checks the texture and its levels
// up to 100001 times and returns the memory even if the graphics chip is still busy.
// @retail 0x1db90
void __stdcall render_target_release(void *unused, long index)
{
    (void)&unused;
    (void)&index;
    s_render_target *entry = &g_render_targets[index];
    if (entry->data)
    {
        index = 0;
        bool busy;
        do
        {
            busy = D3DResource_IsBusy((D3DResource *)&entry->sub_header) != 0;
            if (!busy)
            {
                for (long i = 0; i < entry->element_count; ++i)
                {
                    if (D3DResource_IsBusy((D3DResource *)&entry->elements[i]))
                    {
                        busy = true;
                        break;
                    }
                }
            }
            ++index;
        } while (index <= 100000 && busy);
        texture_cache_take_back_block((long)entry->data);
        entry->width = 0;
        entry->height = 0;
        entry->data = 0;
        entry->is_pending_release = 0;
        *(long *)entry->allocation_kind = 0;
    }
}

// Prefers screen copy 20 over 18 and returns -1 if neither is available.
// @retail 0x25960
long render_target_get_screen_copy(void)
{
	long result = NONE;
	if (g_render_targets[20].data && !g_render_targets[20].is_pending_release)
		return 20;
	if (g_render_targets[18].data && !g_render_targets[18].is_pending_release)
		result = 18;
	return result;
}

// Returns the texture header of a render target, or null if it lacks memory or is pending release.
// @retail 0x1dcc0
void *render_target_get_texture(long index)
{
	s_render_target *e = &g_render_targets[index];
	void *result = 0;
	if (e->data != 0 && !e->is_pending_release)
	{
		result = &e->sub_header;
	}
	return result;
}

// Returns the surface of the first level of a render target, or null if unavailable or pending release.
// @retail 0x1dcf0
void *render_target_get_surface(long index)
{
	s_render_target *e = &g_render_targets[index];
	void *result = 0;
	if (e->data != 0 && !e->is_pending_release && e->element_count > 0)
	{
		result = &e->elements;
	}
	return result;
}

// Returns the surface of the given level of a render target, or null if unavailable or pending release.
// @retail 0x1dd20
void *render_target_get_level_surface(long index, long element)
{
	s_render_target *e = &g_render_targets[index];
	void *result = 0;
	if (e->data != 0 && !e->is_pending_release && element >= 0 && element < e->element_count)
	{
		result = &e->elements[element];
	}
	return result;
}

// Returns the stored size when available. Otherwise targets 0, 3 and 24 default to 640 by 480.
// All other unavailable targets give zero dimensions and return false.
// @retail 0x1dd60
bool render_target_get_size(long index, long *width, long *height)
{
	s_render_target *e = &g_render_targets[index];
	bool result;
	if (e->data != 0 && !e->is_pending_release)
	{
		*width = e->width;
		*height = e->height;
		result = true;
	}
	else if (index == 0 || index == 3 || index == 0x18)
	{
		*width = 0x280;
		*height = 0x1e0;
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

// Updates the dimensions. Only linear targets store packed dimensions and pitch in the texture
// and first surface headers. Other targets get zero in both fields.
// @retail 0x1ddd0
void render_target_set_size(long index, dword width, dword height)
{
	s_render_target *e = &g_render_targets[index];
	long pitch = width * sizeof(dword) / 64;
	long value = ((pitch - 1) << 24) | ((height - 1) << 12) | (width - 1);
	value = e->is_linear ? value : 0;
	e->width = width;
	e->height = height;
	e->sub_header[4] = value;
	e->elements[0][4] = value;
}

// Tells whether a render target has memory and is not about to be released.
// @retail 0x1de20
bool render_target_is_available(long index)
{
	s_render_target *e = &g_render_targets[index];
	bool result = false;
	if (e->data != 0 && !e->is_pending_release)
	{
		result = true;
	}
	return result;
}

dword texture_pack_format(bool linear, bool alternate, dword format, long width, long height);
long g_render_target_failed_create_count;

// With memory supplied, rejects occupied or pending entries and builds up to four surface levels.
// Each level adds a reference to the texture. The first word of each header holds its kind and count.
// With no memory, counts the failure up to a limit of ten and returns true without touching the entry.
// @retail 0x1df20
bool render_target_create(long index, long kind, long width, long height, bool alternate, bool linear, long count, void *data)
{
    bool result = true;
    if (data)
    {
        s_render_target *entry = &g_render_targets[index];
        if (entry->data || entry->is_pending_release)
            result = false;
        else
        {
            *(long *)entry->allocation_kind = kind;
            long offset = 0;
            entry->width = width;
            entry->height = height;
            entry->data = data;
            *(long *)entry->allocation_offset = 0;
            entry->element_count = count < 0 ? 0 : count > 4 ? 4 : count;
            *(long *)entry->level_byte_count = 0;
            entry->sub_header[1] = 0;
            entry->sub_header[2] = 0;
            entry->is_linear = linear;
            entry->sub_header[0] = 0x40001;
            long pitch = width * sizeof(dword) / 64;
            long packed = ((pitch - 1) << 24) | ((height - 1) << 12) | (width - 1);
            entry->sub_header[4] = linear ? packed : 0;
            entry->sub_header[3] = texture_pack_format(linear, alternate, count, width, height);
            D3DResource_Register((D3DResource *)entry->sub_header, data);
            for (long i = 0; i < entry->element_count; ++i)
            {
                long bytes = (((width + 63) & ~63) * height * 4) >> (i * 2);
                entry->elements[i][0] = 0x50001;
                entry->elements[i][1] = entry->sub_header[1] + offset;
                entry->elements[i][2] = entry->sub_header[2];
                entry->elements[i][4] = entry->sub_header[4];
                entry->elements[i][3] = texture_pack_format(linear, alternate, 1, width >> i, height >> i);
                entry->elements[i][5] = (long)entry->sub_header;
                ++entry->sub_header[0];
                offset += bytes;
                *(long *)entry->level_byte_count += bytes;
            }
        }
    }
    else if (g_render_target_failed_create_count < 10)
        ++g_render_target_failed_create_count;
    return result;
}

long texture_cache_borrow_memory_with_timeout(long type, long size, long user_data, long update, long release);

// Makes a render target in memory borrowed from the texture cache, which can take it back. In frame modes 4
// to 7 the memory is asked for as type 2, otherwise as type 1.
// @retail 0x1dc40
bool render_target_create_temporary(long index, long width, long height)
{
    (void)&width;
    (void)&height;
    long size = ((width + 63) & ~63) * height * 4;
    long active = g_frame_parameters.mode >= 4 && g_frame_parameters.mode <= 7;
    void *data = (void *)texture_cache_borrow_memory_with_timeout((long)((byte)active != 0) + 1, size, index, 0, (long)render_target_release);
    if (data)
        XPhysicalProtect(data, size, PAGE_READWRITE | PAGE_WRITECOMBINE);
    return render_target_create(index, 3, width, height, false, true, 1, data);
}

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;
extern long g_object_camera[12];

// Frees the targets that are pending release once the graphics chip is done with them. Requests target 18
// for the screen copy during cutscenes or object camera use and marks it for release otherwise.
// @retail 0x1de50
void render_targets_update(void)
{
	for (long index = 0; index < 39; ++index)
	{
		s_render_target *entry = &g_render_targets[index];
		if (entry->is_pending_release)
		{
			if (!entry->data || D3DResource_IsBusy((D3DResource *)entry->sub_header))
				continue;
			long i;
			for (i = 0; i < entry->element_count; ++i)
			{
				if (D3DResource_IsBusy((D3DResource *)entry->elements[i]))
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
		*(long *)entry->allocation_kind = 0;
	entry_in_use:;
	}
	bool needed = false;
	if (g_cutscene_globals && ((byte *)g_cutscene_globals)[5])
		needed = true;
	else if (g_object_camera[0] != NONE && g_object_camera[0] != 0)
		needed = true;
	if (!needed)
	{
		if (g_render_targets[18].data && !g_render_targets[18].is_pending_release)
			g_render_targets[18].is_pending_release = 1;
	}
	else if (!g_render_targets[18].data)
		render_target_create_temporary(18, 640, 480);
}

// Hands out the next piece of a render target's memory, for a smaller target to lie in.
PRIVATE __forceinline void *allocate_entry_bytes(long index, long size)
{
    void *result = (byte *)g_render_targets[index].data + *(long *)g_render_targets[index].allocation_offset;
    *(long *)g_render_targets[index].allocation_offset += size;
    return result;
}

/* Creates permanent targets until a creation call returns false. Only 1, 9 and 15 have memory
   of their own. The memory of 1 also holds 5, 6 and 23, that of the shadow map 9 all the others. It is
   handed out from its start again several times, so targets lie over each other and cannot be used at the
   same time. */
// @retail 0x1d770
bool render_targets_initialize()
{
    bool success;
    void *data;
    success = (render_target_create_permanent(1, 640, 480, 1, false)) &&
        (render_target_create(5, 2, 320, 240, false, true, 1, allocate_entry_bytes(1, 307200))) &&
        (render_target_create(6, 2, 320, 240, false, true, 1, allocate_entry_bytes(1, 307200))) &&
        (render_target_create_permanent(9, 512, 512, 1, true)) &&
        (render_target_create(10, 2, 128, 128, false, true, 1, allocate_entry_bytes(9, 65536))) &&
        (render_target_create(11, 2, 128, 128, false, true, 1, allocate_entry_bytes(9, 65536))) &&
        (render_target_create(12, 2, 128, 128, false, true, 1, allocate_entry_bytes(9, 65536))) &&
        (*(long *)g_render_targets[9].allocation_offset = 92160, render_target_create(7, 2, 160, 120, false, true, 1, g_render_targets[9].data)) &&
        (render_target_create(8, 2, 160, 120, false, true, 1, allocate_entry_bytes(9, 92160))) &&
        (render_target_create(19, 2, 320, 240, false, true, 1, allocate_entry_bytes(9, 307200))) &&
        (render_target_create(13, 2, 256, 256, false, false, 3, g_render_targets[9].data)) &&
        (*(long *)g_render_targets[9].allocation_offset = 524288, render_target_create(21, 2, 512, 256, false, false, 1, g_render_targets[9].data)) &&
        (render_target_create(22, 2, 512, 256, false, false, 1, allocate_entry_bytes(9, 524288)));
    *(long *)g_render_targets[9].allocation_offset = 0;
    if (!success) goto failure;
    data = allocate_entry_bytes(9, 307200);
    if (!render_target_create(25, 2, 320, 240, false, true, 1, data)) goto failure;
    data = allocate_entry_bytes(9, 307200);
    if (!render_target_create(26, 2, 320, 240, false, true, 1, data)) goto failure;
    data = allocate_entry_bytes(9, 307200);
    if (!render_target_create(27, 2, 320, 240, false, true, 1, data)) goto failure;
    if (!render_target_create(23, 2, 320, 240, false, true, 1, g_render_targets[1].data)) goto failure;
    if (render_target_create_permanent(15, 64, 64, 0, false))
        return true;
failure:
    return false;
}

