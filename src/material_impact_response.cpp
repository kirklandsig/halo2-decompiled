// @flags /O2 /Ob1 /arch:SSE /Gr
/* Global materials determine which sounds and effects play when objects touch a surface.
   Materials can inherit responses from their parents. This file also reads the first local
   player's look settings and pitch. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "sound_sources.h"
#include "impacts.h"
#include "main_messages.h"
#include <math.h>
#include "material_impact_response.h"
#include "object_queries.h"
#include "camera_observer_motion.h"
#include "vector3d_compression.h"
#include "sound_play_requests.h"
#include "effect_new_from_impact.h"
#include "unit_record.h"
#include "gamepad_preferences.h"
#include "model_tag.h"
#include "object_tag_definitions.h"

enum e_material_response_kind
{
	_material_response_sound = 0,
	_material_response_effect = 1
};

enum e_material_effect_entry_type
{
	_material_effect_entry_adds_material_tag = 1
};

enum e_material_variant_slot
{
	_material_sound_variant_continuous = 3,
	_material_effect_variant_sliding = 3,
	_material_effect_variant_rolling = 4,
	k_material_variant_count = 7
};

enum e_material_effect_event
{
	_material_effect_footstep_slow = 0,
	_material_effect_footstep_normal = 1,
	_material_effect_footstep_slide = 2,
	_material_effect_footstep_turn = 3,
	_material_effect_footstep_jump = 4,
	_material_effect_footstep_land = 5,
	_material_effect_footstep_boost = 6,
	_footstep_effect_for_event_10 = 7,
	_material_effect_unknown_8 = 8,
	_material_effect_unknown_9 = 9,
	_material_effect_impact_size_0 = 10,
	_material_effect_impact_size_1 = 11,
	_material_effect_impact_size_2 = 12,
	_material_effect_rolling = 13,
	_material_effect_sliding = 14,
	_material_effect_detonate = 15,
	_material_effect_projectile_remove = 16,
	_material_effect_penetrate = 17,
	_material_effect_attach = 18,
	_material_effect_reflect = 19,
	_material_effect_bounce_without_damage = 20
};

enum e_material_effect_slot
{
	_material_slot_primary = 0,
	_material_slot_hit_material,
	_material_slot_secondary,
	k_material_effect_slot_count
};

enum
{
	_camera_distance_unscaled = 0,
	_impact_effect_mode_default = 0,
	_impact_effect_non_deterministic = 0
};

#define k_material_effect_surface_offset 0.01f

#define k_default_material_response_radius 10.0f
#define k_medium_impact_radius 20.0f
#define k_large_impact_radius 40.0f
#define k_continuous_contact_radius 15.0f
#define k_detonation_radius 50.0f
#define k_projectile_contact_radius 20.0f

// The first local player's controller supplies the setting. Without a controller the result is false.
// @retail 0x187ec0
bool player_control_is_look_inverted(void)
{
	bool result = false;
	long local_player_index = local_player_first_index();

	if (local_player_index != NONE)
	{
		long player_index = g_local_player_assignments->entries[local_player_index];
		// Keep the index addressable and copy the whole settings record for the original compiler.
		long const &player_index_ref = player_index;
		long controller_index = PLAYER_DATUM_AT(player_index_ref)->controller_index;
		if (controller_index != NONE)
		{
			s_gamepad_preferences preferences;
			preferences = ((s_gamepad_preferences *)g_input_gamepad_globals)[controller_index];
			result = preferences.is_look_inverted;
		}
	}
	return result;
}

// The first local player's pitch is in radians above the horizontal, or zero without a unit.
// @retail 0x187f30
real player_control_get_look_pitch(void)
{
	real result = 0.0f;
	long local_player_index = local_player_first_index();

	if (local_player_index != NONE)
	{
		long player_index = g_local_player_assignments->entries[local_player_index];
		// Keep the test and the three vector components as references for the original compiler.
		bool const &has_player = player_index != NONE;
		if (has_player)
		{
			long unit_index = PLAYER_DATUM_AT(player_index)->unit_index;
			if (unit_index != NONE)
			{
				vector3f look_vector = ((s_unit_record *)OBJECT_DATUM_AT(unit_index))->look_vector;
				real const &i = look_vector.i;
				real const &j = look_vector.j;
				real const &k = look_vector.k;
				result = (real)atan2(k, sqrt(i * i + j * j));
			}
		}
	}
	return result;
}

// Each global material has its own variants and can refer to a table of responses to other materials.
struct s_globals_element
{
	long key;
	byte unknown04[4];
	short parent_index;
	byte unknown0a[0x38 - 0xa]; /* s_breakable_surface_material_view names the armor pair and breakable surface tag. */
	s_tag_reference sound_variants[k_material_variant_count];
	s_tag_reference effect_variants[k_material_variant_count];
	byte unknowna8[4];
	s_tag_reference material_effects;
};
CHECK_SIZE(s_globals_element, 0xb4);
CHECK_OFFSET(s_globals_element, sound_variants, 0x38);
CHECK_OFFSET(s_globals_element, effect_variants, 0x70);
CHECK_OFFSET(s_globals_element, material_effects, 0xac);

