// @flags /O2 /arch:SSE /Gr
// Local cameras blend between commands and use their positions to predict which resources to load.
// Cluster visibility and tag references guide requests for geometry, lighting, textures and sounds.

#include "projection_storage.h"
#include "first_person_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "real_math_types.h"
#include "geometry_cache.h"
#include "sound_cache.h"
#include "bitmap_texture_fetch.h"

#include <string.h>
#include "vector_products.h"

bool geometry_block_touch_or_request(s_geometry_block_info *block);

extern dword g_geometry_cache_memory;
extern vector3f *g_real_math_up3d;

struct s_lightmap_color_block
{
	byte unknown00[0xc];
	s_geometry_block_info block;
	byte unknown_end[0x38 - 0xc - sizeof(s_geometry_block_info)];
};

struct s_lightmap_color_reference
{
	word unknown0;
	word cluster_index;
	byte unknown4[8];
};

/* Each structure lightmap bitmap reference occupies four bytes. */
struct s_lightmap_bitmap_reference
{
	short bitmap_index;
	byte unknown2[2];
};

struct s_lightmap_resources_view
{
	byte unknown00[4];
	long checksum;
	byte unknown08[0x1c - 0x8];
	long bitmap_tag_index;
	byte unknown20[0x2c - 0x20];
	s_lightmap_bitmap_reference *cluster_bitmaps;
	byte unknown30[0x40 - 0x30];
	long cluster_count;
	s_lightmap_color_block *clusters;
	byte unknown48[4];
	s_lightmap_bitmap_reference *instance_bitmaps;
	byte unknown50[4];
	s_lightmap_color_reference *instance_color_references;
	byte unknown58[0x64 - 0x58];
	s_lightmap_color_reference *object_color_references;
};

struct s_structure_bsp_checksum_view
{
	byte unknown0[8];
	long checksum;
};

/* The geometry block begins at offset 0x28 and its section data at offset 0x50. */
struct s_structure_geometry_resource
{
	byte unknown00[0x28];
	s_geometry_block_info block;
	byte unknown_pad[0x50 - 0x28 - sizeof(s_geometry_block_info)];
	long value;
};

__declspec(noinline) long structure_geometry_get_sections(s_structure_geometry_resource *resource);

// Returns the sections directly when the geometry cache is absent. With a cache, returns zero
// if the block is unavailable.
// @retail 0x16e290
long structure_geometry_get_sections(s_structure_geometry_resource *resource)
{
	long result = 0;

	if (!g_geometry_cache_memory || geometry_cache_block_acquire(&resource->block, 0))
	{
		result = resource->value;
	}
	return result;
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

struct s_instance_geometry_definition_view
{
	byte unknown00[0x28];
	s_geometry_block_info block;
	byte unknown_pad[0xc8 - 0x28 - sizeof(s_geometry_block_info)];
};

struct s_structure_instance_view
{
	byte unknown00[0x34];
	short section_index;
	byte unknown36[0x58 - 0x36];
};

struct s_structure_instance_lists_view
{
	byte unknown000[0x13c];
	s_instance_geometry_definition_view *sections;
	byte unknown140[4];
	s_structure_instance_view *permutations;
};

// Requests the instance's geometry and returns true if it was already linked to a cache block.
// @retail 0x16e770
bool structure_bsp_request_instance_geometry(long render_model_index, long permutation_index)
{
	s_structure_instance_lists_view *render_model = (s_structure_instance_lists_view *)g_tag_instances[render_model_index & 0xffff].bytes;
	s_instance_geometry_definition_view *section = &render_model->sections[render_model->permutations[permutation_index].section_index];

	return geometry_block_touch_or_request(&section->block);
}

// Requests the object's vertex colors. Missing or mismatched lightmaps count as ready.
// @retail 0x16e890
bool lightmap_request_object_colors(long index)
{
	bool result = true;

	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_lightmap_resources_view *bsp = g_level_baked_lighting->bsp;

		if (bsp->bitmap_tag_index != NONE && bsp->checksum == ((s_structure_bsp_checksum_view *)g_loaded_level_section)->checksum)
		{
			s_lightmap_color_block *cluster = &bsp->clusters[bsp->object_color_references[index].cluster_index];

			result = geometry_block_touch_or_request(&cluster->block);
		}
	}
	return result;
}

// Requests the instance's vertex colors from the cluster named by its lightmap reference.
// @retail 0x16e8f0
bool lightmap_request_instance_colors(long index)
{
	bool result = true;

	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_lightmap_resources_view *bsp = g_level_baked_lighting->bsp;

		if (bsp->bitmap_tag_index != NONE && bsp->checksum == ((s_structure_bsp_checksum_view *)g_loaded_level_section)->checksum)
		{
			s_lightmap_color_block *cluster = &bsp->clusters[bsp->instance_color_references[index].cluster_index];

			result = geometry_block_touch_or_request(&cluster->block);
		}
	}
	return result;
}

struct s_camera_command_defaults_view
{
	byte unknown00[0x28];
	real scale;
	vector3f forward;
	vector3f up;
	byte unknown44[0xac - 0x44];
};

extern real g_camera_default_fov;

// Clears a camera command and gives it the default axes and field of view.
// @retail 0x16f460
void camera_command_set_defaults(s_camera_command_defaults_view *state)
{
	memset(state, 0, sizeof(s_camera_command_defaults_view));
	state->forward = *g_real_math_forward3d;
	state->up = *g_real_math_up3d;
	state->scale = g_camera_default_fov;
}

bool g_resource_loading_structure_wait_requested;
extern byte g_resource_loading_full_wait_requested;
extern long g_geometry_cache_wait_frame_count;
extern long g_geometry_cache_wait_mode;
extern long g_geometry_cache_last_recovery_time;
extern long g_texture_cache_wait_frame_count;
long g_texture_cache_wait_mode;

