// @flags /O1 /Oi /arch:SSE /Gr
/* The first person weapons of the four local users. Each user holds the unit whose view it shows and two
   weapons, the second for dual wielding. A weapon has its own animations and recoil, the maps from the nodes
   of the weapon and arms models to those of the animation graph, and the node matrices last built. */

#include "object_kinds.h"
#include "string_handles.h"
#include "orientations_storage.h"
#include "first_person_storage.h"
#include "view_context_storage.h"
#include "hud_messages.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "real_math_types.h"
#include "animation_playback_sampling.h"

#include <string.h>

#include "first_person_users.h"
#include "character_physics_walking.h"
#include "matrix_products.h"
#include "matrix4x3.h"
#include "local_player_lookup.h"
#include "camera_modes.h"
#include "object_queries.h"
#include "unit_weapon_queries.h"
#include "unit_dual_wielding.h"
#include "game_time_conversion.h"
#include "sound_play_requests.h"
#include "animation_blend_counter.h"
#include "first_person_weapon_slot.h"
#include "player_lifecycle.h"
#include "first_person_weapon_lookup.h"
#include "effect_instances.h"
#include "render_model_attachment_transforms.h"
#include "first_person_user_unit.h"
#include "resource_requests.h"
#include "weapons.h"
#include "sound_playback.h"
#include "animation_channel_state.h"
#include "fullscreen_passes.h"
#include "object_baked_lighting.h"
#include "cutscene_state.h"
#include "player_control_view.h"
#include "motion_smoothing.h"
#include "unit_object_type.h"
#include "animation_graph_lookups.h"
#include "object_transforms.h"
#include "object_nodes_access.h"

#define MAXIMUM_FIRST_PERSON_USERS 4
#define MAXIMUM_FIRST_PERSON_WEAPONS 2
#define MAXIMUM_FIRST_PERSON_NODES 64

#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))
#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

/* The flags of a first person weapon: the view shows it, it has the node map of the weapon model, and it has
   that of the arms. */
enum
{
	_first_person_weapon_active_bit = 0,
	_first_person_weapon_animated_bit,
	_first_person_weapon_arms_animated_bit
};

/* The flags of a first person user: the look angles of the last tick are known, a pose has been built, and
   adjustment is valid. */
enum
{
	_first_person_user_active_bit = 0,
	_first_person_user_animated_bit,
	_first_person_user_adjusted_bit
};

/* the timer of a blend between two poses (src/animation_blend_counter.cpp) */
struct s_blend_counter
{
	char progress_ticks;
	char duration_ticks;
	byte curve_type;
	byte blend_flags;
};

struct s_blend_orientation;
struct rigid_transform_scaled;
struct real_quaternion_transform;

/* the animation state of src/animation_state.cpp, as this file sees it */
struct s_animation_state
{
	c_animation_channel channels[3];
	byte unknown60[4];
	s_blend_counter pose_blend;
	long graph_tag_index;
	word flags;
	word unknown6e;
	long unknown70;
	long unknown74;
	long unknown78;
	long animation_name;
	real unknown80;
	vector3f unknown84;

	s_animation_state();
	bool animation_set(long mode, long weapon_class, long weapon_type, long set, long state_flags, long unknown);
	void reset();
	bool initialize(long graph_tag_index, long model_tag_index, bool flag);
	__declspec(noinline) void channels_clear_partial();
	s_graph_entry *entry_get(long index);
	long node_find(long name);
	bool node_map_build(long render_model_tag_index, long *node_count, long *node_map);
	s_graph_tag *graph_get();
	c_animation_in_graph overlay_get(long set);
	short node_count_get();
	bool pairs_iterate(s_graph_pair_iterator *iterator);
	bool channel_play(c_animation_channel *channel, c_animation_in_graph animation_id, dword channel_flags);
	void sample(long unused1, real weight, dword const *node_mask, real_quaternion_transform *transforms, long unused5,
		long unused6, long node_count);
	void orientations_blend(s_blend_orientation const *targets, short count, dword const *mask,
		s_blend_orientation *orientations);
	void nodes_compute(transform4x3f *matrices, rigid_transform_scaled const *orientations, transform4x3f const *root);
	void nodes_compute_mirrored(transform4x3f *matrices, rigid_transform_scaled const *orientations,
		transform4x3f const *root, short mirrored_node_index, short mirror_parent_index);
	bool channel_update(c_animation_channel *channel, animation_event_callback callback, long user);
	bool blend_counters_update();
	bool update(animation_event_callback callback, long user, long node_count, s_blend_orientation *orientations,
		s_blend_orientation const *targets);
	bool overlay_play_for_class(c_animation_channel *channel, dword channel_flags, long weapon_class, long weapon_type,
		long set);
	c_animation_in_graph overlay_find_for_class(long weapon_class, long weapon_type, long set);
};

/* The ids of the aiming, sway and ammunition overlays, each a graph and an animation index, and the recoil:
   its amount from 0 to 1 and how fast it changes. */
struct s_first_person_indices
{
	short aiming_graph_index;
	short aiming_animation_index;
	short sway_graph_index;
	short sway_animation_index;
	short ammo_graph_index;
	short ammo_animation_index;
	real recoil_weight;
	real recoil_velocity;
};

/* one animation id of s_first_person_indices: the graph index, then the animation index */
struct s_first_person_short_pair
{
	short first;
	short second;
};

static inline void first_person_short_pair_reset(s_first_person_short_pair *pair)
{
	pair->first = NONE;
	pair->second = NONE;
}

static inline void first_person_indices_reset(s_first_person_indices *indices)
{
	first_person_short_pair_reset((s_first_person_short_pair *)&indices->sway_graph_index);
	first_person_short_pair_reset((s_first_person_short_pair *)&indices->ammo_graph_index);
	first_person_short_pair_reset((s_first_person_short_pair *)&indices->aiming_graph_index);
}

/* A first person weapon (0x1010 bytes). orientation_count and node_count refer to the animation graph.
   mirrored_root_node_index is the node
   of a second weapon that is mirrored, and mirrored_attachment_node_index the node it then hangs from, or both are NONE.
   sound_index tracks the last sound. sound_animation holds the low 16 bits of the animation name. */
struct s_first_person_weapon
{
	dword flags;
	long weapon_index;
	s_animation_state animation;
	c_animation_channel movement_overlay;
	c_animation_channel charged_overlay;
	s_first_person_indices indices;
	short idle_ticks;
	short idle_delay_ticks;
	short resource_request_ticks;
	short fire_hold_ticks;
	long weapon_node_count;
	long arms_node_count;
	long weapon_node_map[MAXIMUM_FIRST_PERSON_NODES];
	long arms_node_map[MAXIMUM_FIRST_PERSON_NODES];
	short mirrored_root_node_index;
	short mirrored_attachment_node_index;
	long orientation_count;
	long node_count;
	transform4x3f nodes[MAXIMUM_FIRST_PERSON_NODES];
	long sound_index;
	short sound_animation;
	byte unknown100e[2];
};

/* the s_blend_counter that fades the overlays in and out */
struct s_overlay_blend_counter
{
	byte progress_ticks;
	byte duration_ticks;
	byte curve_type;
	byte blend_flags;
};

/* A local user's first person state (0x20cc bytes). sway_state holds pairs of reals: how far the view sways
   from movement (+0) and from looking (+0x10), the speeds of these two (+8 and +0x18), the yaw and pitch of
   the last tick (+0x20) and their change in that tick (+0x28). matrix leads from the weapon's space to the
   world. adjustment is the first weapon's adjustment node matrix with first_person_offset removed. */
struct s_first_person_user
{
	dword flags;
	long unit_index;
	long character_index;
	s_first_person_weapon weapons[MAXIMUM_FIRST_PERSON_WEAPONS];
	s_overlay_blend_counter overlay_blend;
	byte sway_state[0x2060 - 0x2030];
	transform4x3f matrix;
	long adjustment_node_index;
	transform4x3f adjustment;
};

/* the node matrices of one model built for rendering (0xd0c bytes) */
struct s_first_person_model
{
	long render_model_index;
	long object_index;
	long render_flags;
	transform4x3f nodes[MAXIMUM_FIRST_PERSON_NODES];
};

/* an object marker (0x70 bytes): its node matrix, then the marker's own */
struct s_first_person_marker
{
	short node_index;
	short unknown02;
	transform4x3f node_matrix;
	transform4x3f matrix;
	byte unknown6c[4];
};

/* an event of an animation, as first_person_weapon_sound_event reads it; type 1 is a sound */
struct s_first_person_event
{
	short type;
	short unknown02;
	long sound_tag_index;
	byte unknown08[4];
	byte flags;
};

/* the objects, as this file reads them */
struct s_first_person_object
{
	long definition_index;
	byte unknown004[0x13c - 0x4];
	long player_index;
	byte unknown140[0x154 - 0x140];
	long unit_index;
};

struct s_first_person_object_header
{
	byte unknown00[8];
	s_first_person_object *object;
};

/* the first person model and animations of a weapon for one character type (16 bytes) */
struct s_first_person_interface
{
	byte unknown00[4];
	long render_model_index;
	byte unknown08[4];
	long animation_graph_index;
};

struct s_first_person_weapon_definition
{
	byte unknown000[0x12c];
	dword unknown12c_bits0 : 17;
	dword holds_firing_animation : 1;
	dword unknown12c_bits18 : 14;
	byte unknown130[0x292 - 0x130];
	short reload_style;
	byte unknown294[0x2a8 - 0x294];
	long interface_count;
	s_first_person_interface *interfaces;
	byte unknown2b0[0x2b8 - 0x2b0];
	byte preload_list[4];
};

/* The render model stores its node count at +0x48. */
struct s_first_person_render_model
{
	byte unknown00[0x48];
	long node_count;
};

/* The first person arms and body of a player (0xbc bytes). */
struct s_player_representation
{
	byte unknown00[4];
	long arms_render_model_index;
	byte unknown08[4];
	long body_render_model_index;
	byte unknown10[0xbc - 0x10];
};

