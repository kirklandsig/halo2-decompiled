// @flags /O2 /arch:SSE /Gr
/* The records of the decals: making them, keeping them in lists by layer and cluster, fading them, and
   deleting them. The vertices of a decal are a block of the decal vertex cache, which can evict old blocks to
   make room. Permanent and cache-protected decals keep their blocks. */

#include "handles_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "game_state_memory.h"
#include "physical_memory.h"
#include <string.h>
#include <xtl.h>

D3DResource *g_decal_vertex_buffer;

/* A decal (g_decals, 0x40 bytes).
   is_cache_protected, is_permanent  the vertex cache must not throw it out
   cell_x, cell_y   its layer and its cluster; cell_y is NONE in the unassigned list
   definition_index its block in the vertex cache
   lifetime         in seconds, 0 for no end; it fades over the last fade_time of them
   first_index      the first of its group, which is a decal and its copies in other clusters */
struct s_decal_datum
{
	short salt;
	union
	{
		byte flags;
		struct
		{
			byte is_cache_protected : 1;
			byte is_permanent : 1;
			byte : 6;
		};
	};
	char cell_x;
	long definition_index;
	short last_view_index;
	short cell_y;
	point3f position;
	long creation_time;
	real lifetime;
	real fade_time;
	union
	{
		dword color;
		struct
		{
			byte unknown24[3];
			byte alpha;
		};
	};
	byte unknown28[8];
	long previous_index;
	long next_index;
	long first_index;
	long next_in_group_index;
};

/* The lists of decals in the game state (g_decal_globals, 0x3c2c bytes): one for each of the 7 layers and
   each cluster, and one for the decals in no cluster. fading_count is the number of decals with
   is_cache_protected. */
struct s_decal_globals
{
	long cells[7][512];
	long unassigned_index;
	long fading_count;
	long permanent_count;
	byte unknown380c[0x3c2c - 0x380c];
};

s_decal_globals *g_decal_globals;

void crc32_add_bytes(dword *crc_reference, void const *buffer, long buffer_size);
void decal_vertex_cache_initialize(void);
__declspec(noinline) void decal_vertex_cache_new_frame(void);
void decals_clear_structure_clusters(void);
void __stdcall decals_update_active_clusters(long a, long b, long c);
void decals_clear_kept_marks(bool permanent);
void decal_unlink_and_release(long decal_index);

struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

struct s_decal_structure_leaf
{
	short cluster_index;
	byte unknown02[6];
};

struct s_decal_structure_bsp
{
	byte unknown00[0x30];
	s_decal_structure_leaf *leaves;
};

#define DECAL(index) ((s_decal_datum *)g_decals->data + ((index) & 0xffff))

// Allocates the decal records and the decal lists of the game state, and sets up the vertex cache.
// @retail 0x17d220
void decals_allocate_pool(void)
{
	g_decals = data_new_inlined("decals", 0x400, sizeof(s_decal_datum), 0, g_game_state_allocator);

	long size = sizeof(s_decal_globals);
	byte *base = game_state_globals.base_address + game_state_globals.cpu_allocation_size;

	game_state_globals.cpu_allocation_size += sizeof(s_decal_globals);
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, 4);
	g_decal_globals = (s_decal_globals *)base;
	decal_vertex_cache_initialize();
}

// Forgets the decal records and releases the vertex buffer and the vertex cache.
// @retail 0x17d2a0
void decals_free_vertex_memory(void)
{
	g_decals = 0;
	if (g_decal_vertex_buffer)
	{
		D3DResource_Release(g_decal_vertex_buffer);
		g_decal_vertex_buffer = 0;
	}
	g_decal_vertex_cache->allocator->deallocate(g_decal_vertex_cache);
}

// Empties all lists and frees every decal for a new map.
// @retail 0x17d2e0
void decals_initialize_for_new_map(void)
{
	s_decal_globals *globals = g_decal_globals;
	s_record_pool *decals = g_decals;

	memset(globals, 0, sizeof(*globals));
	memset(globals->cells, 0xff, sizeof(globals->cells));
	globals->unassigned_index = NONE;
	globals->fading_count = 0;
	globals->permanent_count = 0;
	decals->valid = true;
	record_pool_release_all(decals);
}