// Outside multiplayer, a request gives geometry and texture loads priority for three frames.
// The last frame waits for the selected loads.
// A full wait takes precedence when both requests are pending.
// @retail 0x16f200
void resource_loading_start_requested_waits(void)
{
	if (g_resource_loading_structure_wait_requested)
	{
		if (g_current_game_options->state != 2)
		{
			g_geometry_cache_wait_mode = 1;
			g_geometry_cache_wait_frame_count = 3;
			g_geometry_cache_last_recovery_time = 0;
			g_texture_cache_wait_frame_count = 3;
			g_texture_cache_wait_mode = 1;
		}
		g_resource_loading_structure_wait_requested = false;
	}
	if (g_resource_loading_full_wait_requested)
	{
		if (g_current_game_options->state != 2)
		{
			g_geometry_cache_wait_mode = 0;
			g_geometry_cache_wait_frame_count = 3;
			g_geometry_cache_last_recovery_time = 0;
			g_texture_cache_wait_frame_count = 3;
			g_texture_cache_wait_mode = 0;
		}
		g_resource_loading_full_wait_requested = false;
	}
}

struct s_location;
void location_find_for_position(s_location *location, point3f const *point);

struct s_cutscene_running_view
{
	byte unknown0[5];
	bool active;
};

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

bool local_player_is_active(long local_player_index);

// Locates each active camera in the new structure. After play starts, a change outside a cutscene
// also requests a short wait for geometry and textures.
// @retail 0x16f120
void camera_observer_cameras_enter_level_part(void)
{
	long user_index;

	for (user_index = 0; user_index < 4; user_index++)
	{
		if (local_player_is_active(user_index))
		{
			// The inline depth is set here to match the original's code.
#pragma inline_depth(0)
			location_find_for_position((s_location *)g_camera_observer_cameras[user_index].state.location, &g_camera_observer_cameras[user_index].state.position);
#pragma inline_depth()
		}
	}
	if ((!g_cutscene_globals || !((s_cutscene_running_view *)g_cutscene_globals)->active) && g_game_time_globals->game_time > 0)
	{
		g_resource_loading_structure_wait_requested = true;
	}
}

struct s_camera_view_defaults
{
	point3f position;
	long leaf_index;
	short cluster_index;
	short bsp_index;
	vector3f velocity;
	vector3f forward;
	vector3f up;
	real scale;
	byte unknown3c[4];
	real scale_x;
	real scale_y;
};

extern point3f *g_real_math_origin3d;
extern vector3f *g_real_math_zero_vector3d;

// Resets a view to the origin, the default axes and the default field of view.
// @retail 0x16f3c0
void camera_view_set_defaults(s_camera_view_defaults *state)
{
	state->position = *g_real_math_origin3d;
	state->bsp_index = g_scenario_loaded_structure;
	state->leaf_index = NONE;
	state->cluster_index = NONE;
	state->velocity = *g_real_math_zero_vector3d;
	state->forward = *g_real_math_forward3d;
	state->up = *g_real_math_up3d;
	state->scale = g_camera_default_fov;
	state->scale_x = 0.0f;
	state->scale_y = 0.0f;
}

struct s_visibility_portal_view
{
	short first_cluster;
	short second_cluster;
	byte unknown04[0x18 - 4];
	dword flags;
	byte unknown1c[0x24 - 0x1c];
};

struct s_visibility_cluster_view
{
	byte unknown00[0x80];
	dword flags;
	byte unknown84[8];
	long portal_count;
	short *portals;
	byte unknown94[0xb0 - 0x94];
};

/* Each visibility row has one bit per cluster and ends on a 32-bit boundary. */
struct s_cluster_visibility_bits_view
{
	byte unknown00[0x54];
	dword size;
	dword *bits;
	long portal_count;
	s_visibility_portal_view *portals;
	byte unknown64[0x9c - 0x64];
	long count;
	s_visibility_cluster_view *clusters;
};

// Uses the second table for closed doors if present. Otherwise it returns the ordinary visibility row.
// @retail 0x16e150
dword *cluster_get_closed_door_visibility(s_cluster_visibility_bits_view const *table, short index)
{
	long row_words = (table->count + 31) >> 5;
	long table_words = table->count * row_words;

	if ((dword)(table_words * 4) < table->size)
	{
		return &table->bits[index * row_words + table_words];
	}
	return &table->bits[((table->count + 31) >> 5) * index];
}

struct s_word_bit_iterator
{
	short count;
	short index;
	dword remaining;
	dword const *words;
};

bool word_bit_iterator_next(s_word_bit_iterator *iterator, long *out);

/* For clusters with flag 2, start with doors shut and add visibility through open portals with flag 4.
   Repeat until no more clusters appear, keeping only those in the starting cluster's ordinary row. */
// @retail 0x16de20
void cluster_get_visible_clusters(short index, s_cluster_visibility_bits_view const *table, dword *output)
{
	long count = table->count;
	long bytes = ((table->count + 31) >> 5) * 4;
	dword const *base = table->bits + index * ((table->count + 31) >> 5);
	if (table->clusters[index].flags & 2)
	{
		dword portal_bits[16];
		dword expanded[16];
		dword visited[16];
		memcpy(output, cluster_get_closed_door_visibility(table, index), bytes);
		memcpy(expanded, output, bytes);
		memset(visited, 0, ((table->portal_count + 31) >> 5) * sizeof(dword));
		long word_count = (count + 31) >> 5;
		for (;;)
		{
			s_word_bit_iterator iterator;
			iterator.count = (short)((count + 31) >> 5);
			iterator.index = 0;
			iterator.remaining = *output;
			iterator.words = output;
			long cluster_index;
			while (word_bit_iterator_next(&iterator, &cluster_index))
			{
				s_visibility_cluster_view const *cluster = &table->clusters[cluster_index];
				for (long i = 0; i < cluster->portal_count; ++i)
				{
					long portal_index = cluster->portals[i];
					dword bit = 1 << (portal_index & 31);
					if (!(visited[portal_index >> 5] & bit))
					{
						s_visibility_portal_view const *portal = &table->portals[portal_index];
						if ((portal->flags & 4) && (((dword *)g_machine_portal_open_bits)[portal_index >> 5] & bit))
						{
							memcpy(portal_bits, cluster_get_closed_door_visibility(table, portal->first_cluster), bytes);
							dword const *other = cluster_get_closed_door_visibility(table, portal->second_cluster);
							long j;
							for (j = word_count - 1; j >= 0; --j)
								portal_bits[j] |= other[j];
							for (j = word_count - 1; j >= 0; --j)
								portal_bits[j] &= base[j];
							for (j = word_count - 1; j >= 0; --j)
								expanded[j] |= portal_bits[j];
						}
						visited[portal_index >> 5] |= bit;
					}
				}
			}
			if (memcmp(expanded, output, bytes) == 0)
				break;
			memcpy(output, expanded, bytes);
		}
	}
	else
		memcpy(output, base, bytes);
}