/* The wrapper returns the block index through memory to match the original's code. */
class c_block_index
{
public:
	c_block_index(short index) : m_index(index)
	{
	}
	short m_index;
};

// The first matching material wins. A missing key returns NONE.
// @retail 0x1885f0
c_block_index global_material_find_index(s_tag_header_globals const *globals, long key)
{
	long count = globals->material_count;
	short result = NONE;
	for (long index = 0; index < count; ++index)
	{
		if (key == ((s_globals_element *)globals->materials)[index].key)
		{
			result = (short)index;
			break;
		}
	}
	return c_block_index(result);
}

// The key lookup reuses the caller's globals pointer to match the original's code.
// global_material_get_by_index reads it afresh.
static inline s_globals_element *global_material_at(s_tag_header_globals const *globals, short index)
{
	s_globals_element *result = NULL;

	if (index != NONE && index >= 0 && index < globals->material_count)
	{
		result = &((s_globals_element *)globals->materials)[index];
	}
	return result;
}

// This declaration keeps the original inlining of the key lookup.
inline s_globals_element *global_material_get_by_key(long key);

// A missing key gives the same null result as an invalid material index.
// @retail 0x188640
s_globals_element *global_material_get_by_key(long key)
{
	s_tag_header_globals *globals = g_globals_tag;

	// Taking the address preserves the original stack slot for the key.
	long const *key_ref = &key;
	c_block_index material_index = global_material_find_index(globals, *key_ref);
	return global_material_at(globals, material_index.m_index);
}

// The 32-bit read of the 16-bit index matches the original's code.
// @retail 0x188690
s_globals_element *global_material_get_by_index(c_surface_material_index index)
{
	short const *index_field = &index.m_index;
	long raw_index = *(long const volatile *)index_field;
	return global_material_at(g_globals_tag, (short)raw_index);
}

// A response can add a variant from the hit material to its own two tags.
struct s_material_effect_entry
{
	s_tag_reference primary;
	s_tag_reference secondary;
	byte unknown10[4];
	short material_index;
	byte type;
	byte unknown17;
};

CHECK_SIZE(s_material_effect_entry, 0x18);
CHECK_OFFSET(s_material_effect_entry, material_index, 0x14);

/* Each event has separate lists of sounds and visual effects, in that order. */
struct s_material_effect_event
{
	byte unknown00[8];
	long sound_count;
	s_material_effect_entry *sound_entries;
	long effect_count;
	s_material_effect_entry *effect_entries;
};

struct s_material_effects_definition
{
	long event_count;
	s_material_effect_event *events;
};

/* Searches an event's sound or effect entries for the hit material.
   If it has no entry, the search tries its parents in order, nearest first. */
// @retail 0x187fe0
s_material_effect_entry *material_effects_find_inherited_entry(
	long response_kind, s_material_effect_event const *event, c_surface_material_index hit_material_index)
{
	bool is_sound = response_kind == _material_response_sound;
	s_material_effect_entry *result = NULL;
	long count = is_sound ? event->sound_count : event->effect_count;
	c_surface_material_index material_index = hit_material_index;

	while (global_material_at(g_globals_tag, material_index.m_index) != NULL)
	{
		s_globals_element *material = global_material_at(g_globals_tag, material_index.m_index);

		for (long entry_index = 0; entry_index < count; entry_index++)
		{
			s_material_effect_entry *entry = is_sound ? &event->sound_entries[entry_index] :
				&event->effect_entries[entry_index];
			if (entry->material_index == material_index.m_index)
			{
				result = entry;
				break;
			}
		}
		material_index = c_surface_material_index(material->parent_index);
		if (result)
		{
			break;
		}
	}
	return result;
}

