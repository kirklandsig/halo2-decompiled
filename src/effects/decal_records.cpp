// @flags /O2 /arch:SSE /Gr
/* Keeps surface marks (decals) in lists by drawing layer and level region (cluster).
   Permanent decals are the marks that the level itself places. They never expire, but
   decals_update_clusters adds them as their clusters enter view and removes them as the
   clusters leave. All other decals are temporary.
   A decal and its copies in other clusters form a group. They share one block of vertices.
   When the cache deletes the block, its deletion callback removes the whole group.
   The cache can evict old blocks to make room unless the group head is permanent or
   cache-protected. Start at decal_create for placement, decals_frame_update for fading
   and decal_delete_group for removal. */

#include "data_array.h"
#include "decal_vertex_block_owners.h"
#include "bitmap_pixels.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "game_state_memory.h"
#include "physical_memory.h"
#include <string.h>
#include <xtl.h>
#include "decal_records.h"
#include "crc.h"
#include "game_state_module_callbacks.h"
#include "cluster_decals.h"
#include "structure_location.h"
#include "structure_cluster_portals.h"
#include "data_slot_walk.h"
#include "structure_geometry.h"

#define k_pixel32_alpha_shift 24
#define k_pixel32_channel_max 255.0f
#define k_decal_alpha_steps 256.0f

// Compare a 16-bit draw times 100 with the desired percentage times the largest draw.
#define k_decal_roll_scale 100
#define k_decal_roll_maximum 0xffff
enum
{
	k_decal_protected_limit = 256,
	k_decal_protected_target = 128,
	k_decal_protection_chance = 10 * k_decal_roll_maximum,
	k_decal_protection_loss_chance = 41 * k_decal_roll_maximum,
	k_decal_reduction_attempts = 100,
};

D3DResource *g_decal_vertex_buffer;
s_decal_globals *g_decal_globals;

// Starts a new frame in the decal vertex cache. decals_frame_update calls this without inlining it
// to match the original's code.
__declspec(noinline) void decal_vertex_cache_new_frame(void);
void decals_clear_protection_flags(bool clears_permanence);
void decal_unlink_and_release(long decal_index);

// The low half of a decal index selects the pool slot. The high half (salt) distinguishes reuses.
#define DECAL(index) ((s_decal_datum *)g_decals->data + ((index) & k_record_pool_index_mask))

// Allocates the decal records and the decal lists of the game state, and sets up the vertex cache.
// @retail 0x17d220
void decals_allocate_pool(void)
{
	g_decals = data_new_inlined("decals", k_decal_limit, sizeof(s_decal_datum), 0, g_game_state_allocator);

	long globals_size = sizeof(s_decal_globals);
	byte *base = g_game_state_globals.base_address + g_game_state_globals.cpu_allocation_size;

	g_game_state_globals.cpu_allocation_size += sizeof(s_decal_globals);
	crc32_add_bytes(&g_game_state_globals.allocation_size_checksum, &globals_size, (long)sizeof(globals_size));
	g_decal_globals = (s_decal_globals *)base;
	decal_vertex_cache_initialize();
}

// Drops the pool pointer and releases the vertex buffer. The vertex cache stays allocated
// because the game state allocator ignores individual requests to free memory.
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
	// Filling every byte with 0xff sets each layer and cluster list head to NONE.
	memset(globals->layer_cluster_heads, 0xff, sizeof(globals->layer_cluster_heads));
	globals->unassigned_index = NONE;
	globals->protected_count = 0;
	globals->permanent_count = 0;
	decals->valid = true;
	record_pool_release_all(decals);
}

// Deletes the map's decals and closes the record pool. Clears both kinds of protection before
// flushing the vertex cache. The flush deletes even busy blocks. Each block's deletion callback
// frees the decal group that owns it, if any.
// @retail 0x17d330
void decals_end_map(void)
{
	decals_clear_protection_flags(true);
	// g_decal_vertex_cache exposes the callbacks. Flushing and deleting blocks need the full page allocator.
	physical_memory_flush((s_page_cache_allocator *)g_decal_vertex_cache);
	g_decals->valid = false;
}

// Puts a decal at the start of the list of its layer and cluster.
// @retail 0x17ce00
void decal_link(short cluster_index, short layer, long decal_index)
{
	// The original compiler indexes the layer and cluster table as one flat array here and on removal. Each layer
	// occupies one row.
	long *cell = &g_decal_globals->layer_cluster_heads[0][layer * k_decal_cluster_limit + cluster_index];
	long next_index = *cell;
	s_decal_datum *decal = DECAL(decal_index);

	decal->previous_index = NONE;
	decal->next_index = next_index;
	decal->cluster_index = cluster_index;
	decal->layer = (char)layer;
	decal->last_view_index = NONE;
	if (next_index != NONE)
		DECAL(next_index)->previous_index = decal_index;
	*cell = decal_index;
}