/* Bit 4 makes every valid cluster pass the fog test. */
struct s_cluster_fog_flags
{
	dword unknown0 : 4;
	dword all_clusters : 1;
	dword unknown5 : 27;
};

s_cluster_fog_flags g_fog_cluster_flags;

struct s_cluster_fog_reference_view
{
	byte unknown00[0x70];
	char cluster_reference;
	byte unknown71[0xb0 - 0x71];
};

struct s_fog_plane_index_view
{
	short index;
	byte unknown02[0x18 - 2];
};

struct s_structure_fog_planes_view
{
	byte unknown00[0x68];
	s_fog_plane_index_view *references;
	byte unknown6c[0xa0 - 0x6c];
	s_cluster_fog_reference_view *clusters;
};

struct s_scenario_fog_entry
{
	byte unknown00[8];
	long value;
	byte unknown0c[4];
};

struct s_cluster_fog_palette_view
{
	byte unknown000[0x34c];
	s_scenario_fog_entry *sources;
};

__forceinline s_cluster_fog_reference_view *prediction_cluster_get(s_structure_fog_planes_view *match, long index)
{
	s_cluster_fog_reference_view *result = NULL;
	if (index != NONE)
	{
		result = &match->clusters[index];
	}
	return result;
}

// A value of NONE accepts any fog. The high bit of a fog reference selects a plane lookup
// instead of a direct index into the scenario palette.
// @retail 0x16e210
bool cluster_contains_fog(long cluster_index, long value)
{
	s_structure_fog_planes_view *match = (s_structure_fog_planes_view *)g_loaded_level_section;
	s_cluster_fog_palette_view *globals = (s_cluster_fog_palette_view *)g_scenario;
	bool result = false;

	if (globals && match && cluster_index != NONE)
	{
		if (TEST_FIELD_BIT(g_fog_cluster_flags.all_clusters))
		{
			result = true;
		}
		else
		{
			long reference = prediction_cluster_get(match, cluster_index)->cluster_reference;

			if ((char)reference != NONE)
			{
				if (value == NONE)
				{
					result = true;
				}
				else
				{
					long index;

					if (reference & 0x80)
					{
						index = match->references[reference & 0x7f].index;
					}
					else
					{
						index = reference & 0x7f;
					}
					if (index != NONE && globals->sources[index].value == value)
					{
						result = true;
					}
				}
			}
		}
	}
	return result;
}

/* Each local player has a 0x358-byte entry in g_camera_observer_cameras. */
struct s_camera_observer
{
	dword signature;
	byte unknown004[4];
	s_camera_command_defaults_view view;
	byte is_awaiting_command;
	bool has_received_command;
	bool is_following_object;
	byte unknown0b7;
	s_camera_view_defaults state;
	byte unknown100[0x130 - 0x100];
	real scale;
	vector3f forward;
	vector3f up;
	byte unknown14c[0x354 - 0x14c];
	dword end_signature;
};

// Resets the camera of one local player to the default view with no command yet.
// @retail 0x16f4b0
void __stdcall camera_observer_reset(void *player_)
{
	s_camera_observer *player = (s_camera_observer *)player_;

	player->forward = *g_real_math_forward3d;
	player->up = *g_real_math_up3d;
	player->scale = g_camera_default_fov;
	camera_view_set_defaults(&player->state);
	camera_command_set_defaults(&player->view);
	player->end_signature = 'rad!';
	player->signature = 'rad!';
	player->is_awaiting_command = 1;
	player->has_received_command = false;
	player->is_following_object = false;
}

/* Bitmap records in a tag occupy 0x74 bytes each. */
struct s_bitmap_data;

struct s_bitmap_tag_bitmaps_view
{
	byte unknown00[0x48];
	byte *bitmaps;
};

bool texture_cache_bitmap_request(s_bitmap_data *bitmap);

static inline s_bitmap_data *bitmap_group_bitmap(s_bitmap_tag_bitmaps_view *group, long bitmap_index)
{
	return (s_bitmap_data *)(group->bitmaps + bitmap_index * 0x74);
}

// Requests the cluster bitmap. An absent bitmap reference or a mismatched lightmap counts as ready.
// @retail 0x16e7b0
bool lightmap_request_cluster_bitmap(long index)
{
	bool result = true;

	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_lightmap_resources_view *bsp = g_level_baked_lighting->bsp;

		if (*(volatile long *)&bsp->bitmap_tag_index != NONE && bsp->checksum == ((s_structure_bsp_checksum_view *)g_loaded_level_section)->checksum)
		{
			long bitmap_index = bsp->cluster_bitmaps[index].bitmap_index;

			if (bitmap_index != NONE)
			{
				s_bitmap_tag_bitmaps_view *group = (s_bitmap_tag_bitmaps_view *)g_tag_instances[bsp->bitmap_tag_index & 0xffff].bytes;

				result = texture_cache_bitmap_request(bitmap_group_bitmap(group, bitmap_index));
			}
		}
	}
	return result;
}

// Requests the instance bitmap only when the lightmap matches the current structure.
// @retail 0x16e820
bool lightmap_request_instance_bitmap(long index)
{
	bool result = true;

	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_lightmap_resources_view *bsp = g_level_baked_lighting->bsp;

		if (*(volatile long *)&bsp->bitmap_tag_index != NONE && bsp->checksum == ((s_structure_bsp_checksum_view *)g_loaded_level_section)->checksum)
		{
			long bitmap_index = bsp->instance_bitmaps[index].bitmap_index;

			if (bitmap_index != NONE)
			{
				s_bitmap_tag_bitmaps_view *group = (s_bitmap_tag_bitmaps_view *)g_tag_instances[bsp->bitmap_tag_index & 0xffff].bytes;

				result = texture_cache_bitmap_request(bitmap_group_bitmap(group, bitmap_index));
			}
		}
	}
	return result;
}