struct s_first_person_globals_view
{
	byte unknown000[0x138];
	long representation_count;
	s_player_representation *representations;
};

/* the players (0x21c bytes) */
struct s_first_person_player
{
	byte unknown000[0x28];
	short local_user_index;
	byte unknown02a[2];
	long unit_index;
	byte unknown030[0x88 - 0x30];
	char character_type;
	byte unknown089[0x21c - 0x89];
};

/* The users and the orientation buffers, which first_person_weapons_allocate reserves. A weapon has 0x1000
   bytes of orientations: 64 nodes of the current pose, then 64 of the pose it blends from. */
#define first_person_users ((s_first_person_user *)g_first_person_users)
#define first_person_orientations ((byte *)g_first_person_orientation_memory)

s_animation const *animation_find_weapon_set_entry(s_animation_state *state, long weapon_class, long weapon_type, long name);

static inline s_first_person_object *first_person_object_get(long object_index)
{
	return ((s_first_person_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

static inline s_first_person_weapon_definition *first_person_object_definition_get(s_first_person_object *object)
{
	return (s_first_person_weapon_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
}

static inline s_first_person_player *first_person_player_get(long player_index)
{
	return (s_first_person_player *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_first_person_player));
}

// Returns the player representation for a character type. In multiplayer the types 0 and 1 have the
// representations 2 and 3.
// @retail 0x16896f
long first_person_character_from_player(long character)
{
	if (g_current_game->game_type == 2)
	{
		if (character == 0)
		{
			character = 2;
		}
		if (character == 1)
		{
			character = 3;
		}
	}
	return character;
}

// Turns a player representation back into the character type by which a weapon lists its first person models.
// @retail 0x16898b
long first_person_character_to_interface(long character)
{
	if (g_current_game->game_type == 2)
	{
		if (character == 2)
		{
			character = 0;
		}
		if (character == 3)
		{
			character = 1;
		}
	}
	return character;
}

// Copies the matrices of an animation graph's nodes to the nodes of a render model, relative to base if it is
// given. A node without a match in the graph is left as it is.
// @retail 0x168395
void first_person_nodes_remap(transform4x3f const *base, transform4x3f *out, long out_count,
	transform4x3f const *nodes, long const *node_map, long render_model_index)
{
	s_first_person_render_model *model = (s_first_person_render_model *)g_tag_instances[render_model_index & 0xffff].bytes;
	long count = model->node_count;
	long i;
	if (count > out_count)
		count = out_count;

	for (i = 0; i < count; i++)
	{
		long node_index = node_map[i];

		if (node_index != NONE)
		{
			if (base)
			{
				matrix4x3_concatenate(base, &nodes[node_index], &out[i]);
			}
			else
			{
				out[i] = nodes[node_index];
			}
		}
	}
}

// Fills in one model to be drawn. Without a node map, the matrices are already in the order of the model's
// nodes. unknown08 is kept as the render flags: 1 for the arms and weapons, 0 for the body.
// @retail 0x165e9f
void first_person_model_build(long render_model_index, long node_count, transform4x3f const *nodes, long object_index, long unknown08,
	transform4x3f const *base, long const *node_map, s_first_person_model *model)
{
	model->object_index = object_index;
	model->render_model_index = render_model_index;
	model->render_flags = unknown08;
	if (node_map)
	{
		first_person_nodes_remap(base, model->nodes, NUMBEROF(model->nodes), nodes, node_map, render_model_index);
	}
	else
	{
		node_count = MIN((dword)node_count, NUMBEROF(model->nodes));
		if (base)
		{
			long i;

			for (i = 0; i < node_count; i++)
			{
				matrix4x3_concatenate(base, &nodes[i], &model->nodes[i]);
			}
		}
		else
		{
			memcpy(model->nodes, nodes, node_count * sizeof(transform4x3f));
		}
	}
}

// Finds markers of a weapon as its user sees it in first person, placed in the world, and returns how many.
// It finds none for a user who does not see in first person. The marker 0xa0000b6 is looked up on the arms.
// @retail 0x1662c1
short first_person_weapon_get_markers_internal(long weapon_index, long marker_name, s_first_person_marker *markers, short marker_count)
{
	short result = 0;
	s_object *weapon = object_try_get(weapon_index, k_object_weapon_flag);

	if (weapon)
	{
		long user_index = first_person_find_user_of_weapon(weapon_index);

		if (user_index != NONE && !camera_get_view_type(user_index))
		{
			long equipped_slot_index = first_person_user_find_weapon_slot(user_index, weapon_index);

			if (equipped_slot_index != NONE)
			{
				s_first_person_user *user = &first_person_users[user_index];
				s_first_person_weapon *fp_weapon = &user->weapons[equipped_slot_index];

				if (marker_name != 0xa0000b6)
				{
					s_first_person_interface *interface = &first_person_object_definition_get((s_first_person_object *)weapon)->interfaces[first_person_character_to_interface(user->character_index)];
					long render_model_index = interface->render_model_index;

					if (TEST_FLAG(fp_weapon->flags, _first_person_weapon_animated_bit) && render_model_index != NONE && interface->animation_graph_index != NONE)
					{
						result = render_model_get_named_markers(render_model_index, marker_name, 0, fp_weapon->weapon_node_count, fp_weapon->weapon_node_map,
							MAXIMUM_FIRST_PERSON_NODES, fp_weapon->nodes, 0, markers, marker_count);
					}
				}
				else
				{
					long render_model_index = ((s_first_person_globals_view *)g_globals_tag)->representations[user->character_index].arms_render_model_index;

					if (TEST_FLAG(fp_weapon->flags, _first_person_weapon_arms_animated_bit) && render_model_index != NONE)
					{
						result = render_model_get_named_markers(render_model_index, marker_name, 0, fp_weapon->arms_node_count, fp_weapon->arms_node_map,
							MAXIMUM_FIRST_PERSON_NODES, fp_weapon->nodes, 0, markers, marker_count);
					}
				}

				{
					long i;

					for (i = 0; i < result; i++)
					{
						matrix4x3_concatenate(&user->matrix, &markers[i].matrix, &markers[i].matrix);
					}
				}
			}
		}
	}
	return result;
}

// Does the same as first_person_weapon_get_markers_internal, but only while the view of the user who holds
// the weapon is drawn.
// @retail 0x1662a1
short first_person_weapon_get_markers(long weapon_index, long marker_name, s_first_person_marker *markers, short marker_count)
{
	if (g_render_view_storage.view_context.local_user == first_person_find_user_of_weapon(weapon_index))
	{
		return first_person_weapon_get_markers_internal(weapon_index, marker_name, markers, marker_count);
	}
	return 0;
}

// Returns the weapon class to look animations up by: 0x400054b for a unit with two weapons, or else
// 0x30000d9, which stands for any class.
// @retail 0x166561
long first_person_weapon_mode_name(long user_index)
{
	s_first_person_user *user = &first_person_users[user_index];
	long result = _string_id_any;

	if (user->unit_index != NONE && unit_is_dual_wielding(user->unit_index))
	{
		result = _animation_dual_weapon_class;
	}
	return result;
}

// Maps weapon states to animation names or NONE. State 0 is rest, 1 and 2 fire the two barrels,
// 3 and 4 are failed shots, 7 to 12 reload, 13 charges, 14 overheats and 15 recovers.
// States 17 and 28 to 40 cover melee attacks and their follow-ups. States 26 and 27 throw grenades.
// @retail 0x1665c2
long first_person_weapon_state_animation(short state)
{
	long result = NONE;

	switch (state)
	{
	case _first_person_idle: result = _animation_idle; break;
	case _first_person_fire_0: result = _animation_fire_0; break;
	case _first_person_fire_1: result = _animation_fire_1; break;
	case _first_person_failed_shot_0: result = _animation_failed_shot_0; break;
	case _first_person_failed_shot_1: result = _animation_failed_shot_1; break;
	case 5: result = 0x8000063; break;
	case 6: result = 0x9000062; break;
	case _first_person_reload_empty: result = _animation_first_person_reload_empty; break;
	case _first_person_reload_partial: result = _animation_first_person_reload_partial; break;
	case _first_person_charge: result = _animation_first_person_charge; break;
	case _first_person_overheat: result = _animation_overheat; break;
	case _first_person_recover: result = _animation_recover; break;
	case _first_person_reload_first_stage: result = _animation_first_person_reload_first_stage; break;
	case _first_person_reload_later_stage_empty: result = _animation_first_person_reload_later_stage_empty; break;
	case _first_person_reload_later_stage_partial: result = _animation_first_person_reload_later_stage_partial; break;
	case _first_person_reload_end: result = _animation_first_person_reload_end; break;
	case _first_person_melee: result = _animation_melee; break;
	// States 18 and 19 put the weapon away and 20 to 23 draw it. Immediate removal
	// (24 and 25) has no animation.
	case _first_person_put_away:
	case _first_person_offhand_put_away: result = _animation_put_away; break;
	case _first_person_draw:
	case _first_person_offhand_draw: result = _animation_draw; break;
	case _first_person_draw_alternate_0:
	case _first_person_draw_alternate_1: result = _animation_draw_alternate; break;
	case _first_person_throw_grenade: result = _animation_throw_grenade; break;
	case _first_person_throw_grenade_alternate: result = _animation_throw_grenade_alternate; break;
	case _first_person_melee_first: result = _animation_melee_first; break;
	case _first_person_melee_after_first: result = _animation_melee_after_first; break;
	case _first_person_melee_second: result = _animation_melee_second; break;
	case _first_person_melee_after_second: result = _animation_melee_after_second; break;
	case _first_person_melee_third: result = _animation_melee_third; break;
	case _first_person_melee_random_0: result = _animation_melee_random_0; break;
	case _first_person_melee_random_1: result = _animation_melee_random_1; break;
	case _first_person_melee_random_2: result = _animation_melee_random_2; break;
	case _first_person_melee_random_3: result = _animation_melee_random_3; break;
	case _first_person_lunge: result = _animation_lunge; break;
	case _first_person_lunge_strike: result = _animation_lunge_strike; break;
	case _first_person_airborne_lunge: result = _animation_airborne_lunge; break;
	case _first_person_airborne_lunge_strike: result = _animation_airborne_lunge_strike; break;
	}
	return result;
}

// Keeps the current pose as the one to blend from, and starts a blend of blend_time seconds. A blend that has
// more time left runs on instead, but from this pose.
// @retail 0x166c39
void first_person_weapon_save_orientations(long user_index, long equipped_slot_index, real blend_time)
{
	s_first_person_user *user = &first_person_users[user_index];
	s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

	if (TEST_FLAG(user->flags, _first_person_user_animated_bit))
	{
		byte *orientations = first_person_orientations +(equipped_slot_index + user_index * MAXIMUM_FIRST_PERSON_WEAPONS) * 0x1000;

		memcpy(orientations + 0x800, orientations, weapon->orientation_count * 0x20);
		if (blend_time >= animation_blend_seconds_remaining(&weapon->animation.pose_blend))
		{
			animation_blend_counter_set(&weapon->animation.pose_blend, true, blend_time);
		}
	}
}

// @retail 0x166cb0
void first_person_weapon_reset_blend(long user_index, long equipped_slot_index)
{
	s_blend_counter *blend = &first_person_users[user_index].weapons[equipped_slot_index].animation.pose_blend;

	blend->duration_ticks = 0;
	blend->progress_ticks = 0;
	blend->blend_flags = 0;
}

static inline s_first_person_user *first_person_user_get(long user_index)
{
	return &first_person_users[user_index];
}

// Plays the sound of an animation event on the weapon. A sound with flag 8 plays only in a first person view.
// @retail 0x166cd1
void first_person_weapon_sound_event(long user_index, long equipped_slot_index, s_first_person_event const *event)
{
	s_first_person_user *user = first_person_user_get(user_index);

	if (user && event->type == 1)
	{
		long sound_tag_index = event->sound_tag_index;

		if (sound_tag_index != NONE && (!camera_get_view_type(user_index) || !(event->flags & 8)))
		{
			s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

			weapon->sound_index = sound_play_on_node(weapon->weapon_index, NONE, g_real_math_origin3d, g_real_math_forward3d, 1.0f, sound_tag_index);
			weapon->sound_animation = (short)weapon->animation.animation_name;
		}
	}
}

// @retail 0x166d50
void __stdcall first_person_weapon_sound_event_right(long user_index, real frame, s_first_person_event const *event)
{
	first_person_weapon_sound_event(user_index, 0, event);
}

// @retail 0x166d62
void __stdcall first_person_weapon_sound_event_left(long user_index, real frame, s_first_person_event const *event)
{
	first_person_weapon_sound_event(user_index, 1, event);
}

// @retail 0x168311
void first_person_weapon_set_active(long user_index, long equipped_slot_index, bool active)
{
	s_first_person_weapon *weapon = &first_person_users[user_index].weapons[equipped_slot_index];

	if (active != TEST_FLAG(weapon->flags, _first_person_weapon_active_bit))
	{
		SET_FLAG(weapon->flags, _first_person_weapon_active_bit, active);
	}
}

// Changes the weapon object in a slot and lets the effects on the old and the new one know, since they have
// other locations in a first person view.
// @retail 0x16834a
void first_person_weapon_set_object(long user_index, long equipped_slot_index, long weapon_index)
{
	s_first_person_weapon *weapon = &first_person_users[user_index].weapons[equipped_slot_index];

	if (weapon_index != weapon->weapon_index)
	{
		if (weapon->weapon_index != NONE)
		{
			effects_set_first_person_weapon(user_index, weapon->weapon_index, false);
		}
		weapon->weapon_index = weapon_index;
		if (weapon_index != NONE)
		{
			effects_set_first_person_weapon(user_index, weapon_index, true);
		}
	}
}

#define MAX(a, b) ((a) > (b) ? (a) : (b))

// Finds an animation that a weapon plays in the first person view of the player who holds it, or null.
// first_sound_tag_index_out gets the tag index of its first sound, if it has one, and is left as it is otherwise.
// @retail 0x168470
s_animation const *first_person_weapon_animation_get(long weapon_index, long animation_name, long *first_sound_tag_index_out)
{
	s_animation const *result = NULL;
	s_first_person_object *weapon = first_person_object_get(weapon_index);
	s_first_person_weapon_definition *definition = first_person_object_definition_get(weapon);

	if (weapon->unit_index != NONE)
	{
		s_first_person_object *unit = first_person_object_get(weapon->unit_index);

		if (unit->player_index != NONE)
		{
			long character = first_person_player_get(unit->player_index)->character_type;

			if (character >= 0 && character < definition->interface_count)
			{
				s_first_person_interface *interface = &definition->interfaces[first_person_character_to_interface(character)];

				if (interface->animation_graph_index != NONE)
				{
					s_animation_state state;

					if (state.initialize(interface->animation_graph_index, NONE, true))
					{
						/* A string identifier stores the length in its high byte and the table index in its low sixteen bits. */
						long weapon_type = _string_id_current;
						long weapon_class = weapon_type;

						if (unit_is_dual_wielding(weapon->unit_index))
						{
							weapon_class = _animation_dual_weapon_class;
						}
						result = animation_find_weapon_set_entry(&state, weapon_class, weapon_type, animation_name);
						if (result && (short)animation_first_sound_index(result) != NONE && first_sound_tag_index_out)
						{
							*first_sound_tag_index_out = *(long *)((byte *)state.entry_get((short)animation_first_sound_index(result)) + 4);
						}
					}
					state.channels_clear_partial();
				}
			}
		}
	}
	return result;
}

// Converts frames at 30 per second to ticks. Type 0 uses the full length, type 1 uses event 4 if
// before the end, and other types use the primary event. Type 2 returns NONE for a missing event.
// Other missing events use the full length. Frame zero or no animation gives zero ticks.
// @retail 0x1685a6
short first_person_weapon_animation_ticks(long weapon_index, long animation_name, short type)
{
	short result = 0;
	s_animation const *animation = first_person_weapon_animation_get(weapon_index, animation_name, NULL);

	if (animation)
	{
		long frame_count = *(short const *)((byte const *)animation + 0x14);
		long event_frame = animation_find_event_frame(animation, 4);
		long frame;

		switch (type)
		{
		case 1:
			if (event_frame != NONE && frame_count > event_frame)
			{
				frame = event_frame;
				break;
			}
		case 0:
			frame = frame_count;
			break;
		case 2:
			frame = animation_primary_event_frame(animation);
			break;
		default:
			// Unlike type 2, these requests also use the full length for a primary event at frame zero.
			frame = animation_primary_event_frame(animation);
			if (frame <= 0)
			{
				frame = frame_count;
			}
			break;
		}

		if (frame == NONE)
		{
			result = NONE;
		}
		else if (frame > 0)
		{
			// Positive frame counts always take at least one tick.
			result = (short)game_time_seconds_to_ticks((real)frame * (1.0f / 30.0f));
			result = MAX(result, 1);
		}
	}
	return result;
}

// Gives the place and axes, in the world, of a marker on the first weapon of the player to whom the object or
// its topmost parent belongs. False if no local user sees that weapon in first person.
// @retail 0x16640f
bool first_person_weapon_get_marker(long object_index, long marker_name, point3f *position, vector3f *forward, vector3f *up)
{
	s_first_person_marker marker;
	long unit_index = object_get_root(object_index);
	long user_index = unit_get_player_index(unit_index) == NONE ? NONE : first_person_player_get(unit_get_player_index(unit_index))->local_user_index;
	bool result = false;

	if (user_index != NONE)
	{
		s_first_person_weapon *weapon = &first_person_users[user_index].weapons[0];

		if (TEST_FLAG(weapon->flags, _first_person_weapon_active_bit) &&
			first_person_weapon_get_markers_internal(weapon->weapon_index, marker_name, &marker, 1))
		{
			*position = marker.matrix.position;
			*forward = marker.matrix.forward;
			*up = marker.matrix.up;
			result = true;
		}
	}
	return result;
}

static inline void first_person_bits_reset(s_overlay_blend_counter *bits)
{
	bits->duration_ticks = 0;
	bits->progress_ticks = 0;
	bits->blend_flags = 0;
}

// Clears the first person state of every local user and marks each weapon as absent.
// @retail 0x165ce5
void first_person_users_reset_all(void)
{
	long user_index;

	for (user_index = 0; user_index < MAXIMUM_FIRST_PERSON_USERS; user_index++)
	{
		s_first_person_user *user = &first_person_users[user_index];
		long equipped_slot_index;

		memset(user, 0, sizeof(s_first_person_user));
		user->unit_index = NONE;
		user->character_index = NONE;
		user->adjustment_node_index = NONE;
		user->matrix = *g_real_math_identity_matrix4x3;
		for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
		{
			s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

			weapon->weapon_index = NONE;
			weapon->sound_index = NONE;
			weapon->sound_animation = NONE;
			weapon->animation.reset();
			weapon->movement_overlay.reset();
			weapon->charged_overlay.reset();
			first_person_indices_reset(&weapon->indices);
		}
		first_person_bits_reset(&user->overlay_blend);
		user->overlay_blend.curve_type = 1;
	}
}

/* in first_person_user_unit.cpp */
void first_person_user_set_unit(long unit_index, long user_index, long character_index);

// Takes the unit away from the first person state of every local user.
// @retail 0x165db0
void first_person_users_detach_all(void)
{
	long user_index;

	for (user_index = 0; user_index < MAXIMUM_FIRST_PERSON_USERS; user_index++)
	{
		first_person_user_clear_unit(user_index);
	}
}

// Rebuilds the first person weapon slots that show a weapon object that is being deleted.
// @retail 0x16651c
void __stdcall first_person_weapons_on_object_deleted(long weapon_index)
{
	long user_index;

	for (user_index = 0; user_index < MAXIMUM_FIRST_PERSON_USERS; user_index++)
	{
		s_first_person_user *user = &first_person_users[user_index];
		long equipped_slot_index;

		for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
		{
			if (user->weapons[equipped_slot_index].weapon_index == weapon_index)
			{
				first_person_weapon_rebuild(user_index, equipped_slot_index);
			}
		}
	}
}

// Requests the weapon's predicted resources and resets the periodic request timer to 30 ticks.
// @retail 0x16840e
void first_person_weapon_request_resources(long user_index, long equipped_slot_index)
{
	s_first_person_weapon *weapon = &first_person_users[user_index].weapons[equipped_slot_index];

	if (weapon->weapon_index != NONE)
	{
		s_first_person_weapon_definition *definition = first_person_object_definition_get(first_person_object_get(weapon->weapon_index));

		predicted_resources_request((s_predicted_resource_block const *)definition->preload_list, 0);
	}
	weapon->resource_request_ticks = 30;
}

/* the units' weapon slots, as read here */
struct s_first_person_unit_view
{
	byte unknown000[0x212];
	char weapon_slots[MAXIMUM_FIRST_PERSON_WEAPONS];
};

void __stdcall first_person_user_animate_weapons(long user_index);

// Follows each local user's unit and weapon slots, and updates the first person weapons for a tick.
// @retail 0x165dc1
void first_person_users_tick_all(void)
{
	long user_index;

	for (user_index = 0; user_index < MAXIMUM_FIRST_PERSON_USERS; user_index++)
	{
		long player_index = player_get_index(user_index);

		if (player_index != NONE)
		{
			s_first_person_user *user = &first_person_users[user_index];
			s_first_person_player *player = first_person_player_get(player_index);
			long character_index = first_person_character_from_player(player->character_type);

			if (user->unit_index != player->unit_index || user->character_index != character_index)
			{
				first_person_user_set_unit(player->unit_index, user_index, character_index);
			}
			if (user->unit_index != NONE)
			{
				long equipped_slot_index;

				for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
				{
					s_first_person_unit_view *unit = (s_first_person_unit_view *)first_person_object_get(user->unit_index);

					if (user->weapons[equipped_slot_index].weapon_index != unit_inventory_weapon_index(user->unit_index, unit->weapon_slots[equipped_slot_index]))
					{
						first_person_weapon_rebuild(user_index, equipped_slot_index);
					}
				}
				first_person_user_animate_weapons(user_index);
			}
		}
	}
}

void first_person_weapon_set_animation(long user_index, long equipped_slot_index, long animation_name, bool restart);

// Plays the state in the user's view or on the weapon if there is no local user. State 1 adds recoil.
// States 20, 21, 24 and 25 rebuild both slots. Reload states 10 to 12 suppress the sound fade.
// @retail 0x168896
void first_person_weapon_play_state(long user_index, long weapon_index, long equipped_slot_index, long state)
{
	long animation_name = first_person_weapon_state_animation(state);

	if (user_index != NONE)
	{
		s_first_person_weapon *weapon = &first_person_users[user_index].weapons[equipped_slot_index];
		bool restart;

		switch (state)
		{
		case _first_person_fire_0:
			weapon->fire_hold_ticks = 4;
			weapon->indices.recoil_velocity += 0.05f;
			break;
		case _first_person_draw:
		case _first_person_offhand_draw:
		case _first_person_remove:
		case _first_person_offhand_remove:
			{
				long slot;

				for (slot = 0; slot < MAXIMUM_FIRST_PERSON_WEAPONS; slot++)
				{
					first_person_weapon_rebuild(user_index, slot);
				}
			}
			break;
		}
		restart = weapon->sound_index != NONE && weapon->sound_animation != animation_name;
		if (state >= _first_person_reload_later_stage_empty && state <= _first_person_reload_end)
		{
			restart = false;
		}
		if (animation_name != NONE)
		{
			first_person_weapon_set_animation(user_index, equipped_slot_index, animation_name, restart);
		}
	}
	else if (weapon_index != NONE)
	{
		weapon_play_holder_animation(weapon_index, animation_name);
	}
}

// Changes the weapon animation, blending from the saved pose when requested. On success restart
// can fade the previous sound. The comparison with the overheat name (0xb00006d) cannot match
// because sound_animation holds only a short.
// @retail 0x166992
void first_person_weapon_set_animation(long user_index, long equipped_slot_index, long animation_name, bool restart)
{
	s_first_person_user *user = &first_person_users[user_index];
	s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

	if (user->unit_index != NONE && weapon->weapon_index != NONE)
	{
		s_first_person_weapon_definition *definition = first_person_object_definition_get(first_person_object_get(weapon->weapon_index));
		long current_animation = weapon->animation.animation_name;
		long weapon_class = first_person_weapon_mode_name(user_index);
		real blend_time;
		long flags;

		// Ignore repeats of either draw animation and, with bit 17, the first barrel's firing animation.
		// States 5 and 6 may interrupt only rest or idle.
		switch (animation_name)
		{
		case _animation_draw:
			if (current_animation == _animation_draw)
			{
				animation_name = NONE;
			}
			break;
		case _animation_fire_0:
			if (current_animation == _animation_fire_0 && TEST_FIELD_BIT(definition->holds_firing_animation))
			{
				return;
			}
			break;
		case 0x8000063:
		case 0x9000062:
			if (current_animation != _animation_idle && current_animation != 0x600005f)
			{
				animation_name = NONE;
			}
			break;
		case _animation_draw_alternate:
			if (current_animation == _animation_draw_alternate)
			{
				animation_name = NONE;
			}
			break;
		}
		if (animation_name == NONE)
		{
			return;
		}

		// The default blend lasts 0.267 seconds. Some melee and reload states halve it.
		// Shots and draw animations start no new blend.
		blend_time = 0.267f;
		switch (animation_name)
		{
		case _animation_melee:
		case _animation_first_person_reload_partial:
		case _animation_first_person_reload_empty:
		case _animation_melee_first:
		case _animation_first_person_reload_first_stage:
		case _animation_melee_random_0:
		case _animation_melee_random_1:
		case _animation_melee_random_2:
		case _animation_melee_random_3:
			blend_time = 0.1335f;
			break;
		case _animation_draw:
		case _animation_fire_0:
		case _animation_fire_1:
		case _animation_failed_shot_0:
		case _animation_failed_shot_1:
		case _animation_overheated:
		case _animation_first_person_reload_end:
		case _animation_draw_alternate:
			blend_time = 0.0f;
			break;
		}
		switch (animation_name)
		{
		case _animation_melee:
		case _animation_draw:
		case _animation_melee_first:
		case _animation_melee_second:
		case _animation_melee_third:
		case _animation_melee_random_0:
		case _animation_melee_random_1:
		case _animation_melee_random_2:
		case _animation_melee_random_3:
		case _animation_draw_alternate:
			first_person_weapon_reset_blend(user_index, equipped_slot_index);
			break;
		}
		if (blend_time > 0.0f)
		{
			first_person_weapon_save_orientations(user_index, equipped_slot_index, blend_time);
		}

		// Dual wielding selects sound and effect events by hand with flags 0x1000 and 0x2000.
		flags = 0x3f;
		if (weapon_class == _animation_dual_weapon_class)
		{
			flags = equipped_slot_index ? 0x203f : 0x103f;
		}
		if (weapon->animation.animation_set(_string_id_current, weapon_class, _string_id_default, animation_name, 0x82, flags) && restart &&
			weapon->sound_index != NONE && weapon->sound_animation != _animation_overheat)
		{
			sound_playback_fade_out(weapon->sound_index);
			weapon->sound_index = NONE;
			weapon->sound_animation = NONE;
		}
	}
}

// Most animations return to rest (0x400000c). Bit 17 delays that return while fire_hold_ticks runs.
// Overheating leads to 0xa000066 until recovery (0x8000071). A second barrel shot with reload style 3
// also enters that wait, even during the firing hold. Putting the weapon away keeps its last pose.
// @retail 0x16674e
void first_person_weapon_animation_finished(long user_index, long equipped_slot_index)
{
	s_first_person_user *user = &first_person_users[user_index];
	s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];
	s_first_person_weapon_definition *definition = first_person_object_definition_get(first_person_object_get(weapon->weapon_index));
	long animation_name = weapon->animation.animation_name;
	long next_animation = NONE;

	switch (animation_name)
	{
	case _animation_idle:
	case _animation_melee:
	case _animation_draw:
	case 0x600005f:
	case 0x8000063:
	case _animation_recover:
	case 0x9000062:
	case _animation_failed_shot_0:
	case _animation_failed_shot_1:
	case _animation_first_person_reload_partial:
	case _animation_first_person_reload_end:
	case _animation_lunge_strike:
	case _animation_first_person_reload_empty:
	case _animation_melee_third:
	case _animation_throw_grenade:
	case _animation_melee_random_0:
	case _animation_melee_random_1:
	case _animation_melee_random_2:
	case _animation_melee_random_3:
	case _animation_melee_after_first:
	case _animation_melee_after_second:
	case _animation_airborne_lunge_strike:
		next_animation = _animation_idle;
		break;
	case _animation_fire_0:
	case _animation_fire_1:
		if (!TEST_FIELD_BIT(definition->holds_firing_animation) || weapon->fire_hold_ticks <= 0)
		{
			next_animation = _animation_idle;
		}
		if (definition->reload_style == 3 && animation_name == _animation_fire_1)
		{
			next_animation = _animation_overheated;
		}
		break;
	case _animation_put_away:
		weapon->animation.flags |= 1;
		break;
	case _animation_overheated:
		if (!unit_weapon_is_awaiting_recovery(user->unit_index, equipped_slot_index))
		{
			next_animation = _animation_recover;
		}
		break;
	case _animation_lunge:
		next_animation = _animation_lunge_strike;
		break;
	case _animation_overheat:
	case _animation_throw_grenade_alternate:
	case _animation_draw_alternate:
		next_animation = _animation_overheated;
		break;
	case _animation_melee_first:
		next_animation = _animation_melee_after_first;
		break;
	case _animation_melee_second:
		next_animation = _animation_melee_after_second;
		break;
	case _animation_first_person_reload_first_stage:
	case _animation_first_person_reload_later_stage_partial:
	case _animation_first_person_reload_later_stage_empty:
		next_animation = _animation_first_person_reload_end;
		break;
	case _animation_airborne_lunge:
		next_animation = _animation_airborne_lunge_strike;
		break;
	}
	if (next_animation != NONE)
	{
		first_person_weapon_set_animation(user_index, equipped_slot_index, next_animation, false);
	}
}

static inline void transform4x3f_set_identity(transform4x3f *matrix)
{
	matrix->scale = 1.0f;
	matrix->forward.i = 1.0f;
	matrix->forward.j = 0.0f;
	matrix->forward.k = 0.0f;
	matrix->left.i = 0.0f;
	matrix->left.j = 1.0f;
	matrix->left.k = 0.0f;
	matrix->up.i = 0.0f;
	matrix->up.j = 0.0f;
	matrix->up.k = 1.0f;
	matrix->position.x = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.z = 0.0f;
}

/* Rebuilds the slot's animations and overlays for the equipped weapon. Both the weapon and arms
   must map to the animation graph or the slot stays empty. The second weapon controls only arm
   nodes with flag 0x20 and can mirror its root under the opposite hand. */
// @retail 0x167e86
void __stdcall first_person_weapon_rebuild(long user_index, long equipped_slot_index)
{
	s_first_person_globals_view *globals = (s_first_person_globals_view *)g_globals_tag;
	s_first_person_user *user = &first_person_users[user_index];
	s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];
	bool active = TEST_FLAG(weapon->flags, _first_person_weapon_active_bit);

	if (active)
	{
		first_person_weapon_set_active(user_index, equipped_slot_index, false);
	}
	first_person_weapon_set_object(user_index, equipped_slot_index, NONE);
	SET_FLAG(user->flags, _first_person_user_animated_bit, false);
	transform4x3f_set_identity(&user->adjustment);
	SET_FLAG(user->flags, _first_person_user_adjusted_bit, false);
	weapon->node_count = 0;
	SET_FLAG(weapon->flags, _first_person_weapon_animated_bit, false);
	SET_FLAG(weapon->flags, _first_person_weapon_arms_animated_bit, false);

	if (user->unit_index != NONE && user->character_index >= 0 && user->character_index < globals->representation_count)
	{
		s_player_representation *representation = &globals->representations[user->character_index];
		s_first_person_unit_view *unit = (s_first_person_unit_view *)first_person_object_get(user->unit_index);
		long weapon_index = unit_inventory_weapon_index(user->unit_index, unit->weapon_slots[equipped_slot_index]);

		if (weapon_index != NONE)
		{
			s_first_person_weapon_definition *definition = first_person_object_definition_get(first_person_object_get(weapon_index));
			long interface_index = first_person_character_to_interface(user->character_index);

			if (interface_index >= 0 && interface_index < definition->interface_count)
			{
				s_first_person_interface *interface = &definition->interfaces[interface_index];
				if (interface->render_model_index != NONE && interface->animation_graph_index != NONE)
				{
					s_animation_state *state;

					first_person_bits_reset(&user->overlay_blend);
					state = &weapon->animation;
					state->initialize(interface->animation_graph_index, NONE, false);
					if (equipped_slot_index == 0)
					{
						user->adjustment_node_index = state->node_find(0xe0000e0);
					}
					if (representation->arms_render_model_index != NONE &&
						state->node_map_build(representation->arms_render_model_index, &weapon->arms_node_count, weapon->arms_node_map))
					{
						SET_FLAG(weapon->flags, _first_person_weapon_arms_animated_bit, true);
						if (equipped_slot_index != 0)
						{
							s_graph_tag *graph = state->graph_get();
							long node_index;

							for (node_index = 0; node_index < weapon->arms_node_count; node_index++)
							{
								long graph_node_index = weapon->arms_node_map[node_index];

								if (graph_node_index != NONE && !(graph->nodes[graph_node_index].flags & 0x20))
								{
									weapon->arms_node_map[node_index] = NONE;
								}
							}
						}
					}
					if (state->node_map_build(interface->render_model_index, &weapon->weapon_node_count, weapon->weapon_node_map))
					{
						SET_FLAG(weapon->flags, _first_person_weapon_animated_bit, true);
						weapon->mirrored_root_node_index = NONE;
						weapon->mirrored_attachment_node_index = NONE;
						if (equipped_slot_index != 0 && weapon->weapon_node_count != 0)
						{
							s_graph_tag *graph = state->graph_get();
							long root_node_index = weapon->weapon_node_map[0];

							if (root_node_index != NONE)
							{
								s_graph_node const *root_node = &graph->nodes[root_node_index];

								if (root_node->parent_index != NONE)
								{
									short node_index;

									// The two attachment nodes have flags 8 and 0x10.
									if (graph->nodes[root_node->parent_index].flags & 8)
									{
										node_index = (short)animation_graph_find_flagged_node(graph, 0x10);
									}
									else
									{
										node_index = (short)animation_graph_find_flagged_node(graph, 8);
									}

									weapon->mirrored_attachment_node_index = node_index;
									if (node_index != NONE)
									{
										weapon->mirrored_root_node_index = (short)root_node_index;
									}
								}
							}
						}
					}

					if (TEST_FLAG(weapon->flags, _first_person_weapon_animated_bit) &&
						TEST_FLAG(weapon->flags, _first_person_weapon_arms_animated_bit))
					{
						long mode = first_person_weapon_mode_name(user_index);

						first_person_weapon_set_object(user_index, equipped_slot_index, weapon_index);
						weapon->idle_ticks = 0;
						weapon->indices.recoil_weight = 0.0f;
						weapon->indices.recoil_velocity = 0.0f;
						first_person_weapon_set_animation(user_index, equipped_slot_index, _animation_idle, true);
						weapon->sound_index = NONE;
						weapon->sound_animation = NONE;
						weapon->charged_overlay.clear();
						weapon->movement_overlay.clear();
						first_person_indices_reset(&weapon->indices);
						state->overlay_play_for_class(&weapon->charged_overlay, 0x803f, mode, _string_id_current, 0x12000068);
						*(c_animation_in_graph *)&weapon->indices.sway_graph_index = state->overlay_find_for_class(mode, _string_id_current, 0x8000061);
						*(c_animation_in_graph *)&weapon->indices.ammo_graph_index = state->overlay_find_for_class(mode, _string_id_current, 0xa000069);
						*(c_animation_in_graph *)&weapon->indices.aiming_graph_index = state->overlay_find_for_class(mode, _string_id_current, 0xe0000de);
						if (active)
						{
							first_person_weapon_set_active(user_index, equipped_slot_index, true);
						}
					}
				}
			}
		}
	}
	first_person_weapon_request_resources(user_index, equipped_slot_index);
}

/* The throttle gives forward (i) and left (j) movement commands from -1 to 1. */
struct s_first_person_unit_control_view
{
	byte unknown000[0x1b0];
	vector3f throttle;
};

struct s_first_person_weapon_overlay_view
{
	byte unknown000[0x188];
	real charge_intensity;
};

struct s_first_person_sway_definition
{
	byte unknown000[0x2e0];
	real aim_sway_acceleration;
	real aim_sway_speed;
	real look_sway_acceleration;
	real look_sway_speed;
};

/* The settings of the idle animations: the bounds of the delay in seconds, and idle_chance, the chance that
   none plays when the delay is over. */
struct s_first_person_weapon_globals
{
	byte unknown00[0x94];
	real_bounds idle_delay;
	real idle_chance;
};

struct s_first_person_idle_globals_view
{
	byte unknown000[0x134];
	s_first_person_weapon_globals *player_settings;
};

struct s_index_pair;
struct s_index_triple;
void __stdcall first_person_weapon_compute_nodes(long user_index, long equipped_slot_index);

point2f *g_real_math_zero_euler2d = (point2f *)g_real_math_zero_components;

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

static __forceinline real random_next_real(dword *seed, char const *file, long line);

// Advances both weapons by one tick and builds the active poses. The first weapon sets the speed
// and acceleration of sway from movement and turning. Turning uses the previous tick's angle changes.
// @retail 0x166d75
void __stdcall first_person_user_animate_weapons(long user_index)
{
	s_first_person_user *user = &first_person_users[user_index];

	if (user->unit_index != NONE)
	{
		s_first_person_unit_control_view *unit = (s_first_person_unit_control_view *)first_person_object_get(user->unit_index);
		long mode = first_person_weapon_mode_name(user_index);
		real spring_a = 72.0f;
		real spring_b = 15.0f;
		real spring_c = 27.0f;
		real spring_d = 6.0f;
		s_first_person_weapon *first_weapon = &user->weapons[0];
		s_view_angles look_angles;
		s_view_angles const *look;
		dword flags;
		long equipped_slot_index;

		if (first_weapon && first_weapon->weapon_index != NONE)
		{
			s_first_person_sway_definition *definition =
				(s_first_person_sway_definition *)first_person_object_definition_get(first_person_object_get(first_weapon->weapon_index));

			if (definition->aim_sway_acceleration != 0.0f)
			{
				spring_a = definition->aim_sway_acceleration;
			}
			if (definition->aim_sway_speed != 0.0f)
			{
				spring_b = definition->aim_sway_speed;
			}
			if (definition->look_sway_acceleration != 0.0f)
			{
				spring_c = definition->look_sway_acceleration;
			}
			if (definition->look_sway_speed != 0.0f)
			{
				spring_d = definition->look_sway_speed;
			}
		}
		real_approach_with_acceleration((real *)&user->sway_state[0x0], (real *)&user->sway_state[0x8], unit->throttle.i, g_game_time_globals->seconds_per_tick, spring_b, spring_a, false, -1.0f, 1.0f);
		real_approach_with_acceleration((real *)&user->sway_state[0x4], (real *)&user->sway_state[0xc], unit->throttle.j, g_game_time_globals->seconds_per_tick, spring_b, spring_a, false, -1.0f, 1.0f);
		look_angles.yaw = PIN(*(real *)&user->sway_state[0x28] / g_game_time_globals->seconds_per_tick, -1.0f, 1.0f);
		s_game_time_globals &frame_settings = *g_game_time_globals;
		look_angles.pitch = PIN(*(real *)&user->sway_state[0x2c] * (-1.0f / frame_settings.seconds_per_tick), -1.0f, 1.0f);
		real_approach_with_acceleration((real *)&user->sway_state[0x10], (real *)&user->sway_state[0x18], look_angles.yaw, frame_settings.seconds_per_tick, spring_d, spring_c, false, -1.0f, 1.0f);
		real_approach_with_acceleration((real *)&user->sway_state[0x14], (real *)&user->sway_state[0x1c], look_angles.pitch, frame_settings.seconds_per_tick, spring_d, spring_c, false, -1.0f, 1.0f);

		look = &g_player_control_globals->entries[user_index].angles;
		flags = user->flags;
		if (TEST_FLAG(flags, _first_person_user_active_bit))
		{
			*(real *)&user->sway_state[0x28] = angle_subtract_wrapped(look->yaw, *(real *)&user->sway_state[0x20]);
			*(real *)&user->sway_state[0x2c] = angle_subtract_wrapped(look->pitch, *(real *)&user->sway_state[0x24]);
		}
		else
		{
			*(point2f *)&user->sway_state[0x28] = *g_real_math_zero_euler2d;
		}
		*(real *)&user->sway_state[0x20] = look->yaw;
		*(real *)&user->sway_state[0x24] = look->pitch;
		user->flags = flags | FLAG(_first_person_user_active_bit);

		for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
		{
			s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];
			bool active;

			if (weapon->fire_hold_ticks > 0)
			{
				weapon->fire_hold_ticks--;
			}
			active = false;
			if (user->unit_index != NONE && weapon->weapon_index != NONE)
			{
				active = !camera_get_view_type(user_index) && animation_state_has_animation((s_index_triple *)&weapon->animation);
			}
			first_person_weapon_set_active(user_index, equipped_slot_index, active);

			if (weapon->weapon_index != NONE)
			{
				s_animation_state *animation = &weapon->animation;
				s_first_person_weapon_overlay_view *weapon_object = (s_first_person_weapon_overlay_view *)first_person_object_get(weapon->weapon_index);
				byte *orientations = first_person_orientations + (equipped_slot_index + user_index * MAXIMUM_FIRST_PERSON_WEAPONS) * 0x1000;
				animation_event_callback callback = equipped_slot_index == 0 ? (animation_event_callback)first_person_weapon_sound_event_right :
					(animation_event_callback)first_person_weapon_sound_event_left;
				real throttle_speed;
				bool is_moving;
				bool is_sprinting;
				c_animation_channel *channel;

				if (animation->update(callback, user_index, weapon->orientation_count,
					(s_blend_orientation *)(orientations + 0x800), (s_blend_orientation const *)orientations))
				{
					long channel_byte = animation->channels[0].status_flags;

					if ((channel_byte & 2) || (channel_byte & 8))
					{
						first_person_weapon_animation_finished(user_index, equipped_slot_index);
					}
				}
				// Sprinting selects overlay 0x60000d8 when available.
				throttle_speed = magnitude3d(&unit->throttle);
				is_moving = throttle_speed > 0.1f;
				is_sprinting = is_moving && unit_is_sprinting(user->unit_index);
				if (unit_is_airborne(user->unit_index))
				{
					is_moving = false;
					is_sprinting = false;
				}
				if (is_sprinting)
				{
					c_animation_in_graph animation_id = animation->overlay_get(0x60000d8);

					if (animation_id.index == NONE)
					{
						is_sprinting = false;
					}
				}
				if (animation_channel_has_animation((s_index_pair *)&weapon->movement_overlay))
				{
					bool should_clear;

					if (is_moving)
					{
						if (!is_sprinting)
						{
							weapon->movement_overlay.rate = PIN(throttle_speed, 0.5f, 1.0f);
						}
						else
						{
							weapon->movement_overlay.rate = 1.0f;
						}
					}
					else if (is_sprinting)
					{
						weapon->movement_overlay.rate = 1.0f;
					}
					animation->channel_update(&weapon->movement_overlay, NULL, 0);
					if (!is_moving && !is_sprinting)
					{
						should_clear = true;
					}
					else
					{
						long current_set = weapon->movement_overlay.set_id;

						should_clear = is_sprinting && current_set != 0x60000d8 || !is_sprinting && current_set == 0x60000d8;
					}
					if (should_clear)
					{
						weapon->movement_overlay.clear();
						if (!is_moving && !is_sprinting && weapon->animation.animation_name == _animation_idle)
						{
							first_person_weapon_save_orientations(user_index, equipped_slot_index, 0.267f);
						}
					}
				}
				if ((is_moving || is_sprinting) && !animation_channel_has_animation((s_index_pair *)&weapon->movement_overlay))
				{
					if (is_sprinting)
					{
						weapon->animation.overlay_play_for_class(&weapon->movement_overlay, 0x3f, mode, _string_id_current, 0x60000d8);
						first_person_weapon_save_orientations(user_index, equipped_slot_index, 0.1335f);
					}
					else if (is_moving)
					{
						weapon->animation.overlay_play_for_class(&weapon->movement_overlay, 0x803f, mode, _string_id_current, 0x6000060);
						first_person_weapon_save_orientations(user_index, equipped_slot_index, 0.1335f);
					}
				}
				// Leaving the charged trigger animation clears this overlay until the slot is rebuilt.
				channel = &weapon->charged_overlay;
				if (animation_channel_has_animation((s_index_pair *)channel))
				{
					if (weapon->animation.animation_name == _animation_first_person_charge)
					{
						real frame;

						weapon->animation.overlay_play_for_class(&weapon->charged_overlay, 0x803f, mode, _string_id_current, 0x12000068);
						frame = (weapon_object->charge_intensity + 1.0f) * g_game_time_globals->seconds_per_tick * 2.0f +
							weapon->charged_overlay.frame_position * (1.0f / 30.0f);
						weapon->charged_overlay.set_frame_position((real)fmod(frame, weapon->charged_overlay.get_duration()) * 30.0f);
					}
					else
					{
						channel->clear();
					}
				}

				real_approach_with_acceleration(&weapon->indices.recoil_weight, &weapon->indices.recoil_velocity, 0.0f, g_game_time_globals->seconds_per_tick, 6.0f, 9.0f, false, 0.0f, 1.0f);
				if (weapon->indices.recoil_weight == 1.0f)
				{
					weapon->indices.recoil_velocity = 0.0f;
				}
				weapon->animation.blend_counters_update();
				// At rest, a random delay and chance govern idle animation 0x600005f.
				// Aiming, zooming, recoil or sway cancels it.
				if (player_control_get_aim_score(user_index) == 0.0f && player_control_current_magnification_index(user_index) == NONE &&
					weapon->indices.recoil_weight == 0.0f && *(real *)&user->sway_state[0x0] == 0.0f &&
					*(real *)&user->sway_state[0x4] == 0.0f && *(real *)&user->sway_state[0x10] == 0.0f &&
					*(real *)&user->sway_state[0x14] == 0.0f)
				{
					if (weapon->animation.animation_name == _animation_idle)
					{
						s_first_person_weapon_globals *globals = ((s_first_person_idle_globals_view *)g_globals_tag)->player_settings;

						if (weapon->idle_delay_ticks == 0)
						{
							weapon->idle_delay_ticks = (short)game_time_seconds_to_ticks(random_real_between(&g_random_seeds->seed, NULL, 0,
								globals->idle_delay.lo, globals->idle_delay.hi));
						}
						if (++weapon->idle_ticks > weapon->idle_delay_ticks)
						{
							weapon->idle_delay_ticks = 0;
							if (random_next_real(&g_random_seeds->seed, NULL, 0) >= globals->idle_chance)
							{
								first_person_weapon_set_animation(user_index, equipped_slot_index, 0x600005f, true);
							}
						}
					}
					else
					{
						weapon->idle_ticks = 0;
					}
				}
				else
				{
					weapon->idle_ticks = 0;
					if (weapon->animation.animation_name == 0x600005f)
					{
						first_person_weapon_set_animation(user_index, equipped_slot_index, _animation_idle, true);
					}
				}
				if (TEST_FLAG(weapon->flags, _first_person_weapon_active_bit))
				{
					first_person_weapon_compute_nodes(user_index, equipped_slot_index);
				}
			}
			if (--weapon->resource_request_ticks <= 0 && !cutscene_is_playing())
			{
				first_person_weapon_request_resources(user_index, equipped_slot_index);
			}
		}
		if (!TEST_FLAG(user->weapons[0].flags, _first_person_weapon_active_bit) &&
			!TEST_FLAG(user->weapons[1].flags, _first_person_weapon_active_bit))
		{
			SET_FLAG(user->flags, _first_person_user_active_bit, false);
		}
		if (user->overlay_blend.duration_ticks)
		{
			animation_blend_counter_advance((s_blend_counter *)&user->overlay_blend);
		}
	}
}