// Copies the group's first decal into another cluster and returns the copy's index or NONE if the pool is full.
// source_index must name the group head. The caller links the copy through the previous member's next_in_group_index.
// @retail 0x17d100
long __stdcall decal_copy_to_cluster(long cluster_index, long source_index)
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
			g_decal_globals->protected_count++;
		decal_link((short)cluster_index, source->layer, decal_index);
	}
	return decal_index;
}

// Moves unassigned decals into the clusters at their stored positions when a section of the level loads.
// A decal on an instance (a placed copy of a shared mesh) stores its position in the instance's own coordinates.
// The search takes it as a world position without conversion, so such a decal can get a wrong cluster or none.
// A decal that lies in no cluster stays on the unassigned list.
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
				// Node zero is the root of the level's partition tree (BSP). Its leaves identify the clusters.
				long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, &decal->position);

				if (leaf_index != NONE)
				{
					s_location cluster_location;
					cluster_location.leaf_index = leaf_index;
					// Keep the cluster in the local location so the compiler reloads it for decal_link.
					volatile short &cluster_index = cluster_location.cluster_index;
					short leaf_cluster = g_loaded_level_section->leaves[leaf_index].cluster_index;
					cluster_index = leaf_cluster;

					if (leaf_cluster != NONE)
					{
						if (next_index != NONE)
							DECAL(next_index)->previous_index = decal->previous_index;
						if (decal->previous_index != NONE)
							DECAL(decal->previous_index)->next_index = decal->next_index;
						else
							g_decal_globals->unassigned_index = decal->next_index;
						decal_link(cluster_index, decal->layer, decal_index);
					}
				}
			}
			decal_index = next_index;
		}
	}
}

// Deletes permanent groups headed in clusters with level decal placements and moves the rest to the unassigned list.
// @retail 0x17d440
void decals_leave_structure_bsp(void)
{
	decals_clear_structure_clusters();

	if (g_decals->valid)
	{
		s_decal_globals *globals = g_decal_globals;

		for (long cluster_index = 0; cluster_index < k_decal_cluster_limit; cluster_index++)
		{
			for (long layer = 0; layer < k_decal_layer_count; layer++)
			{
				long first_index = globals->layer_cluster_heads[layer][cluster_index];
				long decal_index = first_index;

				while (decal_index != NONE)
				{
					s_decal_datum *decal = DECAL(decal_index);
					long next_index = decal->next_index;

					decal->cluster_index = NONE;
					// Splice this entire list in front of the unassigned decals at its last link.
					if (next_index == NONE)
					{
						decal->next_index = globals->unassigned_index;
						if (globals->unassigned_index != NONE)
							DECAL(globals->unassigned_index)->previous_index = decal_index;
						globals->unassigned_index = first_index;
						globals->layer_cluster_heads[layer][cluster_index] = NONE;
					}
					decal_index = next_index;
				}
			}
		}
	}
}

// Takes cache protection and, if asked, permanence from every decal in a valid pool.
// The decals themselves stay. An invalid pool stays unchanged.
// Decrements a count once per flag. decal_create can count a decal and then drop its flag or its record.
// Such an overcount stays.
// @retail 0x17d5f0
void decals_clear_protection_flags(bool clears_permanence)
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
				globals->protected_count--;
			}
			if (clears_permanence && decal->is_permanent)
			{
				decal->is_permanent = false;
				globals->permanent_count--;
			}
			index = next_index;
		}
	}
}

// Tries to place level decals as clusters enter view and removes permanent groups as they leave.
// Only clusters with level placements take part. Each mask has one bit per cluster.
// @retail 0x17d5e0
void __stdcall decals_update_clusters(long previous_mask_address, long current_mask_address, long cluster_count)
{
	// Taking these addresses keeps the callback arguments on the stack.
	long const *old_mask_reference = &previous_mask_address;
	long const *new_mask_reference = &current_mask_address;
	long const *count_reference = &cluster_count;
	decals_update_visible_clusters(*old_mask_reference, *new_mask_reference, *count_reference);
}

// Advances to the next occupied slot and returns its decal, or null at the end of the pool.
// Unlike the shared iterator, this leaves both indices alone at the end of the pool.
PRIVATE __forceinline s_decal_datum *decal_iterator_next(s_record_pool_iterator *iterator)
{
	s_record_pool *pool = iterator->data;
	long next = record_pool_find_used_index(pool, iterator->index + 1);
	if (next == NONE)
		return 0;
	s_decal_datum *datum = (s_decal_datum *)(pool->data + pool->size * next);
	iterator->index = next;
	iterator->datum_index = (datum->salt << k_record_pool_salt_shift) | next;
	return datum;
}