struct s_render_model_section_block_view
{
	byte unknown00[0x38];
	s_geometry_block_info block;
};

struct s_render_model_permutation_section_view
{
	byte unknown00[4];
	short section_index;
	byte unknown06[0x10 - 6];
};

struct s_render_model_region_sections_view
{
	byte unknown00[8];
	long part_count;
	s_render_model_permutation_section_view *parts;
};

struct s_render_model_geometry_view
{
	byte unknown00[0x1c];
	long group_count;
	s_render_model_region_sections_view *groups;
	long section_count;
	s_render_model_section_block_view *sections;
};

// Mode 1 requests only the first section of each permutation. Other modes request every section.
// @retail 0x16e950
bool render_model_request_geometry(long tag_index, short mode)
{
	s_render_model_geometry_view *definition = (s_render_model_geometry_view *)g_tag_instances[tag_index & 0xffff].bytes;
	bool result = true;

	if (mode != 1)
	{
		long section_index;

		for (section_index = 0; section_index < definition->section_count; section_index++)
		{
			s_render_model_section_block_view *section = &definition->sections[section_index];
			bool loaded = geometry_block_touch_or_request(&section->block);

			result = result && loaded;
		}
	}
	else
	{
		long group_index;

		for (group_index = 0; group_index < definition->group_count; group_index++)
		{
			s_render_model_region_sections_view *group = &definition->groups[group_index];
			long part_index;

			for (part_index = 0; part_index < group->part_count; part_index++)
			{
				s_render_model_section_block_view *section = &definition->sections[group->parts[part_index].section_index];
				bool loaded = geometry_block_touch_or_request(&section->block);

				result = result && loaded;
			}
		}
	}
	return result;
}

struct s_sound_pitch_range_permutations_view
{
	byte unknown00[8];
	short first_permutation;
	short permutation_count;
};

struct s_sound_permutation_chunk_view
{
	byte unknown00[0xc];
	short first_chunk;
	byte unknown0e[2];
};

struct s_sound_chunk_tables_view
{
	byte unknown00[0x24];
	s_sound_pitch_range_permutations_view *pitch_ranges;
	byte unknown28[4];
	s_sound_permutation_chunk_view *permutations;
	byte unknown30[0x44 - 0x30];
	s_sound_chunk *chunks;
};

struct s_sound_pitch_range_list_view
{
	byte unknown00[8];
	short first_pitch_range;
	char pitch_range_count;
};

struct s_sound_globals;
extern s_sound_globals *g_sound_globals_definition;

// Checks whether the first chunk of every sound permutation is loaded. The cache ignores flag 8,
// so the call touches existing entries without starting reads for missing chunks.
// @retail 0x16ea60
bool sound_request_first_chunks(long sound_index)
{
	s_sound_pitch_range_list_view *sound = (s_sound_pitch_range_list_view *)g_tag_instances[sound_index & 0xffff].bytes;
	bool result = true;
	long pitch_range_index = 0;
	long pitch_range_count = sound->pitch_range_count;

	for (; pitch_range_index < pitch_range_count; pitch_range_index++)
	{
		s_sound_pitch_range_permutations_view *permutation_set = &((s_sound_chunk_tables_view *)g_sound_globals_definition)->pitch_ranges[sound->first_pitch_range + pitch_range_index];
		long permutation_count = permutation_set->permutation_count;
		long permutation_index;

		for (permutation_index = 0; permutation_index < permutation_count; permutation_index++)
		{
			s_sound_chunk_tables_view *tables = (s_sound_chunk_tables_view *)g_sound_globals_definition;
			s_sound_chunk *chunk = &tables->chunks[tables->permutations[permutation_set->first_permutation + permutation_index].first_chunk];
			dword flags = sound_cache_chunk_acquire_page(sound_index, chunk, 8);

			result = result && (flags & 2);
		}
	}
	return result;
}

extern byte g_camera_observer_was_reset;
void __stdcall camera_observer_reset(void *player_);

// Resets the camera of every local player and forgets their clusters when a map starts.
// @retail 0x16f0e0
void camera_observer_cameras_reset_all(void)
{
	long i;

	g_camera_observer_was_reset = 1;
	for (i = 0; i < 4; i++)
	{
		camera_observer_reset(&g_camera_observer_cameras[i]);
	}
	for (i = 0; i < 5; i++)
	{
		g_camera_observer_saved_clusters[i] = NONE;
	}
}

/* Each geometry part describes an index range in a 0x48-byte record. */
struct s_geometry_part_range
{
	byte unknown00[6];
	word first;
	word count;
	byte unknown0a[0x48 - 0xa];
};

struct s_geometry_part_list
{
	long count;
	s_geometry_part_range *ranges;
};

// Reports the matching part and the offset within it. A miss sets the part to NONE and leaves offset alone.
// @retail 0x16e1b0
void geometry_part_list_find_index(long value, s_geometry_part_list const *list, long *unknown, long *range_index, long *offset)
{
	long i;

	*unknown = 0;
	for (i = 0; i < list->count; i++)
	{
		s_geometry_part_range const *range = &list->ranges[i];

		if (range->first <= value && range->first + range->count > value)
		{
			*offset = value - range->first;
			break;
		}
	}
	if (i == list->count)
	{
		*range_index = NONE;
	}
	else
	{
		*range_index = i;
	}
}

/* Each predicted resource takes eight bytes in the tag. */
struct s_predicted_resource
{
	short type;
	short index;
	long tag_index;
};

struct s_predicted_resource_block
{
	long count;
	s_predicted_resource *resources;
};

/* Structure clusters occupy 0xb0 bytes each. */
struct s_structure_cluster_geometry_view
{
	byte unknown00[0x28];
	s_geometry_block_info block;
	byte unknown4c[0xb0 - 0x28 - sizeof(s_geometry_block_info)];
};

struct s_structure_bsp_geometry_view
{
	byte unknown00[0xa0];
	s_structure_cluster_geometry_view *clusters;
};

