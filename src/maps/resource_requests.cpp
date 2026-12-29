// @flags /O2 /arch:SSE /Gr
// Moves the camera of each local player and asks the caches to load what the camera may soon show.
// The observer blends the camera toward the view that the current camera mode requests in a command.
// Start at camera_observer_update_all, at the end, which runs both parts for a frame.
//
// predicted_resources_request goes through the list of geometry, lighting, textures and sounds that a tag
// (a map asset) predicts. The cache links a geometry block by setting its pointers after the read ends.
// It does not check how many bytes arrived.
// resource_loading_start_requested_waits makes the game wait for loads after a change of level part, a loaded
// game or a request from a script.
//
// The level (the structure) is divided into clusters, such as rooms, and portals lead from one to the next.
// cluster_get_visible_clusters finds the clusters that may be visible with the doors as they stand.
// cluster_contains_fog tests one for a fog. geometry_part_list_find_index finds the part of a mesh an index belongs to.
// structure_bsp_build_instance_shapes builds collision shapes for repeated pieces of level geometry.

#include "base_definitions.h"
#include "bit_vector.h"
#include "bitmap_sequences.h"
#include "first_person_storage.h"
#include "geometry_materials.h"
#include "lightmap_object_lookup.h"
#include "render_model_tag.h"
#include "sound_animation_data.h"
#include "sound_permutation_timing.h"
#include "tag_links.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "object_queries.h"
#include "real_math_types.h"
#include "geometry_cache.h"
#include "sound_cache.h"
#include "sound_definition_records.h"
#include "bitmap_texture_fetch.h"

#include <string.h>
#include "vector_products.h"

#include "geometry_cache_blocks.h"
#include "geometry_cache_memory.h"
#include "view_limits.h"
#include "game_state_module_callbacks.h"
#include "main_requests.h"
#include "structure_location.h"
#include "cutscene_state.h"
#include "local_player_lookup.h"
#include "render_visibility_lists.h"
#include "texture_cache_bitmaps.h"
#include "resource_requests.h"
#include "camera_observer_motion.h"
#include "camera_command.h"
#include "level_collision_shape.h"
#include "structure_cluster_portals.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "character_physics_walking.h"
#include "camera_modes.h"
#include "camera_effects.h"
#include "orthonormal_vectors.h"
#include "vector_magnitudes.h"
#include <stddef.h>
#include "structure_geometry.h"
#include "fog_records.h"
#include "value_limits.h"

// This view of a structure section holds its geometry pointer as a signed long.
struct s_structure_geometry_resource
{
	s_geometry_part_summary info;
	s_geometry_block_info block;
	byte unknown4c[4];
	long geometry_address;
};
CHECK_SIZE(s_structure_geometry_resource, sizeof(s_structure_section));
CHECK_OFFSET(s_structure_geometry_resource, geometry_address, offsetof(s_structure_section, geometry));

// Surface lighting calls this geometry cache check out of line to match the original's code.
__declspec(noinline) long structure_geometry_get_address(s_structure_geometry_resource *resource);

// Returns the address of the section's geometry. With a cache, marks an existing block as used and
// returns zero until the block is linked. Starts no read. Without a cache, returns the stored address unchecked.
// @retail 0x16e290
long structure_geometry_get_address(s_structure_geometry_resource *resource)
{
	long result = 0;

	if (!g_geometry_cache_memory || geometry_cache_block_acquire(&resource->block, k_geometry_block_resident_only))
	{
		result = resource->geometry_address;
	}
	return result;
}

// Requests the instance's geometry and returns true only for a valid block already linked to a cache slot.
// If the block passes the size checks, clears a link without a slot. Even an immediate load returns false.
// @retail 0x16e770
bool structure_bsp_request_instance_geometry(long structure_tag_index, long instance_index)
{
	s_structure_bsp_tag *structure =
		(s_structure_bsp_tag *)g_tag_instances[structure_tag_index & k_tag_index_mask].bytes;
	s_structure_instance_definition *definition =
		&structure->instance_definitions[structure->instances[instance_index].definition_index];

	return geometry_block_touch_or_request(&definition->section.block);
}

// Requests a placed object's baked vertex colors. Returns true for a valid block already linked
// to a cache slot or if the loaded structure has no applicable lightmap or bitmap tag.
// @retail 0x16e890
bool lightmap_request_object_colors(long lightmap_object_index)
{
	bool result = true;

	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;

		if (lightmap->bitmap_tag_index != NONE && lightmap->checksum == g_loaded_level_section->checksum)
		{
			s_lightmap_vertex_resource *resource =
				&lightmap->resources[lightmap->object_runs[lightmap_object_index].resource_index];

			result = geometry_block_touch_or_request(&resource->block);
		}
	}
	return result;
}

// Requests a structure instance's baked vertex colors. Returns true for a valid block already linked
// to a cache slot or if the loaded structure has no applicable lightmap or bitmap tag.
// @retail 0x16e8f0
bool lightmap_request_instance_colors(long instance_index)
{
	bool result = true;

	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;

		if (lightmap->bitmap_tag_index != NONE && lightmap->checksum == g_loaded_level_section->checksum)
		{
			s_lightmap_vertex_resource *resource =
				&lightmap->resources[lightmap->instance_runs[instance_index].resource_index];

			result = geometry_block_touch_or_request(&resource->block);
		}
	}
	return result;
}

// A camera command under the name that camera_command_set_defaults takes. It adds no fields.
struct s_camera_command_defaults_view : s_observer_command
{
};
CHECK_SIZE(s_camera_command_defaults_view, sizeof(s_observer_command));

// Clears a camera command and gives it the default axes and field of view.
// @retail 0x16f460
void camera_command_set_defaults(s_camera_command_defaults_view *command)
{
	memset(command, 0, sizeof(s_camera_command_defaults_view));
	command->forward = *g_real_math_forward3d;
	command->up = *g_real_math_up3d;
	command->field_of_view = g_camera_default_fov;
}

enum { k_resource_loading_wait_frame_count = 3 };

bool g_resource_loading_structure_wait_requested;
extern long g_geometry_cache_wait_frame_count;
long g_texture_cache_wait_mode;  // e_cache_wait_mode

// Starts the requested waits for geometry and textures and clears both requests. Multiplayer ignores them.
// For three frames, loads covered by the wait can also evict blocks that were in use a few frames ago.
// On the last of the three the game waits for them. A full wait takes precedence over a request for the
// structure alone.
// @retail 0x16f200
void resource_loading_start_requested_waits(void)
{
	if (g_resource_loading_structure_wait_requested)
	{
		if (g_current_game->game_mode != _game_mode_multiplayer)
		{
			g_geometry_cache_wait_mode = _cache_wait_for_structure;
			g_geometry_cache_wait_frame_count = k_resource_loading_wait_frame_count;
			g_geometry_cache_last_recovery_time = 0;
			g_texture_cache_wait_frame_count = k_resource_loading_wait_frame_count;
			g_texture_cache_wait_mode = _cache_wait_for_structure;
		}
		g_resource_loading_structure_wait_requested = false;
	}
	if (g_resource_loading_full_wait_requested)
	{
		if (g_current_game->game_mode != _game_mode_multiplayer)
		{
			g_geometry_cache_wait_mode = _cache_wait_for_everything;
			g_geometry_cache_wait_frame_count = k_resource_loading_wait_frame_count;
			g_geometry_cache_last_recovery_time = 0;
			g_texture_cache_wait_frame_count = k_resource_loading_wait_frame_count;
			g_texture_cache_wait_mode = _cache_wait_for_everything;
		}
		g_resource_loading_full_wait_requested = false;
	}
}