// Unmarks all kept and permanent decals, empties the vertex cache, which deletes them, and closes the
// records.
// @retail 0x17d330
void decals_end_map(void)
{
	decals_clear_kept_marks(true);
	physical_memory_flush((s_physical_object *)g_decal_vertex_cache);
	g_decals->valid = false;
}

// Puts a decal at the start of the list of its layer (cell_x) and cluster (cell_y).
// @retail 0x17ce00
void decal_link(short cell_y, short cell_x, long decal_index)
{
	long *cell = &g_decal_globals->cells[0][(cell_x << 9) + cell_y];
	long next_index = *cell;
	s_decal_datum *decal = DECAL(decal_index);

	decal->previous_index = NONE;
	decal->next_index = next_index;
	decal->cell_y = cell_y;
	decal->cell_x = (char)cell_x;
	decal->last_view_index = NONE;
	if (next_index != NONE)
		DECAL(next_index)->previous_index = decal_index;
	*cell = decal_index;
}

// Makes a copy of a decal that belongs to the same group and links it into another cluster (cell_y). The
// caller chains the copies by next_in_group_index.
// @retail 0x17d100
long __stdcall decal_copy_to_cluster(long cell_y, long source_index)
{
	long decal_index = record_pool_allocate(g_decals);

	if (decal_index != NONE)
	{
		s_decal_datum *decal = DECAL(decal_index);
		s_decal_datum *source = DECAL(source_index);
		short salt = decal->salt;

		*decal = *source;
		decal->salt = salt;
		decal->first_index = source_index;
		decal->next_in_group_index = NONE;
		if (source->is_permanent)
			g_decal_globals->permanent_count++;
		if (source->is_cache_protected)
			g_decal_globals->fading_count++;
		decal_link((short)cell_y, source->cell_x, decal_index);
	}
	return decal_index;
}

// Moves the decals of the unassigned list into the clusters that their positions lie in, when a part of the
// level has been loaded. One that lies in no cluster stays in the list.
// @retail 0x17d350
void decals_update_locations(void)
{
	if (g_decals->valid)
	{
		long decal_index = g_decal_globals->unassigned_index;

		while (decal_index != NONE)
		{
			s_decal_datum *decal = DECAL(decal_index);
			long next_index = decal->next_index;

			if (g_scenario_loaded_structure != NONE)
			{
				long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, &decal->position);

				if (leaf_index != NONE)
				{
					s_location cluster_location;
					cluster_location.leaf_index = leaf_index;
					// Written this way to match the original's code.
					volatile short &cluster_index = cluster_location.cluster_index;
					short cluster_value = ((s_decal_structure_bsp *)g_loaded_level_section)->leaves[leaf_index].cluster_index;
					cluster_index = cluster_value;

					if (cluster_value != NONE)
					{
						if (next_index != NONE)
							DECAL(next_index)->previous_index = decal->previous_index;
						if (decal->previous_index != NONE)
							DECAL(decal->previous_index)->next_index = decal->next_index;
						else
							g_decal_globals->unassigned_index = decal->next_index;
						decal_link(cluster_index, decal->cell_x, decal_index);
					}
				}
			}
			decal_index = next_index;
		}
	}
}

// Deletes the decals placed by the level and moves all others from the cluster lists to the unassigned list.
// @retail 0x17d440
void decals_leave_structure_bsp(void)
{
	decals_clear_structure_clusters();

	if (g_decals->valid)
	{
		s_decal_globals *globals = g_decal_globals;

		for (long cell_y = 0; cell_y < 512; cell_y++)
		{
			for (long cell_x = 0; cell_x < 7; cell_x++)
			{
				long first_index = globals->cells[cell_x][cell_y];
				long decal_index = first_index;

				while (decal_index != NONE)
				{
					s_decal_datum *decal = (s_decal_datum *)g_decals->data + (decal_index & 0xffff);
					long next_index = decal->next_index;

					decal->cell_y = NONE;
					if (next_index == NONE)
					{
						decal->next_index = globals->unassigned_index;
						if (globals->unassigned_index != NONE)
							((s_decal_datum *)g_decals->data + (globals->unassigned_index & 0xffff))->previous_index = decal_index;
						globals->unassigned_index = first_index;
						globals->cells[cell_x][cell_y] = NONE;
					}
					decal_index = next_index;
				}
			}
		}
	}
}