// Mode 1 skips bitmaps, mode 2 predicts ordinary textures and mode 3 skips instance geometry.
// Ordinary texture requests do not affect the result. All other requested resources must be ready.
// @retail 0x16e5e0
bool predicted_resources_request(s_predicted_resource_block const *block, short mode)
{
	bool result = true;
	long i;

	for (i = 0; i < block->count; i++)
	{
		s_predicted_resource const *resource = &block->resources[i];
		bool loaded = true;

		switch (resource->type)
		{
		case 0:
			if (mode != 1)
			{
				if (mode == 2)
				{
					s_bitmap_tag_bitmaps_view *group = (s_bitmap_tag_bitmaps_view *)g_tag_instances[resource->tag_index & 0xffff].bytes;

					bitmap_predict_texture((s_bitmap_data *)(group->bitmaps + resource->index * 0x74));
				}
				else
				{
					s_bitmap_tag_bitmaps_view *group = (s_bitmap_tag_bitmaps_view *)g_tag_instances[resource->tag_index & 0xffff].bytes;

					texture_cache_bitmap_request((s_bitmap_data *)(group->bitmaps + resource->index * 0x74));
				}
			}
			break;
		case 1:
			loaded = sound_request_first_chunks(resource->tag_index);
			break;
		case 3:
			{
				s_structure_bsp_geometry_view *bsp = (s_structure_bsp_geometry_view *)g_tag_instances[resource->tag_index & 0xffff].bytes;
				s_structure_cluster_geometry_view *cluster = &bsp->clusters[resource->index];

				loaded = geometry_block_touch_or_request(&cluster->block);
			}
			break;
		case 4:
			if (mode != 3)
			{
				loaded = structure_bsp_request_instance_geometry(resource->tag_index, resource->index);
			}
			break;
		case 7:
			if (mode != 1)
			{
				loaded = lightmap_request_cluster_bitmap(resource->index);
			}
			break;
		case 8:
			if (mode != 1)
			{
				loaded = lightmap_request_instance_bitmap(resource->index);
			}
			break;
		case 5:
			loaded = lightmap_request_object_colors(resource->index);
			break;
		case 6:
			loaded = lightmap_request_instance_colors(resource->index);
			break;
		case 2:
			loaded = render_model_request_geometry(resource->tag_index, mode);
			break;
		}
		result = result && loaded;
	}
	return result;
}

struct s_structure_cluster_resources_view
{
	byte unknown00[0x84];
	s_predicted_resource_block preload_requests;
	byte unknown8c[0xb0 - 0x8c];
};

struct s_structure_bsp_resources_view
{
	byte unknown000[0x9c];
	long cluster_count;
	s_structure_cluster_resources_view *clusters;
	byte unknown0a4[0x138 - 0xa4];
	long section_count;
	s_instance_geometry_definition_view *sections;
};

// Asks for the resources of a cluster or the geometry of an instance definition of the current structure.
// @retail 0x16e510
void structure_bsp_request_resources(short bsp_index, long index, bool sections)
{
	if (bsp_index == g_scenario_loaded_structure)
	{
		s_structure_bsp_resources_view *bsp = (s_structure_bsp_resources_view *)g_loaded_level_section;

		if (index == NONE)
		{
		}
		else if (!sections)
		{
			if (PIN(index, 0, bsp->cluster_count - 1) == index)
			{
				predicted_resources_request(&bsp->clusters[index].preload_requests, 3);
			}
		}
		else
		{
			if (PIN(index, 0, bsp->section_count - 1) == index)
			{
				s_instance_geometry_definition_view *section = &bsp->sections[index];

				geometry_block_touch_or_request(&section->block);
			}
		}
	}
}

/* Each model section occupies 0x5c bytes. The 0x20-byte materials point to shaders that list
   the bitmaps to predict. */
struct s_requested_model_section
{
	byte unknown00[0x38];
	s_geometry_block_info block;
	byte unknown_pad[0x5c - 0x38 - sizeof(s_geometry_block_info)];
};

struct s_render_model_material_view
{
	byte unknown00[0xc];
	long shader_tag_index;
	byte unknown10[0x20 - 0x10];
};

struct s_render_model_extra_geometry
{
	byte unknown00[0x34];
	s_geometry_block_info block;
};

struct s_render_model_resources_view
{
	byte unknown00[0x24];
	long section_count;
	s_requested_model_section *sections;
	byte unknown2c[0x60 - 0x2c];
	long material_count;
	s_render_model_material_view *materials;
	byte unknown68[0x74 - 0x68];
	long extra_count;
	s_render_model_extra_geometry *extras;
};

/* Each shader bitmap reference occupies 12 bytes. */
struct s_shader_bitmap_reference_view
{
	long bitmap_tag_index;
	byte unknown04[8];
};

struct s_shader_bitmap_list_view
{
	byte unknown00[4];
	long count;
	s_shader_bitmap_reference_view *references;
};

struct s_shader_bitmaps_view
{
	byte unknown00[0x24];
	s_shader_bitmap_list_view *bitmaps;
};

struct s_bitmap_tag_request_view
{
	byte unknown00[0x44];
	long bitmap_count;
	s_bitmap_predict_view *bitmaps;
};

long g_render_model_last_requested_tag = NONE;

// A section index of NONE requests all sections. Consecutive requests for the same model skip
// the shader bitmap predictions and the extra geometry block.
// @retail 0x16e330
void render_model_request_resources(long tag_index, long section_index)
{
	if (tag_index != NONE)
	{
		s_render_model_resources_view *definition = (s_render_model_resources_view *)g_tag_instances[tag_index & 0xffff].bytes;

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

		if (g_render_model_last_requested_tag != tag_index)
		{
			long material_index;

			g_render_model_last_requested_tag = tag_index;
			for (material_index = 0; material_index < definition->material_count; material_index++)
			{
				s_render_model_material_view *material = &definition->materials[material_index];

				if (material->shader_tag_index != NONE)
				{
					s_shader_bitmaps_view *shader = (s_shader_bitmaps_view *)g_tag_instances[material->shader_tag_index & 0xffff].bytes;
					s_shader_bitmap_list_view *bitmaps = shader->bitmaps;
					long reference_index;

					for (reference_index = 0; reference_index < bitmaps->count; reference_index++)
					{
						s_shader_bitmap_reference_view *reference = &bitmaps->references[reference_index];

						if (reference->bitmap_tag_index != NONE)
						{
							s_bitmap_tag_request_view *group =
								(s_bitmap_tag_request_view *)g_tag_instances[reference->bitmap_tag_index & 0xffff].bytes;
							long bitmap_index;

							for (bitmap_index = 0; bitmap_index < group->bitmap_count; bitmap_index++)
							{
								s_bitmap_predict_view *bitmap = &group->bitmaps[bitmap_index];

								if (bitmap)
								{
									bitmap_predict_inline(bitmap, 0xe);
								}
							}
						}
					}
				}
			}
			if (definition->extra_count > 0)
			{
				geometry_block_touch_or_request(&definition->extras->block);
			}
		}
	}
}

