#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "real_math_types.h"
#include "engine_peer.h"

// @flags /O2 /arch:SSE /Gr

/* MULTIPLAYER_STARTING_WEAPONS.CPP: the multiplayer weapon choices (a weapon type names
   one of the multiplayer globals' weapon references, or a random one) and
   weighted random choices from a tag's list */

struct s_tag_reference_view
{
	dword group_tag;
	long index;
};

/* the multiplayer globals' weapon references */
struct s_multiplayer_weapons
{
	s_tag_reference_view references[18];
};

struct s_multiplayer_runtime_globals
{
	byte unknown00[0x6c];
	s_multiplayer_weapons *weapons;
};

struct s_multiplayer_globals_definition
{
	byte unknown00[0xc];
	s_multiplayer_runtime_globals *runtime;
};

/* the weapon of a weapon type: none, a random one other than the excluded
   one, one of the globals' weapons, or the default */
// @retail 0x19eda0
long __stdcall multiplayer_weapon_from_setting(long default_weapon, char type, long excluded)
{
	long result = default_weapon;
	long index = g_globals_tag->index & 0xffff;
	s_multiplayer_runtime_globals *runtime = ((s_multiplayer_globals_definition *)g_tag_instances[index].bytes)->runtime;
	switch (type)
	{
	case 1:
		result = NONE;
		break;
	case 2:
	{
		do
		{
			result = multiplayer_weapon_from_setting(default_weapon, (char)(random_index(&g_random_seeds->deterministic_seed, 16) + 3), excluded);
		} while (result == excluded && excluded != NONE || result == NONE);
		break;
	}
	case 3:
		result = runtime->weapons->references[3].index;
		break;
	case 4:
		result = runtime->weapons->references[0].index;
		break;
	case 5:
		result = runtime->weapons->references[1].index;
		break;
	case 6:
		result = runtime->weapons->references[6].index;
		break;
	case 7:
		result = runtime->weapons->references[7].index;
		break;
	case 8:
		result = runtime->weapons->references[5].index;
		break;
	case 9:
		result = runtime->weapons->references[2].index;
		break;
	case 10:
		result = runtime->weapons->references[4].index;
		break;
	case 11:
		result = runtime->weapons->references[12].index;
		break;
	case 12:
		result = runtime->weapons->references[9].index;
		break;
	case 13:
		result = runtime->weapons->references[10].index;
		break;
	case 14:
		result = runtime->weapons->references[13].index;
		break;
	case 15:
		result = runtime->weapons->references[11].index;
		break;
	case 16:
		result = runtime->weapons->references[15].index;
		break;
	case 17:
		result = runtime->weapons->references[14].index;
		break;
	case 18:
		result = runtime->weapons->references[8].index;
		break;
	case 19:
		result = runtime->weapons->references[16].index;
		break;
	case 20:
		result = runtime->weapons->references[17].index;
		break;
	}
	return result;
}

struct s_weighted_choice
{
	real weight;
	byte unknown04[4];
	long value;
	long extra;
};

struct s_weighted_choice_block
{
	long count;
	s_weighted_choice *choices;
};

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

// @retail 0x19f1a0
long weighted_choice_random(long tag_index, long *extra)
{
	s_weighted_choice_block *block = (s_weighted_choice_block *)g_tag_instances[tag_index & 0xffff].bytes;
	long count = block->count;
	s_weighted_choice *choices = block->choices;
	long result = NONE;
	real total = weighted_choices_total(block);

	if (count > 1)
	{
		real value = (real)random_index(&g_random_seeds->deterministic_seed, (short)(long)total);

		for (long i = 0; i < count; i++)
		{
			s_weighted_choice *choice = &choices[i];

			value -= choice->weight;
			if (value <= 0.0f)
			{
				result = choice->value;
				if (extra)
					*extra = choice->extra;
				break;
			}
		}
	}
	else if (count > 0)
	{
		result = choices[0].value;
		if (extra)
			*extra = choices[0].extra;
	}

	return result;
}

/* the same code as above for the vehicle collections, which the linker folded into 0x19f1a0
   (retail calls it from a separate block in game_engine_create_map_item); keep the two bodies identical */
long weighted_vehicle_choice_random(long tag_index, long *extra)
{
	s_weighted_choice_block *block = (s_weighted_choice_block *)g_tag_instances[tag_index & 0xffff].bytes;
	long count = block->count;
	s_weighted_choice *choices = block->choices;
	long result = NONE;
	real total = weighted_choices_total(block);

	if (count > 1)
	{
		real value = (real)random_index(&g_random_seeds->deterministic_seed, (short)(long)total);

		for (long i = 0; i < count; i++)
		{
			s_weighted_choice *choice = &choices[i];

			value -= choice->weight;
			if (value <= 0.0f)
			{
				result = choice->value;
				if (extra)
					*extra = choice->extra;
				break;
			}
		}
	}
	else if (count > 0)
	{
		result = choices[0].value;
		if (extra)
			*extra = choices[0].extra;
	}

	return result;
}


struct s_weapon_rule_choice
{
    long tag_index;
    long unknown04;
};

