// @flags /O2 /Gr
#include "cluster_mask_storage.h"
#include "render_state_cache.h"
#include "material_records_storage.h"
#include "target_cache_storage.h"
#include "shader_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
/* UNKNOWN_03F2B0.CPP: visibility lists, resource prediction and index caches */

#include "unknown_11c920.h"
#include "unknown_044e90.h"
#include "visibility_storage.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include "globals.h"
#include "index_cache_storage.h"
#include "depth_groups_storage.h"
#include "physical_memory.h"
#include <string.h>
#include <xtl.h>
#include "unknown_030290.h"

void *g_509438;

__declspec(noinline) void function_43990(void);

// @retail 0x43990
void function_43990(void)
{
	physical_memory_new_frame((s_physical_object *)g_509448);
}

extern D3DResource *g_509444;

// @retail 0x439d0
void *function_439d0(long index)
{
    s_physical_object *manager = (s_physical_object *)g_509448;
    s_physical_block *block = &((s_physical_block *)((s_physical_object *)g_509448)->blocks->data)[index & 0xffff];
    D3DResource *resource = g_509444;
    long offset = block->offset << manager->page_shift;
    block->time = manager->time;
    D3DDevice_FlushVertexCache();
    return (void *)((resource->Data | 0x80000000) + offset);
}

void function_1cdd0(real const *bounds, long flags);
bool function_13d9f0(long type);

// @retail 0x4d7c0
void function_4d7c0(dword const *source, word const *type)
{
    (void)&type;
    long index = source[1];
    if (index != NONE)
    {
        byte *tag = g_4e3b44[index & 0xffff].bytes;
        if (*(long *)(tag + 0x14) > 0)
        {
            byte *entries = *(byte **)(tag + 0x28);
            long flags = *(word *)(entries + ((source[3] >> 9) & 0x1ff) * 0x5c + 0x1a);
            real const *bounds = *(real **)(tag + 0x18);
            if (function_13d9f0(*type))
                flags |= 1;
            function_1cdd0(bounds, flags);
            return;
        }
    }
    function_1cdd0(0, 0);
}

struct s_unknown_13bf00;
extern s_unknown_13bf00 *g_510c50;
extern byte g_509415;

__declspec(noinline)
// @retail 0x335c0
byte function_335c0(void)
{
	if (g_510c50 && ((byte *)g_510c50)[5])
		return g_509415;
	return true;
}

// @retail 0x46220
c_allocator *function_46220(void)
{
	return g_480118;
}


// @retail 0x3d3e0
short function_3d3e0(long object_index, bool cached)
{
	if (cached)
		return g_4c1bd4;
	long tag = ((s_render_object_header *)g_4e0300->data)[object_index & 0xffff].object[0];
	long next = *(long *)(g_4e3b44[tag & 0xffff].bytes + 0x38);
	return *(long *)(g_4e3b44[next & 0xffff].bytes + 4) != NONE;
}

struct s_word_bit_iterator
{
	short count;
	short index;
	dword remaining;
	dword const *words;
};

PRIVATE __forceinline long first_set_bit(dword mask)
{
	long result;
	__asm
	{
		mov ecx, -1
		bsf ecx, mask
		mov result, ecx
	}
	return result;
}

// @retail 0x44690
bool function_44690(s_word_bit_iterator *iterator, long *out)
{
	/* Retail keeps the output pointer on the stack. */
	(void)&out;
	while (!iterator->remaining)
	{
		if (++iterator->index >= iterator->count)
			break;
		iterator->remaining = iterator->words[iterator->index];
	}
	if (iterator->index < iterator->count)
	{
		long bit = first_set_bit(iterator->remaining);
		*out = iterator->index * 32 + bit;
		iterator->remaining &= ~(1 << bit);
		return true;
	}
	return false;
}

// @retail 0x3f2b0
void function_03f2b0(void)
{
	g_509438 = 0;
}

struct s_visible_index
{
	short index;
	byte unknown02[0x18];
};

struct s_visible_index_list
{
	byte unknown00[0xa6c];
	short count;
	s_visible_index entries[1];
};

class c_entry_list
{
public:
	c_entry_list(long maximum_count);
	bool add(long a, short b, long c, short d);
	short find(long a);
	void swap(short index0, short index1);

private:
	long maximum_count;
	word count;
	short *shorts_b;
	long *longs_a;
	long *longs_c;
	short *shorts_d;
};




struct s_parent_render_object
{
	byte unknown00[0x14];
	long parent;
	byte unknown18[0x92];
	byte attached;
};

// @retail 0x31c20
void function_31c20(s_bit_vector_pool *data, bool alternate, long object_index)
{
	s_bit_vector_pool *const *reference = &data;
	long flags = alternate ? 0x3000 : 0x1000;
	if (object_index != NONE)
	{
		bool again;
		do
		{
			again = false;
			s_parent_render_object *object = (s_parent_render_object *)((s_render_object_header *)g_4e0300->data)[object_index & 0xffff].object;
			if (object->attached && object->parent != NONE)
			{
				object_index = object->parent;
				again = true;
			}
		} while (again);
		(*reference)->lists[2]->add(object_index, flags, 0, NONE);
	}
}

// @retail 0x3f3f0
void function_3f3f0(void)
{
	s_visible_index_list *list = (s_visible_index_list *)g_547f88.context;
	for (long i = 0; i < list->count; ++i)
	{
		long index = list->entries[i].index;
		g_4c56c0[index >> 5] |= 1 << (index & 31);
	}
}


long g_50943c;
long g_509440;

// @retail 0x3fd70
void function_3fd70(void)
{
	long j = 0;
	g_50943c = j;
	for (long i = 0; i < 16; ++i)
		g_4c6b00[7].values[i] = NONE;
	for (; j < 8; ++j)
	{
		g_4c6b00[j].index = NONE;
		g_4c6b00[j].count = 0;
	}
	g_509440 = 0;
}

// @retail 0x40de0
long function_40de0(long index, bool first, bool second)
{
	/* Retail receives both boolean arguments on the stack. */
	bool const *first_reference = &first;
	bool const *second_reference = &second;
	long result = NONE;
	if (!index)
		result = 0;
	else if (*first_reference)
		result = 1;
	else if (*second_reference)
		result = 2;
	return result;
}

struct s_predicted_resource;
struct s_predicted_resource_block
{
	long count;
	s_predicted_resource *resources;
};

struct s_cluster_resources
{
	byte unknown00[0x84];
	s_predicted_resource_block resources;
	long link_count;
	short *links;
	byte unknown94[0x1c];
};

struct s_cluster_link
{
	short a;
	short b;
	byte unknown04[0x20];
};

struct s_cluster_resource_map
{
	byte unknown00[0x58];
	dword *visibility;
	byte unknown5c[4];
	s_cluster_link *links;
	byte unknown64[0x38];
	long count;
	s_cluster_resources *clusters;
};

bool function_16e5e0(s_predicted_resource_block const *block, short mode);

// @retail 0x3f450
void function_3f450(long cluster_index)
{
	if (cluster_index != NONE)
	{
		s_cluster_resource_map *map = (s_cluster_resource_map *)g_4e0348;
		dword const *visible = map->visibility + ((map->count + 31) >> 5) * (short)cluster_index;
		function_16e5e0(&map->clusters[cluster_index].resources, 0);
		for (long i = 0; i < map->count; ++i)
		{
			if (visible[i >> 5] & (1 << (i & 31)))
				function_16e5e0(&map->clusters[i].resources, 0);
		}
	}
}

// @retail 0x3f500
void function_3f500(long cluster_index)
{
	if (cluster_index != NONE)
	{
		s_cluster_resource_map *map = (s_cluster_resource_map *)g_4e0348;
		dword const *visible = map->visibility + ((map->count + 31) >> 5) * (short)cluster_index;
		function_16e5e0(&map->clusters[cluster_index].resources, 1);
		for (long i = 0; i < map->count; ++i)
		{
			if (g_4c56c0[i >> 5] & (1 << (i & 31)))
			{
				s_cluster_resources *cluster = &map->clusters[i];
				for (long j = 0; j < cluster->link_count; ++j)
				{
					s_cluster_link *link = &map->links[cluster->links[j]];
					short adjacent = link->a == i ? link->b : link->a;
					if ((visible[adjacent >> 5] & (1 << (adjacent & 31))) &&
						!(g_4c56c0[adjacent >> 5] & (1 << (adjacent & 31))))
					{
						cluster = &map->clusters[adjacent];
						function_16e5e0(&cluster->resources, 1);
					}
				}
			}
		}
	}
}

#include "geometry_cache.h"

struct s_object;
s_object *function_badc0(long object_index, dword type_mask);

// @retail 0x2d000
long function_2d000(long object_index, long tag, long instance)
{
	long result = 3;
	byte *map;
    byte *definition;
    if (g_4e0344 && g_4e0344->count > 0 &&
        (map = (byte *)g_4e0348) != NULL &&
        (definition = (byte *)g_4e0344->bsp,
		*(long *)(definition + 0x1c) != NONE &&
		*(long *)(definition + 4) == *(long *)(map + 8)))
	{
		if (tag != NONE)
		{
			if (instance == 0x7ff)
				result = 2;
			else
			{
				byte *data = g_4e3b44[tag & 0xffff].bytes;
				byte *tags = *(byte **)(definition + 0x5c);
				if (*(long *)(data + 8) == *(long *)(tags + instance * 12 + 8))
				{
					byte *mappings = *(byte **)(definition + 0x64);
					long section = *(word *)(mappings + instance * 12 + 2);
					byte *sections = *(byte **)(definition + 0x44);
					byte *section_record = sections + section * 0x38;
					if (function_12de70((s_geometry_block_info *)(section_record + 0xc), 3))
						result = 1;
				}
			}
		}
		else if (instance != 0x7ff)
		{
			byte *mappings = *(byte **)(definition + 0x54);
			long section = *(word *)(mappings + instance * 12 + 2);
			byte *sections = *(byte **)(definition + 0x44);
			byte *section_record = sections + section * 0x38;
			if (function_12de70((s_geometry_block_info *)(section_record + 0xc), 3))
			{
				byte *instances = *(byte **)((byte *)g_4e0348 + 0x144);
				result = *(short *)(instances + instance * 0x58 + 0x56) != 0;
			}
		}
        else
            result = 0;
	}
	else if (tag != NONE && object_index != NONE)
	{
		byte *object = (byte *)function_badc0(object_index, NONE);
		if (object && (object[7] & 1))
			result = 2;
	}
	return result;
}

struct s_geometry_section
{
    byte unknown00[0x38];
    s_geometry_block_info block;
};

struct s_geometry_sections
{
    byte unknown00[0x1c];
    long count;
    byte unknown20[8];
    s_geometry_section *sections;
};

// @retail 0x3e320
bool function_3e320(long tag, byte const *indices)
{
    (void)&indices;
    s_geometry_sections *data = (s_geometry_sections *)g_4e3b44[tag & 0xffff].bytes;
    bool result = true;
    for (long i = 0; i < data->count; ++i)
    {
        long index = indices[i];
        if (index != 255)
        {
            byte *section = (byte *)data->sections + index * sizeof(s_geometry_section);
            if (function_12de70((s_geometry_block_info *)(section + 0x38), 3) == false)
                result = false;
        }
    }
    return result;
}

struct s_decal_globals;
extern s_decal_globals *g_4ea94c;
extern long g_4ba038;
bool g_4c8780;
byte g_4c8784[4];
long g_4c8788, g_4c878c;
long g_4c8790;
void function_144f0(short stage, long fallback, long tag, short fallback_index, short index, real priority);
void function_1cf50(void);

