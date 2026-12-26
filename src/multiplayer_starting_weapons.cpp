// @flags /O2 /arch:SSE /Gr
/* Scenario rules and game variants determine a player's starting weapons and grenade counts.
   Map items and vehicles also use weighted choices from collections.
   A scrolling band marks the edge of a hill or goal area. */

#include "tag_groups.h"
#include "base_definitions.h"
#include "render_globals_definition.h"
#include "object_datum.h"
#include "camera_storage.h"
#include "globals.h"
#include "real_math_types.h"
#include "game_engine_interface.h"
#include "multiplayer_starting_weapons.h"
#include "shader_pass_parameters.h"
#include "render_device.h"
#include "game_engine_shared_rules.h"
#include "unit_object_type.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "object_placement_data.h"
#include "unit_script_queries.h"
#include "object_deletion.h"

#include <xtl.h>
#include <math.h>
#include "effects.h"
#include "flexible_surface_calls.h"
#include "geometry_materials.h"
#include "shader_cache.h"
#include "shader_pass_records.h"

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

// The variant numbers and the weapon list have different orders. Settings without
// an identified weapon name the slot they select in the multiplayer globals.
enum
{
	_starting_weapon_none = 1,
	_starting_weapon_random = 2,
	_starting_weapon_battle_rifle = 3,
	_starting_weapon_pistol = 4,
	_starting_weapon_for_slot_1 = 5,
	_starting_weapon_plasma_pistol = 6,
	_starting_weapon_for_slot_7 = 7,
	_starting_weapon_rocket_launcher = 8,
	_starting_weapon_shotgun = 9,
	_starting_weapon_sniper_rifle = 10,
	_starting_weapon_brute = 11,
	_starting_weapon_needler = 12,
	_starting_weapon_rifle = 13,
	_starting_weapon_for_slot_13 = 14,
	_starting_weapon_for_slot_11 = 15,
	_starting_weapon_for_slot_15 = 16,
	_starting_weapon_sword = 17,
	_starting_weapon_for_slot_8 = 18,
	_starting_weapon_for_slot_16 = 19,
	_starting_weapon_for_slot_17 = 20,
	k_random_weapon_count = 16
};

enum
{
	k_weapon_rule_type_count = 4,
	k_weapon_rule_choice_count = 5,
	k_rule_no_grenades = 1,
	k_rule_second_grenades_only = 2,
	_starting_primary = 0,
	_starting_secondary = 1,
	k_starting_weapon_count = 2
};