struct s_weapon_rule
{
    byte flags;
    byte unknown01[3];
    short types[4];
    byte unknown0c[0x40 - 0x0c];
    s_weapon_rule_choice choices[5];
    byte unknown68[0x9c - 0x68];
};

struct s_weapon_rule_globals
{
    byte unknown000[0x128];
    long count;
    s_weapon_rule *rules;
};

struct s_weapon_rule_header
{
    byte unknown00[8];
    byte *object;
};

struct s_effect_owner;
long game_engine_type_list_find(long type, long count, short const *types);
void __stdcall unit_strip_weapons(long unit_index);
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *creation);
bool unit_has_weapon_definition(long unit_index, long definition_index);
bool __stdcall unit_give_weapon(long unit_index, long weapon_index, short mode);
void __stdcall object_request_deletion(long object_index);

// Strips a unit, gives it the starting weapons of the scenario and variant, and adjusts its grenade counts.
// @retail 0x19ef40
void __stdcall unit_give_starting_weapons(long unit_index, long *first_count, long *second_count)
{
    s_weapon_rule_globals *globals = (s_weapon_rule_globals *)g_scenario;
    for (long i = 0; i < globals->count; i++)
    {
        s_weapon_rule *rule = &globals->rules[i];
        long type = NONE;
        c_engine_peer *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
        if (engine)
            type = engine->p0();
        if (game_engine_type_list_find(type, 4, rule->types) != NONE)
        {
            unit_strip_weapons(unit_index);
            long weapons[2];
            weapons[0] = NONE;
            weapons[1] = NONE;
            for (long j = 0; j < 5; j++)
            {
                long tag_index = rule->choices[j].tag_index;
                if (tag_index != NONE)
                {
                    long extra;
                    long weapon = weighted_choice_random(tag_index, &extra);
                    if (weapon != NONE)
                    {
                        if (weapons[0] == NONE)
                            weapons[0] = weapon;
                        else if (weapon != weapons[0])
                        {
                            weapons[1] = weapon;
                            break;
                        }
                    }
                }
            }
            if (*((byte *)g_current_game_options + 0x212) == 2)
            {
                weapons[1] = multiplayer_weapon_from_setting(weapons[1], *((char *)g_current_game_options + 0x213), NONE);
                weapons[0] = multiplayer_weapon_from_setting(weapons[0], *((char *)g_current_game_options + 0x212), weapons[1]);
            }
            else
            {
                weapons[0] = multiplayer_weapon_from_setting(weapons[0], *((char *)g_current_game_options + 0x212), NONE);
                weapons[1] = multiplayer_weapon_from_setting(weapons[1], *((char *)g_current_game_options + 0x213), weapons[0]);
            }
            for (long k = 0; k < 2; k++)
            {
                if (weapons[k] != NONE)
                {
                    byte creation[0xc4];
                    object_placement_set_defaults(creation, weapons[k], NONE, NULL);
                    *(long *)(creation + 0x0c) = 0;
                    long weapon_index = object_new_from_placement(creation);
                    if (weapon_index != NONE)
                    {
                        byte *weapon = ((s_weapon_rule_header *)g_object_headers->data)[weapon_index & 0xffff].object;
                        if (!unit_has_weapon_definition(unit_index, *(long *)weapon))
                            unit_give_weapon(unit_index, weapon_index, 1);
                        else
                            object_request_deletion(weapon_index);
                    }
                }
            }
            if (rule->flags & 1)
            {
                *first_count = 0;
                *second_count = 0;
            }
            if (rule->flags & 2)
            {
                *second_count += *first_count;
                *first_count = 0;
            }
            break;
        }
    }
}

#include <xtl.h>
#include <math.h>
#include "effects.h"
#include "flexible_surface_calls.h"
extern byte *g_render_globals_definition;
void vertex_format_select_immediate(long format);
void vertex_shader_apply_current();
void texture_stages_apply();

class c_polygon_material_reference_19f
{
public:
    virtual void slot0() = 0;
    virtual void slot1() = 0;
    virtual void slot2() = 0;
    virtual void slot3() = 0;
    virtual void slot4() = 0;
    virtual void slot5() = 0;
    virtual void slot6() = 0;
    virtual void slot7() = 0;
    virtual void slot8() = 0;
    virtual void slot9() = 0;
    virtual byte *reference() = 0;
};

PRIVATE inline byte *polygon_tag_19f(long index)
{
    return g_tag_instances[index & 0xffff].bytes;
}

PRIVATE inline byte *polygon_pointer_19f(byte *base, long offset)
{
    return *(byte **)(base + offset);
}

PRIVATE inline real polygon_distance_19f(real x, real y)
{
    return (real)sqrt(x * x + y * y);
}

PRIVATE __forceinline long polygon_round_19f(real value);
PRIVATE inline long polygon_round_19f(real value)
{
    long result;
    __asm
    {
        fld value
        fistp result
    }
    return result;
}

/* how far past its radius a hill's ring fades out, as a multiple of the radius (retail's .data float
   at g_hill_ring_fade_radius_scale; only hill_ring_draw reads it) */