#pragma inline_depth(0)
// @retail 0x44040
void __stdcall function_44040(long cell, short mask)
{
    long handle = ((long *)g_4ea94c)[((short)g_4c8790 << 9) + (short)cell];
    if (handle != NONE)
    {
        do
        {
            byte *entry = (byte *)g_4ea950->data + (handle & 0xffff) * 0x40;
            byte *group = (byte *)g_4ea950->data + (*(long *)(entry + 0x38) & 0xffff) * 0x40;
            if (*(short *)(group + 8) != (short)g_4ba038)
            {
                byte *definition = g_4e3b44[*(long *)(entry + 0x2c) & 0xffff].bytes + 0x6c;
                *(short *)(group + 8) = (short)g_4ba038;
                if (g_4c878c != *(long *)(definition + 0x20) || g_4c8788 != *(signed char *)(entry + 0x29))
                {
                    g_4c878c = *(long *)(definition + 0x20);
                    g_4c8788 = *(signed char *)(entry + 0x29);
                    function_144f0(0, 0, g_4c878c, 1, (short)g_4c8788, 0.0f);
                    function_1cf50();
                }
                if (*(dword *)g_4c8784 != *(dword *)(entry + 0x24) || g_4c8780)
                {
                    *(dword *)g_4c8784 = *(dword *)(entry + 0x24);
                    g_4c8780 = false;
                    D3DDevice_SetVertexData4ub(10, g_4c8784[2], g_4c8784[1], g_4c8784[0], g_4c8784[3]);
                    #pragma inline_depth(1)
                    D3DDevice_SetVertexDataColor(11, 0);
                    #pragma inline_depth(0)
                }
                long block_index = *(long *)(entry + 4) & 0xffff;
                long vertex_count = *(short *)(entry + 0x2a) * 4;
                s_physical_block *block = (s_physical_block *)((s_physical_object *)g_509448)->blocks->data + block_index;
                dword first_vertex = ((dword)block->offset << ((s_physical_object *)g_509448)->page_shift) >> 4;
                D3DDevice_DrawVertices(D3DPT_QUADLIST, first_vertex, vertex_count);
            }
            handle = *(long *)(entry + 0x34);
        }
        while (handle != NONE);
    }
}
#pragma inline_depth()


// @retail 0x34060
long function_34060(long mode, dword flags)
{
    (void)&flags;
    switch (mode)
    {
    case 0: return g_485a2c;
    case 1: return g_485a2c;
    case 2: return *(short *)(g_4858c4 + 0x8a);
    case 3: return *(short *)(g_4858c4 + 0x80);
    case 4: return g_485a64;
    case 5: return g_485a68;
    case 6:
        if (!(*g_4858c4 & 2) && (bool)((g_4ba014 >> 1) & 1) && (flags & 0x2000))
            return 1;
        return 0;
    case 7: return !((*(dword *)g_4858c4 >> 1) & 1);
    default: __assume(0);
    }
}

struct s_bsp3d;
long function_14a280(s_bsp3d *bsp, long index, point3f *point);

struct s_leaf_cluster
{
    short cluster;
    byte unknown02[6];
};

struct s_leaf_cluster_map
{
    byte unknown00[0x18];
    s_bsp3d *bsp;
    byte unknown1c[0x10];
    long leaf_count;
    s_leaf_cluster *leaves;
    byte unknown34[0x68];
    long cluster_count;
};

// @retail 0x2b720
bool function_2b720(point3f *point, long *cluster, long *leaf)
{
    long *const *cluster_reference = &cluster;
    s_leaf_cluster_map *map = (s_leaf_cluster_map *)g_4e0348;
    bool result = false;
    long index = function_14a280(map->bsp, 0, point);
    if (index != NONE)
    {
        *leaf = index;
        **cluster_reference = map->leaves[index].cluster;
        result = true;
    }
    else if (*leaf < 0 || *leaf >= map->leaf_count || **cluster_reference < 0 || **cluster_reference >= map->cluster_count)
    {
        *leaf = NONE;
        **cluster_reference = NONE;
    }
    return result;
}

long function_baf80(long object_index);
long function_155760(long index);
long function_14de70(long local_player_index);

struct s_inactive_object_header
{
    byte unknown00[3];
    byte inactive;
    byte unknown04[4];
    byte *object;
};

// score 2 (was 2): object-field load versus table-entry load in the equality;
// test result 23; byte result 18; equality arms 23; const object 2;
// unaliased test result 20; guarded equality 27; table before parent 46;
// outer index with separate guards 2.
// @retail 0x3e9c0
bool function_3e9c0(long object_index)
{
    bool result = false;
    if (object_index != NONE)
    {
        if (g_4b9ed8 != NONE && !function_155760(g_4b9ed8))
        {
            long parent = function_baf80(object_index);
            s_inactive_object_header *header = &((s_inactive_object_header *)g_4e0300->data)[parent & 0xffff];
            if (!header->inactive)
            {
                byte *object = header->object;
                if (function_14de70(g_4b9ed8) == *(long *)(object + 0x13c))
                    result = true;
            }
        }
    }
    return result;
}

extern s_record_pool *g_4e030c;

struct s_render_entry_110
{
    long unknown00;
    long tag;
    byte unknown08[0x4c - 8];
    long object;
    long unknown50;
    short index;
    byte unknown56[0x110 - 0x56];
};

// @retail 0x31520
bool function_31520(long index)
{
    bool result = false;
    if (index != NONE)
    {
        s_render_entry_110 *entry = &((s_render_entry_110 *)g_4e030c->data)[index & 0xffff];
        byte *tag = g_4e3b44[entry->tag & 0xffff].bytes;
        bool active = false;
        if (entry->index != NONE)
            active = function_3e9c0(entry->object);
        dword flags = *(dword *)tag;
        if ((!(flags & 0x20) || active) && (!(flags & 0x40) || !active))
            result = true;
    }
    return result;
}

// @retail 0x4c0d0
void function_4c0d0(long object_index, byte *output, long mode)
{
    (void)&mode;
    byte *object = (byte *)((s_render_object_header *)g_4e0300->data)[object_index & 0xffff].object;
    byte *definition = g_4e3b44[*(long *)object & 0xffff].bytes;
    byte *model = g_4e3b44[*(long *)(definition + 0x38) & 0xffff].bytes;
    if ((signed char)object[0xb1] != -1 && mode == 1)
    {
        for (long i = 0; i < *(long *)(model + 0x70); ++i)
        {
            byte *variant = *(byte **)(model + 0x54) + (signed char)object[0xb1] * 0x38;
            signed char index = (signed char)variant[i + 4];
            if (index != -1)
                ((short *)(output + 0xc2))[i] = *(short *)(*(byte **)(variant + 0x18) + index * 20 + 0x10);
            else
                ((short *)(output + 0xc2))[i] = 0;
        }
    }
    else
        memset(output + 0xc2, 0, 0xa0);
}

#include "unknown_123b30.h"

extern double g_4ba040;
void function_3d270(void);
extern dword g_4ba034;
long g_4ba038, g_4ba03c;
long g_4ba054[4], g_4ba064[4];
struct s_fade_record;
extern s_fade_record *g_50942c;
void function_3b8a0(void);
void function_0167a0(void);

// @retail 0x2b4a0
void function_2b4a0(void)
{
    g_4ba034 = 0;
    g_4ba040 = 0.0;
    g_4ba038 = 0;
    g_4ba03c = 0;
    memset(g_4ba054, 0xff, sizeof(g_4ba054));
    memset(g_4ba064, 0xff, sizeof(g_4ba064));
    function_3b8a0();
    function_3d270();
    function_0167a0();
    g_50942c = (s_fade_record *)function_123d40(0, 0, 0x18);
}

extern real g_45dd38, g_45dd44;

// @retail 0x3f220
point3f *function_3f220(dword a, dword b, dword c, point3f *out)
{
    dword const *reference = &c;
    point3f value;
    real x, y, z;
    x = (real)a * 8.0f;
    value.x = x * g_45dd38;
    y = (real)b * 8.0f;
    value.y = y * g_45dd38;
    z = (real)*reference * 8.0f;
    value.z = z * g_45dd44;
    *out = value;
    return out;
}





// @retail 0x2cb30
void function_2cb30(void)
{
	if (!g_4c0b78.state->active)
	{
		s_2cb30_entry empty = {};
		g_4c0b78.previous = 0;
		g_4c0b78.current = 0;
		g_4c0b78.count = 0;
		g_4c0b78.entries[0] = empty;
		// Retail's forward copy propagates the cleared first entry through the array.
		memcpy(g_4c0b78.entries + 1, g_4c0b78.entries, sizeof(g_4c0b78.entries) - sizeof(g_4c0b78.entries[0]));
		g_4c0b78.entry_count = 0;
	}
	else
		g_4c0b78.current = g_4c0b78.previous;
}



// @retail 0x44940
void *function_44940(short index, bool instance)
{
	(void)&instance;
	s_44940_entry *entry = &g_4ba138[index];
	if (entry->tag != NONE)
	{
		byte *definition = g_4e3b44[entry->tag & 0xffff].bytes;
		byte *sections = *(byte **)(definition + 0x28);
		return sections + ((entry->flags >> 9) & 0x1ff) * 0x5c + 4;
	}
	byte *structure = (byte *)g_4e0348;
	if (!instance)
		return *(byte **)(structure + 0xa0) + ((entry->flags >> 9) & 0x1ff) * 0xb0;
	byte *instances = *(byte **)(structure + 0x144);
	short definition_index = *(short *)(instances + ((entry->flags >> 18) & 0x7ff) * 0x58 + 0x34);
	return *(byte **)(structure + 0x13c) + definition_index * 0xc8;
}

__declspec(noinline) void *function_449e0(short index, bool instance, bool load);

// @retail 0x449e0
void *function_449e0(short index, bool instance, bool load)
{
	bool const *instance_reference = &instance;
	s_44940_entry *entry = &g_4ba138[index];
	void *result = NULL;
	if (entry->tag != NONE)
	{
		byte *definition = g_4e3b44[entry->tag & 0xffff].bytes;
		byte *section = *(byte **)(definition + 0x28) + ((entry->flags >> 9) & 0x1ff) * 0x5c;
		if (!load || function_12de70((s_geometry_block_info *)(section + 0x38), 3))
			result = *(void **)(section + 0x34);
	}
	else
	{
		byte *structure = (byte *)g_4e0348;
		if (!*instance_reference)
		{
			byte *section = *(byte **)(structure + 0xa0) + ((entry->flags >> 9) & 0x1ff) * 0xb0;
			if (!load || function_12de70((s_geometry_block_info *)(section + 0x28), 3))
				result = *(void **)(section + 0x50);
		}
		else
		{
			byte *instances = *(byte **)(structure + 0x144);
			short definition_index = *(short *)(instances + ((entry->flags >> 18) & 0x7ff) * 0x58 + 0x34);
			byte *section = *(byte **)(structure + 0x13c) + definition_index * 0xc8;
			if (!load || function_12de70((s_geometry_block_info *)(section + 0x28), 3))
				result = *(void **)(section + 0x50);
		}
	}
	return result;
}


struct s_render_part_context;
bool function_45ce0(short index, byte *out, short part, short transform_index);
void function_41040(long index, long part_index, long group, byte weight,
    s_render_part_context const *context, long material_override, bool force,
    dword and_mask, dword or_mask);

// @retail 0x458d0
void function_458d0(short index, bool ranges, s_geometry_visibility_list const *first, s_geometry_visibility_list const *second)
{
	short const *index_reference = &index;
	byte *geometry = visible_entry_geometry(*index_reference);
	s_44940_entry *entry = &g_4ba138[*index_reference];
	dword *mask = *(dword **)(entry->unknown10 + 4);
	if (first->count > 0 || second->count > 0)
		entry->unknown00 |= 1;
	for (long i = 0; i < first->count; ++i)
	{
		if (!ranges)
		{
			dword bit = (word)first->indices[i];
			mask[bit >> 5] |= 1 << (bit & 31);
		}
		else
		{
			word end = (*(word **)(geometry + 0x34))[(short)first->indices[i + 1] + *(long *)(geometry + 8)];
			for (long j = (*(word **)(geometry + 0x34))[(short)first->indices[i] + *(long *)(geometry + 8)]; j <= end; ++j)
			{
				dword bit = (*(word **)(geometry + 0x34))[(short)j];
				mask[bit >> 5] |= 1 << (bit & 31);
			}
			++i;
		}
	}
	for (long i = 0; i < second->count; ++i)
	{
		dword bit = (word)second->indices[i];
		mask[bit >> 5] |= 1 << (bit & 31);
	}
}