PRIVATE __forceinline long record_pool_find_used_index(s_record_pool *data, long index)
{
	if (index >= 0)
	{
		long count = data->high_water_index;
		if (index < count)
		{
			dword const *bits = data->bitmap;
			do
			{
				if (bits[index >> 5] & (1 << (index & 31)))
					return index;
				++index;
			} while (index < count);
		}
	}
	return NONE;
}

// Clears the kept mark of every decal, and the permanent mark too when asked.
// @retail 0x17d5f0
void decals_clear_kept_marks(bool permanent)
{
	s_record_pool *decals = g_decals;

	if (decals->valid)
	{
		s_decal_globals *globals = g_decal_globals;
		long index = NONE;
		s_decal_datum *decal;

		for (;;)
		{
			long next_index = record_pool_find_used_index(decals, index + 1);
			if (next_index == NONE)
				break;
			decal = (s_decal_datum *)(decals->data + decals->size * next_index);
			if (!decal)
				break;
			if (decal->is_cache_protected)
			{
				decal->is_cache_protected = false;
				globals->fading_count--;
			}
			if (permanent && decal->is_permanent)
			{
				decal->is_permanent = false;
				globals->permanent_count--;
			}
			index = next_index;
		}
	}
}

// Takes the addresses of the masks of the clusters that were and that are active, and the number of clusters.
// It draws nothing: it places and deletes the level's own decals. The references match the original's code.
// @retail 0x17d5e0
void __stdcall decals_render(long a, long b, long c)
{
	long const *a_reference = &a;
	long const *b_reference = &b;
	long const *c_reference = &c;
	decals_update_active_clusters(*a_reference, *b_reference, *c_reference);
}

PRIVATE __forceinline s_decal_datum *decal_iterator_next(s_record_pool_iterator *it)
{
	s_record_pool *data = it->data;
	long next = record_pool_find_used_index(data, it->index + 1);
	if (next == NONE)
		return 0;
	s_decal_datum *datum = (s_decal_datum *)(data->data + data->size * next);
	it->index = next;
	it->datum_index = (datum->salt << 16) | next;
	return datum;
}

// Tries up to 100 passes to reduce the protected count to 128 or less. Each protected, nonpermanent
// group has about a 41 percent chance per pass of losing protection, or 100 percent if its first decal
// has no cluster. Returns false if the count is still too high.
// @retail 0x17ce60
bool decals_reduce_kept_count(void)
{
	s_record_pool_iterator iterator;
	iterator.data = g_decals;
	s_decal_globals *globals = g_decal_globals;
	iterator.index = NONE;
	short attempts = 0;

	for (;;)
	{
		if (globals->fading_count <= 0x80)
			return true;
		s_decal_datum *decal = decal_iterator_next(&iterator);
		// Written this way to match the original's code.
		if (!(!decal))
		{} else {
			iterator.data = g_decals;
			iterator.index = NONE;
			attempts++;
			if (attempts >= 100)
				break;
			continue;
		}

		if (decal->first_index == iterator.datum_index && !decal->is_permanent && decal->is_cache_protected)
		{
			long chance = random_next(&g_random_seeds->seed) * 100;

			if (chance < 41 * 0xffff || decal->cell_y == NONE)
			{
				decal->is_cache_protected = false;
				globals->fading_count--;
				for (long member_index = decal->next_in_group_index; member_index != NONE; )
				{
					s_decal_datum *member = DECAL(member_index);

					if (member->is_cache_protected)
					{
						member->is_cache_protected = false;
						globals->fading_count--;
					}
					member_index = member->next_in_group_index;
				}
			}
		}
	}
	return false;
}