/* One local camera in g_camera_observer_cameras: the command it follows, the blend toward that command and the
   finished view. The blended fields from position to up form the channels, parts of the view that each have
   a blend time of their own (e_camera_channel). s_camera_observer_motion in camera_observer_motion.cpp
   lays out the same record with the target channels as one array. */
struct s_camera_observer
{
	dword signature;
	s_observer_command *command;
	s_camera_command_defaults_view target;
	bool is_awaiting_command;
	bool has_received_command;
	bool is_following_object;
	byte unused_after_is_following_object;
	s_view_setup view;  /* the view shown to the player */

	// When the camera follows an object, position, forward and up are in the object's coordinates.
	point3f position;
	vector3f offset;
	real screen_shift_x;
	real screen_shift_y;
	real distance;
	real field_of_view;
	vector3f forward;
	vector3f up;
	transform4x3f object_matrix;

	// Each channel moves along a curve. fifth to constant are its coefficients, by power of the time remaining.
	// Since that time runs down, the first derivative is the negative of velocity.
	real first_derivative[k_camera_curve_value_count];
	real second_derivative[k_camera_curve_value_count];
	real fifth[k_camera_curve_value_count];
	real fourth[k_camera_curve_value_count];
	real third[k_camera_curve_value_count];
	real second[k_camera_curve_value_count];
	real first[k_camera_curve_value_count];
	real constant[k_camera_curve_value_count];
	real delta[k_camera_curve_value_count];
	dword end_signature;
};
CHECK_SIZE(s_camera_observer, sizeof(s_camera_observer_state_view));
CHECK_OFFSET(s_camera_observer, target, 8);
CHECK_OFFSET(s_camera_observer, is_following_object, 0xb6);
CHECK_OFFSET(s_camera_observer, view, 0xb8);
CHECK_OFFSET(s_camera_observer, position, 0x10c);
CHECK_OFFSET(s_camera_observer, object_matrix, 0x14c);
CHECK_OFFSET(s_camera_observer, first_derivative, 0x180);
CHECK_OFFSET(s_camera_observer, end_signature, 0x354);

// Locates each active camera in the new structure. After play starts, a change outside a cutscene
// also requests a short wait for geometry and textures.
// @retail 0x16f120
void camera_observer_cameras_enter_level_part(void)
{
	long user_index;

	for (user_index = 0; user_index < k_local_player_limit; user_index++)
	{
		if (local_player_is_active(user_index))
		{
			// The full observer names the location stored as bytes in the shared view.
			// The inline depth is set here to match the original's code.
#pragma inline_depth(0)
			location_find_for_position(&((s_camera_observer *)g_camera_observer_cameras)[user_index].view.location,
				&((s_camera_observer *)g_camera_observer_cameras)[user_index].view.position);
#pragma inline_depth()
		}
	}
	if ((!g_cutscene_globals || !g_cutscene_globals->is_playing) && g_game_time_globals->game_time > 0)
	{
		g_resource_loading_structure_wait_requested = true;
	}
}

// Resets a view to the origin, the default axes and the default field of view.
// @retail 0x16f3c0
void camera_view_set_defaults(s_view_setup *view)
{
	view->position = *g_real_math_origin3d;
	view->location.bsp_index = g_scenario_loaded_structure;
	view->location.leaf_index = NONE;
	view->location.cluster_index = NONE;
	view->velocity = *g_real_math_zero_vector3d;
	view->forward = *g_real_math_forward3d;
	view->up = *g_real_math_up3d;
	view->field_of_view = g_camera_default_fov;
	view->screen_shift_x = 0.0f;
	view->screen_shift_y = 0.0f;
}

#define BIT_VECTOR_SIZE(count) (((count) + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift)

/* A structure's tag (s_structure_bsp_tag) with the size of its visibility table in bytes. The table has a row
   for each cluster, with one bit for every cluster that may be seen from it. A row ends on a 32-bit boundary. */
struct s_cluster_visibility_bits_view
{
	byte fields_before_visibility[0x54];
	dword cluster_visibility_bytes;
	dword *cluster_visibility;
	long portal_count;
	s_structure_portal *portals;
	byte fields_before_clusters[0x9c - 0x64];
	long cluster_count;
	s_level_cluster *clusters;
};
CHECK_OFFSET(s_cluster_visibility_bits_view, cluster_visibility, offsetof(s_structure_bsp_tag, cluster_visibility));
CHECK_OFFSET(s_cluster_visibility_bits_view, clusters, offsetof(s_structure_bsp_tag, clusters));

// Returns the row of visibility bits of a cluster with all doors shut. It lies in a second table behind the ordinary
// one. Without that table it is the ordinary row.
// @retail 0x16e150
dword *cluster_get_closed_door_visibility(s_cluster_visibility_bits_view const *structure, short cluster_index)
{
	long row_words = BIT_VECTOR_SIZE(structure->cluster_count);
	long table_words = structure->cluster_count * row_words;

	if ((dword)(table_words * (long)sizeof(dword)) < structure->cluster_visibility_bytes)
	{
		return &structure->cluster_visibility[cluster_index * row_words + table_words];
	}
	return &structure->cluster_visibility[BIT_VECTOR_SIZE(structure->cluster_count) * cluster_index];
}

/* Finds the clusters that may be visible from the starting cluster with doors in their current positions and
   writes one bit for each to output. For a cluster marked as having doors, the closed-door row supplies the
   initial view when available. Open doors reveal more clusters within the starting cluster's ordinary row. */