// Zero and unrecognized settings keep the scenario weapon. A random draw skips
// the last two settings and retries missing weapons and the other slot's weapon.
// @retail 0x19eda0
long __stdcall multiplayer_weapon_from_setting(long default_weapon, char setting, long excluded_weapon)
{
	long result = default_weapon;
	long globals_index = g_globals_tag->index & 0xffff;
	s_multiplayer_globals_data *runtime = ((s_multiplayer_globals_tag *)g_tag_instances[globals_index].bytes)->data;
	switch (setting)
	{
	// Resolve the two settings that do not select a fixed list slot.
	case _starting_weapon_none:
		result = NONE;
		break;
	case _starting_weapon_random:
	{
		do
		{
			result = multiplayer_weapon_from_setting(default_weapon,
				(char)(random_index(&g_random_seeds->deterministic_seed, k_random_weapon_count) +
					(long)_starting_weapon_battle_rifle), excluded_weapon);
		} while (result == excluded_weapon && excluded_weapon != NONE || result == NONE);
		break;
	}

	// Each remaining setting selects one reference from the shared list.
	case _starting_weapon_battle_rifle:
		result = runtime->weapons[_listed_weapon_battle_rifle].tag_index;
		break;
	case _starting_weapon_pistol:
		result = runtime->weapons[_listed_weapon_pistol].tag_index;
		break;
	case _starting_weapon_for_slot_1:
		result = runtime->weapons[_listed_weapon_slot_1].tag_index;
		break;
	case _starting_weapon_plasma_pistol:
		result = runtime->weapons[_listed_weapon_plasma_pistol].tag_index;
		break;
	case _starting_weapon_for_slot_7:
		result = runtime->weapons[_listed_weapon_slot_7].tag_index;
		break;
	case _starting_weapon_rocket_launcher:
		result = runtime->weapons[_listed_weapon_rocket_launcher].tag_index;
		break;
	case _starting_weapon_shotgun:
		result = runtime->weapons[_listed_weapon_shotgun].tag_index;
		break;
	case _starting_weapon_sniper_rifle:
		result = runtime->weapons[_listed_weapon_sniper_rifle].tag_index;
		break;
	case _starting_weapon_brute:
		result = runtime->weapons[_listed_weapon_brute].tag_index;
		break;
	case _starting_weapon_needler:
		result = runtime->weapons[_listed_weapon_needler].tag_index;
		break;
	case _starting_weapon_rifle:
		result = runtime->weapons[_listed_weapon_rifle].tag_index;
		break;
	case _starting_weapon_for_slot_13:
		result = runtime->weapons[_listed_weapon_slot_13].tag_index;
		break;
	case _starting_weapon_for_slot_11:
		result = runtime->weapons[_listed_weapon_slot_11].tag_index;
		break;
	case _starting_weapon_for_slot_15:
		result = runtime->weapons[_listed_weapon_slot_15].tag_index;
		break;
	case _starting_weapon_sword:
		result = runtime->weapons[_listed_weapon_sword].tag_index;
		break;
	case _starting_weapon_for_slot_8:
		result = runtime->weapons[_listed_weapon_slot_8].tag_index;
		break;
	case _starting_weapon_for_slot_16:
		result = runtime->weapons[_listed_weapon_slot_16].tag_index;
		break;
	case _starting_weapon_for_slot_17:
		result = runtime->weapons[_listed_weapon_slot_17].tag_index;
		break;
	}
	return result;
}

struct s_weighted_choice
{
	real weight;
	byte unknown04[4];
	long tag_index;
	long model_variant;
};

CHECK_SIZE(s_weighted_choice, 0x10);
CHECK_OFFSET(s_weighted_choice, tag_index, 8);
CHECK_OFFSET(s_weighted_choice, model_variant, 0xc);

struct s_weighted_choice_block
{
	long count;
	s_weighted_choice *choices;
};
CHECK_SIZE(s_weighted_choice_block, 8);

// @retail 0x19f130
real weighted_choices_total(s_weighted_choice_block *block)
{
	long count = block->count;
	s_weighted_choice *choices = block->choices;
	real total = 0.0f;

	for (long i = 0; i < count; i++)
		total = choices[i].weight + total;

	return total;
}

// The result is an item tag or NONE for an empty collection. The draw uses the integer part
// of the total weight. A draw on a boundary belongs to the earlier choice.
// @retail 0x19f1a0
long weighted_choice_random(long tag_index, long *model_variant)
{
	s_weighted_choice_block *block = (s_weighted_choice_block *)g_tag_instances[tag_index & 0xffff].bytes;
	long count = block->count;
	s_weighted_choice *choices = block->choices;
	long result = NONE;
	real total = weighted_choices_total(block);

	if (count > 1)
	{
		real draw = (real)random_index(&g_random_seeds->deterministic_seed, (short)(long)total);

		for (long i = 0; i < count; i++)
		{
			s_weighted_choice *choice = &choices[i];

			draw -= choice->weight;
			if (draw <= 0.0f)
			{
				result = choice->tag_index;
				if (model_variant)
					*model_variant = choice->model_variant;
				break;
			}
		}
	}
	else if (count > 0)
	{
		result = choices[0].tag_index;
		if (model_variant)
			*model_variant = choices[0].model_variant;
	}

	return result;
}

/* game_engine_create_map_item calls this version for vehicle collections. Its body stays
   identical to weighted_choice_random so the two share code as in the original. */