// Links a decal in layer decal_type to its cluster and vertex cache block (definition_index). New groups
// (first_index == NONE) have about a 10 percent chance of protection unless permanent. Above 256 protected
// records, creation fails with NONE if the count cannot be reduced to 128 or less.
// @retail 0x17cfa0
long decal_create(long definition_index, long first_index, short cluster_index, short decal_type, bool permanent)
{
	s_record_pool *decals = g_decals;
	long decal_index = record_pool_allocate(decals);

	if (decal_index != NONE)
	{
		s_decal_datum *decal = DECAL(decal_index);
		s_decal_globals *globals;
		bool first;

		decal->definition_index = definition_index;
		first = false;
		if (first_index != NONE)
		{
			decal->first_index = first_index;
			if (DECAL(first_index)->is_cache_protected)
			{
				decal->is_cache_protected = true;
				g_decal_globals->fading_count++;
			}
			else
			{
				decal->is_cache_protected = false;
			}
			globals = g_decal_globals;
		}
		else
		{
			globals = g_decal_globals;
			decal->first_index = decal_index;
			first = true;
		}
		decal->next_in_group_index = NONE;
		s_decal_datum *head = DECAL(decal_index);
		if (head->first_index == decal_index)
			g_handles_storage.handles[head->definition_index & 0xffff] = decal_index;
		if (permanent)
		{
			decal->flags = 2;
			globals->permanent_count++;
		}
		else if ((long)(random_next(&g_random_seeds->seed) * 100) < 10 * 0xffff && first)
		{
			decal->flags = 1;
			globals->fading_count++;
		}
		else
		{
			decal->flags = 0;
		}
		if (globals->fading_count > 0x100 && !decals_reduce_kept_count())
		{
			record_pool_release(decals, decal_index);
			return NONE;
		}
		decal_link(cluster_index, decal_type, decal_index);
	}
	else if (definition_index != NONE)
	{
		long index = definition_index & 0xffff;

		if ((index < 0 ? 0 : (index > 0x3ff ? 0x3ff : index)) == index)
			g_handles_storage.handles[index] = NONE;
	}
	return decal_index;
}

// Fades a decal near the end of its life and deletes its group when the time is up; returns true if deleted.
// @retail 0x17ccd0
bool decal_update_lifetime(long decal_index)
{
	s_decal_datum *decal = DECAL(decal_index);
	real age = (real)(g_game_time_globals->game_time - decal->creation_time) * g_game_time_globals->rate;
	bool result = false;

	decal->alpha = 0xff;
	if (!decal->is_permanent)
	{
		if (decal->lifetime != 0.0f && !(decal->lifetime > age))
		{
			if (decal->is_cache_protected)
			{
				decal->is_cache_protected = false;
				g_decal_globals->fading_count--;
				for (long index = decal->next_in_group_index; index != NONE; )
				{
					s_decal_datum *member = DECAL(index);

					if (member->is_cache_protected)
					{
						member->is_cache_protected = false;
						g_decal_globals->fading_count--;
					}
					index = member->next_in_group_index;
				}
			}
			((s_physical_object *)g_decal_vertex_cache)->block_delete(decal->definition_index);
			result = true;
		}
		else if (decal->lifetime > 0.0f && decal->fade_time > 0.0f)
		{
			real remaining = decal->lifetime - age;

			if (decal->fade_time > remaining)
			{
				real value = remaining / decal->fade_time * 256.0f;
				real alpha = 0.0f > value ? 0.0f : (value > 255.0f ? 255.0f : value);

				decal->color = ((long)alpha << 24) | (decal->color & 0xffffff);
			}
		}
	}
	return result;
}

// Updates the first decal. If the group survives, its copies receive the first decal's opacity from
// before this update, so their fade lags by one update.
// @retail 0x17cc60
void decal_group_update_fade(long decal_index)
{
	s_decal_datum *decal = DECAL(decal_index);

	if (decal->first_index == decal_index)
	{
		long index = decal->next_in_group_index;
		long alpha = decal->alpha;

		if (!decal_update_lifetime(decal->first_index))
		{
			while (index != NONE)
			{
				s_decal_datum *member = DECAL(index);

				index = member->next_in_group_index;
				member->color = (alpha << 24) | (member->color & 0xffffff);
			}
		}
	}
}