/* the parts of the weapon, its definition and the render models read here */
struct s_first_person_ammunition_view
{
	byte unknown000[0x188];
	real charge_intensity;
	byte unknown18c[0x226 - 0x18c];
	short remaining_reload_ticks;
	short reload_duration_ticks;
	byte unknown22a[2];
	short loaded_round_count;
};

struct s_first_person_magazine_view
{
	byte unknown00[0xa];
	short rounds_maximum;
};

struct s_first_person_pose_definition
{
	byte unknown000[0x292];
	short reload_style;
	byte unknown294[0x2a8 - 0x294];
	long interface_count;
	s_first_person_interface *interfaces;
	byte unknown2b0[0x2c4 - 0x2b0];
	s_first_person_magazine_view *magazines;
	byte unknown2c8[0x308 - 0x2c8];
	point3f first_person_offset;
};

struct s_render_model_default_node
{
	byte unknown00[0xc];
	point3f default_translation;
	quaternionf default_rotation;
	byte unknown28[0x60 - 0x28];
};

struct s_render_model_default_nodes
{
	byte unknown00[0x48];
	long node_count;
	s_render_model_default_node *nodes;
};

/* the orientation of a node (0x20 bytes) */
struct s_node_orientation
{
	quaternionf rotation;
	point3f position;
	real scale;
};