/* Each bitmap tag reference occupies eight bytes. */
struct s_bitmap_tag_reference
{
	dword group_tag;
	long bitmap_tag_index;
};

/* The lookup uses only the low 16 bits of the index and ignores the tag group. */
static inline void *bitmap_request_get_tag(dword group_tag, long tag_index)
{
	return g_tag_instances[tag_index & 0xffff].bytes;
}

struct s_bitmap_tag_reference_list
{
	long count;
	s_bitmap_tag_reference *entries;
};

// Asks for the textures of every bitmap named in a list of tag references.
// @retail 0x16eb20
void bitmap_references_request_textures(s_bitmap_tag_reference_list const *block)
{
	long i;

	for (i = 0; i < block->count; i++)
	{
		s_bitmap_tag_reference const *entry = &block->entries[i];

		if (entry->bitmap_tag_index != NONE)
		{
			s_bitmap_tag_request_view *group = (s_bitmap_tag_request_view *)bitmap_request_get_tag(entry->group_tag, entry->bitmap_tag_index);
			long bitmap_index;

			for (bitmap_index = 0; bitmap_index < group->bitmap_count; bitmap_index++)
			{
				bitmap_predict_inline(&group->bitmaps[bitmap_index], 2);
			}
		}
	}
}

struct s_observer_command
{
	dword flags;
	byte unknown004[0x88 - 0x4];
	real timer;
	byte unknown8c[0x94 - 0x8c];
	vector3f position_channel_timers;
	vector3f unknowna0;
};

struct s_camera_observer_command_view
{
	byte unknown000[4];
	s_observer_command *command;
	byte unknown008[0xb4 - 0x8];
	bool is_awaiting_command;
	bool has_received_command;
	byte unknown0b6[0x358 - 0xb6];
};

void camera_command_make_valid(s_observer_command *command);

__declspec(noinline) void camera_observer_submit_command(long user_index, s_observer_command *command);

// Validates the next camera command and clears the blend times on the first command.
// @retail 0x16f190
void camera_observer_submit_command(long user_index, s_observer_command *command)
{
	s_camera_observer_command_view *observer = &((s_camera_observer_command_view *)g_camera_observer_cameras)[user_index];

	camera_command_make_valid(command);
	observer->command = command;
	observer->is_awaiting_command = false;
	if (!observer->has_received_command)
	{
		observer->has_received_command = true;
		command->timer = 0.0f;
		observer->command->flags |= 8;
		memset(&observer->command->position_channel_timers, 0, 2 * sizeof(vector3f));
	}
}

/* The structure stores one 0xc8-byte collision record per instance definition. */
struct s_instance_collision_shape_view
{
	byte unknown00[0x70];
	byte shape_source[0x98 - 0x70];
	long count;
	byte unknown9c[0xb4 - 0x9c];
	long shape_storage;
	byte unknownb8[0xc8 - 0xb8];
};

struct s_structure_collision_shapes_view
{
	byte unknown000[0x138];
	long entry_count;
	s_instance_collision_shape_view *entries;
};

void collision_bsp_construct_shapes(long unknown, void *block);

// Builds collision shapes for instance definitions with a positive collision count.
// @retail 0x16e2c0
void structure_bsp_build_instance_shapes(long tag_index)
{
	s_structure_collision_shapes_view *definition = (s_structure_collision_shapes_view *)g_tag_instances[tag_index & 0xffff].bytes;
	long i;

	for (i = 0; i < definition->entry_count; i++)
	{
		s_instance_collision_shape_view *entry = &definition->entries[i];

		if (entry->count > 0)
		{
			collision_bsp_construct_shapes(entry->shape_storage, entry->shape_source);
		}
	}
}

real g_camera_observer_time_step;

extern short g_camera_observer_curve_stride_table[6];

struct s_camera_observer_curves
{
	byte unknown000[8];
	dword flags;
	byte unknown00c[0x4c - 0xc];
	real velocity[3];
	byte unknown058[0x9c - 0x58];
	real times[6];
	byte unknown0b4[2];
	bool suppress_velocity;
	byte unknown0b7[0x180 - 0xb7];
	real first_derivative[13];
	real second_derivative[13];
	real fifth[13];
	real fourth[13];
	real third[13];
	real second[13];
	real first[13];
	real constant[13];
	real delta[13];
	byte unknown354[4];
};