// Starts a new frame of the vertex cache and ages and fades every decal group.
// @retail 0x17d690
void decals_frame_update(void)
{
	s_record_pool_iterator iterator;
	iterator.data = g_decals;
	if (iterator.data->valid)
	{
		decal_vertex_cache_new_frame();
		iterator.index = NONE;
		while (data_iterator_next_inlined(&iterator))
			decal_group_update_fade(iterator.datum_index);
	}
}

// Clears the kept marks and deletes every decal group that is not permanent.
// @retail 0x17d520
void decals_delete_all_temporary(void)
{
	decals_clear_kept_marks(false);

	s_physical_object *manager = (s_physical_object *)g_decal_vertex_cache;

	if (manager->time == 0x7fffffff)
		physical_memory_reset_time(manager);
	else
		manager->time++;
	for (long i = 0; i < 8; i++)
		manager->limits[i] = 0x7fffffff;

	s_record_pool *decals = g_decals;
	long index = NONE;

	for (;;)
	{
		long next_index = record_pool_find_used_index(decals, index + 1);
		if (next_index == NONE)
			break;

		s_decal_datum *decal = (s_decal_datum *)(decals->data + decals->size * next_index);

		long datum_index = (decal->salt << 16) | next_index;
		index = next_index;
		if (decal->first_index == datum_index && !decal->is_permanent)
			((s_physical_object *)g_decal_vertex_cache)->block_delete(decal->definition_index);
	}
}

// Deletes permanent groups whose first decal is in this cluster, or in the unassigned list for -1.
// @retail 0x17d710
void decals_delete_permanent_in_cluster(short cluster_index)
{
	if (g_decals->valid)
	{
		for (short i = 0; i < 7; i++)
		{
			long decal_index;

			if (cluster_index == NONE)
			{
				if (i != 0)
					continue;
				decal_index = g_decal_globals->unassigned_index;
			}
			else
			{
				decal_index = g_decal_globals->cells[i][cluster_index];
			}
			while (decal_index != NONE)
			{
				s_decal_datum *decal = DECAL(decal_index);
				long next_index = decal->next_index;

				if (decal->is_permanent && decal->first_index == decal_index)
				{
					decal->is_permanent = false;
					g_decal_globals->permanent_count--;
					for (long index = decal->next_in_group_index; index != NONE; )
					{
						s_decal_datum *member = DECAL(index);

						if (member->is_permanent)
						{
							member->is_permanent = false;
							g_decal_globals->permanent_count--;
						}
						index = member->next_in_group_index;
					}
					((s_physical_object *)g_decal_vertex_cache)->block_delete(decal->definition_index);
				}
				decal_index = next_index;
			}
		}
	}
}

// Deletes a decal and the copies that follow it in its group.
// @retail 0x17d810
void decal_delete_group(long decal_index)
{
	long next_index = DECAL(decal_index)->next_in_group_index;

	decal_unlink_and_release(decal_index);
	while (next_index != NONE)
	{
		long index = next_index;

		next_index = DECAL(index)->next_in_group_index;
		decal_unlink_and_release(index);
	}
}

// Takes one decal out of its cluster list or the unassigned list and releases its record.
// @retail 0x17d860
void decal_unlink_and_release(long decal_index)
{
	s_decal_datum *decal = DECAL(decal_index);

	if (decal->next_index != NONE)
		DECAL(decal->next_index)->previous_index = decal->previous_index;
	if (decal->previous_index != NONE)
		DECAL(decal->previous_index)->next_index = decal->next_index;
	else if (decal->cell_y == NONE)
		g_decal_globals->unassigned_index = decal->next_index;
	else
		g_decal_globals->cells[0][(decal->cell_x << 9) + decal->cell_y] = decal->next_index;
	record_pool_release(g_decals, decal_index);
}