// @retail 0x16de20
void cluster_get_visible_clusters(short start_cluster, s_cluster_visibility_bits_view const *structure, dword *output)
{
	long count = structure->cluster_count;
	long bytes = BIT_VECTOR_SIZE(structure->cluster_count) * (long)sizeof(dword);
	dword const *ordinary_row = structure->cluster_visibility + start_cluster * BIT_VECTOR_SIZE(structure->cluster_count);
	if (structure->clusters[start_cluster].flags & k_cluster_has_doors_flag)
	{
		dword visible_through_portal[k_game_cluster_mask_words];
		dword expanded[k_game_cluster_mask_words];
		dword visited_portals[sizeof(s_machine_portal_mask) / sizeof(dword)];

		// Start with the closed-door row, or the ordinary row if there is none.
		memcpy(output, cluster_get_closed_door_visibility(structure, start_cluster), bytes);
		memcpy(expanded, output, bytes);
		memset(visited_portals, 0, BIT_VECTOR_SIZE(structure->portal_count) * sizeof(dword));

		// Each pass can reveal more clusters whose portals still need checking.
		long word_count = BIT_VECTOR_SIZE(count);
		for (;;)
		{
			s_word_bit_iterator iterator;
			iterator.count = (short)BIT_VECTOR_SIZE(count);
			iterator.index = 0;
			iterator.remaining = *output;
			iterator.words = output;
			long cluster_index;
			while (word_bit_iterator_next(&iterator, &cluster_index))
			{
				s_level_cluster const *cluster = &structure->clusters[cluster_index];
				for (long i = 0; i < cluster->portal_count; ++i)
				{
					long portal_index = cluster->portal_indices[i];
					dword bit = 1 << (portal_index & k_bit_vector_dword_mask);
					if (!(visited_portals[portal_index >> k_bit_vector_dword_shift] & bit))
					{
						s_structure_portal const *portal = &structure->portals[portal_index];
						if ((portal->flags & k_portal_has_door_flag) &&
							(((dword *)g_machine_portal_open_bits->open_bits)[portal_index >> k_bit_vector_dword_shift] & bit))
						{
							// Combine the views on both sides, within the starting cluster's normal view.
							memcpy(visible_through_portal,
								cluster_get_closed_door_visibility(structure, portal->back_cluster_index), bytes);
							dword const *other =
								cluster_get_closed_door_visibility(structure, portal->front_cluster_index);
							long j;
							for (j = word_count - 1; j >= 0; --j)
								visible_through_portal[j] |= other[j];
							for (j = word_count - 1; j >= 0; --j)
								visible_through_portal[j] &= ordinary_row[j];
							for (j = word_count - 1; j >= 0; --j)
								expanded[j] |= visible_through_portal[j];
						}
						visited_portals[portal_index >> k_bit_vector_dword_shift] |= bit;
					}
				}
			}

			// Stop as soon as another pass adds no clusters.
			if (memcmp(expanded, output, bytes) == 0)
				break;
			memcpy(output, expanded, bytes);
		}
	}
	else
		memcpy(output, ordinary_row, bytes);
}

// With a scenario and structure loaded, all_clusters lets every index except NONE pass the fog test.
// Nothing in this source sets it.
struct s_cluster_fog_flags
{
	dword unknown0 : 4;
	dword all_clusters : 1;
	dword unknown5 : 27;
};

s_cluster_fog_flags g_fog_cluster_flags;

// Returns a cluster of the structure, or NULL for NONE.
__forceinline s_level_cluster *prediction_cluster_get(s_structure_bsp_tag *structure, long index)
{
	s_level_cluster *result = NULL;
	if (index != NONE)
	{
		result = &structure->clusters[index];
	}
	return result;
}

// Returns true if the cluster has the requested fog or g_fog_cluster_flags.all_clusters is set.
// A fog tag of NONE accepts any fog reference, whether direct or through a plane.
// A cluster index of NONE and a missing scenario or structure always give false. No other index is checked.
// @retail 0x16e210
bool cluster_contains_fog(long cluster_index, long fog_tag_index)
{
	s_structure_bsp_tag *structure = g_loaded_level_section;
	s_loaded_scenario *scenario = g_scenario;
	bool result = false;

	if (scenario && structure && cluster_index != NONE)
	{
		if (TEST_FIELD_BIT(g_fog_cluster_flags.all_clusters))
		{
			result = true;
		}
		else
		{
			long reference = prediction_cluster_get(structure, cluster_index)->fog_reference;

			// fog_reference is a char. Only the low byte of the long is compared with NONE.
			if ((char)reference != NONE)
			{
				if (fog_tag_index == NONE)
				{
					result = true;
				}
				else
				{
					long palette_index;

					if (reference & k_fog_reference_plane_flag)
					{
						palette_index = structure->fog_planes[
							reference & k_fog_reference_index_mask].planar_fog_index;
					}
					else
					{
						palette_index = reference & k_fog_reference_index_mask;
					}
					if (palette_index != NONE && scenario->planar_fogs[palette_index].tag_index == fog_tag_index)
					{
						result = true;
					}
				}
			}
		}
	}
	return result;
}

#define k_camera_observer_signature 'rad!'

// Where the rotation vector starts among the 13 values of a curve row. It stands for the change of the forward
// and up axes. The ten values before it belong to the other channels.
enum
{
	k_camera_curve_rotation = 10
};

// Resets one local camera to the default view and marks it as awaiting its first command.
// Leaves the command pointer and blend derivatives intact.
// @retail 0x16f4b0
void __stdcall camera_observer_reset(void *observer_memory)
{
	s_camera_observer *observer = (s_camera_observer *)observer_memory;

	observer->forward = *g_real_math_forward3d;
	observer->up = *g_real_math_up3d;
	observer->field_of_view = g_camera_default_fov;
	camera_view_set_defaults(&observer->view);
	camera_command_set_defaults(&observer->target);
	observer->end_signature = k_camera_observer_signature;
	observer->signature = k_camera_observer_signature;
	observer->is_awaiting_command = true;
	observer->has_received_command = false;
	observer->is_following_object = false;
}

// Returns a bitmap of a tag as the texture cache takes it.
// The cache and the predictor each use their own view of an s_bitmap_element.
static inline s_bitmap_data *bitmap_group_bitmap(s_bitmap_tag *group, long bitmap_index)
{
	return (s_bitmap_data *)&group->bitmaps[bitmap_index];
}

// Requests the cluster's lightmap bitmap. Returns true if the read of its full size has finished, even if it
// brought too few bytes. For an assigned bitmap, a closed texture request pool gives false.
// Missing or mismatched lightmaps and missing bitmaps count as ready.
// @retail 0x16e7b0
bool lightmap_request_cluster_bitmap(long cluster_index)
{
	bool result = true;

	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;

		// The bitmap tag index is read separately for validation and lookup to match the original's code.
		if (*(volatile long *)&lightmap->bitmap_tag_index != NONE &&
			lightmap->checksum == g_loaded_level_section->checksum)
		{
			long bitmap_index = lightmap->cluster_bitmaps[cluster_index].bitmap_index;

			if (bitmap_index != NONE)
			{
				s_bitmap_tag *group =
					g_tag_instances[lightmap->bitmap_tag_index & k_tag_index_mask].bitmap;

				result = texture_cache_bitmap_request(bitmap_group_bitmap(group, bitmap_index));
			}
		}
	}
	return result;
}