real g_hill_ring_fade_radius_scale = 1.5f;

#include "shader_storage.h"
extern byte const g_vertex_stream_descriptor_table[63][21];
PRIVATE inline real planar_distance_19f(point2f const *a, point2f const *b)
{
    double x = (double)a->x - (double)b->x;
    double y = (double)a->y - (double)b->y;
    return (real)sqrt(x * x + y * y);
}

// Draws the upright band around a hill or goal area, fading as the camera gets farther away.
// @retail 0x19f680
void hill_ring_draw(long tag, long group, long variant, long pass, void *context,
    point2f const *vertices, long count, point3f const *center, real radius,
    real perimeter, point3f const *color, real height)
{
    real inner_radius = radius - 0.0001f;
    real fade = planar_distance_19f((point2f const *)center, (point2f const *)&g_render_view_storage.camera.position) - radius;
    if (fade < 0.0f)
        fade = 0.0f;
    else if (fade > g_hill_ring_fade_radius_scale * radius)
        fade = g_hill_ring_fade_radius_scale * radius;
    fade = 1.0f - fade / (g_hill_ring_fade_radius_scale * radius);
    if (fade > 0.0f)
    {
        real spread = fade * radius * 2.0f;
        real maximum_distance = inner_radius + spread;
        shader_inputs_set_context(0);
        vertex_compression_set_constants(0, 0);
        material_pass_select(tag, group, ((byte *)context)[4], variant, pass);
        long material = tag == NONE ? *(long *)(g_render_globals_definition + 0xd0) : tag;
        byte *reference;
        dword kind = *(dword *)&g_tag_instances[(short)material];
        if (kind == 0x5052544d || kind == 0x70727433)
            reference = ((c_polygon_material_reference_19f *)particle_get_tag_interface(material))->reference();
        else
            reference = polygon_pointer_19f(polygon_tag_19f(material), 0x24);
        byte *groups = polygon_pointer_19f(polygon_tag_19f(*(long *)reference), 0x5c);
        long group_offset = *(word *)(polygon_pointer_19f(groups, 4) + group * 10) & 0x1ff;
        long variant_offset = *(word *)(polygon_pointer_19f(groups, 0xc) + (group_offset + variant) * 2) & 0x1ff;
        long shader = *(long *)(polygon_pointer_19f(groups, 0x14) + (variant_offset + pass) * 10 + 4);
        byte *attributes = polygon_pointer_19f(polygon_tag_19f(*(long *)(polygon_pointer_19f(
            polygon_pointer_19f(polygon_tag_19f(shader), 0x20), 4) + 0x100)), 8);
        long attribute_count = *(long *)(attributes + 4);
        long uv = NONE;
        for (long i = 0; i < attribute_count; ++i)
        {
            if ((*(short **)(attributes + 8))[i] == 3)
            {
                uv = i;
                break;
            }
        }
        DWORD old_cull;
        D3DDevice_GetRenderState(D3DRS_CULLMODE, &old_cull);
        {
            byte const *descriptor = g_vertex_stream_descriptor_table[59];
            vertex_streams_reset(g_shader_storage.binding_cache);
            *(byte const **)((byte *)g_shader_storage.binding_cache + 0x8c) = descriptor;
            if (*(byte const **)((byte *)g_shader_storage.binding_cache + 0xcc) != descriptor)
                *(bool *)((byte *)g_shader_storage.binding_cache + 0x20c) = true;
            vertex_shader_apply(g_shader_storage.binding_cache);
        }
        vertex_shader_apply(g_shader_storage.binding_cache);
        texture_stages_apply();
        D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
        real repetitions = perimeter / (height * 1.2f);
        long rounded = polygon_round_19f(repetitions);
        real texture_scale = (real)(rounded < 2 ? 2 : polygon_round_19f(repetitions)) / perimeter;
        long period = g_game_time_globals->ticks_per_second * 2;
        real texture_position = (real)(g_game_time_globals->game_time % period) / (real)period;
        for (long step = 0; step <= count; ++step)
        {
            long index = step == count ? 0 : step;
            real alpha = (maximum_distance - planar_distance_19f(&vertices[index], (point2f const *)&g_render_view_storage.camera.position)) /
                (maximum_distance - spread);
            if (alpha < 0.0f)
                alpha = 0.0f;
            else if (alpha > 1.0f)
                alpha = 1.0f;
            point3f bottom = { vertices[index].x, vertices[index].y, center->z };
            point3f top = bottom;
            top.z += height;
            D3DDevice_SetVertexData4f(11, color->x, color->y, color->z, alpha);
            if (uv != NONE)
                D3DDevice_SetVertexData2f(uv, texture_position, 1.0f);
            D3DDevice_SetVertexData4f(0, bottom.x, bottom.y, bottom.z, 1.0f);
            if (uv != NONE)
                D3DDevice_SetVertexData2f(uv, texture_position, 0.0f);
            D3DDevice_SetVertexData4f(0, top.x, top.y, top.z, 1.0f);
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