/* Puts the nodes of a render model that the graph has into their default pose. */
static __forceinline void first_person_orientations_set_default(s_render_model_default_nodes const *render_model, long const *node_map,
	s_node_orientation *orientations)
{
	short node_index;

	for (node_index = 0; node_index < render_model->node_count; node_index++)
	{
		s_render_model_default_node const *node = &render_model->nodes[node_index];
		short graph_node_index = (short)node_map[node_index];

		if (graph_node_index != NONE)
		{
			orientations[graph_node_index].rotation = node->default_rotation;
			orientations[graph_node_index].position = node->default_translation;
			orientations[graph_node_index].scale = 1.0f;
		}
	}
}

/* Samples a sway animation at its frame for the sign of the value, with the value's size times weight as the
   weight. value is read again after the frame is set, to match the original's code. */
#define FIRST_PERSON_CHANNEL_SAMPLE_SWAY(channel, value, positive_frame, negative_frame, weight, node_count, orientations) \
	if ((value) > 0.0f) \
	{ \
		(channel).set_frame_position(positive_frame); \
		(channel).sample(NULL, (value) * (weight), NULL, (node_count), (real_quaternion_transform *)(orientations), 0, 0); \
	} \
	else if (0.0f > (value)) \
	{ \
		(channel).set_frame_position(negative_frame); \
		(channel).sample(NULL, 0.0f - (value) * (weight), NULL, (node_count), (real_quaternion_transform *)(orientations), 0, 0); \
	}