// Requests the instance's lightmap bitmap. Returns true if the read of its full size has finished, even if it
// brought too few bytes. For an assigned bitmap, a closed texture request pool gives false.
// Missing or mismatched lightmaps and missing bitmaps count as ready.
// @retail 0x16e820
bool lightmap_request_instance_bitmap(long instance_index)
{
	bool result = true;

	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;

		// The bitmap tag index is read separately for validation and lookup to match the original's code.
		if (*(volatile long *)&lightmap->bitmap_tag_index != NONE &&
			lightmap->checksum == g_loaded_level_section->checksum)
		{
			long bitmap_index = lightmap->instance_bitmaps[instance_index].bitmap_index;

			if (bitmap_index != NONE)
			{
				s_bitmap_tag *group =
					g_tag_instances[lightmap->bitmap_tag_index & k_tag_index_mask].bitmap;

				result = texture_cache_bitmap_request(bitmap_group_bitmap(group, bitmap_index));
			}
		}
	}
	return result;
}

// Requests model geometry and returns true if all requested sections already have valid linked blocks.
// A mode without bitmaps requests only the farthest detail level of each region variant (permutation).
// Other modes request all sections.
// @retail 0x16e950
bool render_model_request_geometry(long tag_index, short mode)
{
	s_render_model_tag_view *definition =
		(s_render_model_tag_view *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	bool result = true;

	if (mode != _predicted_resources_without_bitmaps)
	{
		long section_index;

		for (section_index = 0; section_index < definition->section_count; section_index++)
		{
			s_model_section_record *section = &definition->sections[section_index];
			bool was_linked = geometry_block_touch_or_request(&section->block);

			result = result && was_linked;
		}
	}
	else
	{
		long region_index;

		for (region_index = 0; region_index < definition->region_count; region_index++)
		{
			s_render_model_region_sections *region = &definition->regions[region_index];
			long permutation_index;

			for (permutation_index = 0; permutation_index < region->permutation_count; permutation_index++)
			{
				s_model_section_record *section =
					&definition->sections[region->permutations[permutation_index].section_indices[0]];
				bool was_linked = geometry_block_touch_or_request(&section->block);

				result = result && was_linked;
			}
		}
	}
	return result;
}

// The sound cache ignores this bit, so the call asks for no load, wait or lock.
enum { k_sound_chunk_touch_only = 0x8 };

// Returns true if the cache reports a finished read for the first chunk of every sound variation
// (permutation). A read that brought too few bytes counts too. The check refreshes cached chunks' ages,
// marks finished chunks as used and starts no reads.
// @retail 0x16ea60
bool sound_first_chunks_are_loaded(long sound_tag_index)
{
	s_sound_definition *sound = (s_sound_definition *)g_tag_instances[sound_tag_index & k_tag_index_mask].bytes;
	bool result = true;
	long pitch_range_index = 0;
	long pitch_range_count = sound->pitch_range_count;

	for (; pitch_range_index < pitch_range_count; pitch_range_index++)
	{
		s_sound_pitch_range *range =
			&g_sound_globals_definition->pitch_ranges[sound->pitch_range_base + pitch_range_index];
		long permutation_count = range->permutation_count;
		long permutation_index;

		for (permutation_index = 0; permutation_index < permutation_count; permutation_index++)
		{
			s_sound_globals *tables = g_sound_globals_definition;
			s_sound_chunk *chunk =
				&tables->chunks[tables->permutations[range->first_permutation + permutation_index].first_chunk];
			dword flags = sound_cache_chunk_acquire_page(sound_tag_index, chunk, k_sound_chunk_touch_only);

			result = result && (flags & _sound_cache_read_finished_flag);
		}
	}
	return result;
}

// g_camera_observer_saved_clusters holds the structure index first, then one cluster index per local camera.
enum { k_saved_structure_and_cluster_count = 1 + k_local_player_limit };

// Resets every local camera and forgets the saved structure and clusters when a map starts.
// Asks the next camera_observer_update_all for the full prediction lists.
// @retail 0x16f0e0
void camera_observer_cameras_reset_all(void)
{
	long i;

	g_camera_observer_was_reset = true;
	for (i = 0; i < k_local_player_limit; i++)
	{
		camera_observer_reset(&g_camera_observer_cameras[i]);
	}
	for (i = 0; i < k_saved_structure_and_cluster_count; i++)
	{
		g_camera_observer_saved_clusters[i] = NONE;
	}
}

// Finds the part of a mesh that an index belongs to and the offset within that part. Each part owns a run of the
// mesh's vertex indices and strip_index is a position among them. A miss sets part_index to NONE and leaves
// part_offset alone. zero_out always gets 0.
// @retail 0x16e1b0
void geometry_part_list_find_index(long strip_index, s_geometry_part_list const *list,
	long *zero_out, long *part_index, long *part_offset)
{
	long i;

	*zero_out = 0;
	for (i = 0; i < list->count; i++)
	{
		s_geometry_part_range const *range = &list->ranges[i];

		if (range->first <= strip_index && range->first + range->count > strip_index)
		{
			*part_offset = strip_index - range->first;
			break;
		}
	}
	if (i == list->count)
	{
		*part_index = NONE;
	}
	else
	{
		*part_index = i;
	}
}

/* The kinds of resource that a tag predicts. s_predicted_resource::index selects an entry in the named tag or,
   for lighting, in the loaded structure's lightmap. Sounds and render models use only tag_index. */
enum e_predicted_resource_type
{
	_predicted_resource_bitmap,
	_predicted_resource_sound,
	_predicted_resource_render_model,
	_predicted_resource_structure_cluster,
	_predicted_resource_structure_instance,
	_predicted_resource_lightmap_object_colors,
	_predicted_resource_lightmap_instance_colors,
	_predicted_resource_lightmap_cluster_bitmap,
	_predicted_resource_lightmap_instance_bitmap
};

/* One entry of a prediction list. */
struct s_predicted_resource
{
	short type;                     /* an e_predicted_resource_type */
	short index;
	long tag_index;
};
CHECK_SIZE(s_predicted_resource, 8);

// Requests the resources selected by the mode and returns true if all selected geometry,
// lighting and sound checks pass. Lightmap bitmaps count toward the result, but ordinary
// textures can finish loading later. Sound requests only check the cache.
// @retail 0x16e5e0
bool predicted_resources_request(s_predicted_resource_block const *block, short mode)
{
	bool result = true;
	long i;

	for (i = 0; i < block->count; i++)
	{
		s_predicted_resource const *resource = &block->resources[i];
		bool counts_as_ready = true;

		switch (resource->type)
		{
		// The bitmap lookup is written out here to match the original's code.
		// Lightmap bitmap requests use bitmap_group_bitmap.
		// The mode selects a full-size fetch at raised priority, an ordinary cache request or no request.
		// Neither request waits for the texture to load.
		case _predicted_resource_bitmap:
			if (mode != _predicted_resources_without_bitmaps)
			{
				if (mode == _predicted_resources_prioritize_textures)
				{
					s_bitmap_tag *group =
						g_tag_instances[resource->tag_index & k_tag_index_mask].bitmap;

					bitmap_predict_texture((s_bitmap_data *)&group->bitmaps[resource->index]);
				}
				else
				{
					s_bitmap_tag *group =
						g_tag_instances[resource->tag_index & k_tag_index_mask].bitmap;

					texture_cache_bitmap_request((s_bitmap_data *)&group->bitmaps[resource->index]);
				}
			}
			break;

		// Sound only checks the cache. Missing geometry can start a request.
		case _predicted_resource_sound:
			counts_as_ready = sound_first_chunks_are_loaded(resource->tag_index);
			break;
		case _predicted_resource_structure_cluster:
			{
				s_structure_bsp_tag *bsp =
					(s_structure_bsp_tag *)g_tag_instances[resource->tag_index & k_tag_index_mask].bytes;
				s_level_cluster *cluster = &bsp->clusters[resource->index];

				counts_as_ready = geometry_block_touch_or_request(&cluster->section.block);
			}
			break;
		case _predicted_resource_structure_instance:
			if (mode != _predicted_resources_without_instances)
			{
				counts_as_ready = structure_bsp_request_instance_geometry(resource->tag_index, resource->index);
			}
			break;

		// Vertex lighting is needed even when the caller skips lightmap bitmaps.
		case _predicted_resource_lightmap_cluster_bitmap:
			if (mode != _predicted_resources_without_bitmaps)
			{
				counts_as_ready = lightmap_request_cluster_bitmap(resource->index);
			}
			break;
		case _predicted_resource_lightmap_instance_bitmap:
			if (mode != _predicted_resources_without_bitmaps)
			{
				counts_as_ready = lightmap_request_instance_bitmap(resource->index);
			}
			break;
		case _predicted_resource_lightmap_object_colors:
			counts_as_ready = lightmap_request_object_colors(resource->index);
			break;
		case _predicted_resource_lightmap_instance_colors:
			counts_as_ready = lightmap_request_instance_colors(resource->index);
			break;

		// Let the model choose its sections for this prediction mode.
		case _predicted_resource_render_model:
			counts_as_ready = render_model_request_geometry(resource->tag_index, mode);
			break;
		}
		result = result && counts_as_ready;
	}
	return result;
}

// Asks for a cluster's resources except instance geometry, or the geometry of an instance definition
// of the current structure.
// @retail 0x16e510
void structure_bsp_request_resources(short bsp_index, long resource_index, bool request_instance_definition)
{
	if (bsp_index == g_scenario_loaded_structure)
	{
		s_structure_bsp_tag *bsp = g_loaded_level_section;

		if (resource_index == NONE)
		{
			// NONE requests neither a cluster nor an instance definition.
		}
		else if (!request_instance_definition)
		{
			if (PIN(resource_index, 0, bsp->cluster_count - 1) == resource_index)
			{
				predicted_resources_request(&bsp->clusters[resource_index].expected_resources,
					_predicted_resources_without_instances);
			}
		}
		else
		{
			if (PIN(resource_index, 0, bsp->instance_definition_count - 1) == resource_index)
			{
				s_structure_instance_definition *definition = &bsp->instance_definitions[resource_index];

				geometry_block_touch_or_request(&definition->section.block);
			}
		}
	}
}

long g_render_model_last_requested_tag = NONE;

// Requests a render model's geometry. A section index of NONE requests all sections.
// When the model changes, also predicts its shader bitmaps and requests the light transfer
// data that holds the lighting weights for each vertex.
// @retail 0x16e330
void render_model_request_resources(long tag_index, long section_index)
{
	if (tag_index != NONE)
	{
		s_render_model_tag_view *definition =
			(s_render_model_tag_view *)g_tag_instances[tag_index & k_tag_index_mask].bytes;

		// Request the geometry even if the previous call used this same model.
		if (section_index == NONE)
		{
			long i;

			for (i = 0; i < definition->section_count; i++)
			{
				geometry_block_touch_or_request(&definition->sections[i].block);
			}
		}
		else if (PIN(section_index, 0, definition->section_count - 1) == section_index)
		{
			geometry_block_touch_or_request(&definition->sections[section_index].block);
		}

		// A shader slot can refer to a sequence, so predict every image in its bitmap tag.
		if (g_render_model_last_requested_tag != tag_index)
		{
			long material_index;

			g_render_model_last_requested_tag = tag_index;
			for (material_index = 0; material_index < definition->material_count; material_index++)
			{
				s_material_shader_reference *material = &definition->materials[material_index];

				if (material->shader_tag_index != NONE)
				{
					s_material_shader *shader =
						(s_material_shader *)g_tag_instances[material->shader_tag_index & k_tag_index_mask].bytes;
					s_material_shader_data *slots = shader->data;
					long reference_index;

					for (reference_index = 0; reference_index < slots->bitmap_count; reference_index++)
					{
						s_material_bitmap *reference = &slots->bitmaps[reference_index];

						if (reference->bitmap_tag_index != NONE)
						{
							s_bitmap_tag *group =
								g_tag_instances[reference->bitmap_tag_index & k_tag_index_mask].bitmap;
							long bitmap_index;

							for (bitmap_index = 0; bitmap_index < group->bitmap_count; bitmap_index++)
							{
								s_bitmap_predict_view *bitmap =
									(s_bitmap_predict_view *)&group->bitmaps[bitmap_index];

								// The address of a bitmap in the tag is never NULL.
								if (bitmap)
								{
									bitmap_predict_inline(bitmap, k_bitmap_fetch_load_flag |
										k_bitmap_fetch_full_size_flag | k_bitmap_fetch_raised_priority_flag);
								}
							}
						}
					}
				}
			}

			// Only the first light transfer block is requested.
			if (definition->light_transfer_count > 0)
			{
				geometry_block_touch_or_request(&definition->light_transfer->block);
			}
		}
	}
}

/* Returns the tag that a reference names, by the low 16 bits of its index. The tag group is ignored. */
static inline s_bitmap_tag *bitmap_request_get_tag(dword group_tag, long tag_index)
{
	return g_tag_instances[tag_index & k_tag_index_mask].bitmap;
}

/* A counted list of references to bitmap tags, such as the one in an item's definition. */
struct s_bitmap_tag_reference_list
{
	long count;
	s_tag_reference *entries;
};

// Asks for the textures of every bitmap named in a list of tag references.
// @retail 0x16eb20
void bitmap_references_request_textures(s_bitmap_tag_reference_list const *block)
{
	long i;

	for (i = 0; i < block->count; i++)
	{
		s_tag_reference const *entry = &block->entries[i];

		if (entry->tag_index != NONE)
		{
			s_bitmap_tag *group = bitmap_request_get_tag(entry->group_tag, entry->tag_index);
			long bitmap_index;

			for (bitmap_index = 0; bitmap_index < group->bitmap_count; bitmap_index++)
			{
				bitmap_predict_inline((s_bitmap_predict_view *)&group->bitmaps[bitmap_index], k_bitmap_fetch_load_flag);
			}
		}
	}
}

// The camera modes call this function out of line to match the original's code.
__declspec(noinline) void camera_observer_submit_command(long user_index, s_observer_command *command);

// Validates a camera command in place and keeps its pointer for the next update.
// Clears the first command's blend times and sets its blend reset flag. If it supplies a view,
// the camera takes that view when the blend advances.
// @retail 0x16f190
void camera_observer_submit_command(long user_index, s_observer_command *command)
{
	s_camera_observer *observer = &((s_camera_observer *)g_camera_observer_cameras)[user_index];

	camera_command_make_valid(command);
	observer->command = command;
	observer->is_awaiting_command = false;
	if (!observer->has_received_command)
	{
		observer->has_received_command = true;
		command->timer = 0.0f;
		observer->command->flags |= k_camera_command_resets_blend_flag;
		memset(&observer->command->channel_timers, 0, sizeof(observer->command->channel_timers));
	}
}

// Builds collision shapes for instance definitions that have collision surfaces.
// @retail 0x16e2c0
void structure_bsp_build_instance_shapes(long tag_index)
{
	s_structure_bsp_tag *definition = (s_structure_bsp_tag *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	long i;

	for (i = 0; i < definition->instance_definition_count; i++)
	{
		s_structure_instance_definition *instance_definition = &definition->instance_definitions[i];

		if (instance_definition->bsp.surface_count > 0)
		{
			// The builder takes the address of the storage as a long.
			collision_bsp_construct_shapes((long)instance_definition->shape_storage, &instance_definition->bsp);
		}
	}
}

real g_camera_observer_time_step;

// The observer's record (s_camera_observer) as the curve fitter reads it. flags, command_velocity and times
// belong to the target command. The velocity and the channel timers are flat arrays here because reaching
// them through the full command changes register allocation.
struct s_camera_observer_curves
{
	byte signature_and_command_pointer[8];
	dword flags;
	byte target_view_channels[0x4c - 0xc];
	real command_velocity[3];
	byte target_object_and_timer_settings[0x9c - 0x58];
	real times[k_camera_channel_count];
	byte command_status_flags[2];
	bool is_following_object;
	byte unused_after_is_following_object;
	byte view_channels_and_object_matrix[0x180 - 0xb8];
	real first_derivative[k_camera_curve_value_count];
	real second_derivative[k_camera_curve_value_count];
	real fifth[k_camera_curve_value_count];
	real fourth[k_camera_curve_value_count];
	real third[k_camera_curve_value_count];
	real second[k_camera_curve_value_count];
	real first[k_camera_curve_value_count];
	real constant[k_camera_curve_value_count];
	real delta[k_camera_curve_value_count];
	dword end_signature;
};
CHECK_SIZE(s_camera_observer_curves, sizeof(s_camera_observer));
CHECK_OFFSET(s_camera_observer_curves, command_velocity, 0x4c);
CHECK_OFFSET(s_camera_observer_curves, times, 0x9c);
CHECK_OFFSET(s_camera_observer_curves, delta, offsetof(s_camera_observer, delta));

// Fits a fifth-degree curve to each camera channel with more than one time step left to blend, if the command sets a
// view. A curve gives the way from the present value to the commanded one. It runs in the time that is left: at the
// full time it starts at 0 with the channel's present slope and acceleration, and at time 0 it has covered delta.
// There it ends without acceleration and with a slope of zero. Only a position in world space ends with another
// slope, the velocity that the command supplies. first_derivative is a slope over the time left, so it is minus the
// velocity of the camera. The command's velocity goes into the curve without that change of sign.
// @retail 0x16ff10
void camera_observer_fit_curves(long user_index)
{
	s_camera_observer_curves *state = (s_camera_observer_curves *)g_camera_observer_cameras + user_index;
	real *acceleration = state->second_derivative;
	real *delta = state->delta;
	real *slope = state->first_derivative;
	real *fifth = state->fifth;
	real *fourth = state->fourth;
	real *third = state->third;
	real *second = state->second;
	real *first = state->first;
	real *constant = state->constant;
	real *time = state->times;

	// Validation takes the whole target command. Each channel has one timer for all its components.
	camera_command_make_valid(&((s_camera_observer *)state)->target);
	for (short channel = 0; channel < k_camera_channel_count; ++time, ++channel)
	{
		if ((state->flags & k_camera_command_sets_view_flag) && *time > g_camera_observer_time_step)
		{
			// Fit the remaining displacement and its first two derivatives.
			real inverse = 1.0f / *time;
			real inverse2 = inverse * inverse;
			real inverse3 = inverse2 * inverse;
			real inverse4 = inverse3 * inverse;
			real inverse5 = inverse4 * inverse;
			for (short i = 0; i < g_camera_observer_curve_stride_table[channel]; ++i)
			{
				fifth[i] = acceleration[i] * inverse3 * 0.5f -
					((real)(delta[i] * inverse5 * 6.0f) + (real)(slope[i] * inverse4 * 3.0f));
				fourth[i] = delta[i] * inverse4 * 15.0f + slope[i] * inverse3 * 7.0f - acceleration[i] * inverse2;
				third[i] = acceleration[i] * inverse * 0.5f - (delta[i] * inverse3 * 10.0f + slope[i] * inverse2 * 4.0f);
				second[i] = 0.0f;
				first[i] = 0.0f;
				constant[i] = delta[i];

				// Only a world-space position takes the velocity supplied by the camera.
				if (channel == _camera_channel_position && !state->is_following_object)
				{
					real target_velocity = state->command_velocity[i];
					fifth[i] -= target_velocity * inverse4 * 3.0f;
					fourth[i] += target_velocity * inverse3 * 8.0f;
					third[i] -= target_velocity * inverse2 * 6.0f;
					first[i] += target_velocity;
				}
			}
		}

		// Skipped channels still occupy their places in each row.
		long count = g_camera_observer_curve_stride_table[channel];
		fifth += count;
		fourth += count;
		third += count;
		second += count;
		first += count;
		real *next_constant = constant + count;
		acceleration += count;
		delta += count;
		slope += count;
		constant = next_constant;
	}
}

real g_camera_observer_time_scale = 1.0f;

// Turns and scales a vector by a matrix in place. This function and the next keep the original order of the products
// in the camera blend.
PRIVATE inline void camera_observer_transform_vector(transform4x3f const *matrix, vector3f *vector)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	if (matrix->scale != 1.0f)
	{
		x *= matrix->scale;
		y *= matrix->scale;
		z *= matrix->scale;
	}
	vector->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	vector->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	vector->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

// Turns, scales and moves a point by a matrix in place.
PRIVATE inline void camera_observer_transform_point(transform4x3f const *matrix, point3f *point)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	point->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	point->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	point->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

// Camera updates use byte offsets to access observer fields to match the original's code.
#define OBSERVER_ADDRESS(field) (observer + offsetof(s_camera_observer, field))
#define OBSERVER_FIELD(type, field) (*(type *)OBSERVER_ADDRESS(field))
#define OBSERVER_ROTATION(row) \
	((vector3f *)(observer + (offsetof(s_camera_observer, row) + k_camera_curve_rotation * sizeof(real))))

#define k_maximum_carried_blend_seconds 2.0f

// Takes the submitted command as the new camera target and sets the blend time of each channel. Does so only if the
// validated command supplies a view. A channel whose old blend has more time left than the new duration keeps that
// time, but at most two seconds, unless a reset flag discards it. The durations are written into the submitted
// command, which is then copied to the target.
// Converts the view and its motion when the frame of reference changes.
// @retail 0x16f570
void __stdcall camera_observer_accept_command(long user_index)
{
	byte *observer = (byte *)&g_camera_observer_cameras[user_index];
	s_observer_command *command = OBSERVER_FIELD(s_observer_command *, command);
	real *durations = command->channel_timers;
	real *times = (real *)OBSERVER_ADDRESS(target.channel_timers);
	byte *flags = command->channel_flags;
	camera_command_make_valid(command);
	if (OBSERVER_FIELD(s_observer_command *, command)->flags & k_camera_command_sets_view_flag)
	{
		// A channel can override both the common timer and its reset flag.
		for (long remaining = k_camera_channel_count; remaining; --remaining, ++durations, ++times, ++flags)
		{
			if (*flags & k_camera_channel_has_own_timer_flag)
			{
				if (!(*flags & k_camera_channel_resets_blend_flag) && *times > *durations)
					*durations = *times > k_maximum_carried_blend_seconds ? k_maximum_carried_blend_seconds : *times;
			}
			else
			{
				command = OBSERVER_FIELD(s_observer_command *, command);
				if (*times > command->timer && !(command->flags & k_camera_command_resets_blend_flag))
					*durations = *times > k_maximum_carried_blend_seconds ? k_maximum_carried_blend_seconds : *times;
				else
					*durations = command->timer;
			}
		}

		// A change of reference frame affects both the view and its motion.
		bool was_following_object = OBSERVER_FIELD(bool, is_following_object);
		if (was_following_object ||
			(OBSERVER_FIELD(s_observer_command *, command)->flags & k_camera_command_uses_object_matrix_flag))
		{
			command = OBSERVER_FIELD(s_observer_command *, command);
			if ((char)((command->flags >> _camera_command_uses_object_matrix_bit) & 1) != was_following_object ||
				command->object_index != OBSERVER_FIELD(long, target.object_index))
			{
				// Map the old coordinates into the new object's space, or back into world space.
				transform4x3f matrix;
				// The low byte of the command flags is read again to match the original's code.
				if (*(byte volatile *)&command->flags & k_camera_command_uses_object_matrix_flag)
					matrix4x3_invert(&command->object_matrix, &matrix);
				else
					matrix = *g_real_math_identity_matrix4x3;
				if (was_following_object)
					matrix4x3_concatenate(&matrix, (transform4x3f *)OBSERVER_ADDRESS(object_matrix), &matrix);

				// Only the position moves with the origin. The axes and curve vectors just turn and scale.
				camera_observer_transform_point(&matrix, (point3f *)OBSERVER_ADDRESS(position));
				camera_observer_transform_vector(&matrix, (vector3f *)OBSERVER_ADDRESS(forward));
				camera_observer_transform_vector(&matrix, (vector3f *)OBSERVER_ADDRESS(up));
				camera_observer_transform_vector(&matrix, (vector3f *)OBSERVER_ADDRESS(first_derivative));
				camera_observer_transform_vector(&matrix, OBSERVER_ROTATION(first_derivative));
				camera_observer_transform_vector(&matrix, (vector3f *)OBSERVER_ADDRESS(second_derivative));
				camera_observer_transform_vector(&matrix, OBSERVER_ROTATION(second_derivative));
				camera_observer_transform_vector(&matrix, (vector3f *)OBSERVER_ADDRESS(delta));
				camera_observer_transform_vector(&matrix, OBSERVER_ROTATION(delta));
			}
			command = OBSERVER_FIELD(s_observer_command *, command);
			OBSERVER_FIELD(bool, is_following_object) =
				(bool)((command->flags >> _camera_command_uses_object_matrix_bit) & 1);
			if (OBSERVER_FIELD(bool, is_following_object))
				OBSERVER_FIELD(transform4x3f, object_matrix) = command->object_matrix;
		}

		// The observer counts down the timers in its own copy.
		memcpy(OBSERVER_ADDRESS(target), OBSERVER_FIELD(s_observer_command *, command),
			sizeof(s_camera_command_defaults_view));
	}
}

// Blends the camera toward its target for one time step and counts down the timers unless
// the command holds the camera. Without a target view, expired channels keep their velocity.
// @retail 0x16fe90
void camera_observer_advance(long user_index)
{
	s_camera_observer *observers = (s_camera_observer *)g_camera_observer_cameras;
	byte *observer = (byte *)&observers[user_index];
	real *time = (real *)OBSERVER_ADDRESS(target.channel_timers);
	if (!(observers[user_index].command->flags & k_camera_command_holds_blend_flag))
	{
		// The difference replaces the forward and up axes with one rotation vector.
		camera_observer_get_state_difference((real *)OBSERVER_ADDRESS(position),
			(real *)OBSERVER_ADDRESS(target.position), (real *)OBSERVER_ADDRESS(delta));
		camera_observer_fit_curves(user_index);
		camera_observer_step_acceleration(user_index);
		camera_observer_step_velocity(user_index);
		camera_observer_step_state(user_index);
		long remaining = k_camera_channel_count;
		do
		{
			real seconds_left = *time - g_camera_observer_time_step;
			*time++ = seconds_left > 0.0f ? seconds_left : 0.0f;
		}
		while (--remaining);
	}
}

#define k_obstructed_camera_distance_fraction 0.9f

enum { k_first_person_user_adjusted_flag = 1 << _first_person_user_has_adjustment_bit };

// Moves the finished view by first-person motion and camera shake. If an obstruction is in the way, the camera
// travels only a part of the distance to it, unless the command ignores walls.
// @retail 0x16ebf0
void camera_observer_apply_effects(long user_index)
{
	transform4x3f adjustment = *g_real_math_identity_matrix4x3;
	byte *observer = (byte *)g_camera_observer_cameras + user_index * (long)sizeof(s_camera_observer);

	// The primary weapon can move the first-person view. Camera shake can move scripted views too.
	if (user_index != NONE)
	{
		// In first person the weapon's adjustment node can move the camera.
		if (camera_get_view_type(user_index) == _camera_view_first_person)
		{
			s_first_person_user *user = TABLE_ENTRY(s_first_person_user, g_first_person_users, user_index);
			if (user->adjustment_node_index != NONE && (user->flags & k_first_person_user_adjusted_flag))
				matrix4x3_concatenate(&adjustment, &user->adjustment, &adjustment);
		}

		// Pausing an active game stops camera shake.
		s_game_time_globals *game_time = g_game_time_globals;
		if (!game_time->active || !game_time->is_paused)
		{
			switch (camera_get_view_type(user_index))
			{
			case _camera_view_first_person:
			case _camera_view_scripted:
				{
					// The function pointer preserves the calling convention for the motion callback.
					void (__stdcall *const adjust_view)(long, transform4x3f *) = camera_effects_apply_motion;
					adjust_view(user_index, &adjustment);
				}
				break;
			}
		}
	}

	// The adjustment moves and rotates the camera in view space.
	vector3f forward = OBSERVER_FIELD(vector3f, view.forward);
	point3f *original_position = (point3f *)OBSERVER_ADDRESS(view.position);
	vector3f up = OBSERVER_FIELD(vector3f, view.up);
	transform4x3f matrix;
	matrix.scale = 1.0f;
	cross3f(&up, &forward, &matrix.left);
	matrix.forward = OBSERVER_FIELD(vector3f, view.forward);
	matrix.up = OBSERVER_FIELD(vector3f, view.up);
	matrix.position = *original_position;
	matrix4x3_concatenate(&matrix, &adjustment, &matrix);
	forward = matrix.forward;
	up = matrix.up;
	point3f point = matrix.position;

	// Normalize both axes if needed. Use the default orientation if they still lack unit length
	// or are not perpendicular to each other.
	if (!vectors_are_orthonormal(&forward, &up))
	{
		vector3f_normalize_or_default(&forward, g_real_math_forward3d);
		// Both axes use forward as their fallback before the pair is checked again.
		vector3f_normalize_or_default(&up, g_real_math_forward3d);
		if (!vectors_are_orthonormal(&forward, &up))
		{
			forward = *g_real_math_forward3d;
			up = *g_real_math_up3d;
		}
	}

	// Ignore fog planes if the moved camera is already in a fog that has a material. It is in the fog if the fog fills
	// the cluster or if the camera is behind the fog plane. The material comes from the fog plane at the reference's
	// index, even if the fog fills the cluster and the index names a planar fog of the scenario.
	if (!(OBSERVER_FIELD(dword, target.flags) & k_camera_command_ignores_walls_flag))
	{
		s_location location;
		location_find_for_position(&location, &point);
		bool exclude_fog_planes = false;
		if (location.cluster_index != NONE)
		{
			s_structure_bsp_tag *structure = g_loaded_level_section;
			s_level_cluster *cluster = &structure->clusters[location.cluster_index];
			if (cluster->fog_reference != NONE)
			{
				s_bsp_fog_plane *fog_plane =
					&structure->fog_planes[cluster->fog_reference & k_fog_reference_index_mask];
				if (fog_plane->material_type != NONE)
				{
					exclude_fog_planes = !(cluster->fog_reference & k_fog_reference_plane_flag) ||
						plane_distance_to_point(&fog_plane->plane, &point) < 0.0f;
				}
			}
		}

		// The camera stops short of the obstruction.
		real fraction;
		if (camera_trace_obstruction(original_position, &point, &fraction, exclude_fog_planes))
		{
			real amount = fraction * k_obstructed_camera_distance_fraction;
			real_point3d_set(&point,
				original_position->x * (1.0f - amount) + point.x * amount,
				original_position->y * (1.0f - amount) + point.y * amount,
				original_position->z * (1.0f - amount) + point.z * amount);
		}
	}

	// Outside cutscenes, the observer also predicts resources from the adjusted position.
	OBSERVER_FIELD(point3f, view.position) = point;
	OBSERVER_FIELD(vector3f, view.forward) = forward;
	OBSERVER_FIELD(vector3f, view.up) = up;
}

#undef OBSERVER_ROTATION
#undef OBSERVER_FIELD
#undef OBSERVER_ADDRESS

enum { k_structure_root_node = 0 };

// Tells whether a local user slot has a player.
static inline bool local_user_exists(long user_index)
{
	return g_local_player_assignments->players_by_user[user_index] != NONE;
}

// Finds the leaf and cluster of the level that a point lies in, as location_find_for_position does.
// The camera update inlines the location lookup to match the original's code.
// Entering a level part calls location_find_for_position out of line.
static inline void camera_observer_find_location(s_location *location, point3f *point)
{
	if (g_scenario_loaded_structure == NONE)
	{
		// Without a structure its index is NONE, which serves for the cluster too.
		location->cluster_index = g_scenario_loaded_structure;
		location->bsp_index = g_scenario_loaded_structure;
		location->leaf_index = NONE;
	}
	else
	{
		long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, k_structure_root_node, point);
		location->leaf_index = leaf_index;
		location->cluster_index = leaf_index != NONE ?
			g_loaded_level_section->leaves[leaf_index].cluster_index : NONE;
		location->bsp_index = g_scenario_loaded_structure;
	}
}

/* Moves the camera of each local player for one frame and requests what it may show next. Each camera takes its
   command, advances the blend, builds the view and applies the camera effects.
   Then, outside cutscenes, the cluster that the camera ended up in selects the resources. The first update after
   a reset of all cameras requests the full lists of that cluster and of all clusters potentially visible from it.
   Later updates
   skip bitmaps and request the camera's own cluster. They search through portals from clusters seen in the last
   draw for unseen clusters that are potentially visible.
   A cutscene uses up the reset without these requests. Building the view can make requests of its own
   (camera_observer_build_view), in cutscenes too. */
// @retail 0x16f280
void __stdcall camera_observer_update_all(real elapsed_seconds)
{
	long user_index;

	g_camera_observer_time_step = g_camera_observer_time_scale * elapsed_seconds;
	for (user_index = 0; user_index < k_local_player_limit; user_index++)
	{
		bool available = false;

		if (user_index != NONE)
			available = local_user_exists(user_index);
		if (available)
		{
			s_camera_observer *observer = &((s_camera_observer *)g_camera_observer_cameras)[user_index];
			short cluster_index;

			// A zero time step still takes a new command but leaves the blend where it is.
			observer->is_awaiting_command = true;
			camera_observer_accept_command(user_index);
			if (g_camera_observer_time_step != 0.0f)
			{
				camera_observer_advance(user_index);
			}
			camera_observer_build_view(user_index);
			camera_observer_apply_effects(user_index);

			// Predict from the position after camera effects and obstruction checks.
			s_location location;
			camera_observer_find_location(&location, &observer->view.position);
			cluster_index = location.cluster_index;
			if (!g_cutscene_globals || !g_cutscene_globals->is_playing)
			{
				if (g_camera_observer_was_reset)
				{
					if (cluster_index != NONE)
					{
						cluster_predict_visible_resources(cluster_index);
					}
				}
				else
				{
					cluster_predict_adjacent_resources(cluster_index);
				}
			}
		}
	}
	g_camera_observer_was_reset = false;
}