// An event falls back only when its entire sound or effect list is empty or absent.
// The first event with entries supplies the index. If the chain runs out, the result is NONE.
// @retail 0x188090
long material_effects_resolve_event(long tag_index, long event_index, long response_kind)
{
	long result = NONE;

	if (event_index != NONE)
	{
		s_material_effects_definition *definition =
			(s_material_effects_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		do
		{
			// A list for the other response kind does not stop the fallback search.
			if (event_index < definition->event_count)
			{
				s_material_effect_event *event = &definition->events[event_index];
				if (response_kind == _material_response_sound)
				{
					if (event->sound_count > 0)
					{
						goto event_found;
					}
				}
				else
				{
					if (event->effect_count > 0)
					{
						goto event_found;
					}
				}
				goto try_fallback;
event_found:
				result = event_index;
				break;
try_fallback:
				;
			}

			// Each pass tries one less specific event, such as sliding for a missing roll.
			long fallback_event_index = NONE;
			switch (event_index)
			{
			case _material_effect_projectile_remove:
				fallback_event_index = _material_effect_detonate;
				break;
			case _material_effect_penetrate:
				fallback_event_index = _material_effect_detonate;
				break;
			case _material_effect_reflect:
				fallback_event_index = _material_effect_projectile_remove;
				break;
			case _material_effect_bounce_without_damage:
				fallback_event_index = _material_effect_reflect;
				break;
			case _material_effect_rolling:
				fallback_event_index = _material_effect_sliding;
				break;
			}
			event_index = fallback_event_index;
		} while (event_index != NONE);
	}
	return result;
}

static inline s_material_effect_entry *material_effect_entry_find(
	long tag_index, long event_index, long response_kind, short hit_material_index)
{
	long resolved_event_index = material_effects_resolve_event(tag_index, event_index, response_kind);
	s_material_effect_entry *result = NULL;

	if (resolved_event_index != NONE)
	{
		s_material_effects_definition *definition =
			(s_material_effects_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		result = material_effects_find_inherited_entry(response_kind, &definition->events[resolved_event_index],
			c_surface_material_index(hit_material_index));
	}
	return result;
}

// The event is chosen before the material search. A missing material cannot trigger another event.
// @retail 0x188130
s_material_effect_entry *material_effects_find_tag_entry(
	long tag_index, long event_index, long response_kind, short hit_material_index)
{
	return material_effect_entry_find(tag_index, event_index, response_kind, hit_material_index);
}

/* Each source material can have its own response tag. The search visits the source and then
   its parents, checking each tag for the hit material and its parents. */
// @retail 0x1882d0
s_material_effect_entry *material_effects_find_source_response(
	long response_kind, c_surface_material_index source_material_index,
	long event_index, c_surface_material_index hit_material_index)
{
	c_surface_material_index material_index = source_material_index;
	s_material_effect_entry *result = NULL;

	while (global_material_at(g_globals_tag, material_index.m_index) != NULL)
	{
		s_globals_element *material = global_material_at(g_globals_tag, material_index.m_index);
		long tag_index = material->material_effects.tag_index;
		if (tag_index != NONE)
		{
			result = material_effect_entry_find(tag_index, event_index, response_kind, hit_material_index.m_index);
		}
		material_index = c_surface_material_index(material->parent_index);
		if (result)
		{
			break;
		}
	}
	return result;
}

// The event sets the radius in world units. The distance check passes if any local camera is inside it.
// @retail 0x188370
real material_effects_get_distance_limit(long event_index)
{
	real result = k_default_material_response_radius;

	switch (event_index)
	{
	case _material_effect_footstep_slow:
	case _material_effect_footstep_normal:
	case _material_effect_footstep_slide:
	case _material_effect_footstep_turn:
	case _material_effect_footstep_jump:
	case _material_effect_footstep_land:
	case _material_effect_footstep_boost:
	case _footstep_effect_for_event_10:
	case _material_effect_unknown_8:
	case _material_effect_unknown_9:
	case _material_effect_impact_size_0:
		result = k_default_material_response_radius;
		break;
	case _material_effect_impact_size_1:
		result = k_medium_impact_radius;
		break;
	case _material_effect_impact_size_2:
		result = k_large_impact_radius;
		break;
	case _material_effect_rolling:
		result = k_continuous_contact_radius;
		break;
	case _material_effect_sliding:
		result = k_continuous_contact_radius;
		break;
	case _material_effect_detonate:
		result = k_detonation_radius;
		break;
	case _material_effect_projectile_remove:
		result = k_projectile_contact_radius;
		break;
	case _material_effect_penetrate:
		result = k_projectile_contact_radius;
		break;
	case _material_effect_attach:
		result = k_projectile_contact_radius;
		break;
	case _material_effect_reflect:
		result = k_projectile_contact_radius;
		break;
	case _material_effect_bounce_without_damage:
		result = k_projectile_contact_radius;
		break;
	}
	return result;
}

// Choose sounds and effects independently. Even when a parent supplies the entry,
// its extra variant comes from the material that was hit.
// @retail 0x1883e0
void material_effects_select_tags(
	long tag_index, bool ignore_distance, point3f const *point,
	c_surface_material_index source_material_index, c_surface_material_index hit_material_index,
	long event_index, long variant, long *primary_sound_tag_index, long *primary_effect_tag_index,
	long *material_sound_tag_index, long *material_effect_tag_index,
	long *secondary_sound_tag_index, long *secondary_effect_tag_index)
{
	s_globals_element *hit_material = global_material_at(g_globals_tag, hit_material_index.m_index);
	/* Rolling shares the sliding sound event, while keeping its own effect event.
	   Both continuous events use fixed sound and effect variant slots on the hit material. */
	long sound_event_index = event_index == _material_effect_rolling ? _material_effect_sliding : event_index;
	long primary_sound = NONE;
	long primary_effect = NONE;
	long material_sound = NONE;
	long material_effect = NONE;
	long secondary_sound = NONE;
	long secondary_effect = NONE;

	// Skip both searches outside the event radius unless the caller forces playback.
	if (ignore_distance || camera_observer_is_near_point(_camera_distance_unscaled, point,
		material_effects_get_distance_limit(event_index)))
	{
		s_material_effect_entry *sound_entry = NULL;
		s_material_effect_entry *effect_entry = NULL;

		// Try the supplied response tag first, then fall back to the source material chain.
		if (tag_index != NONE)
		{
			sound_entry = material_effects_find_tag_entry(tag_index, sound_event_index, _material_response_sound,
				hit_material_index.m_index);
			effect_entry = material_effects_find_tag_entry(tag_index, event_index, _material_response_effect,
				hit_material_index.m_index);
		}
		if (!sound_entry)
		{
			sound_entry = material_effects_find_source_response(_material_response_sound, source_material_index,
				sound_event_index, hit_material_index);
		}
		if (!effect_entry)
		{
			effect_entry = material_effects_find_source_response(_material_response_effect, source_material_index,
				event_index, hit_material_index);
		}

		// Unpack the sound entry and any sound variant supplied by the hit material.
		if (sound_entry)
		{
			if (sound_entry->type == _material_effect_entry_adds_material_tag && variant != NONE)
			{
				if (event_index >= _material_effect_rolling && event_index <= _material_effect_sliding)
				{
					material_sound = hit_material->sound_variants[_material_sound_variant_continuous].tag_index;
				}
				else
				{
					material_sound = hit_material->sound_variants[variant].tag_index;
				}
			}
			primary_sound = sound_entry->primary.tag_index;
			secondary_sound = sound_entry->secondary.tag_index;
		}

		// Unpack the effect entry and any effect variant supplied by the hit material.
		if (effect_entry)
		{
			if (effect_entry->type == _material_effect_entry_adds_material_tag && variant != NONE)
			{
				if (event_index >= _material_effect_rolling && event_index <= _material_effect_sliding)
				{
					switch (event_index)
					{
					case _material_effect_rolling:
						material_effect = hit_material->effect_variants[_material_effect_variant_rolling].tag_index;
						break;
					case _material_effect_sliding:
						material_effect = hit_material->effect_variants[_material_effect_variant_sliding].tag_index;
						break;
					}
				}
				else
				{
					material_effect = hit_material->effect_variants[variant].tag_index;
				}
			}
			primary_effect = effect_entry->primary.tag_index;
			secondary_effect = effect_entry->secondary.tag_index;
		}
	}

	// Fill only the requested slots. A skipped search leaves all six at NONE.
	if (primary_sound_tag_index)
	{
		*primary_sound_tag_index = primary_sound;
	}
	if (primary_effect_tag_index)
	{
		*primary_effect_tag_index = primary_effect;
	}
	if (material_sound_tag_index)
	{
		*material_sound_tag_index = material_sound;
	}
	if (material_effect_tag_index)
	{
		*material_effect_tag_index = material_effect;
	}
	if (secondary_sound_tag_index)
	{
		*secondary_sound_tag_index = secondary_sound;
	}
	if (secondary_effect_tag_index)
	{
		*secondary_effect_tag_index = secondary_effect;
	}
}

/* Passing NONE as the source material limits the search to the supplied tag. */
short g_surface_material_none = NONE;

// Sounds and effects share a point 0.01 world units off the surface along its normal.
// The impact direction pointer arrives as a long. The scale applies only to the sounds.
// @retail 0x188180
void material_effects_play(
	long tag_index, long object_index, long event_index, long variant,
	c_surface_material_index hit_material_index, point3f const *point, vector3f const *surface_normal,
	long impact_direction, s_location const *location, real sound_scale)
{
	long sound_tag_indices[k_material_effect_slot_count];
	long effect_tag_indices[k_material_effect_slot_count];
	point3f effect_point;
	s_sound_position position;

	effect_tag_indices[_material_slot_primary] = NONE;
	effect_tag_indices[_material_slot_hit_material] = NONE;
	effect_tag_indices[_material_slot_secondary] = NONE;
	sound_tag_indices[_material_slot_primary] = NONE;
	sound_tag_indices[_material_slot_hit_material] = NONE;
	sound_tag_indices[_material_slot_secondary] = NONE;

	// Choose tags at the contact point but start them just outside the surface.
	effect_point.x = surface_normal->i * k_material_effect_surface_offset + point->x;
	effect_point.y = surface_normal->j * k_material_effect_surface_offset + point->y;
	effect_point.z = surface_normal->k * k_material_effect_surface_offset + point->z;
	material_effects_select_tags(tag_index, false, point, c_surface_material_index(g_surface_material_none),
		hit_material_index, event_index, variant,
		&sound_tag_indices[_material_slot_primary], &effect_tag_indices[_material_slot_primary],
		&sound_tag_indices[_material_slot_hit_material], &effect_tag_indices[_material_slot_hit_material],
		&sound_tag_indices[_material_slot_secondary], &effect_tag_indices[_material_slot_secondary]);

	for (dword effect_slot = 0; effect_slot < NUMBEROF(effect_tag_indices); effect_slot++)
	{
		if (effect_tag_indices[effect_slot] != NONE)
		{
			effect_new_from_impact(&effect_point, (vector3f const *)impact_direction, surface_normal,
				effect_tag_indices[effect_slot], _impact_effect_mode_default, _impact_effect_non_deterministic);
		}
	}

	// All sound layers face out from the surface and start at rest.
	position.position = effect_point;
	position.compressed_forward = vector3d_compress(surface_normal);
	position.velocity = *g_real_math_zero_vector3d;
	position.location = *location;
	for (dword sound_slot = 0; sound_slot < NUMBEROF(sound_tag_indices); sound_slot++)
	{
		if (sound_tag_indices[sound_slot] != NONE)
		{
			sound_play_relative_to_camera(&position, object_index, sound_tag_indices[sound_slot], sound_scale);
		}
	}
}

// Prefer the biped's living or dead material. Fall back to the first damage record on the model.
// @retail 0x1886d0
short *object_resolve_damage_material(long object_index, short *material_index)
{
	// Keep the signed bit field for the original compiler's short stores.
	struct s_object_material_index
	{
		signed short material_index : 16;
	};
	s_object_material_index resolved;
	resolved.material_index = g_surface_material_none;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;

	if (object_try_get(object_index, k_object_biped_flag))
	{
		if (TEST_FIELD_BIT(object->body_depleted))
		{
			resolved.material_index = ((s_biped_definition *)definition)->biped.physics.dead_global_material_index;
		}
		else
		{
			resolved.material_index = ((s_biped_definition *)definition)->biped.physics.living_global_material_index;
		}
		if (resolved.material_index != g_surface_material_none)
		{
			goto return_material;
		}
	}
	if (definition->model_tag_index != NONE)
	{
		s_model_tag_view *model =
			(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		if (model->damage_info_count)
		{
			resolved.material_index = model->damage_info->default_material_index;
		}
	}
return_material:
	*material_index = resolved.material_index;
	return material_index;
}