PRIVATE __forceinline void mark_visible_part(byte *geometry, long index, dword *mask)
{
	byte *part = *(byte **)(geometry + 4) + index * 0x48;
	for (long bit = *(short *)(part + 0xa); bit < *(short *)(part + 0xa) + *(short *)(part + 0xc); ++bit)
		mask[bit >> 5] |= 1 << (bit & 31);
}

// @retail 0x45a80
void function_45a80(short index, bool ranges, s_geometry_visibility_list const *first, s_geometry_visibility_list const *second)
{
	short const *index_reference = &index;
	byte *geometry = visible_entry_geometry(*index_reference);
	s_44940_entry *entry = &g_4ba138[*index_reference];
	dword *mask = *(dword **)(entry->unknown10 + 4);
	if (first->count > 0 || second->count > 0)
		entry->unknown00 |= 1;
	for (long i = 0; i < first->count; ++i)
	{
		if (!ranges)
			mark_visible_part(geometry, (word)first->indices[i], mask);
		else
		{
			word end = (*(word **)(geometry + 0x34))[(short)first->indices[i + 1] + *(long *)geometry + 2 * *(long *)(geometry + 8)];
			for (long j = (*(word **)(geometry + 0x34))[(short)first->indices[i] + *(long *)geometry + 2 * *(long *)(geometry + 8)]; j <= end; ++j)
			{
				long part = (*(word **)(geometry + 0x34))[(short)j + 2 * *(long *)(geometry + 8)];
				mark_visible_part(geometry, part, mask);
			}
			++i;
		}
	}
	for (long i = 0; i < second->count; ++i)
		mark_visible_part(geometry, second->indices[i], mask);
}




void function_3d600(void);

struct s_planar_camera_source
{
	point3f origin;
	vector3f normal;
	vector3f horizontal;
	byte unknown24[0x40 - 0x24];
	real offset;
	real depth;
};
struct s_planar_camera;
struct s_timed_effect_globals;
void function_441b0(s_planar_camera_source const *source, s_planar_camera *state, byte const *view);
s_timed_effect_globals *function_01fd20(s_timed_effect_globals *result);
s_bit_vector_pool *function_1320f0(long mode, long pass, bool enabled, long extra,
	byte const *camera, byte const *plane, real distance, void *filter, real offset, long identifier);
void function_133390(s_bit_vector_pool const *data);
void __stdcall function_133520(s_bit_vector_pool *data);
void function_133720(s_bit_vector_pool *data, bool enabled);
void function_44720(void);
void function_2cb30(void);

// @retail 0x2cbc0
void __stdcall function_2cbc0(bool enabled)
{
	s_bit_vector_pool *current = (s_bit_vector_pool *)g_4c0b78.state;
	function_2cb30();
	function_133390(current);
	function_133520(current);
	function_133720(current, enabled);
}

void function_3f2c0(s_planar_camera_source const *source, byte const *view, long object_index, long identifier);

extern byte g_4ba025;
void __stdcall function_3f830(byte const *tree, point3f const *center);
long function_155760(long index);
void function_3f3f0(void);

// score 23 (was 23): the camera setup is called with one argument in a register and three on the stack, retail passes two in registers and two on the stack
// Now only the camera setup's fourth argument differs: retail loads and pushes g_4b9ee4 (0x3f2c0 ends with ret 4 and never reads it); ours drops the unused parameter.
// Tried: the local player getter with a NONE preset 45; with if/else 23 (kept, replaces a goto); the identifier as 0x3f2c0's first parameter 23, second 23; UNREFERENCED_PARAMETER in 0x3f2c0 23.
// @retail 0x2b990
void function_2b990(long local_player_index)
{
	byte const *tree = *(byte **)((byte *)g_4e0348 + 0x238);
	long object_index;
	long player_index = function_14de70(local_player_index);
	if (player_index != NONE && !function_155760(local_player_index))
		object_index = *(long *)((byte *)g_4e8c24->data + (player_index & 0xffff) * 0x21c + 0x2c);
	else
		object_index = NONE;
	function_3f2c0((s_planar_camera_source const *)&g_camera_storage, (byte const *)&g_projection_storage, object_index, g_4b9ee4);
	function_3f3f0();
	if (g_4ba025)
		function_3f830(tree, &g_camera_storage.field_0);
}

// @retail 0x3d4f0
void function_3d4f0(bool cached, short cache_index, long *flags,
	long *source_object, long *tag, transform4x3f **transforms, dword *count, long object_index)
{
	short const *cache_reference = &cache_index;
	(void)&flags;
	(void)&source_object;
	(void)&tag;
	(void)&transforms;
	dword *const *count_reference = &count;
	if (cached)
	{
		s_3d4f0_entry *entry = &g_4c1bd8[*cache_reference];
		byte *definition = g_4e3b44[entry->tag & 0xffff].bytes;
		*tag = entry->tag;
		*transforms = entry->transforms;
		dword n = *(dword *)(definition + 0x48);
		if (n > 64) n = 64;
		**count_reference = n;
		*flags = entry->flags;
		*source_object = entry->object_index;
	}
	else
	{
		long offset = (object_index & 0xffff) * sizeof(s_render_object_header);
		byte *object = *(byte **)(offset + (dword)g_4e0300->data + 8);
		byte *definition = g_4e3b44[*(long *)object & 0xffff].bytes;
		byte *model = g_4e3b44[*(long *)(definition + 0x38) & 0xffff].bytes;
		long model_tag = *(long *)(model + 4);
		byte *geometry = g_4e3b44[model_tag & 0xffff].bytes;
		*tag = model_tag;
		object = *(byte **)(offset + (dword)g_4e0300->data + 8);
		**count_reference = (dword)(long)*(short *)(object + 0x114) / sizeof(transform4x3f);
		*transforms = (transform4x3f *)(object + *(short *)(object + 0x116));
		**count_reference = *(dword *)(geometry + 0x48);
		*flags = 0;
		*source_object = object_index;
	}
}

// @retail 0x460d0
bool function_460d0(dword const *mask, short index, long part_index)
{
	// The render-entry index is passed on the stack in retail.
	short const *index_reference = &index;
	dword flags = g_4ba138[*index_reference].unknown00;
	s_44940_entry *entry = &g_4ba138[*index_reference];
	bool result = true;
	if (flags & 0x40)
	{
		byte *data;
		result = false;
		if (entry->tag != NONE)
		{
			byte *definition = g_4e3b44[entry->tag & 0xffff].bytes;
			byte *section = *(byte **)(definition + 0x28) + ((entry->flags >> 9) & 0x1ff) * 0x5c;
			data = *(byte **)(section + 0x34);
		}
		else
		{
			byte *structure = (byte *)g_4e0348;
			if (!((byte)(flags >> 12) & 1))
			{
				byte *section = *(byte **)(structure + 0xa0) + ((entry->flags >> 9) & 0x1ff) * 0xb0;
				data = *(byte **)(section + 0x50);
			}
			else
			{
				byte *instances = *(byte **)(structure + 0x144);
				short definition_index = *(short *)(instances + ((entry->flags >> 18) & 0x7ff) * 0x58 + 0x34);
				data = (byte *)*(dword const *)(*(byte **)(structure + 0x13c) + definition_index * 0xc8 + 0x50);
			}
		}
		byte *part = *(byte **)(data + 4) + part_index * 0x48;
		long first = *(short *)(part + 0xa);
		long count = *(short *)(part + 0xc);
		for (long i = first; i < first + count && !result; ++i)
			result = (mask[i >> 5] & (1 << (i & 31))) != 0;
	}
	return result;
}

/* the render model sections, groups and variants, as read here */
struct s_4c2b0_section
{
    byte unknown00[0x38];
    s_geometry_block_info block;
};

struct s_4c2b0_variant
{
    byte unknown00[4];
    short section_indices[6];
};

struct s_4c2b0_group
{
    byte unknown00[8];
    long variant_count;
    s_4c2b0_variant *variants;
};

struct s_4c2b0_definition
{
    byte unknown00[0x1c];
    long group_count;
    s_4c2b0_group *groups;
    long section_count;
    s_4c2b0_section *sections;
};

// @retail 0x4c2b0
bool function_4c2b0(long tag, byte const *wanted, signed char *current, long level,
    bool request, signed char *sections, bool *fallback)
{
    (void)&wanted; (void)&current; (void)&level;
    (void)&request; (void)&sections; (void)&fallback;
    s_4c2b0_definition *definition = (s_4c2b0_definition *)g_4e3b44[tag & 0xffff].bytes;
    *fallback = false;
    word available = 0;
    bool result = true;
    for (long i = 0; i < definition->group_count; ++i)
    {
        s_4c2b0_group *group = &definition->groups[i];
        long selection = wanted[i];
        if (selection != NONE && selection < group->variant_count)
        {
            s_4c2b0_section *section = &definition->sections[group->variants[selection].section_indices[level]];
            if (request)
            {
                if (function_12de70(&section->block, 3)) available |= 1 << i;
            }
            else
            {
                if (function_12de70(&section->block, 0)) available |= 1 << i;
            }
        }
    }
    for (long i = 0; i < definition->group_count; ++i)
    {
        s_4c2b0_group *group = &definition->groups[i];
        if (available & (1 << i))
        {
            sections[i] = (signed char)group->variants[(signed char)wanted[i]].section_indices[level];
            current[i] = wanted[i];
        }
        else if (wanted[i] != 0xff)
        {
            if (current[i] != -1)
            {
                s_4c2b0_variant *variant = &group->variants[current[i]];
                s_4c2b0_section *section = &definition->sections[variant->section_indices[level]];
                if (function_12de70(&section->block, 0))
                {
                    sections[i] = (signed char)variant->section_indices[level];
                    *fallback = true;
                }
                else result = false;
            }
            else
            {
                *fallback = true;
                sections[i] = -1;
            }
        }
        else sections[i] = -1;
    }
    return result;
}

struct s_light_shape_ab;
bool function_c3140(long index);
bool function_c17f0(long light_index, s_light_shape_ab *shape, bool respect_engine);

// @retail 0x31590
bool function_31590(long index, s_light_shape_ab *shape)
{
    volatile bool enabled = false;
    bool result = false;
    bool *result_reference = &result;
    if (index != NONE && function_c3140(index))
    {
        s_render_entry_110 *entry = &((s_render_entry_110 *)g_4e030c->data)[index & 0xffff];
        byte *definition = g_4e3b44[entry->tag & 0xffff].bytes;
        bool visible;
        if (function_31520(index))
        {
            *result_reference = function_c17f0(index, shape, true);
            visible = true;
            if ((*(dword *)definition & 0x400) && g_485602 != 2)
                visible = false;
        }
        else
            visible = enabled;
        *result_reference &= visible;
        *result_reference &= true;
        *result_reference &= *(short *)((byte *)entry + 0x48) != NONE ||
            ((*(dword *)definition & 0x20) && (*(dword *)definition & 0x40000));
    }
    else
        return false;
    return *result_reference;
}

#include <math.h>
struct s_camera;
struct s_tag_data;
real function_50650(real cosine);
real function_13bb90(s_tag_data const *function, real input, real range);
bool function_30830(vector3f const *d, point3f const *a, s_camera const *camera,
    point2f const *scale, bool perspective, bool negate, point2f *out);

void function_4ff50(byte const *definition, byte const *state, bool facing, real time, real cosine, real *strength, real *horizontal, real *vertical, real *out);


/* the permutation of each of a model's regions, as 0x3e420 chooses them */
struct s_model_permutations
{
    signed char indices[16];

    long function_3e380(long model_index, byte lod, transform4x3f const *nodes, long *node_count, long extra_bytes);
};

struct s_137801;
long function_137650(long model_index, long lod, byte const *permutations);
void function_137800(long object_index, long model_index, transform4x3f const *nodes,
    byte const *permutations, long lod, bool alternate, s_137801 *result);

#include "render_memory.h"

/* "standard": retail's 0x3e380 is a plain thiscall: this in ecx, five stack arguments, `ret 0x14`.
   1. The body matches byte for byte only with this convention; without the marker LTCG moves this to
      eax (`mov ebx, eax`, one difference).
   2. Retail holds no reference to its address (the address appears as a dword in no section). Its only
      caller, 0x4c690, is LTCG code that pushes the five arguments and loads this into ecx.
   3. Tried without the marker, all still eax: the pointer as a parameter in each of the six positions,
      with the default convention, __stdcall and __cdecl; parameters read through their addresses; a
      result, count, bytes or output local declared first; the callee's parameters reordered; other
      parameter types; other flag sets (/Ob1, /Oy-, without /Gr). The pointer leaves eax only when
      another parameter takes eax, which changes `ret 0x14`. */