// Fits a fifth-degree curve to each camera channel with more than one time step left to blend.
// @retail 0x16ff10
void camera_observer_fit_curves(long user_index)
{
	s_camera_observer_curves *state = (s_camera_observer_curves *)g_camera_observer_cameras + user_index;
	real *acceleration = state->second_derivative;
	real *delta = state->delta;
	real *velocity = state->first_derivative;
	real *fifth = state->fifth;
	real *fourth = state->fourth;
	real *third = state->third;
	real *second = state->second;
	real *first = state->first;
	real *constant = state->constant;
	real *time = state->times;
	camera_command_make_valid((s_observer_command *)((byte *)state + 8));
	for (short group = 0; group < 6; ++time, ++group)
	{
		if ((state->flags & 1) && *time > g_camera_observer_time_step)
		{
			real inverse = 1.0f / *time;
			real inverse2 = inverse * inverse;
			real inverse3 = inverse2 * inverse;
			real inverse4 = inverse3 * inverse;
			real inverse5 = inverse4 * inverse;
			for (short i = 0; i < g_camera_observer_curve_stride_table[group]; ++i)
			{
				fifth[i] = acceleration[i] * inverse3 * 0.5f - ((real)(delta[i] * inverse5 * 6.0f) + (real)(velocity[i] * inverse4 * 3.0f));
				fourth[i] = delta[i] * inverse4 * 15.0f + velocity[i] * inverse3 * 7.0f - acceleration[i] * inverse2;
				third[i] = acceleration[i] * inverse * 0.5f - (delta[i] * inverse3 * 10.0f + velocity[i] * inverse2 * 4.0f);
				second[i] = 0.0f;
				first[i] = 0.0f;
				constant[i] = delta[i];
				if (!group && !state->suppress_velocity)
				{
					real value = state->velocity[i];
					fifth[i] -= value * inverse4 * 3.0f;
					fourth[i] += value * inverse3 * 8.0f;
					third[i] -= value * inverse2 * 6.0f;
					first[i] += value;
				}
			}
		}
		long count = g_camera_observer_curve_stride_table[group];
		fifth += count;
		fourth += count;
		third += count;
		second += count;
		first += count;
		real *next_constant = constant + count;
		acceleration += count;
		delta += count;
		velocity += count;
		constant = next_constant;
	}
}

real g_camera_observer_time_scale = 1.0f;

struct s_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);
extern s_bsp3d *g_structure_bsp3d;
extern short g_scenario_loaded_structure;
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

void __stdcall camera_observer_accept_command(long user_index);

void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
extern transform4x3f *g_real_math_identity_matrix4x3;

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

// Updates six blend times, carrying over at most two seconds from an earlier blend.
// When the camera changes which object it follows, it converts the saved motion to the new frame.
// @retail 0x16f570
void __stdcall camera_observer_accept_command(long user_index)
{
	byte *state = (byte *)&g_camera_observer_cameras[user_index];
	s_observer_command *command = *(s_observer_command **)(state + 4);
	real *durations = (real *)((byte *)command + 0x94);
	real *times = (real *)(state + 0x9c);
	byte *flags = (byte *)command + 0x8c;
	camera_command_make_valid(command);
	if ((*(s_observer_command **)(state + 4))->flags & 1)
	{
		for (long remaining = 6; remaining; --remaining, ++durations, ++times, ++flags)
		{
			if (*flags & 1)
			{
				if (!(*flags & 2) && *times > *durations)
					*durations = *times > 2.0f ? 2.0f : *times;
			}
			else
			{
				command = *(s_observer_command **)(state + 4);
				if (*times > command->timer && !(command->flags & 8))
					*durations = *times > 2.0f ? 2.0f : *times;
				else
					*durations = command->timer;
			}
		}
		bool previous = *(bool *)(state + 0xb6);
		if (previous || ((*(s_observer_command **)(state + 4))->flags & 0x40))
		{
			command = *(s_observer_command **)(state + 4);
			if ((char)((command->flags >> 6) & 1) != previous ||
				*(long *)((byte *)command + 0x84) != *(long *)(state + 0x8c))
			{
				transform4x3f matrix;
				if (*(byte volatile *)command & 0x40)
					matrix4x3_invert((transform4x3f *)((byte *)command + 0x50), &matrix);
				else
					matrix = *g_real_math_identity_matrix4x3;
				if (previous)
					matrix4x3_concatenate(&matrix, (transform4x3f *)(state + 0x14c), &matrix);
				camera_observer_transform_point(&matrix, (point3f *)(state + 0x10c));
				camera_observer_transform_vector(&matrix, (vector3f *)(state + 0x134));
				camera_observer_transform_vector(&matrix, (vector3f *)(state + 0x140));
				camera_observer_transform_vector(&matrix, (vector3f *)(state + 0x180));
				camera_observer_transform_vector(&matrix, (vector3f *)(state + 0x1a8));
				camera_observer_transform_vector(&matrix, (vector3f *)(state + 0x1b4));
				camera_observer_transform_vector(&matrix, (vector3f *)(state + 0x1dc));
				camera_observer_transform_vector(&matrix, (vector3f *)(state + 0x320));
				camera_observer_transform_vector(&matrix, (vector3f *)(state + 0x348));
			}
			command = *(s_observer_command **)(state + 4);
			*(bool *)(state + 0xb6) = (bool)((command->flags >> 6) & 1);
			if (*(bool *)(state + 0xb6))
				*(transform4x3f *)(state + 0x14c) = *(transform4x3f *)((byte *)command + 0x50);
		}
		memcpy(state + 8, *(s_observer_command **)(state + 4), 0xac);
	}
}

void camera_observer_advance(long user_index);

void camera_observer_get_state_difference(real const *second, real const *first, real *out);
void camera_observer_step_acceleration(long player_index);
void camera_observer_step_velocity(long player_index);
void camera_observer_step_state(long player_index);

// Blends a local camera towards its command by one time step and counts down the blend times.
// Command flag 0x20 skips this blend step and leaves the timers unchanged.
// @retail 0x16fe90
void camera_observer_advance(long user_index)
{
	s_camera_observer_command_view *observers = (s_camera_observer_command_view *)g_camera_observer_cameras;
	byte *state = (byte *)&observers[user_index];
	real *time = (real *)(state + 0x9c);
	if (!(observers[user_index].command->flags & 0x20))
	{
		camera_observer_get_state_difference((real *)(state + 0x10c), (real *)(state + 0xc), (real *)(state + 0x320));
		camera_observer_fit_curves(user_index);
		camera_observer_step_acceleration(user_index);
		camera_observer_step_velocity(user_index);
		camera_observer_step_state(user_index);
		long remaining = 6;
		do
		{
			real value = *time - g_camera_observer_time_step;
			*time++ = value > 0.0f ? value : 0.0f;
		} while (--remaining);
	}
}

void __stdcall camera_observer_build_view(long user_index);
long camera_get_view_type(long user_index);
void __stdcall camera_effects_apply_motion(long user_index, transform4x3f *matrix);
bool vectors_are_orthonormal(vector3f const *forward, vector3f const *up);
real vector3f_normalize_or_default(vector3f *vector, vector3f const *fallback);
bool camera_trace_obstruction(point3f const *start, point3f const *end, real *fraction, bool narrow);