/* Builds the weapon and arm matrices from the current animation, overlays and saved pose.
   Animation flag 0x10 fades out movement, charge, aim and sway. The ammunition display still
   applies at full weight before the pose blend. */
// @retail 0x16760c
void __stdcall first_person_weapon_compute_nodes(long user_index, long equipped_slot_index)
{
	s_first_person_user *user = &first_person_users[user_index];
	s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];
	long weapon_index = weapon->weapon_index;

	if (weapon_index != NONE)
	{
		s_first_person_ammunition_view *weapon_object = (s_first_person_ammunition_view *)first_person_object_get(weapon_index);
		s_first_person_pose_definition *definition =
			(s_first_person_pose_definition *)first_person_object_definition_get((s_first_person_object *)weapon_object);
		long interface_index = first_person_character_to_interface(user->character_index);
		s_render_model_default_nodes *weapon_node_source = (s_render_model_default_nodes *)
			g_tag_instances[definition->interfaces[interface_index].render_model_index & 0xffff].bytes;
		s_render_model_default_nodes *arms_model = (s_render_model_default_nodes *)
			g_tag_instances[((s_first_person_globals_view *)g_globals_tag)->representations[user->character_index].arms_render_model_index & 0xffff].bytes;
		s_animation_state *state = &weapon->animation;
		c_animation_channel channel;
		byte *orientations;
		transform4x3f root;
		long node_index;

		if (weapon->weapon_node_count != weapon_node_source->node_count || weapon->arms_node_count != arms_model->node_count)
		{
			first_person_weapon_rebuild(user_index, equipped_slot_index);
		}
		weapon->orientation_count = state->node_count_get();
		orientations = first_person_orientations + (equipped_slot_index + user_index * MAXIMUM_FIRST_PERSON_WEAPONS) * 0x1000;
		for (node_index = 0; node_index < weapon->orientation_count; node_index++)
		{
			((s_node_orientation *)orientations)[node_index] = *(s_node_orientation *)g_real_math_identity_transform;
		}
		first_person_orientations_set_default(weapon_node_source, weapon->weapon_node_map, (s_node_orientation *)orientations);
		first_person_orientations_set_default(arms_model, weapon->arms_node_map, (s_node_orientation *)orientations);

		if (animation_state_has_animation((s_index_triple *)state))
		{
			bool full_blend = true;
			s_animation *animation;
			real blend_time;

			state->sample(0, 1.0f, NULL, (real_quaternion_transform *)orientations, 0, 0, weapon->orientation_count);
			object_apply_function_animations(weapon_index, weapon_node_source, state, 0, weapon->orientation_count, orientations);
			animation = state->channels[0].animation_channel_get_clip();
			if (animation && (((byte *)animation)[0x18] & 0x10))
				full_blend = false;
			blend_time = full_blend ? 0.4f : 0.2f;
			animation_blend_counter_set((s_blend_counter *)&user->overlay_blend, full_blend, blend_time);
			if (user->overlay_blend.duration_ticks)
			{
				real weight = animation_blend_get_weight((s_blend_counter *)&user->overlay_blend);

				if (weight > 0.0001f)
				{
					bool aimed;

					if (animation_channel_has_animation((s_index_pair *)&weapon->movement_overlay))
					{
						weapon->movement_overlay.sample(NULL, weight, NULL, weapon->orientation_count, (real_quaternion_transform *)orientations, 0, 0);
					}
					if (animation_channel_has_animation((s_index_pair *)&weapon->charged_overlay))
					{
						weapon->charged_overlay.sample(NULL, weight * (weapon_object->charge_intensity + 0.5f), NULL, weapon->orientation_count,
							(real_quaternion_transform *)orientations, 0, 0);
					}
					aimed = false;
					if (weapon->indices.aiming_animation_index != NONE &&
						state->channel_play(&channel, *(c_animation_in_graph *)&weapon->indices.aiming_graph_index, 0))
					{
						channel.sample_aiming(*(real *)&user->sway_state[0x10], *(real *)&user->sway_state[0x24], weight, NULL,
							weapon->orientation_count, (real_quaternion_transform *)orientations);
						aimed = true;
					}
					if (weapon->indices.sway_animation_index != NONE &&
						state->channel_play(&channel, *(c_animation_in_graph *)&weapon->indices.sway_graph_index, 0))
					{
						// Sway needs nine frames. Forward and back use 0 and 1, sideways 3 and 2,
						// yaw 4 and 5, pitch 7 and 6, and recoil 8. Aiming replaces yaw and pitch.
						if (channel.animation_channel_get_clip()->frame_count >= 9)
						{
							FIRST_PERSON_CHANNEL_SAMPLE_SWAY(channel, *(real const *)&user->sway_state[0x0], 0.0f, 1.0f, weight, weapon->orientation_count, orientations);
							FIRST_PERSON_CHANNEL_SAMPLE_SWAY(channel, *(real const *)&user->sway_state[0x4], 3.0f, 2.0f, weight, weapon->orientation_count, orientations);
							if (!aimed)
							{
								FIRST_PERSON_CHANNEL_SAMPLE_SWAY(channel, *(real const *)&user->sway_state[0x10], 4.0f, 5.0f, weight, weapon->orientation_count, orientations);
								FIRST_PERSON_CHANNEL_SAMPLE_SWAY(channel, *(real const *)&user->sway_state[0x14], 7.0f, 6.0f, weight, weapon->orientation_count, orientations);
							}
							if (weapon->indices.recoil_weight > 0.0f)
							{
								channel.set_frame_position(8.0f);
								channel.sample(NULL, weapon->indices.recoil_weight * weight, NULL, weapon->orientation_count,
									(real_quaternion_transform *)orientations, 0, 0);
							}
						}
						else
						{
							weapon->indices.sway_graph_index = NONE;
							weapon->indices.sway_animation_index = NONE;
						}
					}
				}
			}
			if (weapon->indices.ammo_animation_index != NONE &&
				state->channel_play(&channel, *(c_animation_in_graph *)&weapon->indices.ammo_graph_index, 0))
			{
				s_animation *ammo_animation = channel.animation_channel_get_clip();
				long frame;

				// Loaded rounds select the frame. In these style 2 reloads the display moves
				// from the current count at tick 44 to the available magazine load at tick 49.
				if (definition->reload_style == 2 &&
					(state->animation_name == _animation_first_person_reload_empty || state->animation_name == _animation_first_person_reload_partial))
				{
					short rounds = weapon_object->loaded_round_count;
					short loaded = weapon_object->reload_duration_ticks - weapon_object->remaining_reload_ticks;

					if (loaded >= 0x2c)
					{
						real excess = (real)(loaded - 0x2c);
						real fraction = excess * 0.2f;
						s_first_person_magazine_view *magazine = definition->magazines;
						short maximum;
						short total;

						if (fraction > 1.0f)
						{
							fraction = 1.0f;
						}
						total = (short)weapon_get_total_rounds(0, weapon_index, false);
						maximum = magazine->rounds_maximum;
						if (total > maximum)
						{
							total = maximum;
						}
						rounds += (long)((real)(total - rounds) * fraction);
					}
					frame = rounds;
				}
				else
				{
					short rounds = weapon_object->loaded_round_count;

					if (rounds < 0)
					{
						frame = 0;
					}
					else
					{
						frame = ammo_animation->frame_count - 1;
						if (rounds <= frame)
							frame = rounds;
					}
				}
				channel.set_frame_position((real)frame);
				channel.sample(NULL, 1.0f, NULL, weapon->orientation_count, (real_quaternion_transform *)orientations, 0, 0);
			}
			if (TEST_FLAG(user->flags, _first_person_user_animated_bit) && state->pose_blend.duration_ticks)
			{
				state->orientations_blend((s_blend_orientation const *)(orientations + 0x800), (short)weapon->orientation_count,
					NULL, (s_blend_orientation *)orientations);
			}
		}

		SET_FLAG(user->flags, _first_person_user_animated_bit, true);
		matrix4x3_from_position(&definition->first_person_offset, &root);
		weapon->node_count = weapon->orientation_count;
		if (weapon->mirrored_root_node_index != NONE && weapon->mirrored_attachment_node_index != NONE)
		{
			state->nodes_compute_mirrored(weapon->nodes, (rigid_transform_scaled const *)orientations, &root,
				weapon->mirrored_root_node_index, weapon->mirrored_attachment_node_index);
		}
		else
		{
			state->nodes_compute(weapon->nodes, (rigid_transform_scaled const *)orientations, &root);
		}
		if (equipped_slot_index == 0)
		{
			if (user->adjustment_node_index != NONE)
			{
				user->adjustment = weapon->nodes[user->adjustment_node_index];
				user->adjustment.position.x -= definition->first_person_offset.x;
				user->adjustment.position.y -= definition->first_person_offset.y;
				user->adjustment.position.z -= definition->first_person_offset.z;
				SET_FLAG(user->flags, _first_person_user_adjusted_bit, true);
			}
			else
			{
				SET_FLAG(user->flags, _first_person_user_adjusted_bit, false);
			}
		}
	}
}