long weighted_vehicle_choice_random(long tag_index, long *model_variant)
{
	s_weighted_choice_block *block = (s_weighted_choice_block *)g_tag_instances[tag_index & 0xffff].bytes;
	long count = block->count;
	s_weighted_choice *choices = block->choices;
	long result = NONE;
	real total = weighted_choices_total(block);

	if (count > 1)
	{
		real draw = (real)random_index(&g_random_seeds->deterministic_seed, (short)(long)total);

		for (long i = 0; i < count; i++)
		{
			s_weighted_choice *choice = &choices[i];

			draw -= choice->weight;
			if (draw <= 0.0f)
			{
				result = choice->tag_index;
				if (model_variant)
					*model_variant = choice->model_variant;
				break;
			}
		}
	}
	else if (count > 0)
	{
		result = choices[0].tag_index;
		if (model_variant)
			*model_variant = choices[0].model_variant;
	}

	return result;
}

struct s_weapon_rule_choice
{
	long collection_index;
	long unknown04;
};

CHECK_SIZE(s_weapon_rule_choice, 8);

struct s_weapon_rule
{
	byte flags;
	byte unknown01[3];
	short types[k_weapon_rule_type_count];
	byte unknown0c[0x40 - 0x0c];
	s_weapon_rule_choice choices[k_weapon_rule_choice_count];
	byte unknown68[0x9c - 0x68];
};

CHECK_SIZE(s_weapon_rule, 0x9c);
CHECK_OFFSET(s_weapon_rule, types, 4);
CHECK_OFFSET(s_weapon_rule, choices, 0x40);

// The first scenario rule for this game type replaces the unit's weapons with up to two distinct
// choices. The variant can override either slot. The caller applies grenade limits afterward.
// @retail 0x19ef40
void __stdcall unit_give_starting_weapons(long unit_index, long *first_grenades, long *second_grenades)
{
	s_loaded_scenario *scenario = g_scenario;

	// Use the first rule that includes the active game type.
	for (long i = 0; i < scenario->weapon_rule_count; i++)
	{
		s_weapon_rule *rule = &scenario->weapon_rules[i];
		long game_type = NONE;
		c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
		if (engine)
			game_type = engine->get_type();
		if (game_engine_type_list_find(game_type, (long)NUMBEROF(rule->types), rule->types) != NONE)
		{
			// Draw from successive collections until two different definitions turn up.
			unit_strip_weapons(unit_index);
			long weapons[k_starting_weapon_count];
			weapons[_starting_primary] = NONE;
			weapons[_starting_secondary] = NONE;
			for (long j = 0; j < (long)NUMBEROF(rule->choices); j++)
			{
				long collection_index = rule->choices[j].collection_index;
				if (collection_index != NONE)
				{
					long model_variant;
					long weapon_tag = weighted_choice_random(collection_index, &model_variant);
					if (weapon_tag != NONE)
					{
						if (weapons[_starting_primary] == NONE)
							weapons[_starting_primary] = weapon_tag;
						else if (weapon_tag != weapons[_starting_primary])
						{
							weapons[_starting_secondary] = weapon_tag;
							break;
						}
					}
				}
			}

			// A random primary comes last so the draw can exclude the secondary weapon.
			if (g_current_game->primary_starting_weapon_byte == _starting_weapon_random)
			{
				weapons[_starting_secondary] = multiplayer_weapon_from_setting(weapons[_starting_secondary],
					g_current_game->secondary_starting_weapon, NONE);
				weapons[_starting_primary] = multiplayer_weapon_from_setting(weapons[_starting_primary],
					g_current_game->primary_starting_weapon, weapons[_starting_secondary]);
			}
			else
			{
				weapons[_starting_primary] = multiplayer_weapon_from_setting(weapons[_starting_primary],
					g_current_game->primary_starting_weapon, NONE);
				weapons[_starting_secondary] = multiplayer_weapon_from_setting(weapons[_starting_secondary],
					g_current_game->secondary_starting_weapon, weapons[_starting_primary]);
			}

			// Starting equipment ignores the model variant in the collection. Discard duplicate weapons.
			for (long k = 0; k < (long)NUMBEROF(weapons); k++)
			{
				if (weapons[k] != NONE)
				{
					s_object_placement_data creation;
					object_placement_set_defaults(&creation, weapons[k], NONE, NULL);
					creation.model_variant_override = 0;
					long weapon_index = object_new_from_placement(&creation);
					if (weapon_index != NONE)
					{
						s_object_common_datum *weapon = OBJECT_DATUM_AT(weapon_index);
						if (!unit_has_weapon_definition(unit_index, weapon->definition_index))
							unit_give_weapon(unit_index, weapon_index, _give_weapon_best_immediate);
						else
							object_request_deletion(weapon_index);
					}
				}
			}

			// Apply the scenario grenade rules before the match limits each count.
			if (rule->flags & k_rule_no_grenades)
			{
				*first_grenades = 0;
				*second_grenades = 0;
			}
			if (rule->flags & k_rule_second_grenades_only)
			{
				*second_grenades += *first_grenades;
				*first_grenades = 0;
			}
			break;
		}
	}
}