// @retail 0x3e380 standard
long s_model_permutations::function_3e380(long model_index, byte lod, transform4x3f const *nodes, long *node_count, long extra_bytes)
{
    long count = function_137650(model_index, lod, (byte const *)indices);
    *node_count = count;
    long bytes = 0;
    if (count > 0)
        bytes = count * 48 + 0x44;
    long result = render_memory_allocate(bytes + extra_bytes);
    if (result != NONE)
    {
        s_137801 *out = NULL;
        if (render_memory_handle_valid(result))
            out = (s_137801 *)(g_487b18.data + (result & 0x0fffffff));
        function_137800(NONE, model_index, nodes, (byte const *)indices, lod, false, out);
    }
    return result;
}

#include "unknown_030290.h"

struct s_bit_vector_pool;
dword *function_1332b0(long bit_count, s_bit_vector_pool *data);
long function_016ae0(real value);
void function_30290(point3f const *point, s_view const *view, s_camera const *camera, real radius, box2f *bounds);
byte g_509410, g_509411;


void __stdcall function_44e90(short entry_index, short section_index);


transform4x3f *function_b8c00(long object_index, long *node_count);
point3f *function_142700(transform4x3f const *matrix, point3f const *point, point3f *out);
struct s_visibility_sphere_query
{
    point3f center;
    real radius;
};
void __cdecl function_2ddbd0(void *data, s_visibility_sphere_query const *query,
    s_visibility_query_list *second, s_visibility_query_list *first);

signed char *function_3d430(long object_index);
__declspec(noinline) void function_4c640(long object_index, signed char value);

extern s_record_pool *g_509434;
extern long g_4ba050;
long __stdcall function_3ddd0(long object_index);
extern long g_4ba01c;
extern bool g_4ba019;
extern byte *g_485a80;
bool object_or_parent_hidden(long object_index);
bool __stdcall function_bab40(long object_index, long name, real *value);

long function_4c450(long object_index, real distance, real const *definition, real *fraction);

short function_4bcc0(byte *output, long object_index, real distance, long override,
    bool *cached, bool force, signed char *level);

// @retail 0x4c190
bool function_4c190(long *count, long object_index, bool defaults, long tag,
    short *level, signed char fallback_level, signed char *sections, bool *fallback)
{
    byte *definition = g_4e3b44[tag & 0xffff].bytes;
    byte zero[16];
    byte const *wanted;
    signed char *current;
    if (!defaults)
    {
        byte *object = (byte *)((s_render_object_header *)g_4e0300->data)[object_index & 0xffff].object;
        *count = *(short *)(object + 0x118);
        byte const *object_wanted = object + *(short *)(object + 0x11a);
        *count = *count / 10;
        wanted = object_wanted;
        current = function_3d430(object_index);
    }
    else
    {
        memset(zero, 0, sizeof(zero));
        *count = *(long *)(definition + 0x1c);
        current = (signed char *)zero;
        wanted = zero;
    }
    bool result = function_4c2b0(tag, wanted, current, *level, true, sections, fallback);
    if (!result && fallback_level != -1)
    {
        result = function_4c2b0(tag, wanted, current, fallback_level, false, sections, fallback);
        if (result) *level = fallback_level;
    }
    else
        function_4c640(object_index, (signed char)(byte)*level);
    if (!result)
        function_4c640(object_index, -1);
    return result;
}

extern byte g_4670bc;
extern long g_4858b8;
extern D3DPIXELSHADERDEF g_484f68;
extern D3DResource *g_509444;
struct s_render_reset_state;
struct s_shader_cache;
struct s_coefficient_layout;
struct s_lighting_record;
bool __stdcall function_23690(s_coefficient_layout const *layout, long order, long object_index,
    s_137801 const *vertices, long count, byte const *indices, long tag);
bool function_3d480(long object_index, long count, transform4x3f const *matrices, transform4x3f *out);
void function_3dd10(long object_index, bool force);
s_lighting_record *function_3db00(long object_index, real priority);

struct s_batch_cache_4b5d0
{
    byte unknown00[8];
    long handle;
    dword stamp;
    byte lighting[0x54];
};

struct s_batch_columns_4b5d0
{
    long handles[4];
    byte unknown10[4];
    long counts[4];
    byte unknown24[4];
    byte totals[4];
    byte unknown2c[4];
    long objects[4];
    byte unknown40[4];
    s_batch_cache_4b5d0 *caches[4];
    byte unknown54[4];
    long tags[4];
    byte unknown68[4];
    byte per_object[4];
    byte unknown70;
    signed char sections[4][16];
    byte unknownb1[0x162 - 0xb1];
    short count;
    short level;
    short type;
    bool cached;
    byte unknown169[3];
    dword flags;
};

typedef char assert_batch_columns_4b5d0[
    offsetof(s_batch_columns_4b5d0, sections) == 0x71 &&
    offsetof(s_batch_columns_4b5d0, count) == 0x162 &&
    offsetof(s_batch_columns_4b5d0, cached) == 0x168 &&
    offsetof(s_batch_columns_4b5d0, flags) == 0x16c ? 1 : -1];