/* The timer of the fade by which a unit's hands reach for its weapon. aiming_offset leads to the part of the
   unit that holds it. */
struct s_unit_aiming_offset_view
{
	byte unknown000[0x33e];
	short aiming_offset;
};

struct s_unit_aiming_blend_view
{
	byte unknown00[0x80];
	s_blend_counter blend;
};

/* a render model's marker group (0xc bytes) and its markers */
struct s_render_model_marker_view
{
	byte unknown00[2];
	byte node_index;
	byte unknown03;
	point3f position;
	quaternionf rotation;
};

struct s_first_person_marker_group
{
	long name;
	long marker_count;
	s_render_model_marker_view *markers;
};

struct s_render_model_markers_view
{
	byte unknown00[0x48];
	long node_count;
	byte unknown4c[0x5c - 0x4c];
	s_first_person_marker_group *marker_groups;
};

/* Pulls the first person arms to the markers of a single weapon, by the weight of the same fade that does so
   for the unit's own limbs (unit_animation_hold_weapon). The graph names the pairs of markers. */
// @retail 0x168644
void first_person_arms_attach_to_weapon(long user_index, s_first_person_model *arms, s_first_person_model *weapon_node_source)
{
	s_first_person_user *user = &first_person_users[user_index];
	long unit_index = user->unit_index;

	if (unit_index != NONE && TEST_FLAG(user->weapons[0].flags, _first_person_weapon_active_bit) &&
		!TEST_FLAG(user->weapons[1].flags, _first_person_weapon_active_bit) && user->weapons[0].weapon_index != NONE &&
		!unit_is_dual_wielding(unit_index))
	{
		s_unit_aiming_offset_view *unit = (s_unit_aiming_offset_view *)first_person_object_get(unit_index);
		s_unit_aiming_blend_view *aiming = (s_unit_aiming_blend_view *)((byte *)unit + unit->aiming_offset);
		s_animation_state *state = &user->weapons[0].animation;

		if (animation_state_has_animation((s_index_triple *)state) && aiming->blend.duration_ticks)
		{
			real weight = animation_blend_get_weight(&aiming->blend);

			if (!(0.0001f > (real)fabs(weight)))
			{
				s_graph_pair_iterator iterator;

				animation_marker_pair_iterator_reset((long *)&iterator);
				while (state->pairs_iterate(&iterator))
				{
					if (iterator.b != NONE && iterator.b != 0 && user->character_index >= 0 &&
						user->character_index < ((s_first_person_globals_view *)g_globals_tag)->representation_count)
					{
						long arms_render_model_index =
							((s_first_person_globals_view *)g_globals_tag)->representations[user->character_index].arms_render_model_index;
						long interface_index = first_person_character_to_interface(user->character_index);
						long weapon_render_model_index =
							first_person_object_definition_get(first_person_object_get(user->weapons[0].weapon_index))->
								interfaces[interface_index].render_model_index;

						if (arms_render_model_index != NONE && weapon_render_model_index != NONE)
						{
							s_render_model_markers_view *arms_definition =
								(s_render_model_markers_view *)g_tag_instances[arms_render_model_index & 0xffff].bytes;
							long arms_group_index = render_model_marker_group_index(arms_render_model_index, iterator.a);
							long weapon_group_index = render_model_marker_group_index(weapon_render_model_index, iterator.b);

							if (arms_group_index != NONE && weapon_group_index != NONE)
							{
								s_first_person_marker_group *arms_group = &arms_definition->marker_groups[arms_group_index];
								s_first_person_marker_group *weapon_group = &((s_render_model_markers_view *)
									g_tag_instances[weapon_render_model_index & 0xffff].bytes)->marker_groups[weapon_group_index];

								/* Read this way to match the original's code. */
								long arms_marker_count = *(volatile long *)&arms_group->marker_count;

								if (arms_marker_count > 0 && weapon_group->marker_count > 0)
								{
									s_render_model_marker_view *weapon_marker = weapon_group->markers;
									s_render_model_marker_view *arms_marker = arms_group->markers;
									transform4x3f arms_matrix;
									transform4x3f weapon_matrix;

									matrix4x3_from_position_and_quaternion(&arms_matrix, &arms_marker->position, &arms_marker->rotation);
									matrix4x3_from_position_and_quaternion(&weapon_matrix, &weapon_marker->position,
										&weapon_marker->rotation);
									matrix4x3_concatenate(&weapon_node_source->nodes[weapon_marker->node_index], &weapon_matrix, &weapon_matrix);
									render_model_reach_marker_target(arms_render_model_index, arms_marker->node_index, arms->nodes, &arms_matrix,
										&weapon_matrix, weight, arms_definition->node_count);
								}
							}
						}
					}
				}
			}
		}
	}
}