#define k_ring_radius_inset 0.0001f
#define k_ring_fade_width_scale 2.0f
#define k_ring_texture_aspect 1.2f

enum
{
	k_shader_range_index_mask = 0x1ff,
	_vertex_input_uv = 3,
	_ring_vertex_format = 59,
	_ring_position_register = 0,
	_ring_color_register = 11,
	k_ring_minimum_repeats = 2,
	k_ring_scroll_seconds = 2
};

/* The first program in the pass supplies the vertex inputs used by the ring. */
struct s_shader_pass_programs
{
	byte unknown00[4];
	s_shader_pass_program_view *programs;
};

struct s_shader_pass_tag
{
	byte unknown00[0x20];
	s_shader_pass_programs *records;
};
CHECK_OFFSET(s_shader_pass_tag, records, 0x20);
CHECK_OFFSET(s_shader_pass_programs, programs, 4);
CHECK_OFFSET(s_shader_entry, input_count, 4);
CHECK_OFFSET(s_shader_entry, inputs, 8);

PRIVATE inline byte *polygon_tag(long index)
{
	return g_tag_instances[index & 0xffff].bytes;
}

// Keep the force-inline declaration separate so the x87 conversion expands at both calls.
PRIVATE __forceinline long polygon_round(real repetitions);
PRIVATE inline long polygon_round(real repetitions)
{
	long result;
	__asm
	{
		fld repetitions
		fistp result
	}
	return result;
}

/* The camera can travel another 1.5 radii beyond the edge before the ring disappears. */
real g_hill_ring_fade_radius_scale = 1.5f;

PRIVATE inline real planar_distance(point2f const *first, point2f const *second)
{
	double x = (double)first->x - (double)second->x;
	double y = (double)first->y - (double)second->y;
	return (real)sqrt(x * x + y * y);
}