// Tries to reduce the protected count to k_decal_protected_target or less. Returns true on success.
// Returns false if the count is still too high after k_decal_reduction_attempts passes.
// Each protected temporary group gets one roll per visit to its head. An unassigned temporary head
// loses protection regardless of the roll.
// The whole group loses protection together. Each protected copy counts, and decal_create can overcount copies.
// @retail 0x17ce60
bool decals_reduce_protected_count(void)
{
	s_record_pool_iterator iterator;
	iterator.data = g_decals;
	s_decal_globals *globals = g_decal_globals;
	iterator.index = NONE;
	short attempts = 0;

	for (;;)
	{
		if (globals->protected_count <= k_decal_protected_target)
			return true;
		s_decal_datum *decal = decal_iterator_next(&iterator);
		// Keep the empty branch for the original compiler. An attempt is a whole pass through the pool.
		if (!(!decal))
		{
		}
		else
		{
			iterator.data = g_decals;
			iterator.index = NONE;
			attempts++;
			if (attempts >= k_decal_reduction_attempts)
				break;
			continue;
		}

		if (decal->first_index == iterator.datum_index && !decal->is_permanent && decal->is_cache_protected)
		{
			long roll = random_next(&g_random_seeds->local_seed) * k_decal_roll_scale;

			if (roll < k_decal_protection_loss_chance || decal->cluster_index == NONE)
			{
				decal->is_cache_protected = false;
				globals->protected_count--;
				for (long member_index = decal->next_in_group_index; member_index != NONE; )
				{
					s_decal_datum *member = DECAL(member_index);

					if (member->is_cache_protected)
					{
						member->is_cache_protected = false;
						globals->protected_count--;
					}
					member_index = member->next_in_group_index;
				}
			}
		}
	}
	return false;
}

// Allocates a decal, links it into its layer and cluster, records its vertex cache block
// and returns the decal index or NONE.
// The caller fills in the position, creation time, lifetime, fade time and drawing data.
// NONE for first_index starts a group. A new temporary group may get cache protection at random.
// With an existing group, first_index names the head and the caller must link the new member into the chain.
// Allocation fails if the pool is full or the protected count exceeds the limit and cannot be reduced to the target.
// @retail 0x17cfa0
long decal_create(long vertex_block_index, long first_index, short cluster_index, short layer, bool permanent)
{
	s_record_pool *decals = g_decals;
	long decal_index = record_pool_allocate(decals);

	if (decal_index != NONE)
	{
		s_decal_datum *decal = DECAL(decal_index);
		s_decal_globals *globals;
		bool starts_group;

		// Join the existing group or make this record its own head.
		decal->vertex_block_index = vertex_block_index;
		starts_group = false;
		if (first_index != NONE)
		{
			decal->first_index = first_index;
			if (DECAL(first_index)->is_cache_protected)
			{
				decal->is_cache_protected = true;
				g_decal_globals->protected_count++;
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
			starts_group = true;
		}
		decal->next_in_group_index = NONE;

		// Keep the second lookup for the compiler. The cache's deletion callback finds the group head through this table.
		s_decal_datum *added_decal = DECAL(decal_index);
		if (added_decal->first_index == decal_index)
			g_decal_vertex_block_owners.handles[added_decal->vertex_block_index & k_record_pool_index_mask] = decal_index;

		// As in the original, joining a protected group loses the copied flag but keeps the count.
		// Every temporary record here consumes a roll, but only a new group can win protection.
		if (permanent)
		{
			decal->flags = k_decal_is_permanent_flag;
			globals->permanent_count++;
		}
		else if ((long)(random_next(&g_random_seeds->local_seed) * k_decal_roll_scale) < k_decal_protection_chance &&
			starts_group)
		{
			decal->flags = k_decal_is_cache_protected_flag;
			globals->protected_count++;
		}
		else
		{
			decal->flags = 0;
		}

		// Once over the limit, the count must fall to the target.
		if (globals->protected_count > k_decal_protected_limit && !decals_reduce_protected_count())
		{
			// As in the original, release leaves the counts and the block owner unchanged.
			record_pool_release(decals, decal_index);
			return NONE;
		}
		decal_link(cluster_index, layer, decal_index);
	}
	else if (vertex_block_index != NONE)
	{
		// Allocation failure clears even an existing owner if the slot is in range.
		long index = vertex_block_index & k_record_pool_index_mask;

		if ((index < 0 ? 0 : (index > (long)NUMBEROF(g_decal_vertex_block_owners.handles) - 1 ?
			(long)NUMBEROF(g_decal_vertex_block_owners.handles) - 1 : index)) == index)
			g_decal_vertex_block_owners.handles[index] = NONE;
	}
	return decal_index;
}

// Updates opacity and returns true if it deletes the expired group.
// Temporary decals fade over their last fade_time seconds. Permanent decals and those
// with zero lifetime stay opaque and never expire.
// @retail 0x17ccd0
bool decal_update_lifetime(long decal_index)
{
	s_decal_datum *decal = DECAL(decal_index);
	real age = (real)(g_game_time_globals->game_time - decal->creation_time) * g_game_time_globals->seconds_per_tick;
	bool result = false;

	decal->alpha = k_pixel32_alpha_opaque;
	if (!decal->is_permanent)
	{
		if (decal->lifetime != 0.0f && !(decal->lifetime > age))
		{
			if (decal->is_cache_protected)
			{
				decal->is_cache_protected = false;
				g_decal_globals->protected_count--;
				for (long index = decal->next_in_group_index; index != NONE; )
				{
					s_decal_datum *member = DECAL(index);

					if (member->is_cache_protected)
					{
						member->is_cache_protected = false;
						g_decal_globals->protected_count--;
					}
					index = member->next_in_group_index;
				}
			}
			((s_page_cache_allocator *)g_decal_vertex_cache)->block_delete(decal->vertex_block_index);
			result = true;
		}
		else if (decal->lifetime > 0.0f && decal->fade_time > 0.0f)
		{
			real remaining = decal->lifetime - age;

			if (decal->fade_time > remaining)
			{
				real scaled_alpha = remaining / decal->fade_time * k_decal_alpha_steps;
				real alpha = 0.0f > scaled_alpha ? 0.0f :
					(scaled_alpha > k_pixel32_channel_max ? k_pixel32_channel_max : scaled_alpha);

				decal->color = ((long)alpha << k_pixel32_alpha_shift) | (decal->color & k_pixel32_rgb_mask);
			}
		}
	}
	return result;
}

// Updates the group's lifetime and fade if decal_index names the group head. Does nothing for a copy.
// If the group survives, its copies receive the head's opacity from before this update, so their
// fade lags by one update.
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
				member->color = (alpha << k_pixel32_alpha_shift) | (member->color & k_pixel32_rgb_mask);
			}
		}
	}
}