/* Sets the user's world matrix from the camera and inverse adjustment. Returns the model count
   in drawing order, with the arms first, then active weapons and optionally the unit's body.
   Campaign modifier 6 suppresses all of them. */
// @retail 0x165f16
long __stdcall first_person_weapons_get_models(long user_index, long unit_index, long maximum_count,
	s_first_person_model *models)
{
	long count = 0;

	if (!campaign_modifier_is_active(6) && user_index != NONE)
	{
		s_first_person_user *user = &first_person_users[user_index];
		bool active = false;
		bool armed = false;
		long equipped_slot_index;

		for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
		{
			s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

			active |= TEST_FLAG(weapon->flags, _first_person_weapon_active_bit);
			armed |= weapon->weapon_index != NONE;
		}
		if (active && armed && user->unit_index == unit_index && user->unit_index != NONE)
		{
			s_first_person_globals_view *globals = (s_first_person_globals_view *)g_globals_tag;

			if (user->character_index >= 0 && user->character_index < globals->representation_count)
			{
				s_player_representation *representation = &globals->representations[user->character_index];
				long arms_render_model_index = representation->arms_render_model_index;
				long body_render_model_index = representation->body_render_model_index;
				long unit_node_count = 0;
				transform4x3f *unit_nodes = NULL;
				long unit_render_model_index = NONE;
				transform4x3f base;
				transform4x3f adjustment;
				s_first_person_model *model;

				if (unit_index != NONE)
				{
					long model_index = *(long *)((byte *)first_person_object_definition_get(first_person_object_get(unit_index)) + 0x38);

					if (model_index != NONE)
					{
						long render_model_index = *(long *)(g_tag_instances[model_index & 0xffff].bytes + 4);

						if (render_model_index != NONE)
						{
							unit_render_model_index = render_model_index;
							unit_nodes = object_nodes_get(unit_index, &unit_node_count);
						}
					}
				}
				matrix4x3_from_position_and_axes(&base, &g_render_view_storage.camera.position, &g_render_view_storage.camera.forward, &g_render_view_storage.camera.up);
				if (TEST_FLAG(user->flags, _first_person_user_adjusted_bit))
				{
					matrix4x3_invert(&user->adjustment, &adjustment);
					matrix4x3_concatenate(&base, &adjustment, &base);
				}
				user->matrix = base;
				// Both weapons contribute to one arms model. Its slot counts even when maximum_count
				// is too small to build it.
				count = 1;
				for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
				{
					s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

					if (TEST_FLAG(weapon->flags, _first_person_weapon_active_bit) && weapon->weapon_index != NONE &&
						maximum_count > 1 && TEST_FLAG(weapon->flags, _first_person_weapon_arms_animated_bit) &&
						arms_render_model_index != NONE)
					{
						first_person_model_build(arms_render_model_index, weapon->node_count, weapon->nodes, unit_index, 1, &base,
							weapon->arms_node_map, models);
					}
				}
				model = &models[1];
				for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
				{
					s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

					if (TEST_FLAG(weapon->flags, _first_person_weapon_active_bit) && weapon->weapon_index != NONE)
					{
						long interface_index = first_person_character_to_interface(user->character_index);
						long render_model_index = first_person_object_definition_get(first_person_object_get(weapon->weapon_index))->
							interfaces[interface_index].render_model_index;

						if (count < maximum_count && TEST_FLAG(weapon->flags, _first_person_weapon_animated_bit) &&
							render_model_index != NONE)
						{
							transform4x3f *nodes = weapon->nodes;

							first_person_model_build(render_model_index, NONE, nodes, weapon->weapon_index, 1, &base,
								(long *)((byte *)nodes - ((byte *)weapon->nodes - (byte *)weapon->weapon_node_map)), model);
							count++;
							model++;
						}
					}
				}
				if (count < maximum_count && body_render_model_index != NONE && unit_render_model_index != NONE && unit_nodes)
				{
					s_first_person_render_model *unit_model =
						(s_first_person_render_model *)g_tag_instances[unit_render_model_index & 0xffff].bytes;
					s_first_person_render_model *body = (s_first_person_render_model *)g_tag_instances[body_render_model_index & 0xffff].bytes;

					// The body reuses the unit's nodes. A nonzero threshold at +0x70 requires the
					// camera's forward vector to have a lower vertical component.
					if (body->node_count == unit_model->node_count &&
						*(long *)((byte *)body + 0x44) == *(long *)((byte *)unit_model + 0x44) &&
						(*(real *)((byte *)body + 0x70) == 0.0f || *(real *)((byte *)body + 0x70) > g_render_view_storage.camera.forward.k))
					{
						first_person_model_build(body_render_model_index, unit_node_count, unit_nodes, unit_index, 0, NULL, NULL,
							&models[count]);
						count++;
					}
				}
				first_person_arms_attach_to_weapon(user_index, models, &models[1]);
			}
		}
	}
	return count;
}