// The ring is a vertical band. Horizontal distance from the camera to the center sets
// the fade range, and distance to each vertex controls the opacity there.
// @retail 0x19f680
void hill_ring_draw(long tag, long group, long stage, long pass, void *sort_record,
	point2f const *vertices, long count, point3f const *center, real radius,
	real perimeter, point3f const *color, real height)
{
	// Fade the entire band as the camera leaves the hill.
	real inner_radius = radius - k_ring_radius_inset;
	real fade = planar_distance((point2f const *)center, (point2f const *)&g_render_view_storage.camera.position) - radius;
	if (fade < 0.0f)
		fade = 0.0f;
	else if (fade > g_hill_ring_fade_radius_scale * radius)
		fade = g_hill_ring_fade_radius_scale * radius;
	fade = 1.0f - fade / (g_hill_ring_fade_radius_scale * radius);
	if (fade > 0.0f)
	{
		real spread = fade * radius * k_ring_fade_width_scale;
		real maximum_distance = inner_radius + spread;

		// Select the draw variant, then follow the material template to its pass.
		shader_inputs_set_context(0);
		vertex_compression_set_constants(0, 0);
		material_pass_select(tag, group, ((s_sorted_draw_record_view *)sort_record)->variant, stage, pass);
		long material = tag == NONE ? render_globals_get()->default_material.tag_index : tag;
		s_material_shader_data const *reference;
		dword material_group = *(dword *)g_tag_instances[(short)material].group_and_index;
		if (material_group == _tag_code_particle_model || material_group == _tag_code_particle)
			reference = (s_material_shader_data const *)particle_get_tag_interface(material)->shader_reference();
		else
			reference = ((s_material_shader *)polygon_tag(material))->data;
		s_shader_pass_tables *tables = ((s_material_shader_template *)polygon_tag(reference->template_index))->tables;
		long first_stage = tables->groups[group].stage_range & k_shader_range_index_mask;

		// Byte strides keep the index additions ahead of the table loads.
		long first_pass = *(word *)((byte *)tables->stage_ranges +
			(first_stage + stage) * (long)sizeof(word)) & k_shader_range_index_mask;
		long pass_tag = ((s_shader_pass_entry *)((byte *)tables->passes +
			(first_pass + pass) * (long)sizeof(s_shader_pass_entry)))->pass_tag;
		s_shader_entry *program = ((s_shader_tag *)polygon_tag(
			((s_shader_pass_tag *)polygon_tag(pass_tag))->records->programs[0].program))->entries;

		// Only shaders with a texture input need scrolling coordinates.
		long input_count = *(long *)&program->input_count;
		long uv_register = NONE;
		for (long i = 0; i < input_count; ++i)
		{
			if (((short *)program->inputs)[i] == _vertex_input_uv)
			{
				uv_register = i;
				break;
			}
		}

		// Draw the strip directly without binding a vertex buffer.
		DWORD old_cull;
		D3DDevice_GetRenderState(D3DRS_CULLMODE, &old_cull);
		select_immediate_descriptor(_ring_vertex_format);
		// The repeated shader call matches the original's code.
		vertex_shader_apply(g_shader_storage.binding_cache);
		texture_stages_apply();
		D3DDevice_Begin(D3DPT_TRIANGLESTRIP);

		// A whole number of repeats closes the texture at the seam. It scrolls one repeat every two seconds.
		real repetitions = perimeter / (height * k_ring_texture_aspect);
		long rounded = polygon_round(repetitions);
		real texture_scale = (real)(rounded < k_ring_minimum_repeats ?
			(long)k_ring_minimum_repeats : polygon_round(repetitions)) / perimeter;
		long period = g_game_time_globals->ticks_per_second * k_ring_scroll_seconds;
		real texture_position = (real)(g_game_time_globals->game_time % period) / (real)period;

		// Repeat the first pair of vertices to close the strip.
		for (long step = 0; step <= count; ++step)
		{
			long index = step == count ? 0 : step;
			real alpha = (maximum_distance - planar_distance(&vertices[index],
				(point2f const *)&g_render_view_storage.camera.position)) / (maximum_distance - spread);
			if (alpha < 0.0f)
				alpha = 0.0f;
			else if (alpha > 1.0f)
				alpha = 1.0f;
			point3f bottom = { vertices[index].x, vertices[index].y, center->z };
			point3f top = bottom;
			top.z += height;
			D3DDevice_SetVertexData4f(_ring_color_register, color->x, color->y, color->z, alpha);
			if (uv_register != NONE)
				D3DDevice_SetVertexData2f(uv_register, texture_position, 1.0f);
			D3DDevice_SetVertexData4f(_ring_position_register, bottom.x, bottom.y, bottom.z, 1.0f);
			if (uv_register != NONE)
				D3DDevice_SetVertexData2f(uv_register, texture_position, 0.0f);
			D3DDevice_SetVertexData4f(_ring_position_register, top.x, top.y, top.z, 1.0f);
			// Advance once per vertex pair by the length of the incoming edge.
			long previous = index != 0 ? step - 1 : count - 1;
			point2f const *vertex = &vertices[index];
			double edge_x = (double)vertices[previous].x - (double)vertex->x;
			double edge_y = (double)vertices[previous].y - (double)vertex->y;
			texture_position = texture_position - (real)sqrt(edge_x * edge_x + edge_y * edge_y) * texture_scale;
		}
		D3DDevice_End();
		D3DDevice_SetRenderState(D3DRS_CULLMODE, old_cull);
	}
}