struct s_camera_fog_plane_reference
{
	short field_0;
	short index;
	plane3f plane;
	byte field_14[4];
};

// Applies first-person motion and camera shake. Unless flag 0x10 disables the obstruction test,
// the camera travels only 90 percent of the distance to a hit.
// @retail 0x16ebf0
void camera_observer_apply_effects(long user_index)
{
	transform4x3f adjustment = *g_real_math_identity_matrix4x3;
	byte *state = (byte *)g_camera_observer_cameras + user_index * 0x358;
	if (user_index != NONE)
	{
		if (camera_get_view_type(user_index) == 0)
		{
			byte *user = (byte *)g_first_person_users + user_index * 0x20cc;
			if (*(long *)(user + 0x2094) != NONE && (*user & 4))
				matrix4x3_concatenate(&adjustment, (transform4x3f *)(user + 0x2098), &adjustment);
		}
		s_game_time_globals *game_time = g_game_time_globals;
		if (!game_time->active || !game_time->is_paused)
		{
			switch (camera_get_view_type(user_index))
			{
			case 0:
			case 2:
				{
					void (__stdcall *const adjust_view)(long, transform4x3f *) = camera_effects_apply_motion;
					adjust_view(user_index, &adjustment);
				}
				break;
			}
		}
	}
	vector3f forward = *((vector3f *)(state + 0xd8));
	point3f *original_position = (point3f *)(state + 0xb8);
	vector3f up = *((vector3f *)(state + 0xe4));
	transform4x3f matrix;
	matrix.scale = 1.0f;
	cross3f(&up, &forward, &matrix.left);
	matrix.forward = *((vector3f *)(state + 0xd8));
	matrix.up = *((vector3f *)(state + 0xe4));
	matrix.position = *original_position;
	matrix4x3_concatenate(&matrix, &adjustment, &matrix);
	forward = matrix.forward;
	up = matrix.up;
	point3f point = matrix.position;
	if (!vectors_are_orthonormal(&forward, &up))
	{
		vector3f_normalize_or_default(&forward, g_real_math_forward3d);
		vector3f_normalize_or_default(&up, g_real_math_forward3d);
		if (!vectors_are_orthonormal(&forward, &up))
		{
			forward = *g_real_math_forward3d;
			up = *g_real_math_up3d;
		}
	}
	if (!(*(dword *)(state + 8) & 0x10))
	{
		s_location location;
		location_find_for_position(&location, &point);
		bool narrow = false;
		if (location.cluster_index != NONE)
		{
			s_structure_fog_planes_view *geometry = (s_structure_fog_planes_view *)g_loaded_level_section;
			s_cluster_fog_reference_view *cluster = &geometry->clusters[location.cluster_index];
			if (cluster->cluster_reference != NONE)
			{
				s_camera_fog_plane_reference *entry =
					&((s_camera_fog_plane_reference *)geometry->references)[cluster->cluster_reference & 0x7f];
				if (entry->index != NONE)
				{
					narrow = !(cluster->cluster_reference & 0x80) ||
						plane_distance_to_point(&entry->plane, &point) < 0.0f;
				}
			}
		}
		real fraction;
		if (camera_trace_obstruction(original_position, &point, &fraction, narrow))
		{
			real amount = fraction * 0.9f;
			real_point3d_set(&point,
				original_position->x * (1.0f - amount) + point.x * amount,
				original_position->y * (1.0f - amount) + point.y * amount,
				original_position->z * (1.0f - amount) + point.z * amount);
		}
	}
	*(point3f *)(state + 0xb8) = point;
	*((vector3f *)(state + 0xd8)) = forward;
	*((vector3f *)(state + 0xe4)) = up;
}

void cluster_predict_visible_resources(long cluster_index);
void cluster_predict_adjacent_resources(long cluster_index);

struct s_observer_bsp_leaf
{
	short cluster_index;
	byte unknown02[6];
};

struct s_observer_bsp_leaves_view
{
	byte unknown00[0x30];
	s_observer_bsp_leaf *leaves;
};

struct s_cutscene_playing_flags
{
	byte unknown0[5];
	bool active;
};

static inline bool local_user_exists(long user_index)
{
	return g_local_player_assignments->entries[user_index] != NONE;
}

/* Like location_find_for_position, this clears all three indices if no structure is loaded. */
static inline void camera_observer_find_location(s_location *location, point3f *point)
{
	if (g_scenario_loaded_structure == NONE)
	{
		location->cluster_index = g_scenario_loaded_structure;
		location->bsp_index = g_scenario_loaded_structure;
		location->leaf_index = NONE;
	}
	else
	{
		long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, point);
		location->leaf_index = leaf_index;
		location->cluster_index = leaf_index != NONE ? ((s_observer_bsp_leaves_view *)g_loaded_level_section)->leaves[leaf_index].cluster_index : NONE;
		location->bsp_index = g_scenario_loaded_structure;
	}
}

/* Updates each local view before predicting resources from its final position. Outside cutscenes,
   the first update after a reset predicts visible clusters. Later updates request the camera's
   cluster and potentially visible neighbors of clusters seen this frame. */
// @retail 0x16f280
void __stdcall camera_observer_update_all(real dt)
{
	long user_index;

	g_camera_observer_time_step = g_camera_observer_time_scale * dt;
	for (user_index = 0; user_index < 4; user_index++)
	{
		bool available = false;

		if (user_index != NONE)
			available = local_user_exists(user_index);
		if (available)
		{
			s_camera_observer_command_view *observer = &((s_camera_observer_command_view *)g_camera_observer_cameras)[user_index];
			short cluster_index;

			observer->is_awaiting_command = true;
			camera_observer_accept_command(user_index);
			if (g_camera_observer_time_step != 0.0f)
			{
				camera_observer_advance(user_index);
			}
			camera_observer_build_view(user_index);
			camera_observer_apply_effects(user_index);
			s_location location;

			camera_observer_find_location(&location, (point3f *)((byte *)observer + 0xb8));
			cluster_index = location.cluster_index;
			if (!g_cutscene_globals || !((s_cutscene_playing_flags *)g_cutscene_globals)->active)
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
	g_camera_observer_was_reset = 0;
}