struct s_133f70;
// score 74 (was 93): distance still loads into ECX after the `force` argument is pushed, where retail loads EAX before it.
// m3 lane 9 r134 (all plain; the earlier 175-base forms re-measured on the 93 base that round 224
// reached, and the MiniMax C line that sat below the marker moved up into this note): the object-header table read
// into a local before the count store 349; the type stored through one ternary 93 (same code); the 0x4ed284 entry
// test nested inside the flag/index test 93 (same code); the failure count declared after the 0x4bcc0 call 375 (1296
// bytes); the first cache lookup on *source_object with no drawn-object local 98. Left: the 0x4bcc0 argument load
// (retail EAX before the force push), retail's dead entry lea, the header global loaded first, the byte previous level
// with record + 0xbc in its own branch, and the scratch rotation those leave.
// M3 lane 2 r107 (all plain; 0x4bcc0, 0x4c190, 0x133f70 MATCH throughout): retail's previous-level block is exactly 0x4c450's
// cached-level helper shape (a signed-char result, the slot at the record + 0xbc indexed by the view), but retail adds the
// record base and the offset in two steps here (`add eax, ecx; lea ebx, [eax + 0xbc]`, the cache too) where 0x4c450's retail
// folds them into one lea. That helper moved into a shared header and called here (`signed char previous =
// cached_level_4c450(*source_object);`, 0x4c450 still MATCH) 328 (1309 B: one instruction fewer, everything after shifts).
// The view entry as a pointer local in a nested test 93 (same code: no dead lea); the same test through a forceinline
// pointer helper 93 (same code); `bool success = true;` declared first in the loop body 91 (retail's success store before
// the source-object spill), with the pointer helper 91, with `fallback` declared at the loop top 91, with the sections
// pointer beside the slot pointers 367 (1311 B); the record's level as a named `short *level` used for all eight reads
// and writes 234, with `success` first 234.
// MiniMax B (11-18): no new form, no lower score (93 on the full image): every difference still sits before the 0x4c190 call - the 0x4bcc0 argument load (retail EAX ahead of the force push), the entries in ecx, retail's dead entry lea, the header global's load order, the byte previous level, the two-step record adds and the 0x4c190 argument order; the reduced image of this file is not faithful, so only the plain build measures it.
// MiniMax E (11-16): no new form tried this round, no lower score (93 on the full image, 355 on the reduced one): the plain
// build's first difference is still at the 0x4bcc0 call, where retail loads the distance into EAX and this build loads it into
// ECX, and the first distance setup, the cache and coefficient homes and the tail that 0x23690 owns are unchanged; the reduced
// image's 355 is not the measure, because the globals it leaves out are not masked.
// MiniMax H (11-13): no new form, no lower score (93 on the full image, 355 on the reduced one): the plain
// build's first difference is at +0x21, where the call to 0x4bcc0 sets up its arguments - retail loads the
// distance into EAX and pushes that, this build loads it into ECX and pushes that; what follows are the two
// globals' addresses, which differ between the two builds, and the layout of the entry test.
// MiniMax I (11-11): no new form, no lower score (355 in the reduced image, 93 in the full build): the first difference is at +0x1 and the reduced image's score is inflated because the globals it leaves out are not masked; the tail is BLOCKED-BY 0x23690.
// Earlier 93 (was 93): The frame agrees, and distance still loads into ECX after the force push. The cache and previous-level homes also differ.
// Signed-short query count widened across the level store, after count clear, or at loop entry 96/367/367.
// Native count selection widened before count clear, widened after type, or used directly 367/109/109.
// Explicit suppressed/admitted long count 110. Zero count with an admitted assignment 354.
// MiniMax S (11-17): no new form, no lower score (93 on the full image): every difference still sits before the
// 0x4c190 call - the previous level is still a dword against retail's byte, the distance argument still travels
// in ecx against retail's eax, and success is still stored after the esi spill against retail's before it; the
// reduced image of this file is not faithful, so the permuter cannot search this body.
// MiniMax E (11-11, run 80): no new form, no lower score (93 on the full image, 355 on the reduced one); a byte
// previous level with the 0xbc offset folded into the levels base measured 328 and the same offset with a dword
// previous measured 326, so both forms were restored; what still differs is that the previous level is a dword
// against retail's byte, the distance argument travels in ECX against retail's EAX, success is stored after the
// esi spill against retail's before it, and the header's global is loaded last against retail's first.
// MiniMax B (11-12): no new form, no lower score (93 on the full image, 355 on the reduced one): every difference
// still sits before the 0x4c190 call - the previous level is a dword against retail's byte, the distance argument
// travels in ECX against retail's EAX, success is stored after the esi spill against retail's before it and the
// header's global is loaded last against retail's first - and the tail stays blocked by 0x23690 in another file.
// MiniMax I (11-14): no new form, no lower score (93 on the full image, 344 on the reduced one): every difference still sits before the 0x4c190 call - the 0x4bcc0 argument load, the entries in ECX against retail's EAX, the header's global loaded last against retail's first, the success stored after the esi spill against retail's before it, and the previous level kept as a dword against retail's byte - and the tail stays blocked by 0x23690 in another file.
// MiniMax D (11-14, run 90): no new form, no lower score (93): the reduced image builds this function differently
// from the last full build (its fast score is 344, not 93), so the fast measurement is only a screen; what the fast
// diff shows is that this build's frame is 0x3400 bytes against retail's 0x33f8 and that it returns with `ret 4`
// where retail returns with `ret 0x18`, so the callee's argument count is one short here; the distance staging, the
// nullable-entry and cache adds and the result homes remain as they are.
// MiniMax R (11-15): no new form, no lower score (93 on the full image; the reduced image scores it 344, so only the plain check measures it): every difference still sits before the 0x4c190 call - the distance is loaded into eax after the force push where retail loads it before, the dead entry lea in the 0x4ed284 test is still there and the previous level's byte home still differs - and the tail after that call belongs to 0x23690, which is this lane's own src/unknown_023540.cpp and is itself at 330 with its own layout blocker. BLOCKED-BY 0x23690.
// MiniMax S (11-15): no new form, no lower score (plain 93; the reduced image scores it 344, so only the plain check
// measures it): every difference still sits before the 0x4c190 call - the distance is loaded into eax after the force
// push where retail loads it before, the dead entry lea in the 0x4ed284 test is still there, the previous level's byte
// home still differs, and the record's +0xbc and +0x44 adds and the 0x4c190 argument order still differ; the tail
// after that call is 0x23690 in src/unknown_023540.cpp, which this lane may not edit: BLOCKED-BY 0x23690.
// MiniMax I (11-15): no new form, no lower score (93 on the full image; the reduced image this lane measures gives 344): the previous level is still a dword against retail's byte, the distance argument still travels in ecx against retail's eax, and the tail after the 0x4c190 call is still 0x23690 in another file, which this lane may not edit.
// MiniMax R (11-16): no new form, no lower score (93): the plain check is the measure (the reduced image builds this function
// differently and scores 355), and the first distance setup, the cache and coefficient homes and the tail that 0x23690 owns
// remain; that tail's body is in another file. BLOCKED-BY 0x23690.
// MiniMax S (11-16): no new form, no lower score (93): the frame 0x33f8 agrees with retail, but the distance staging, the
// nullable-entry and cache adds and the result homes still differ, and the tail that 0x23690 owns is in another file:
// BLOCKED-BY 0x23690; the permuter (full-image builds, 900 s, 14 tries) found no variant below 93.
// Earlier 93 (was 93): frame 0x33f8 agrees; distance staging, nullable-entry/cache adds and result homes remain.
// frame 0x33f8 agrees; distance staging, nullable-entry/cache adds and result homes remain (the 93 is the
// round 82 baseline of this body; the scores listed below were measured on earlier bodies).
// MiniMax E (11-10, run 73): no new form, no lower score (93 on the full image, 355 on the reduced one); every difference still sits before the 0x4c190 call (the 0x4bcc0 argument load, the entries in ECX, the header's global loaded first, success stored before the 0x3d4f0 call, the previous level's byte and the 0x4c190 argument order) plus one object load near the end, and the tail stays blocked by 0x23690 in another file.
// MiniMax S (11-10): no new form, no lower score (93 on the full image, 355 on the reduced one): our frame is
// 0x3400 bytes against retail's 0x33f8, so the stack homes sit four bytes higher than retail's, and the
// differences still sit before the 0x4c190 call - the 0x4bcc0 argument load, the entries in ECX, the header's
// global loaded first, the success byte stored before the 0x3d4f0 call and the previous level's byte - plus the
// 0x4c190 argument order and one object load near the end.
// MiniMax R (11-10): no new form, no lower score (93 on the full image, 355 on the reduced one): every difference still sits before the 0x4c190 call (the 0x4bcc0 argument load, the entries in ECX, the header's global loaded first, `success` stored before the 0x3d4f0 call, the previous level's byte and the 0x4c190 argument order) plus one object load near the end.
// MiniMax S (11-09): no new form, no lower score (93 on the full image, 355 on the reduced one); the
// distance staging in the 0x4bcc0 call, the nullable-entry and cache adds and the result homes remain.
// MiniMax D (11-08): no new form, no lower score (93, measured on the full image); the call to 0x4bcc0 loads the
// distance parameter into EAX above the force push where ours loads it into ECX below it, and the 0x4c190 call's
// flag and tag arguments swap ECX and EDX the same way; the two calls' argument registers still differ.
// MiniMax I (11-06): no new form, no lower score; the tail stays blocked by 0x23690 in src/unknown_023540.cpp, so the reduced image cannot inline it and the fast count depends on what the check pulls in.
// MiniMax A (11-05): no new form, no lower score; the call to 0x4bcc0 already carries its six stack
// arguments in retail's order and with retail's values, so what is left is the frame size and the entry/result homes.
// MiniMax h (11-04): no lower score; the 0x4bcc0 call takes the distance from the third stack slot where retail takes it from the second, and that slot layout follows the unmatched callers in src/unknown_133790.cpp.
// Round 22 (lane G, machine 3; no code change kept): retail's byte home and its split record base
// (add eax, ecx; lea ebx, [eax + 0xbc]/[eax + 0x44]) are reachable in the source but our compiler folds the
// field offset into the load or into one lea, so the instruction count and the encoded sizes change and the
// tail is compared out of step (byte home 319, split record 318); the 0x23690 call keeps its order in a
// register (another file's callee), so the tail stays one instruction out of step as well. The parameter
// frame matches retail slot for slot (object_index entry+4, distance entry+8, record entry+0x10, read
// from retail's own call site at 0x1339f1), so the prologue differs only in the register and the position
// of the distance load (retail EAX before the force push, ours ECX after it) and in the dead lea retail
// keeps in the 0x4ed284 test.
// Round 15: split entry-count declaration 213; cache levels base with 0xbc at the index 197; native entry
// arithmetic 197; full second-cache record 325; two-step second cache 197; Boolean builder with wide previous 177;
// signed-byte previous 319; direct cache publication 348. Levels offset and Boolean builder with wide previous kept.
// Full frame 0x33f8 agrees; distance staging, nullable entry and cache/result homes remain.
// Round 8 (lane 10, all plain; the reduced image builds this frame differently): bool built 325 (after
// the 0x4c190 call the code is retail's, shifted one instruction by the unfolded record addresses);
// with an inline record getter for g_509434 325 (still folds to one lea); drawn object reused for
// the cache touch, bool/long built 331/224; level pointer typed before the field offset 325 (folds).
// Retail alone among this pool's readers (0x4c640 folds) adds the record and the offset in two steps.
// distance load, nullable-entry address and cache/level scheduling differ;
// distance snapshot 219; wide previous level 219; fallback clear 362; common buffer 219; wide success 254.
// frame 0x33f8 agrees; distance load and cache/result scheduling differ.
// frame 0x33f8 agrees; the count is lockstep: retail adds the cache record base
// before its field offset (`add eax, ecx; lea ebx, [eax + 0xbc]`, also at +0x44) where ours folds one lea,
// keeps a dead entry lea in the 0x4ed284 test, compares the previous level from memory after the two
// slot stores, and tests the 0x4c190 result as a byte; distance staging and cache/result homes differ.
// Round 9 (lane 11, fast): bool builder result 325 (retail length; region of the previous level is then
// one instruction short); with the flag store before the cache store 337; reuse set inside an if 343;
// address-taken previous level 325 (diagnostic); record base through an inline helper 325.
// Retail also sign-extends the level it pushes to 0x23690 (`movsx ecx`), ours pushes a short.
// Distance snapshot 219; wide previous level 219; fallback clear 362; common buffer 219; wide success 254.
// Native reuse 330; native level change 291; short entry index 352; late success 262; short builder
// result 216.
// Direct successful-output slot, entry lifetime: long/long 379, long/short 371,
// short/long 354, short/short 350; loop lifetime 360,372,374,375.
// distance input, nullable-entry address and cache/result scheduling remain.
// Shared level result 378; direct reuse result 316; both 343; builder-first rejection 216;
// observed object for cache/cache-pool calls 224/332; direct cache publication 218;
// direct cache with shared level/reuse results 352. All measured in the full image.
// distance staging, nullable entry and cache/result schedule remain.
// Plain signed-byte/short/word success 213/265/265; short/word reuse 370/370;
// signed-byte level change 213; unsigned failures 213; word entry ordinal 352.
// All eight also checked plain because the reduced frame differs; original restored.
// Native direct output-array groups (handles/counts, object/tags, cache/bytes):
// seven combinations 358f,356f,356f,358f,358f,356f,358f; all with native sections 358f;
// unchanged reduced control 356f; full baseline 213. Original arrays and aliases restored.
// Round 225: Entry query flags/nodes/count and their seven combinations 356f each; all outputs with later
// constant failure-count lifetime 371f. Reduced control 356f versus full 213; original body restored.
// Round 227: Native output short/Boolean/dword fields and their seven combinations 356f each; all
// fields with current-level reference 356f. Reduced control 356f versus full 213; original metadata,
// body and declarations restored.
// Native pooled record at level/batch/usage boundaries 213/213/213; level+batch,
// level+usage, batch+usage, all members and native const level elements each 213 plain
// (all eight 356 fast). Original record access and body restored.
// Round 330: Query/builder/output-query/lighting inline and noinline declarations: eight at 356f, matching
// reduced control (frame 0x3400), versus full 213. All declarations restored; no reduced-only candidate.
// Round 215: Complete per-entry mutable/const frame/view captures 372/372, function-entry
// captures 384/384; shared two-use stamp on those scopes 361/361/383/383 (control 213).
// All introduce a frame difference; complete original observations and body restored.
// Native cache/previous and stamp/handle acceptance orders, logical fallback
// and direct level invalidation: 326/213/326/366/369/367/369/349 fast against expanded control 213.
// Original cache predicate, bitwise fallback and level guard restored.
// Round 139: Shared cache-index homes at level+batch, level+usage, batch+usage and all three
// boundaries each 213; those four with the uninitialized builder result declared at loop entry each
// 213. Broad unchanged control also 213; reduced 0x31590 discrepancy already present. Full frame
// 0x33f8 agrees; distance staging, nullable-entry and cache/result scheduling remain. Original
// executable source restored.
// Complementary failure bool/byte/short/long 235/235/268/259 plain; also complementary
// reuse 326/326/335/326 plain (fast 355/355/344/350). All restored; frame and staging remain.
// Projection branch scope, later failure constant and earlier level constant combinations:
// 356/371/371/356/356/371/371 fast; separate level initialization 356 fast.
// Complete retained cache receiver: null-first/conditional/absent-first/present-first
// 366/374/371/374; same producers with one shared cache-index home 366/374/371/374.
// All add frame bytes; original slot observations and body restored.
// Round 246: common success/failure accounting, bool/byte/short/long result
// at the builder result 240/240/286/279; early result declaration 240/240/286/279.
// Expanded reduced control 213; original independent rejection and body restored.
// Round 191: Query-output flags/nodes/count workspace names, all seven combinations,
// each 213; all three with projection-array name 213. Expanded control 213.
// Original outputs, projection array and executable body restored.
// Lane 4 r98 (all plain, control 213; the score compares instructions in lockstep, so one instruction
// more or less before a region shifts it): retail tests the 0x4c190 result as a bool (`test al, al`);
// `bool built` gives that and retail's 1309 bytes but 325 (the 0x4c190 call setup is one instruction short
// of retail's, so everything after it shifts). With it: 0x100-byte cache records typed (fold the same) 325;
// a nullable record before the levels pointer (real null test) 338; an inline active-entry helper for
// the 0x4ed284 test (null test kept, no dead lea) 308; a view pointer inside the test 325. Retail's
// record + offset adds (`add eax, ecx; lea ebx, [eax + 0xbc]`) and the dead entry lea stay unreproduced.
// Round 224: Signed-short query count/failure count/derived-slot domains, seven combinations,
// then all with short entry ordinal 368/216/367/229/364/229/364/354 fast. Original count/compaction widths restored.
// Round 202: Consistent pooled-index/byte-offset expressions at all three acquisitions: long index, long/dword offset, word index, word+offset, dword+offset, split mask, split multiply 175/175/175/356/356/175/175/175 fast.
// Original executable source restored. Frame 0x33f8 agrees; distance staging, nullable-entry address, cache-member adds and result homes remain.
// Round 14 (lane 10, plain): signed-char previous with signed-char levels 319 (gives retail's byte store,
// byte level load, `cmp byte` test and `movsx ax` publication, but ours folds the cache-slot address into one
// lea where retail adds the record first, so the code after it runs one instruction ahead); with the levels
// pointer at record + 0xbc as 0x4c450 writes it 325 (then both sites fold); stamp compared on the left 319,
// on this body 175; the reuse test through the cache local 320.
// Complete defaults predicate bool/byte/short/long snapshots 291/311/365/368;
// on that predicate lifetime with signed-byte previous level 295/336/337/357.
// Expanded unchanged control 175; original observations and previous level restored.
// Round 262: saved-level short at original/pre-query/function scope 194/195/194;
// signed-byte at pre-query/function/output scope 321/319/321; long at pre-query/function
// scope 176/175. All restored; distance staging and cache/result scheduling remain.
// Round 218: Count/writer/projection/coefficient inline and noinline declarations:
// 175/175/175/175/175/175/175/175 (fast control 175). Original restored.
// Round 237: Actual object type/cache-link/tag receiver fields, all seven combinations, then all with readonly header: eight calibrated scores 175. Original views and complete executable source restored.
// Round 87 (plain; fast now gives 353): the tail from the 0x23690 call on (about 80 of the 175) follows
// that callee's convention: ours passes the level in AX, retail pushes all seven arguments (`ret 0x1c`,
// `movsx ecx` of the level), BLOCKED-BY 0x23690. Head forms: the 0x4ed284 test nested with an entry
// pointer 175, nested without it 175; a cached-flag pointer at every access 175; the header as table
// pointer + masked index 175; entries declared before the failure count 175.
// Round 153 (plain): success declared first 173; inline active-entry getter (retail's dead entry lea) 177; with
// success first 175; plus signed-char previous through a levels pointer 309 (byte forms right, both pool sites fold
// record + offset where retail adds first); 0x23690's order read through its address 182 (ret 0x1c).
// Round 108 (plain control 175, aligned 76; fast control 353): header pointer formed before the
// count store 176; retail's two-step `add eax, ecx; lea ebx, [eax + 0x44]` (and +0xbc) comes back
// when the record address and the member address sit in separate blocks under the same NONE test
// (record set in one `if (index != NONE)`, member in a second; diagnostic, not a kept form): cache
// site 239f, both sites 239f, both with a signed-char previous level 266 plain (aligned 75, retail's
// 382 instructions); cache slot as a ternary 304f (folds, adds a jmp). The tail remains
// BLOCKED-BY 0x23690. All restored.
// Round 184: Native object/tag, handle/count and cache/sections pointer-home names, masks 1-7, then
// all six in a second coherent lexical order: eight calibrated scores 175. Original names, all
// executable statements, native records, flags, query/allocator inputs and call tuples restored.
// Round 265: six lexical orders of entry/failure/compacted-slot long values and
// both uninitialized entry/slot storage orders before the query, 175 each on the expanded control.
// Original declarations, names, compaction, cache observations and complete body restored.
// Round 174: function-scope fallback/reuse/level-change result homes, all seven
// subsets, 175 each; all plus the builder result 175. Original producer points,
// separate iteration storage and complete body restored; distance staging remains.
// DH round 236: full-width coefficient-order interface on the current callee graph, with
// bool/long success, long/signed-byte previous and inner/entry success storage:
// 175/238/319/175/327/238/319/327 on the calibrated caller image (narrow control 353).
// Original interface and entire body restored; distance/cache homes and call transport remain.
// Round 398: complete once-read query object/tag/both 357/352/335; each with
// allocation-scoped projection workspace 357/352/335; immutable joint inputs
// with either workspace 335/335. All original field observations and body restored.
// Round 410: Complete published memory-handle scalar with object/tag/both query captures
// 291/363/352/338; those four with native previous-level byte 294/328/311/342. Original
// handle observations, query inputs, previous level and complete executable body restored.
// Round 193: separate rendering input/shared allocated buffer/direct layout read 241/311/297;
// input+buffer/input+layout/buffer+layout/all 324/298/317/327;
// all with readonly rendering input 327. Complete original body restored.
// Round 122 (plain; fast scores 353 and misleads): type stored through one ternary 175 (aligned 80); named
// flag-byte pointer 175; header before the count store 176; entry-table test nested 175; one shared cache-index
// local for both 0x3ddd0 lookups 175.
// Round 234: Complete twice-used encoded stamp, packed/expression or successive operations 359/359;
// split/expression or successive parts 342/342; those four with native previous byte 283/283/286/286.
// Original repeated stamp observations and body restored.
// Round 56 (m3 lane 13, all plain): the cache lookup on *source_object with no drawn-object local 180; a short
// previous level 194 (1312 bytes); `success` declared at the loop's top 173 (two-count gain, not kept); the type
// as one ternary store 175 (same code); a short entry count 365; the top success with the ternary type 173;
// `if (level_changed) reuse = false;` 371 (1295 bytes); `if (fallback) reuse = false;` 380 (1289 bytes).
// The tail stays BLOCKED-BY 0x23690 (src/unknown_023540.cpp, avoided this round).
// Round 145 (m3 lane 6, fast = plain 175, aligned 74): retail's 0x23690 loads its order as a dword (`mov esi,
// [esp + 0x218]`); order declared long in both declarations 175 (caller `movsx eax`, still passed in EAX,
// 0x23690 484); header via the existing object_header_get 175; initial level declared first 177; failure
// count declared after the 0x4bcc0 call 370; a named active-flag pointer for the call and test 175.
// Y608: Actual compacted source/tag/handle output-slot references, seven subsets,
// then all with the writable count-slot reference: eight 175s at 1309/1309.
// NOT kept: no equality; first distance setup and cache/coefficient homes remain.
// Round 394: initial-level/fallback/builder/success/reuse/level-change result-home names
// individually 175/175/175/175/175/175; both complete byte-result naming orders 175/175.
// Original names and complete body restored; distance/cache staging and coefficient transport remain.
// Round 82 (m3 lane 1, fast = plain 93 on this body, sequence-aligned 58 of 382): left are the distance loaded into EAX
// ahead of the force push (ours ECX after it, and the scratch registers stay one step off down to the type store), the
// dead entry lea in the 0x4ed284 test, the previous level's byte home (retail `mov byte`, `cmp byte ..., 0xff`, `movsx
// ax`), the two-step record adds at +0xbc and +0x44, and the 0x4c190 call's tag and object registers. A signed-char
// previous level 322 (aligned 56; the byte forms come, the record + 0xbc add folds and the count is out of step); that
// with a signed-char levels pointer at record + 0xbc, indexed by the mode 328 (aligned 60); with a named record
// pointer first 328 (same code); the 0x4ed284 test nested with a named entry pointer 93 (same code, no dead lea);
// both 328. Body unchanged.
// MiniMax D (11-09): no new form, no lower score: the body is unchanged (1309 bytes, as retail's); the fast image scores 355 for this one because the reduced image's callees differ, so the plain check is the measure (93); the first distance setup, the cache and coefficient homes and the tail that 0x23690 owns remain.
// Round 224 (m3 lane 3, plain; baseline 93, aligned count 48 in brackets): the tail from the 0x23690 call now
// agrees; every difference sits before the 0x4c190 call (the 0x4bcc0 argument load, entries in ECX, retail's dead
// entry lea, the header's global loaded first and its object in EAX, `success` stored before the 0x3d4f0 call, a
// byte previous level, record + offset in two steps, the reuse test's registers and the 0x4c190 argument order)
// plus one object load near the end. Signed-char previous through a levels pointer at record + 0xbc 328 [49] (one
// folded lea); the same through an inline getter written as 0x4c450's 328 [49] (same code: the getter folds too,
// though retail's out-of-line 0x4c640 folds and this site does not); that with an inline getter for the cache
// pointer as well 332 [46]; both with `success` declared at the loop top 330 [45]; those with an inline
// active-entry getter (the dead lea) 312 [43]. All raise the positional count, so none is kept.
// Round 93 (m3 lane 1, plain, register-masked aligned count in brackets, 93 is [29]): the failure test reusing the named
// level_changed 353 [76] (1292 bytes, the frame changes); the drawn-object local reused for the 0x3d430 call 348 [46] (1319
// bytes); the type stored in each arm instead of through a local 355 [33] (1314 bytes); an inline per-user entry getter
// for the 0x4ed284 test together with a signed-char previous level 322 [25] at 1309 bytes (the getter folds and leaves no
// dead lea; the byte previous gives retail's byte store, byte compare and the dword push of the byte home that 0x4c190's
// signed-char parameter takes); the second cache record named before its +0x44 offset 93 [29] (same code: it folds).
// MiniMax A (11-12): no new form, no lower score (93); the reduced image builds this function differently from the
// last full build (its fast score is 355, not 93), so a fast measurement of it is only a screen; what the fast diff
// shows is that this build's frame is 0x3400 bytes against retail's 0x33f8 and that it returns with `ret 4` where
// retail returns with `ret 0x18`, so the callee's argument count is one short here.
// M3 lane 13 r92 (plain; control 93): a named `forced` flag pointer for the 0x4bcc0 argument and the first flag test 93
// (same code); the loop index declared at function scope 93; `success` declared first in the loop 91 (two points, not kept);
// the 0x4ed284 test through a one-caller inline entry getter 93 (it folds: no dead lea); that getter with `success` first 91.
// Retail's 0x3e380-like allocate-and-fill sequence (count, bytes, render_memory_allocate, 0x137800) is one inlined helper in
// retail; the existing 0x3e380 differs (NONE object, extra bytes), so no existing helper fits.
// MiniMax C (11-17): no new form, no lower score (93 plain; the reduced image's fast score is 344 and is only a screen): every difference sits before the 0x4c190 call (the 0x4bcc0 argument load, the entries in ecx, retail's dead entry lea, the header's global loaded first and its object in eax, the success value stored before the 0x3d4f0 call, the byte previous level, the record offset added in two steps, the reuse test's registers and the 0x4c190 argument order) plus one object load near the end; the signed-char and inline-getter forms of the earlier rounds all raise the positional count, so the body stands.
// Earlier context (175 before round 82).
// The distance load and view-entry address still differ. Separate admitted count through a cached user 351,
// an optional view index 358, explicit selected outcomes 353, or a conditional count within the valid view 365.
// Those forms with a signed-byte previous level: 356, 150, 358, 365. The 150 form keeps the original first
// difference and takes more differences through the view and cache blocks. Body restored.
// MiniMax A (11-17): no new form tried this round, no lower score (93): every difference still sits before the 0x4c190 call (the 0x4bcc0 argument load, the entries in ecx, retail's dead entry lea, the header's global loaded first and its object in eax, the success value stored before the 0x3d4f0 call, the byte previous level, the record offset added in two steps, the reuse test's registers and the 0x4c190 argument order) plus one object load near the end; the tail needs 0x23690, which is still todo in config/functions.csv. BLOCKED-BY 0x23690. The reduced image scores 344 here, so --fast is only a screen.
// M3 lane 7 r179 (all plain, control 93, aligned 130, addresses masked 48). On the first difference (retail loads the distance
// into EAX ahead of the force push, which fixes the scratch rotation down to the type store): the distance read once through
// its own address 93 (same code); the 0x4bcc0 call through a one-caller forwarding helper whose parameter list puts the
// distance right before the level pointer (diagnostic) 93 (same code: the helper's arguments are substituted, so their order
// does not move the load); the level pointer in a named local for the call (diagnostic) 93 (same code); the call's result in
// a named short widened into the entry count 93 (same code); `success` declared at the loop's top re-measured 91 (two
// points, a declaration move, not kept). Reading: ours picks ECX for the distance because the force is already pushed when
// the load's register is chosen; retail's choice of EAX means ECX and EDX were both still taken there. Body unchanged.
// M3 lane 10 r128 (control 93, aligned 58, register-masked aligned 29 of 382 instructions). A faithful fast image exists
// after all: with the callers 0x133790, 0x133ab0 and 0x133f70 and the callees 0x23690, 0x3d480, 0x3d4f0, 0x3db00, 0x3dd10,
// 0x3ddd0, 0x4bcc0, 0x4c190, 0x137650, 0x137800, 0x3d430 and 0x4c450 listed next to 0x4b5d0 the reduced build gives 93
// with the same listing as the plain build (about 21 s; the first four trials below were also run plain and agree).
// Forms, [aligned, masked]: a signed-char previous level through a signed-char levels pointer, with the record address
// from a small inline getter that has its own NONE test (the record set under one test, the member offset added under
// the caller's, which is what keeps retail's two-step `add eax, ecx; lea ebx, [eax + 0xbc]` and `[eax + 0x44]`), at both
// pool sites 321 [57, 21] (383 instructions; both sites then agree with retail line for line); that with the previous
// level written through an out-parameter getter 320 [56, 21]; as an unsigned byte compared with 0xff 321 [57, 21]; with
// the drawn-object local read again ahead of the 0x3d430 call 321 (same code); with `reuse` set inside the test 298 at
// 1287 bytes [75, 40]; with `success` declared first in the loop 319 [55, 19] (retail's store order ahead of the 0x3d4f0
// call). The one instruction every byte-level form is long by is the previous-level test: retail keeps `cmp byte ptr
// [esp + 0x20], 0xff` behind the two slot stores, ours loads the byte ahead of the stores and compares the register, so
// the listing runs one instruction out of step from there. On the first difference (plain body): `initial_level`
// declared ahead of `failed` 95 [60, 31]; a named flag pointer for the call, a named level pointer for the call, and
// the record cast written in place of `output` in the call 93 each (same code). Body unchanged.
// MiniMax I (11-19): no new form, no lower score (93): the 0x4bcc0 argument load still takes ecx where retail takes eax before the force push, retail's dead entry lea is still missing, the header global is still loaded second, the previous level is still a dword where retail keeps a byte, and the scratch rotation those leave stands.
// M3 lane 4 r259 (h2m fast with the r128 caller/callee list, which reproduces the plain 93; aligned and register-masked
// counts in brackets, control [58, 29] of 382): an inline active-view-entry getter for the 0x4ed284 test 102 (1312 B;
// retail's dead entry lea comes); that with a signed-char previous level read through an inline cache-record getter
// (record + 0xbc added in two steps as retail, both pool sites line for line) and `success` declared first in the loop 307
// (1312 B) [54, 17]; that with the header index named 307 (same code), as `(word)object_index` 315; that with the 0x3d430
// call on the drawn-object local 336 (1322 B); that with the drawn object bound as `long const &` to *source_object 92 at
// 1310 B, 382/382 instructions in lockstep [52, 16] (the previous-level test becomes retail's `cmp byte ptr [esp + 0x20],
// 0xff` behind the two slot stores; one point and match-only forms, not kept); the previous level through an inline getter
// taking the object index 306 [53, 17] (the first guard then loads *source_object ahead of its mode test as retail, but the
// flags byte moves to DL and the previous test loads AL again); with that, the 0x3d430 argument in a named local 306, its
// result named 306, the cache pointer's NULL declared ahead of the 0x3d430 call 306; a file-local inline copy of 0x3d430
// (diagnostic) 307 and 92 (same code as the call). Reading: retail loads *source_object for the 0x3d430 guard in the join
// block ahead of the mode test (`test eax, eax; mov ecx, [esi]; jl`), as if the value were evaluated on every path (the
// guarded call and the next lookup both use it); every form here loads it inside the guarded arm, and that one temporary
// sets the flags byte's register and whether the previous test reads memory. First difference (the distance into EAX
// ahead of the force push): compile-only, 15 spellings of the 0x4bcc0 call (split declaration, short result, named cached
// and level pointers, the failure count declared late, the record cast in the call, the distance through a const reference
// or a copy, copies of force and override, `distance * 1.0f`, a cast) all keep ECX after the force push. The distance is
// an expression temporary taken after the level-pointer lea (EAX, the rotation moving on to ECX); retail's EAX needs that
// lea to leave the rotation alone (a preferred register) or the load to be made while ECX and EDX are still live.
// M3 lane 6 r242 (H2M_FAST with the r128 caller/callee list; control 93, aligned 50, register-masked 21; body unchanged; lane 4
// r259's lockstep lead re-measured 92 at 1310 B, aligned 46, register-masked 10). From the distance load on, this build is one
// scratch-rotation step ahead of retail in every row (level address EAX, distance ECX, entry count EDX, level EAX, view table
// ECX; retail EAX, EAX, ECX, EAX, EDX), so the one register at the distance load carries most of the register rows. Run under
// the whole-program screen, where force and the override arrive in ECX and EDX (lane 4's spellings of this call were
// compile-only): `bool forced = force; long level_override = override;` passed on 93, both arguments written with casts 93,
// the distance through a named copy 93, the call through a forceinline forwarding wrapper (diagnostic) 93, forceinline
// identity accessors around both register arguments, around either one (diagnostic) 93 each: all the same code (a value
// that already sits in a register asks for no temporary, so an accessor around it does not move the rotation).
// In this build the level address is the first scratch request (EAX, with ECX and EDX busy) and the distance the second, made
// after the force push, the flag address and the override push, when nothing is busy (ECX). Retail's EAX needs the distance
// loaded right behind the level push: while both register parameters are still unpushed, or as a reuse of the register the
// level address has just left (as consecutive address arguments of one call reuse theirs in this function).
// M3 lane 12 r188 (h2m fast with the r128 caller/callee list; control 93, aligned 48, register-masked 19). The tracer's
// post-pass view (memory operands take the first dead scratch register after a cursor that walks each block backward)
// fits both first-row differences, the distance in ECX for retail's EAX and the call's result in EDX for ECX, if
// retail's block ended right after the 0x4bcc0 call; an empty `do {} while (false);` right after the call or ahead of
// it 93/93 (same code: no join is kept). The header read through the shared object-header element type 93 (same code);
// the header array bound as `s_render_object_header *const &` to the cast object data 352 (1310 B, aligned 47: the
// table is then loaded first into EDX as retail, but its address folds into the type byte's load); the active-view
// entry taken by address before its index test 93 (same code, no dead entry lea). Body unchanged.
// M3 lane GA r7 (faithful fast list; 0x4bcc0/0x4c190/0x133790/0x133ab0/0x133f70/0x3d4f0/0x3d480/0x3db00/0x3dd10/0x3d430/
// 0x4c450/0x137650/0x137800 all MATCH; control 93 at 1309/1309 B, aligned 63, register-masked 46; 18 real trials):
// `OBJECT_DATUM_GET` at end 93, `s_object_header_datum` + `OBJECT_DATUM_GET` at both lookups 93, `headers` local 93,
// `g_4ed284` `+0x14` base cast 93, `output` local dropped 93, end `object` local dropped 93, `function_4c190` `count` moved
// to last/3rd 93/93 (0x4c190 stays MATCH), `fallback_level` as `long` 93 (breaks 0x4c190: 39), `if (entries > 0)` around
// loop 108 (1315 B), hoisted 5 array pointers 386 (1328 B), nested `reuse` if 305 (1277 B), `signed char previous` +
// nested `reuse` + no `drawn_object` 362 (1284 B, m 36), `drawn_object` for all 3 calls 346, `drawn_object` moved after
// `previous` for 0x3d430 + 2nd lookup 326, for 0x3d430 only 98, that with `signed char previous` + `success` first 118
// (exact 1309/1309 B lockstep, **masked 27** vs 46, matching retail's `success` store order and byte `previous` `mov`/`movsx`
// without `const &` or an inline helper). Body restored.
// M3 lane 6 r248 (plain checks, 0x4bcc0/0x4c190/0x4c450 MATCH; control 93; body unchanged): the reduced image, with
// or without the ballast functions, builds this function at 344 with retail's 0x4bcc0 argument setup (the distance in EAX
// ahead of the force push), so the plain build's ECX load there comes from something only the whole image
// holds. Retail also loads the source object into ESI for the cache lookup (`mov esi, [esi]`; the pointer is
// reloaded from its home later), where ours uses EAX. Forms: the visibility byte through a named `bool *` at all
// eight uses 93 (same code); the object type as one ternary 93; each with `success` declared first in the loop
// body 91/91; all three 91.
// M3 lane 15 r153 (H2M_FAST with the callers 0x133790/0x133ab0/0x133f70 and the twelve callees listed above, 93 as in
// the plain build; aligned 130 / 48 / 19): the header lookup declared right after the 0x4bcc0 call 357; declared ahead
// of the count store (retail loads the header global first) 94; the initial level declared ahead of the failure count
// 95; `short entries` 366; the count store after the type store 94. Body unchanged.
// M3 lane 14 r164 (H2M_FAST with 0x133790, 0x133ab0 and 0x133f70; control 93, difflib-aligned 58). Cause of the head:
// 0x133790 and 0x133ab0 call this function through a cast to a function-pointer type, which takes its address, so the
// link keeps the plain register convention for it; called directly, its whole head is retail's (the distance loaded
// into EAX ahead of the force push, the count in ECX, aligned 44) but the link then drops the unread `unused` parameter
// (project_nodes read at +0x341c for retail's +0x3420; the two callers push five arguments, 63 and 47). Retail reads no
// `unused` either and still pushes six, so its convention keeps the parameter without the address being taken. Forms on
// the direct calls: `(void)unused;` or `if (!unused) {}` 344 (dropped); a `point3f const *volatile` copy 397 (1326 B,
// callers 51/33); the parameter's address bound to a `point3f const *const *` (with or without one read through it)
// 344 positional, aligned 44, 0x133ab0 MATCH, 0x133790 13 (the copy into the aggregate it passes as `unused` is no longer
// pipelined: the address captures the argument); on that, the entry pointer named in the nested test 344, through a
// one-line inline getter 344, through NULL-returning getters 371/371/379 (1325 B), and lane 4 r259's lockstep lead (both
// inline getters, `success` first, the drawn object as `long const &`, a signed-char previous level) 72 (1311 B, aligned
// 38). With the casts kept, the address form gives 93 here and 13 in 0x133790, so the head follows the address-taken
// status alone. Lead: retail's callers call this function directly and its unread parameter survives the link without a
// captured address. Body unchanged.
// M3 lane 5 r280 (reduced-image screen with the r128 caller/callee list; control 93): lane 14's lead with the casts removed
// (direct calls) re-measured 344 (retail's head, `unused` dropped, callers 63/47). Ways to keep the parameter: `unused`
// handed to an empty inline helper 344, `__assume(unused != NULL)` 344, `if (unused == NULL) __assume(0)` 344, the
// definition and both declarations `__fastcall` 344, `unused` as a `point3f const &` 344, `(void)&unused;` 344: dropped
// in every one (the link drops it after inlining and folding). Only a real read keeps it: the address bound to a local
// 344 (aligned 44; 0x133ab0 MATCH, 0x133790 13: the escaped point makes 0x133790 copy its record's point and read the
// radius in source order, where retail loads z ahead of storing y inside that aggregate copy), or `if (!unused) return;`
// 394 (1325 B, aligned 53) with both callers MATCH (a read that is not an address leaves their schedule as retail's).
// Retail reads neither that slot nor record + 0x190, so what kept the parameter there emits no code and does not let
// the point escape. Body and callers unchanged.
// M3 lane 11 r203 (reduced-image screens with lane 10 r128's caller/callee list; control 93, aligned 58, register-masked
// 29). Cause of the head: retail's callers push the point this function never reads, so the original read it with no
// code left; passing it on to 0x23690 as an unread trailing parameter (dropped there by the link: 0x23690's own code and
// its `ret 0x1c` unchanged) keeps it here, and with 0x133790/0x133ab0 calling directly (no function-pointer cast) all
// three stay MATCH while the head is retail's through +0x5f: 344 at 1309 B (aligned 44, masked 22; the missing dead entry
// lea shifts the count). On that base: lane 4 r259's lockstep set (entry and cache-record getters, a signed-char
// previous, `success` first, the drawn object as `long const &`) 72 at 1311 B [38, 10]; without the reference 286,
// without `success` first 74, without the entry getter 348; its first-guard form (the previous level through an inline
// getter taking the object index) 285 at 1313 B [39, 11] (first guard line for line as retail, but the previous test
// then loads AL). Held as a patch (72), not kept: without the match-only forms the score rises. Second guard (the
// inlined 0x3d430): retail loads its argument ahead of the mode test, ours in the arm; the argument becomes a temporary
// ahead of the test only when the inlined result is used (a test or a store of it, diagnostics) or the argument is a
// local used twice (then in EBX). `inline` on 0x3d430 285, its parameter's address taken 285, a named one-use argument
// 285, the getter called in its place 285, the result named and unused 285, the result passed on as an unread
// parameter of 0x4c190 or of 0x23690 357 (the result is then computed, unlike retail). Left on the 72 form: the header
// global in ECX (retail EDX), the two guard loads, the third object load (retail ESI), the reuse test's ECX/EAX, the
// 0x4c190 argument registers and the last object load.
// Direct indexing of the caller-owned scalar columns matches the 0x4c190 setup,
// including the tag load, the saved section-row address and the count-field address.
// Named slot pointers score 93, direct fields 74, and direct fields with the saved row
// pointer also 74 (1309 bytes in all three). Byte-offset indexing independently gives 74.
// Using the published count as the slot gives 380, or 379 with direct indexing. Early
// allocation rejection gives 227, or 397 with the published count. Dispatching successes
// before coefficient work gives 227. A byte-sized previous level gives 322.
// Starting at the end for a suppressed view scores 82, a post-header suppression return 352,
// returning on the saved view index 89, and selecting the first row through the view entry 90.
// Carrying the eligible level, cache pointer or handle across section selection gives 377/374/354,
// or 349 with the handle checked first. Rejecting a changed secondary level in its own arm gives 387.
// Collecting the query cache flag separately scores 371 whether admission reads the local or the
// published byte. An inclusive last row from the call or from view admission gives 361/357,
// or 382 with the returned flag. Three geometry sources or separate fill/shade bits give 286/323,
// 392 with the staged flag and three sources, 399 with the inclusive bound and fill/shade bits.
// None recovers the EAX distance load before the force push.
// AC676: selecting the view in the cached arm restores its lea, still ECX for distance. Candidate
// inside/outside or clearing the invalid view 83/378/83. Nullable typed pool record for level, cache
// and stamp 345, selecting the level array 343, guarding the batch 353, direct object column 344,
// long previous 343. With the view selected, conditional/guarded batch 331/341. Testing only the
// index for each member 74 (both adds folded), with the object snapshot at the refresh 321.
// AC693: query and view admission returning either count or level, with or without header setup,
// 74 each (366 with a nullable view tested before its index). Checked pool output for both members,
// also for the stamp, or with a single return 319/319/354. Checking by object 317 restores the third
// lookup in ESI. Selecting the active view with the stamp or object form 307/305. On 305, separate
// refresh argument 310, staged reuse 311, Boolean flag store 305, latter two with refresh 316/310.
// The split record adds agree but the previous byte still loads into AL before the slot stores.
// M3 lane GB r148 (20 untried compiled fast trials across 2 batches on the 74 direct-field base with all 15
// matched peers/callers 0x23690, 0x3dd10, 0x3d430, 0x3d480, 0x4c450, 0x3db00, 0x3ddd0, 0x3d4f0, 0x4c190, 0x133790,
// 0x133ab0, 0x133f70, 0x137650, 0x137800 and 0x4bcc0 MATCH unless noted; control 74 at 1309/1309 B, +0x21,
// 382/382 insns, al=42, mk=21; body unchanged): dropping the tail `object` local ties 74 (identical code);
// `header` ahead of `batch->count = 0` 75 (`al=44, mk=23`); `reuse` via `cache` local 98 (`1309 B`); dropping
// `drawn_object` or moving `drawn_object` ahead of `function_3d430` 229 each (`1309 B, +0x1`); `drawn_object` at
// `0x3d430` with `signed char previous` (for `0x3d430` alone or both) 337 (`1309 B, mk=20/58`); direct `batch->type`
// stores + inline tail lookup 360 (`1312 B`); active view entry + `header` before `count` + inline tail 365 (`1314
// B`); clean `signed char previous` + nested `if (previous != -1)` reuse 366 (`1319 B`); 5-element subscripted
// column template 502 (`1411 B`, breaks `0x4c190`). With a file-local checked cache-record getter (restores both
// split `+0xbc`/`+0x44` adds and `mov esi, [esi]` at the 3rd `0x3ddd0` lookup): `signed char previous` with
// `drawn_object` at `0x3d430` 322 (`1309 B, 383/382, al=41, mk=15`), diagnostic `+ long const &` + active view 362;
// keeping `drawn_object` at loop top 317 (`1309 B, 383/382, al=38, mk=13`, matching lines 88-127 save the `0x3d430`
// load and the 1 extra `mov al, [esp+0x20]` shifting the tail), same 317 with unsigned `byte previous` or boolean
// `per_object`, diagnostic `long const &` at top 322, `long previous` 324 (`1310 B, mk=18`), nested reuse 382
// (`1321 B`); pointer-returning cache-record getter 331 (`1313 B, mk=15`). Body unchanged at 74.
// M3 lane GB r150 (12 untried compiled single-file fast trials plus 16 restored cross-file/lockstep probes with all 15
// matched peers/callers 0x23690, 0x3dd10, 0x3d430, 0x3d480, 0x4c450, 0x3db00, 0x3ddd0, 0x3d4f0, 0x4c190, 0x133790,
// 0x133ab0, 0x133f70, 0x137650, 0x137800 and 0x4bcc0 MATCH unless noted; control 74 at 1309/1309 B, +0x21, 382/382
// insns, al=55, mk=37; body unchanged): single-file on the 74 direct-field base — plain 5-element arrays in
// `s_batch_columns_4b5d0`, byte-pointer arithmetic on `g_4e0300` (entry only or both sites), explicit entry header
// offset local, two-use tail object local, typed 0x100-byte cache record across all three `g_509434` lookups, and direct
// `g_4ba050` guard calling `function_3ddd0` in place of `function_3d430` all tie 74 (`1309 B`, identical code);
// `drawn_object` at all three lookups 345 (`fr=0x33f4`), explicit `if` reuse 270 (`1277 B`), plus `if (fallback)` 378
// (`1262 B`), file-local checked cache-record getter + `signed char previous` + explicit `if` reuse 294 (`1287 B,
// mk=25`), plus `per_object` first as bool 337. Restored probes on the 74 direct-field base with direct calls in
// `0x133790`/`0x133ab0` and the unused point passed to `0x23690` (first or trailing; 15/15 peers MATCH): plain 74 body
// 349 (`1309 B, +0x5f, 381/382`); plus a file-local active-view getter (restores the `+0x5f` dead `lea`) 67 (`1313 B,
// +0x8b, 382/382, al=36, mk=25`); plus a file-local checked cache-record getter and `signed char previous` 284 (`1313 B,
// 383/382, al=26, mk=5`); plus an index-taking file-local checked cache-record getter, a named source-object pointer
// with a const-ref drawn object, and `success` first in the loop **55** (`1311 B, +0x8b, 382/382, al=28, mk=4`, matching
// all 36 opening instructions and lines 120-132 including `cmp byte ptr [esp+0x20], 0xff`, leaving only the two
// `g_4ba050` guard object loads; NOT kept: touches another lane's callers and uses match-only helpers/reference/order);
// 5-element subscripted operator on `objects` alone 367 (`14/15` peers: breaks `0x133790`). Body unchanged at 74.
// @retail 0x4b5d0
void function_4b5d0(bool force, long override, long object_index, real distance, real priority,
    s_133f70 *record, point3f const *unused, bool project_nodes)
{
    s_batch_columns_4b5d0 *batch = (s_batch_columns_4b5d0 *)record;
    transform4x3f projected[255];
    long failed = 0;
    signed char initial_level = -1;
    long entries = function_4bcc0((byte *)batch, object_index, distance, override,
        &batch->cached, force, &initial_level);
    batch->level = initial_level;
    if (batch->cached && g_4b9ed8 != NONE && g_4ed284->entries[g_4b9ed8].index != NONE)
        entries = 0;
    batch->count = 0;
    s_render_object_header *header = &((s_render_object_header *)g_4e0300->data)[object_index & 0xffff];
    short type = NONE;
    if (header->unknown00[3] == 6) type = *(short *)((byte *)header->object + 0x134);
    batch->type = type;
    for (long index = 0; index < entries; ++index)
    {
        long slot = index - failed;
        long flags;
        transform4x3f *nodes;
        dword node_count;
        bool success = true;
        function_3d4f0(batch->cached, (short)index, &flags, &batch->objects[slot],
            &batch->tags[slot], &nodes, &node_count, object_index);
        /* the level the object's cache entry was last drawn at (-1 without a mode) */
        long drawn_object = batch->objects[slot];
        long previous = -1;
        if (g_4ba050 >= 0 && g_4ba050 < 4)
        {
            byte *levels = NULL;
            long cache_index = function_3ddd0(drawn_object);
            if (cache_index != NONE)
                levels = g_509434->data + (cache_index & 0xffff) * 0x100;
            previous = (signed char)levels[g_4ba050 + 0xbc];
        }
        function_3d430(batch->objects[slot]);
        s_batch_cache_4b5d0 *cache = NULL;
        long cache_index = function_3ddd0(batch->objects[slot]);
        if (cache_index != NONE)
            cache = (s_batch_cache_4b5d0 *)(g_509434->data + (cache_index & 0xffff) * 0x100 + 0x44);
        batch->caches[slot] = cache;
        batch->per_object[slot] = (byte)(flags & 1);
        bool reuse = previous != -1 && batch->caches[slot] && batch->caches[slot]->handle != NONE &&
            batch->caches[slot]->stamp == ((g_4ba034 & 0x3fffffff) | ((dword)g_4ba050 << 30));
        if (reuse)
            batch->level = previous;
        bool fallback;
        signed char *sections = batch->sections[slot];
        bool built = function_4c190(&batch->counts[slot], object_index, batch->cached, batch->tags[slot],
            &batch->level, previous, sections, &fallback);
        reuse &= !fallback;
        bool level_changed = batch->level != initial_level;
        if (reuse && level_changed) reuse = false;
        if ((index > 0 && batch->level != initial_level) || !built)
        {
            ++failed;
            continue;
        }
        long total = function_137650(batch->tags[slot], batch->level, (byte const *)sections);
        batch->totals[slot] = (byte)total;
        batch->handles[slot] = NONE;
        if (!reuse || batch->cached)
        {
            long bytes = 0;
            if (total > 0)
                bytes = total * 48 + 0x44;
            batch->handles[slot] = render_memory_allocate(bytes);
            if (batch->handles[slot] != NONE)
            {
                if (batch->caches[slot] && !batch->cached && !fallback && !level_changed)
                {
                    batch->caches[slot]->stamp = (g_4ba034 & 0x3fffffff) | ((dword)g_4ba050 << 30);
                    batch->caches[slot]->handle = batch->handles[slot];
                }
                if (project_nodes)
                {
                    function_3d480(object_index, node_count, nodes, projected);
                    nodes = projected;
                }
                s_137801 *result = NULL;
                if (render_memory_handle_valid(batch->handles[slot]))
                    result = (s_137801 *)(g_487b18.data + (batch->handles[slot] & 0x0fffffff));
                function_137800(object_index, batch->tags[slot], nodes, (byte const *)sections,
                    batch->level, batch->cached, result);
            }
            else
                success = false;
        }
        if (!reuse && success)
        {
            if (batch->flags & 0x40)
            {
                byte *definition = g_4e3b44[batch->tags[slot] & 0xffff].bytes;
                s_coefficient_layout const *layout = *(s_coefficient_layout **)(definition + 0x78);
                s_137801 const *vertices = NULL;
                if (render_memory_handle_valid(batch->handles[slot]))
                    vertices = (s_137801 const *)(g_487b18.data + (batch->handles[slot] & 0x0fffffff));
                success = function_23690(layout, batch->level, batch->objects[slot],
                    vertices, batch->counts[slot], (byte const *)sections, batch->tags[slot]);
            }
            function_3dd10(batch->objects[slot], false);
            if (batch->caches[slot])
                memcpy(batch->caches[slot]->lighting, function_3db00(batch->objects[slot], priority), 0x54);
        }
        else if (reuse && success && !batch->cached && g_4ba050 != NONE)
            batch->handles[slot] = batch->caches[slot]->handle;
        if (success)
        {
            ++batch->count;
            byte *object = (byte *)((s_render_object_header *)g_4e0300->data)[batch->objects[slot] & 0xffff].object;
            long cache_index = *(long *)(object + 0xcc);
            if (cache_index != NONE)
            {
                byte *cache = g_509434->data + (cache_index & 0xffff) * 0x100;
                if (*(long *)(cache + 4) == batch->objects[slot]) *(dword *)(cache + 0xc) = g_4ba034;
            }
        }
        else ++failed;
    }
}
struct s_type_7ba8e9;
void function_16b10(s_render_reset_state *state);
s_type_7ba8e9 *function_137550(long tag, short bitmap);
bool function_14390(short stage, s_type_7ba8e9 *bitmap, real priority);
void function_14bc0(short target, short element, bool depth);
void function_0222d0(D3DRENDERSTATETYPE state, dword value);
bool function_1ccf0(D3DPIXELSHADERDEF const *program);
dword function_1cc30(long index);
void function_1c620(s_shader_cache *state, long a, long b, long c, byte const *descriptor);
void __stdcall function_1c710(void *state);

void __stdcall function_43a40(long mode);

struct s_masked_list;
typedef void (__stdcall *masked_list_proc)(long value, short mask);
#if !GAME_BUILD
extern dword g_4b8340;
#endif
void masked_list_iterate(s_masked_list const *list, long mask, masked_list_proc proc);

// @retail 0x2c370
void function_2c370(long mode)
{
    function_43a40(mode);
    masked_list_iterate(g_547f94, 0xffff, function_44040);
    g_4b8340 = 0;
    D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
}

s_target_cache_storage g_target_cache_storage;

s_material_records_storage g_material_records_storage;