// Fades temporary groups and deletes the expired ones. Also starts a new frame in the vertex cache.
// Does nothing if the pool is invalid.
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

// Deletes every temporary group and keeps the permanent ones. First clears cache protection if the pool
// is valid and starts a new frame in the vertex cache.
// @retail 0x17d520
void decals_delete_all_temporary(void)
{
	decals_clear_protection_flags(false);

	s_page_cache_allocator *manager = (s_page_cache_allocator *)g_decal_vertex_cache;

	// Do the work of physical_memory_new_frame: advance the cache clock and clear the failed request sizes
	// in limits. The helper writes each limit separately. This code uses a loop.
	if (manager->time == k_page_cache_maximum_time)
		physical_memory_reset_time(manager);
	else
		manager->time++;
	for (long i = 0; i < (long)NUMBEROF(manager->limits); i++)
		manager->limits[i] = k_page_cache_unbounded_limit;

	s_record_pool *decals = g_decals;
	long index = NONE;

	for (;;)
	{
		long next_index = record_pool_find_used_index(decals, index + 1);
		if (next_index == NONE)
			break;

		s_decal_datum *decal = (s_decal_datum *)(decals->data + decals->size * next_index);

		long datum_index = (decal->salt << k_record_pool_salt_shift) | next_index;
		index = next_index;
		if (decal->first_index == datum_index && !decal->is_permanent)
			((s_page_cache_allocator *)g_decal_vertex_cache)->block_delete(decal->vertex_block_index);
	}
}

// Deletes permanent groups headed in this cluster or, for NONE, on the unassigned list.
// @retail 0x17d710
void decals_delete_permanent_in_cluster(short cluster_index)
{
	if (g_decals->valid)
	{
		for (short i = 0; i < k_decal_layer_count; i++)
		{
			long decal_index;

			if (cluster_index == NONE)
			{
				// All layers share one unassigned list. Visit it once.
				if (i != 0)
					continue;
				decal_index = g_decal_globals->unassigned_index;
			}
			else
			{
				decal_index = g_decal_globals->layer_cluster_heads[i][cluster_index];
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
					((s_page_cache_allocator *)g_decal_vertex_cache)->block_delete(decal->vertex_block_index);
				}
				decal_index = next_index;
			}
		}
	}
}

// Releases this decal and all following copies, leaving the shared block alone.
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
	else if (decal->cluster_index == NONE)
		g_decal_globals->unassigned_index = decal->next_index;
	else
		g_decal_globals->layer_cluster_heads[0][decal->layer * k_decal_cluster_limit + decal->cluster_index] = decal->next_index;
	record_pool_release(g_decals, decal_index);
}
