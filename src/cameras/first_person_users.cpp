// @flags /O1 /Oi /arch:SSE /Gr
/* The first person weapons of the local users, their animations, sounds and recoil, and the models and
   markers built from their poses. A marker is a named attachment point on the model.
   An animation graph lists clips and the nodes (moving parts) that they animate.
   A set name such as idle tells the graph which clip to look up. A channel plays one clip at a time.
   An overlay adds motion such as a walking gait to the base weapon pose.
   A representation is a player model with the arms and body seen in first person (first_person_users.h).
   Each hand has its own weapon slot. Both slots share the user's sway and view adjustment.
   Start at first_person_users_tick_all for the animation update and
   first_person_weapons_get_models at the end for drawing. */

#include "object_kinds.h"
#include "unit_record.h"
#include "unit_animation_access.h"
#include "player_datum.h"
#include "object_markers.h"
#include "string_handles.h"
#include "scratch_pose.h"
#include "quaternion_and_segment_math.h"
#include "first_person_storage.h"
#include "first_person_limits.h"
#include "first_person_render_models.h"
#include "view_context_storage.h"
#include "hud_messages.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "real_math_types.h"
#include "animation_playback_sampling.h"
#include "render_model_tag.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "game_loop.h"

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
#include "structure_geometry.h"
#include "weapons.h"
#include "weapon_definition.h"
#include "sound_playback.h"
#include "animation_channel_state.h"
#include "vector_magnitudes.h"
#include "angles.h"
#include "cutscene_state.h"
#include "player_control_view.h"
#include "motion_smoothing.h"
#include "unit_object_type.h"
#include "animation_graph_lookups.h"
#include "object_transforms.h"
#include "object_nodes_access.h"
#include "animation_state.h"
#include "value_limits.h"

#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

enum
{
	// The values are string handles (see string_handles.h).
	// These two animations can interrupt only rest or a random idle.
	_animation_first_person_from_idle_5 = 0x8000063,
	_animation_first_person_from_idle_6 = 0x9000062,
	// Overlays add movement, aim and weapon effects to the base pose.
	_animation_sprint_overlay = 0x60000d8,
	_animation_movement_overlay = 0x6000060,
	_animation_charge_overlay = 0x12000068,
	_animation_sway_overlay = 0x8000061,
	_animation_ammunition_overlay = 0xa000069,
	_animation_aiming_overlay = 0xe0000de,
	// These two are not animations. They name a node of the animation graph and a marker on the arms model.
	_first_person_adjustment_node = 0xe0000e0,
	_first_person_arms_marker = 0xa0000b6
};

enum
{
	// Neither animation_set nor animation_lookup tests bit 0x80.
	k_weapon_animation_flags = 0x80 | k_animation_set_tries_default_set_flag,
	k_weapon_primary_channel_flags = k_channel_usual_flags | k_channel_plays_primary_weapon_entries_flag,
	k_weapon_offhand_channel_flags = k_channel_usual_flags | k_channel_plays_offhand_weapon_entries_flag,
	k_weapon_delayed_overlay_flags = k_channel_usual_flags | k_channel_starts_late_flag,
	k_offhand_arm_node = 0x20,
	// To mirror the offhand weapon, use B if its root's parent has flag A. Otherwise use A.
	k_weapon_attachment_node_a = 8,
	k_weapon_attachment_node_b = 0x10,
	k_weapon_resource_request_ticks = 30,
	k_minimum_weapon_animation_ticks = 1,
	k_firing_pose_hold_ticks = 4,
	k_ammo_display_magazine = 0,
	k_reload_display_start_tick = 0x2c,
	k_sway_frame_count = 9,
	k_first_person_arms_model_count = 1
};

#define k_pose_blend_seconds 0.267f
#define k_short_pose_blend_seconds 0.1335f
#define k_movement_sway_acceleration 72.0f
#define k_movement_sway_speed 15.0f
#define k_look_sway_acceleration 27.0f
#define k_look_sway_speed 6.0f
#define k_movement_overlay_threshold 0.1f
#define k_movement_overlay_minimum_rate 0.5f
#define k_charge_overlay_rate 2.0f
#define k_charge_overlay_base_weight 0.5f
#define k_barrel_0_recoil_velocity_increment 0.05f
#define k_recoil_return_speed 6.0f
#define k_recoil_return_acceleration 9.0f
#define k_overlay_fade_in_seconds 0.4f
#define k_overlay_fade_out_seconds 0.2f
#define k_minimum_blend_weight 0.0001f
#define k_reload_display_fraction_per_tick 0.2f
#define k_sway_forward_frame 0.0f
#define k_sway_backward_frame 1.0f
#define k_sway_right_frame 2.0f
#define k_sway_left_frame 3.0f
#define k_sway_positive_yaw_frame 4.0f
#define k_sway_negative_yaw_frame 5.0f
#define k_sway_negative_pitch_frame 6.0f
#define k_sway_positive_pitch_frame 7.0f
#define k_sway_recoil_frame 8.0f

// Clears one overlay's graph and animation indices.
static inline void first_person_overlay_id_reset(c_animation_in_graph *pair)
{
	pair->graph_index = NONE;
	pair->index = NONE;
}

// Clears the graph and animation indices of the sway, ammunition and aiming overlays, each pair as one
// c_animation_in_graph to match the original's code. Leaves the recoil alone.
static inline void first_person_overlay_ids_reset(s_first_person_overlays *overlays)
{
	first_person_overlay_id_reset((c_animation_in_graph *)&overlays->sway_graph_index);
	first_person_overlay_id_reset((c_animation_in_graph *)&overlays->ammo_graph_index);
	first_person_overlay_id_reset((c_animation_in_graph *)&overlays->aiming_graph_index);
}

// World and first person markers share the s_object_marker layout.
struct s_first_person_marker : s_object_marker
{
};

// The sound callback reads only the low byte of s_animation_frame_event::flags.
struct s_first_person_event
{
	short category;
	short frame;
	long tag_index;
	long type;
	byte flags_low;
};

CHECK_SIZE(s_first_person_event, 0x10);
CHECK_OFFSET(s_first_person_event, flags_low, offsetof(s_animation_frame_event, flags));
CHECK_OFFSET(s_first_person_event, tag_index, offsetof(s_animation_frame_event, tag_index));

// This view of s_weapon_definition extends past the shared tag fields to the view offset.
struct s_first_person_weapon_definition
{
	byte unknown000[0x12c];
	dword : 17;
	dword holds_firing_animation : 1;
	dword : 14;
	byte unknown130[0x292 - 0x130];
	short weapon_behavior_style;
	byte unknown294[0x2a8 - 0x294];
	long player_animation_count;
	s_weapon_player_animation *player_animations;
	byte unknown2b0[0x2b8 - 0x2b0];
	s_predicted_resource_block preload_list;
	long magazine_count;
	s_weapon_magazine_definition *magazines;
	byte unknown2c8[0x2e0 - 0x2c8];
	real movement_sway_acceleration;
	real movement_sway_speed;
	real look_sway_acceleration;
	real look_sway_speed;
	byte unknown2f0[0x308 - 0x2f0];
	point3f first_person_offset;
};
CHECK_OFFSET(s_first_person_weapon_definition, weapon_behavior_style, offsetof(s_weapon_definition, weapon_behavior_style));
CHECK_OFFSET(s_first_person_weapon_definition, player_animation_count, offsetof(s_weapon_definition, player_animation_count));
CHECK_OFFSET(s_first_person_weapon_definition, player_animations, offsetof(s_weapon_definition, player_animations));
CHECK_OFFSET(s_first_person_weapon_definition, preload_list, 0x2b8);
CHECK_OFFSET(s_first_person_weapon_definition, magazines, offsetof(s_weapon_definition, magazines));
CHECK_OFFSET(s_first_person_weapon_definition, movement_sway_acceleration, 0x2e0);
CHECK_OFFSET(s_first_person_weapon_definition, movement_sway_speed, 0x2e4);
CHECK_OFFSET(s_first_person_weapon_definition, look_sway_acceleration, 0x2e8);
CHECK_OFFSET(s_first_person_weapon_definition, look_sway_speed, 0x2ec);
CHECK_OFFSET(s_first_person_weapon_definition, first_person_offset, sizeof(s_weapon_definition));

// The arms and body models of a representation, which do not depend on the equipped weapon. player_lifecycle.cpp
// reads the unit and variant at the end of the same record as s_player_representation.
struct s_first_person_representation
{
	byte unknown00[4];
	long arms_render_model_index;
	byte unknown08[4];
	long body_render_model_index;
	byte unknown10[0xbc - 0x10];
};

// The representations in the globals tag (s_tag_header_globals::player_representations), read as the record above.
struct s_first_person_globals_view
{
	byte unknown000[0x138];
	long representation_count;
	s_first_person_representation *representations;
};

CHECK_SIZE(s_first_person_representation, 0xbc);
CHECK_OFFSET(s_first_person_globals_view, representation_count, 0x138);

CHECK_OFFSET(s_player_datum, settings.representation_index, 0x88);
CHECK_OFFSET(s_animation, frame_count, 0x14);
CHECK_OFFSET(s_animation, playback_flags, 0x18);
CHECK_OFFSET(s_graph_entry, tag_index, 4);
CHECK_SIZE(s_first_person_marker, 0x70);
CHECK_OFFSET(s_weapon_magazine_definition, rounds_loaded_maximum, 0xa);

// Returns the common start of a live object. Callers know whether the rest is a weapon or a unit.
static inline s_object_common_datum *first_person_object_get(long object_index)
{
	return OBJECT_DATUM_AT(object_index);
}

// Returns the object's tag through the weapon view, which includes the first person positioning fields.
// For a unit, first_person_weapons_get_models uses only the common object definition at the start.
// It is a plain function, not a template, to match the original's code. Callers cast other views of an object.
static inline s_first_person_weapon_definition *first_person_object_definition_get(s_object_common_datum *object)
{
	return (s_first_person_weapon_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
}

// Returns the player record at this index. In first_person_weapon_get_marker the helper
// makes the player index evaluate before the player table loads.
static inline s_player_datum *first_person_player_get(long player_index)
{
	return PLAYER_DATUM_AT(player_index);
}

// Returns the representation index to use in the current game, given the one in the player's settings.
// Multiplayer uses a second pair of representations for the same two characters.
// @retail 0x16896f
long first_person_representation_for_game(long representation_index)
{
	if (g_current_game->game_mode == _game_mode_multiplayer)
	{
		if (representation_index == _campaign_representation_standard_hud)
		{
			representation_index = _multiplayer_representation_standard_hud;
		}
		if (representation_index == _campaign_representation_alternate_hud)
		{
			representation_index = _multiplayer_representation_alternate_hud;
		}
	}
	return representation_index;
}

// Returns the index into the weapon's player_animations for this representation.
// Each multiplayer model shares the weapon model and animation graph of its campaign counterpart.
// @retail 0x16898b
long first_person_representation_to_weapon_animation_index(long representation_index)
{
	if (g_current_game->game_mode == _game_mode_multiplayer)
	{
		if (representation_index == _multiplayer_representation_standard_hud)
		{
			representation_index = _campaign_representation_standard_hud;
		}
		if (representation_index == _multiplayer_representation_alternate_hud)
		{
			representation_index = _campaign_representation_alternate_hud;
		}
	}
	return representation_index;
}

// Copies graph node matrices into render model order, applying the base transform if supplied.
// The node map gives the graph index for each model node.
// Unmatched nodes keep their matrices.
// @retail 0x168395
void first_person_nodes_remap(transform4x3f const *base, transform4x3f *model_nodes, long model_node_capacity,
	transform4x3f const *nodes, long const *node_map, long render_model_index)
{
	s_render_model_tag_view *model = (s_render_model_tag_view *)g_tag_instances[render_model_index & k_tag_index_mask].bytes;
	long count = model->node_count;
	long model_node_index;

	if (count > model_node_capacity)
		count = model_node_capacity;

	for (model_node_index = 0; model_node_index < count; model_node_index++)
	{
		long graph_node_index = node_map[model_node_index];

		PORT_CONTINUE_IF(first_person_bone_place_on_parent(model, node_map, model_node_index, model_nodes));
		if (graph_node_index != NONE)
		{
			if (base)
			{
				matrix4x3_concatenate(base, &nodes[graph_node_index], &model_nodes[model_node_index]);
			}
			else
			{
				model_nodes[model_node_index] = nodes[graph_node_index];
			}
		}
	}
}

// Fills in one model to be drawn. Without a node map, the matrices are already in the order of the model's
// nodes. With a map, node_count is ignored. Arms and weapons share render flags, while the body has its own.
// @retail 0x165e9f
void first_person_model_build(long render_model_index, long node_count, transform4x3f const *nodes, long object_index,
	long render_flags, transform4x3f const *base, long const *node_map, s_first_person_model *model)
{
	model->object_index = object_index;
	model->render_model_index = render_model_index;
	model->render_flags = render_flags;
	if (node_map)
	{
		first_person_nodes_remap(base, model->nodes, NUMBEROF(model->nodes), nodes, node_map, render_model_index);
	}
	else
	{
		node_count = MIN((dword)node_count, NUMBEROF(model->nodes));
		if (base)
		{
			long node_index;

			for (node_index = 0; node_index < node_count; node_index++)
			{
				matrix4x3_concatenate(base, &nodes[node_index], &model->nodes[node_index]);
			}
		}
		else
		{
			memcpy(model->nodes, nodes, node_count * sizeof(transform4x3f));
		}
	}
}

// Writes the weapon's first person markers in world space and returns the count.
// The arms marker comes from the arms model. Inactive slots can supply markers too.
// @retail 0x1662c1
short first_person_weapon_get_markers_internal(long weapon_index, long marker_name,
	s_first_person_marker *markers, short marker_count)
{
	short result = 0;
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)object_try_get(weapon_index, k_object_weapon_flag);

	if (weapon)
	{
		long user_index = first_person_find_user_of_weapon(weapon_index);

		if (user_index != NONE && camera_get_view_type(user_index) == _camera_view_first_person)
		{
			long equipped_slot_index = first_person_user_find_weapon_slot(user_index, weapon_index);

			if (equipped_slot_index != NONE)
			{
				s_first_person_user *user = &first_person_users[user_index];
				s_first_person_weapon *slot = &user->weapons[equipped_slot_index];

				if (marker_name != _first_person_arms_marker)
				{
					s_weapon_player_animation *player_animation =
						&first_person_object_definition_get((s_object_common_datum *)weapon)->player_animations[
							first_person_representation_to_weapon_animation_index(user->representation_index)];
					long render_model_index = player_animation->render_model_index;

					if (TEST_FLAG(slot->flags, _first_person_weapon_has_node_map_bit) && render_model_index != NONE &&
						player_animation->animation_graph_index != NONE)
					{
						result = render_model_get_named_markers(render_model_index, marker_name, 0,
							slot->weapon_node_count, slot->weapon_node_map,
							MAXIMUM_FIRST_PERSON_NODES, slot->nodes, 0, markers, marker_count);
					}
				}
				else
				{
					long render_model_index =
						((s_first_person_globals_view *)g_globals_tag)->representations[user->representation_index].arms_render_model_index;

					if (TEST_FLAG(slot->flags, _first_person_weapon_has_arms_node_map_bit) && render_model_index != NONE)
					{
						result = render_model_get_named_markers(render_model_index, marker_name, 0, slot->arms_node_count,
							slot->arms_node_map,
							MAXIMUM_FIRST_PERSON_NODES, slot->nodes, 0, markers, marker_count);
					}
				}

				{
					// Convert to world space but keep node_matrix relative to the node for effects.
					long marker_index;

					for (marker_index = 0; marker_index < result; marker_index++)
					{
						matrix4x3_concatenate(&user->matrix, &markers[marker_index].matrix, &markers[marker_index].matrix);
					}
				}
			}
		}
	}
	return result;
}

// Writes the weapon's first person markers in world space and returns the count, if the view being
// drawn is that of the user who holds the weapon. Any other view gets zero.
// @retail 0x1662a1
short first_person_weapon_get_markers(long weapon_index, long marker_name, s_first_person_marker *markers, short marker_count)
{
	if (g_render_view_storage.view_context.local_user == first_person_find_user_of_weapon(weapon_index))
	{
		return first_person_weapon_get_markers_internal(weapon_index, marker_name, markers, marker_count);
	}
	return 0;
}

// Returns the weapon class for animation lookups, the dual wielding class if the unit holds two
// weapons and _string_id_any otherwise.
// @retail 0x166561
long first_person_weapon_class_name(long user_index)
{
	s_first_person_user *user = &first_person_users[user_index];
	long result = _string_id_any;

	if (user->unit_index != NONE && unit_is_dual_wielding(user->unit_index))
	{
		result = _animation_dual_weapon_class;
	}
	return result;
}

// Maps a first person weapon state to an animation name or NONE.
// Immediate removal skips the put-away animation and returns NONE.
// @retail 0x1665c2
long first_person_weapon_state_animation(short state)
{
	long result = NONE;

	switch (state)
	{
	case _first_person_idle:
		result = _animation_idle;
		break;
	case _first_person_fire_0:
		result = _animation_fire_0;
		break;
	case _first_person_fire_1:
		result = _animation_fire_1;
		break;
	case _first_person_failed_shot_0:
		result = _animation_failed_shot_0;
		break;
	case _first_person_failed_shot_1:
		result = _animation_failed_shot_1;
		break;
	case _first_person_from_idle_5:
		result = _animation_first_person_from_idle_5;
		break;
	case _first_person_from_idle_6:
		result = _animation_first_person_from_idle_6;
		break;

	// Empty magazines have their own reload except at the first stage of a staged reload.
	case _first_person_reload_empty:
		result = _animation_first_person_reload_empty;
		break;
	case _first_person_reload_partial:
		result = _animation_first_person_reload_partial;
		break;
	case _first_person_charge:
		result = _animation_first_person_charge;
		break;
	case _first_person_overheat:
		result = _animation_overheat;
		break;
	case _first_person_recover:
		result = _animation_recover;
		break;

	// A staged reload has separate animations for starting and finishing.
	case _first_person_reload_first_stage:
		result = _animation_first_person_reload_first_stage;
		break;
	case _first_person_reload_later_stage_empty:
		result = _animation_first_person_reload_later_stage_empty;
		break;
	case _first_person_reload_later_stage_partial:
		result = _animation_first_person_reload_later_stage_partial;
		break;
	case _first_person_reload_end:
		result = _animation_first_person_reload_end;
		break;
	case _first_person_melee:
		result = _animation_melee;
		break;

	// Drawing and stowing share animation names across the two hands.
	case _first_person_put_away:
	case _first_person_offhand_put_away:
		result = _animation_put_away;
		break;
	case _first_person_draw:
	case _first_person_offhand_draw:
		result = _animation_draw;
		break;
	case _first_person_draw_alternate_0:
	case _first_person_draw_alternate_1:
		result = _animation_draw_alternate;
		break;
	case _first_person_throw_grenade:
		result = _animation_throw_grenade;
		break;
	case _first_person_throw_grenade_alternate:
		result = _animation_throw_grenade_alternate;
		break;

	// The next melee strike can replace the first or second follow-through.
	case _first_person_melee_first:
		result = _animation_melee_first;
		break;
	case _first_person_melee_after_first:
		result = _animation_melee_after_first;
		break;
	case _first_person_melee_second:
		result = _animation_melee_second;
		break;
	case _first_person_melee_after_second:
		result = _animation_melee_after_second;
		break;
	case _first_person_melee_third:
		result = _animation_melee_third;
		break;
	case _first_person_melee_random_0:
		result = _animation_melee_random_0;
		break;
	case _first_person_melee_random_1:
		result = _animation_melee_random_1;
		break;
	case _first_person_melee_random_2:
		result = _animation_melee_random_2;
		break;
	case _first_person_melee_random_3:
		result = _animation_melee_random_3;
		break;

	// A lunge and the strike that follows it each have an airborne version.
	case _first_person_lunge:
		result = _animation_lunge;
		break;
	case _first_person_lunge_strike:
		result = _animation_lunge_strike;
		break;
	case _first_person_airborne_lunge:
		result = _animation_airborne_lunge;
		break;
	case _first_person_airborne_lunge_strike:
		result = _animation_airborne_lunge_strike;
		break;
	}
	return result;
}

// Saves the current pose, if any, to blend from over blend_time seconds.
// A longer remaining blend keeps its counter. Otherwise a change in duration or direction
// rescales progress. Blends last at most 127 ticks and are disabled at one tick or less.
// @retail 0x166c39
void first_person_weapon_save_orientations(long user_index, long equipped_slot_index, real blend_time)
{
	s_first_person_user *user = &first_person_users[user_index];
	s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

	if (TEST_FLAG(user->flags, _first_person_user_has_pose_bit))
	{
		// Each slot holds two poses, the current one followed by the one to blend from.
		byte *orientations = first_person_orientations + (equipped_slot_index + user_index * MAXIMUM_FIRST_PERSON_WEAPONS) *
			k_first_person_orientation_bytes;

		memcpy(orientations + k_first_person_pose_bytes, orientations, weapon->orientation_count *
			(long)sizeof(s_animation_node_orientation));
		// The blend helpers read the stored tick bytes as signed counters.
		if (blend_time >= animation_blend_seconds_remaining((s_blend_counter *)&weapon->animation.pose_blend))
		{
			animation_blend_counter_set((s_blend_counter *)&weapon->animation.pose_blend, true, blend_time);
		}
	}
}

// Cancels the blend from the previous weapon pose.
// @retail 0x166cb0
void first_person_weapon_reset_blend(long user_index, long equipped_slot_index)
{
	s_animation_blend_counter *blend = &first_person_users[user_index].weapons[equipped_slot_index].animation.pose_blend;

	blend->duration_ticks = 0;
	blend->progress_ticks = 0;
	blend->blend_flags = 0;
}

// Returns the local user's weapon and pose state for an animation event.
static inline s_first_person_user *first_person_user_get(long user_index)
{
	return &first_person_users[user_index];
}

// Plays the sound of an animation event on the weapon.
// Outside first person view, it skips sounds marked for that view alone.
// @retail 0x166cd1
void first_person_weapon_sound_event(long user_index, long equipped_slot_index, s_first_person_event const *event)
{
	s_first_person_user *user = first_person_user_get(user_index);

	if (user && event->category == _animation_event_category_sound)
	{
		long sound_tag_index = event->tag_index;

		if (sound_tag_index != NONE &&
			(camera_get_view_type(user_index) == _camera_view_first_person ||
				!(event->flags_low & k_graph_entry_plays_only_in_first_person_flag)))
		{
			s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

			weapon->sound_index = sound_play_on_node(weapon->weapon_index, NONE, g_real_math_origin3d, g_real_math_forward3d,
				1.0f, sound_tag_index);
			weapon->sound_animation = (short)weapon->animation.current_set;
		}
	}
}

// Routes sound events from the primary weapon to its slot.
// @retail 0x166d50
void __stdcall first_person_weapon_sound_event_right(long user_index, real frame, s_first_person_event const *event)
{
	first_person_weapon_sound_event(user_index, _unit_hand_primary, event);
}

// Routes sound events from the offhand weapon to its slot.
// @retail 0x166d62
void __stdcall first_person_weapon_sound_event_left(long user_index, real frame, s_first_person_event const *event)
{
	first_person_weapon_sound_event(user_index, _unit_hand_offhand, event);
}

// Enables or disables building and drawing the weapon pose without detaching the weapon.
// The animation clock and sound events still advance in an inactive slot.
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

// Returns the weapon's first person animation with this name for the player who carries the weapon, or null.
// An overlay with this name comes before a base clip.
// The weapon need not be equipped. Only a graph entry for the first sound event sets
// the optional sound tag index, which can be NONE.
// @retail 0x168470
s_animation const *first_person_weapon_animation_get(long weapon_index, long animation_name, long *first_sound_tag_index_out)
{
	s_animation const *result = NULL;
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)first_person_object_get(weapon_index);
	s_first_person_weapon_definition *definition = first_person_object_definition_get((s_object_common_datum *)weapon);

	if (weapon->unit_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)first_person_object_get(weapon->unit_index);

		if (unit->controlling_player != NONE)
		{
			long representation_index = first_person_player_get(unit->controlling_player)->settings.representation_index;

			if (representation_index >= 0 && representation_index < definition->player_animation_count)
			{
				s_weapon_player_animation *player_animation =
					&definition->player_animations[
						first_person_representation_to_weapon_animation_index(representation_index)];

				if (player_animation->animation_graph_index != NONE)
				{
					s_animation_state state;

					if (state.initialize(player_animation->animation_graph_index, NONE, true))
					{
						// Dual wielding replaces the weapon class but keeps the current type.
						long weapon_type = _string_id_current;
						long weapon_class = weapon_type;

						if (unit_is_dual_wielding(weapon->unit_index))
						{
							weapon_class = _animation_dual_weapon_class;
						}
						result = animation_find_weapon_set_entry(&state, weapon_class, weapon_type, animation_name);
						if (result && (short)animation_first_sound_index(result) != NONE && first_sound_tag_index_out)
						{
							*first_sound_tag_index_out = state.sound_entry_get((short)animation_first_sound_index(result))->tag_index;
						}
					}
					state.channels_clear_partial();
				}
			}
		}
	}
	return result;
}

// Return the time to the requested event or the end of the animation, in game ticks.
// A missing animation takes zero ticks. A missing primary event can return NONE.
// @retail 0x1685a6
short first_person_weapon_animation_ticks(long weapon_index, long animation_name, short timing)
{
	short result = 0;
	s_animation const *animation = first_person_weapon_animation_get(weapon_index, animation_name, NULL);

	if (animation)
	{
		long frame_count = animation->frame_count;
		long event_frame = animation_find_event_frame(animation, _animation_event_interrupt);
		long frame;

		switch (timing)
		{
		case _weapon_timing_interrupt_or_end:
			if (event_frame != NONE && frame_count > event_frame)
			{
				frame = event_frame;
				break;
			}
			// fall through
		case _weapon_timing_full_length:
			frame = frame_count;
			break;
		case _weapon_timing_primary:
			frame = animation_primary_event_frame(animation);
			break;
		default:
			// The fallback also covers an event at frame zero.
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
			result = (short)game_time_seconds_to_ticks((real)frame * (1.0f / k_animation_frames_per_second));
			result = MAX(result, (long)k_minimum_weapon_animation_ticks);
		}
	}
	return result;
}

// Returns true if the local player's active primary slot supplies the first person marker.
// The object's topmost parent determines the player if it is a unit. Only success writes the marker's
// world position and forward and up axes.
// @retail 0x16640f
bool first_person_weapon_get_marker(long object_index, long marker_name, point3f *position, vector3f *forward, vector3f *up)
{
	s_first_person_marker marker;
	long root_object_index = object_get_root(object_index);
	long user_index = unit_get_player_index(root_object_index) == NONE ?
		NONE : first_person_player_get(unit_get_player_index(root_object_index))->user_index;
	bool result = false;

	if (user_index != NONE)
	{
		s_first_person_weapon *weapon = &first_person_users[user_index].weapons[_unit_hand_primary];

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

// Cancels an overlay blend and clears its timing and flags.
static inline void first_person_overlay_blend_reset(s_animation_blend_counter *blend)
{
	blend->duration_ticks = 0;
	blend->progress_ticks = 0;
	blend->blend_flags = 0;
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
		user->representation_index = NONE;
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
			first_person_overlay_ids_reset(&weapon->overlays);
		}
		first_person_overlay_blend_reset(&user->overlay_blend);
		user->overlay_blend.curve_type = _animation_blend_smoothstep;
	}
}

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

// Rebuilds every first person weapon slot that holds the object being deleted.
// Inactive slots count too.
// @retail 0x16651c
void __stdcall first_person_weapons_on_object_deleted(long object_index)
{
	long user_index;

	for (user_index = 0; user_index < MAXIMUM_FIRST_PERSON_USERS; user_index++)
	{
		s_first_person_user *user = &first_person_users[user_index];
		long equipped_slot_index;

		for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
		{
			if (user->weapons[equipped_slot_index].weapon_index == object_index)
			{
				first_person_weapon_rebuild(user_index, equipped_slot_index);
			}
		}
	}
}

// Requests the resources on the equipped weapon's preload list. Sound entries check and refresh cached pages
// without requesting missing chunks.
// Resets the countdown to the next request even if the slot is empty.
// @retail 0x16840e
void first_person_weapon_request_resources(long user_index, long equipped_slot_index)
{
	s_first_person_weapon *weapon = &first_person_users[user_index].weapons[equipped_slot_index];

	if (weapon->weapon_index != NONE)
	{
		s_first_person_weapon_definition *definition =
			first_person_object_definition_get(first_person_object_get(weapon->weapon_index));

		predicted_resources_request(&definition->preload_list, _predicted_resources_all);
	}
	weapon->resource_request_ticks = k_weapon_resource_request_ticks;
}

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
			s_player_datum *player = first_person_player_get(player_index);
			long representation_index = first_person_representation_for_game(player->settings.representation_index);

			if (user->unit_index != player->unit_index || user->representation_index != representation_index)
			{
				first_person_user_set_unit(player->unit_index, user_index, representation_index);
			}
			if (user->unit_index != NONE)
			{
				long equipped_slot_index;

				for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
				{
					s_unit_record *unit = (s_unit_record *)first_person_object_get(user->unit_index);

					if (user->weapons[equipped_slot_index].weapon_index != unit_inventory_weapon_index(user->unit_index,
						unit->current_slots[equipped_slot_index]))
					{
						first_person_weapon_rebuild(user_index, equipped_slot_index);
					}
				}
				first_person_user_animate_weapons(user_index);
			}
		}
	}
}

void first_person_weapon_set_animation(long user_index, long equipped_slot_index, long animation_name, bool fade_previous_sound);

// Requests the state's animation in the local slot or on the weapon itself.
// Without a local user, the weapon clears its old animation even if the request fails.
// Starting a new one requires a player-controlled holder.
// @retail 0x168896
void first_person_weapon_play_state(long user_index, long weapon_index, long equipped_slot_index, long state)
{
	long animation_name = first_person_weapon_state_animation(state);

	if (user_index != NONE)
	{
		s_first_person_weapon *weapon = &first_person_users[user_index].weapons[equipped_slot_index];
		bool fade_previous_sound;

		switch (state)
		{
		case _first_person_fire_0:
			weapon->fire_hold_ticks = k_firing_pose_hold_ticks;
			weapon->overlays.recoil_velocity += k_barrel_0_recoil_velocity_increment;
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
		fade_previous_sound = weapon->sound_index != NONE && weapon->sound_animation != animation_name;
		if (state >= _first_person_reload_later_stage_empty && state <= _first_person_reload_end)
		{
			fade_previous_sound = false;
		}
		if (animation_name != NONE)
		{
			first_person_weapon_set_animation(user_index, equipped_slot_index, animation_name, fade_previous_sound);
		}
	}
	else if (weapon_index != NONE)
	{
		weapon_play_holder_animation(weapon_index, animation_name);
	}
}

// Requests a weapon animation, preparing the blend before lookup. If the graph supplies
// an idle clip for a missing set, current_set still holds the requested name.
// Even an overheat sound can fade because sound_animation holds only the low half of the name.
// @retail 0x166992
void first_person_weapon_set_animation(long user_index, long equipped_slot_index, long animation_name, bool fade_previous_sound)
{
	s_first_person_user *user = &first_person_users[user_index];
	s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

	if (user->unit_index != NONE && weapon->weapon_index != NONE)
	{
		s_first_person_weapon_definition *definition =
			first_person_object_definition_get(first_person_object_get(weapon->weapon_index));
		long current_set_name = weapon->animation.current_set;
		long weapon_class = first_person_weapon_class_name(user_index);
		real blend_time;
		long channel_flags;

		// Ignore repeated draws and held barrel 0 shots. Poses 5 and 6 require idle or random idle.
		switch (animation_name)
		{
		case _animation_draw:
			if (current_set_name == _animation_draw)
			{
				animation_name = NONE;
			}
			break;
		case _animation_fire_0:
			if (current_set_name == _animation_fire_0 && TEST_FIELD_BIT(definition->holds_firing_animation))
			{
				return;
			}
			break;
		case _animation_first_person_from_idle_5:
		case _animation_first_person_from_idle_6:
			if (current_set_name != _animation_idle && current_set_name != _animation_random_idle)
			{
				animation_name = NONE;
			}
			break;
		case _animation_draw_alternate:
			if (current_set_name == _animation_draw_alternate)
			{
				animation_name = NONE;
			}
			break;
		}
		if (animation_name == NONE)
		{
			return;
		}

		// Shorten some melee and reload blends. Draws cut straight in. Shots keep the old blend.
		blend_time = k_pose_blend_seconds;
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
			blend_time = k_short_pose_blend_seconds;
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

		// Cancel the old blend for draws and non-lunge melee attacks.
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

		// With two weapons, each hand also accepts events marked for that hand alone.
		channel_flags = k_channel_usual_flags;
		if (weapon_class == _animation_dual_weapon_class)
		{
			channel_flags = equipped_slot_index ? k_weapon_offhand_channel_flags : k_weapon_primary_channel_flags;
		}
		if (weapon->animation.animation_set(_string_id_current, weapon_class, _string_id_default, animation_name,
			k_weapon_animation_flags, channel_flags) && fade_previous_sound &&
			weapon->sound_index != NONE && weapon->sound_animation != _animation_overheat)
		{
			sound_playback_fade_out(weapon->sound_index);
			weapon->sound_index = NONE;
			weapon->sound_animation = NONE;
		}
	}
}

// Chooses the next animation at or one step before the end of the base clip.
// Most return to idle. Sequences can wait for recovery or advance on their own.
// @retail 0x16674e
void first_person_weapon_animation_finished(long user_index, long equipped_slot_index)
{
	s_first_person_user *user = &first_person_users[user_index];
	s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];
	s_first_person_weapon_definition *definition =
		first_person_object_definition_get(first_person_object_get(weapon->weapon_index));
	long current_set_name = weapon->animation.current_set;
	long next_animation = NONE;

	switch (current_set_name)
	{
	case _animation_idle:
	case _animation_melee:
	case _animation_draw:
	case _animation_random_idle:
	case _animation_first_person_from_idle_5:
	case _animation_recover:
	case _animation_first_person_from_idle_6:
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

	// A shot can keep playing instead of returning to idle. The second barrel can override that hold.
	case _animation_fire_0:
	case _animation_fire_1:
		if (!TEST_FIELD_BIT(definition->holds_firing_animation) || weapon->fire_hold_ticks <= 0)
		{
			next_animation = _animation_idle;
		}
		if (definition->weapon_behavior_style == _weapon_style_second_barrel_overheat && current_set_name == _animation_fire_1)
		{
			next_animation = _animation_overheated;
		}
		break;
	case _animation_put_away:
		// Freeze the current frame until another animation starts.
		weapon->animation.flags |= (long)k_animation_state_is_frozen_flag;
		break;
	case _animation_overheated:
		// Recovery can start before the overheat flag clears.
		if (!unit_weapon_is_awaiting_recovery(user->unit_index, equipped_slot_index))
		{
			next_animation = _animation_recover;
		}
		break;

	// A lunge leads into its strike. The first two melee strikes have follow-throughs.
	case _animation_lunge:
		next_animation = _animation_lunge_strike;
		break;

	// Alternate throws and draws enter the overheated pose without rechecking recovery.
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
		// Without another stage request, finish the reload.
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

// Clears the view adjustment by setting its transform to the identity.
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

// Rebuilds the equipped weapon's animations and overlays.
// The slot stays empty unless both the arms and the weapon map to its animation graph.
// Rebuilding either slot clears the shared pose flag and the user's view adjustment.
// @retail 0x167e86
void __stdcall first_person_weapon_rebuild(long user_index, long equipped_slot_index)
{
	s_first_person_globals_view *globals = (s_first_person_globals_view *)g_globals_tag;
	s_first_person_user *user = &first_person_users[user_index];
	s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];
	bool active = TEST_FLAG(weapon->flags, _first_person_weapon_active_bit);

	// Detach the old weapon before discarding its maps and view adjustment.
	if (active)
	{
		first_person_weapon_set_active(user_index, equipped_slot_index, false);
	}
	first_person_weapon_set_object(user_index, equipped_slot_index, NONE);
	SET_FLAG(user->flags, _first_person_user_has_pose_bit, false);
	transform4x3f_set_identity(&user->adjustment);
	SET_FLAG(user->flags, _first_person_user_has_adjustment_bit, false);
	weapon->node_count = 0;
	SET_FLAG(weapon->flags, _first_person_weapon_has_node_map_bit, false);
	SET_FLAG(weapon->flags, _first_person_weapon_has_arms_node_map_bit, false);

	// Find the model and graph for the character holding this weapon.
	if (user->unit_index != NONE && user->representation_index >= 0 && user->representation_index < globals->representation_count)
	{
		s_first_person_representation *representation = &globals->representations[user->representation_index];
		s_unit_record *unit = (s_unit_record *)first_person_object_get(user->unit_index);
		long weapon_index = unit_inventory_weapon_index(user->unit_index, unit->current_slots[equipped_slot_index]);

		if (weapon_index != NONE)
		{
			s_first_person_weapon_definition *definition = first_person_object_definition_get(first_person_object_get(weapon_index));
			long player_animation_index = first_person_representation_to_weapon_animation_index(user->representation_index);

			if (player_animation_index >= 0 && player_animation_index < definition->player_animation_count)
			{
				s_weapon_player_animation *player_animation = &definition->player_animations[player_animation_index];
				if (player_animation->render_model_index != NONE && player_animation->animation_graph_index != NONE)
				{
					s_animation_state *state;

					first_person_overlay_blend_reset(&user->overlay_blend);
					state = &weapon->animation;
					state->initialize(player_animation->animation_graph_index, NONE, false);
					if (equipped_slot_index == _unit_hand_primary)
					{
						user->adjustment_node_index = state->node_find(_first_person_adjustment_node);
					}

					// Keep only the designated arm nodes when mapping the second weapon.
					if (representation->arms_render_model_index != NONE &&
						state->node_map_build(representation->arms_render_model_index, &weapon->arms_node_count, weapon->arms_node_map))
					{
						SET_FLAG(weapon->flags, _first_person_weapon_has_arms_node_map_bit, true);
						if (equipped_slot_index != _unit_hand_primary)
						{
							s_graph_tag *graph = state->graph_get();
							long node_index;

							for (node_index = 0; node_index < weapon->arms_node_count; node_index++)
							{
								long graph_node_index = weapon->arms_node_map[node_index];

								if (graph_node_index != NONE && !(graph->nodes[graph_node_index].flags & k_offhand_arm_node))
								{
									weapon->arms_node_map[node_index] = NONE;
								}
							}
						}
					}

					// The second weapon can use the opposite hand's attachment point.
					if (state->node_map_build(player_animation->render_model_index,
						&weapon->weapon_node_count, weapon->weapon_node_map))
					{
						SET_FLAG(weapon->flags, _first_person_weapon_has_node_map_bit, true);
						weapon->mirrored_root_node_index = NONE;
						weapon->mirrored_attachment_node_index = NONE;
						if (equipped_slot_index != _unit_hand_primary && weapon->weapon_node_count != 0)
						{
							s_graph_tag *graph = state->graph_get();
							long root_node_index = weapon->weapon_node_map[0];

							if (root_node_index != NONE)
							{
								s_graph_node const *root_node = &graph->nodes[root_node_index];

								if (root_node->parent_index != NONE)
								{
									short node_index;

									// Save the root and opposite attachment node for mirroring.
									if (graph->nodes[root_node->parent_index].flags & k_weapon_attachment_node_a)
									{
										node_index = (short)animation_graph_find_flagged_node(graph, k_weapon_attachment_node_b);
									}
									else
									{
										node_index = (short)animation_graph_find_flagged_node(graph, k_weapon_attachment_node_a);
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

					// Attach the weapon and find its overlays even if idle fails to start.
					if (TEST_FLAG(weapon->flags, _first_person_weapon_has_node_map_bit) &&
						TEST_FLAG(weapon->flags, _first_person_weapon_has_arms_node_map_bit))
					{
						long weapon_class = first_person_weapon_class_name(user_index);

						first_person_weapon_set_object(user_index, equipped_slot_index, weapon_index);
						weapon->idle_ticks = 0;
						weapon->overlays.recoil_weight = 0.0f;
						weapon->overlays.recoil_velocity = 0.0f;
						first_person_weapon_set_animation(user_index, equipped_slot_index, _animation_idle, true);
						weapon->sound_index = NONE;
						weapon->sound_animation = NONE;
						weapon->charged_overlay.clear();
						weapon->movement_overlay.clear();
						first_person_overlay_ids_reset(&weapon->overlays);
						state->overlay_play_for_class(&weapon->charged_overlay, k_weapon_delayed_overlay_flags, weapon_class,
							_string_id_current, _animation_charge_overlay);
						// Each clip fills two adjacent shorts, the graph and the animation within it.
						// The casts copy the pair without adding constructors to the slot.
						*(c_animation_in_graph *)&weapon->overlays.sway_graph_index = state->overlay_find_for_class(weapon_class,
							_string_id_current, _animation_sway_overlay);
						*(c_animation_in_graph *)&weapon->overlays.ammo_graph_index = state->overlay_find_for_class(weapon_class,
							_string_id_current, _animation_ammunition_overlay);
						*(c_animation_in_graph *)&weapon->overlays.aiming_graph_index = state->overlay_find_for_class(weapon_class,
							_string_id_current, _animation_aiming_overlay);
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

// This view names the idle timing fields in the globals tag's player settings.
struct s_first_person_weapon_globals
{
	byte unknown00[0x94];
	real_bounds idle_delay;
	real idle_skip_threshold;
};

CHECK_OFFSET(s_first_person_weapon_globals, idle_delay, 0x94);
CHECK_OFFSET(s_first_person_weapon_globals, idle_skip_threshold, 0x9c);

void __stdcall first_person_weapon_compute_nodes(long user_index, long equipped_slot_index);

point2f *g_real_math_zero_euler2d = (point2f *)g_real_math_zero_components;

// Advances the seed and returns a random number from 0 to 1, including both endpoints.
// Declared again with __forceinline to match the original's code. Without it the compiler
// calls this helper in first_person_user_animate_weapons.
static __forceinline real random_next_real(dword *seed, char const *file, long line);

// Updates both slots for one tick and builds active poses. The primary weapon can override
// sway speed and acceleration limits. Turning uses the previous tick's angle changes.
// @retail 0x166d75
void __stdcall first_person_user_animate_weapons(long user_index)
{
	s_first_person_user *user = &first_person_users[user_index];

	if (user->unit_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)first_person_object_get(user->unit_index);
		long weapon_class = first_person_weapon_class_name(user_index);
		real movement_acceleration = k_movement_sway_acceleration;
		real movement_speed = k_movement_sway_speed;
		real look_acceleration = k_look_sway_acceleration;
		real look_speed = k_look_sway_speed;
		s_first_person_weapon *first_weapon = &user->weapons[_unit_hand_primary];
		s_view_angles turn_rates;
		s_view_angles const *look;
		dword flags;
		long equipped_slot_index;

		// Nonzero settings on the primary weapon override the default sway rates.
		if (first_weapon && first_weapon->weapon_index != NONE)
		{
			s_first_person_weapon_definition *definition =
				first_person_object_definition_get(first_person_object_get(first_weapon->weapon_index));

			if (definition->movement_sway_acceleration != 0.0f)
			{
				movement_acceleration = definition->movement_sway_acceleration;
			}
			if (definition->movement_sway_speed != 0.0f)
			{
				movement_speed = definition->movement_sway_speed;
			}
			if (definition->look_sway_acceleration != 0.0f)
			{
				look_acceleration = definition->look_sway_acceleration;
			}
			if (definition->look_sway_speed != 0.0f)
			{
				look_speed = definition->look_sway_speed;
			}
		}

		// Move the sway weights toward throttle and last tick's turn rates, with separate limits for movement and
		// turning.
		real_approach_with_acceleration(&user->sway.forward, &user->sway.forward_velocity, unit->throttle.i,
			g_game_time_globals->seconds_per_tick, movement_speed, movement_acceleration, false, -1.0f, 1.0f);
		real_approach_with_acceleration(&user->sway.left, &user->sway.left_velocity, unit->throttle.j,
			g_game_time_globals->seconds_per_tick, movement_speed, movement_acceleration, false, -1.0f, 1.0f);
		turn_rates.yaw = PIN(user->sway.angle_change.x / g_game_time_globals->seconds_per_tick, -1.0f, 1.0f);
		s_game_time_globals &game_time = *g_game_time_globals;
		turn_rates.pitch = PIN(user->sway.angle_change.y * (-1.0f / game_time.seconds_per_tick), -1.0f, 1.0f);
		real_approach_with_acceleration(&user->sway.yaw, &user->sway.yaw_velocity, turn_rates.yaw,
			game_time.seconds_per_tick, look_speed, look_acceleration, false, -1.0f, 1.0f);
		real_approach_with_acceleration(&user->sway.pitch, &user->sway.pitch_velocity, turn_rates.pitch,
			game_time.seconds_per_tick, look_speed, look_acceleration, false, -1.0f, 1.0f);

		// Save the wrapped change in view angles for the next tick.
		look = &g_player_control_globals->entries[user_index].angles;
		flags = user->flags;
		if (TEST_FLAG(flags, _first_person_user_has_last_angles_bit))
		{
			user->sway.angle_change.x = angle_subtract_wrapped(look->yaw, user->sway.last_angles.x);
			user->sway.angle_change.y = angle_subtract_wrapped(look->pitch, user->sway.last_angles.y);
		}
		else
		{
			user->sway.angle_change = *g_real_math_zero_euler2d;
		}
		user->sway.last_angles.x = look->yaw;
		user->sway.last_angles.y = look->pitch;
		user->flags = flags | FLAG(_first_person_user_has_last_angles_bit);

		for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
		{
			s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];
			bool active;

			// Count down the firing hold. Then show the slot only with a first person camera and a valid animation.
			if (weapon->fire_hold_ticks > 0)
			{
				weapon->fire_hold_ticks--;
			}
			active = false;
			if (user->unit_index != NONE && weapon->weapon_index != NONE)
			{
				active = camera_get_view_type(user_index) == _camera_view_first_person &&
					animation_state_has_animation(&weapon->animation);
			}
			first_person_weapon_set_active(user_index, equipped_slot_index, active);

			if (weapon->weapon_index != NONE)
			{
				s_animation_state *animation = &weapon->animation;
				s_weapon_firing_view *weapon_object = (s_weapon_firing_view *)first_person_object_get(weapon->weapon_index);
				byte *orientations = first_person_orientations + (equipped_slot_index + user_index *
					MAXIMUM_FIRST_PERSON_WEAPONS) * k_first_person_orientation_bytes;
				// Each hand's callback reads just the s_first_person_event prefix of a frame event.
				animation_event_callback callback = equipped_slot_index == _unit_hand_primary ?
					(animation_event_callback)first_person_weapon_sound_event_right :
					(animation_event_callback)first_person_weapon_sound_event_left;
				real throttle_magnitude;
				bool use_movement_overlay;
				bool use_sprint_overlay;
				c_animation_channel *channel;

				// Deliver sound events to the correct hand before choosing the next pose.
				if (animation->update(callback, user_index, weapon->orientation_count,
					(s_blend_orientation *)(orientations + k_first_person_pose_bytes), (s_blend_orientation const *)orientations))
				{
					long channel_status = animation->channels[_animation_channel_base].status_flags;

					if ((channel_status & k_channel_is_ending_flag) || (channel_status & k_channel_has_ended_flag))
					{
						first_person_weapon_animation_finished(user_index, equipped_slot_index);
					}
				}

				// Above the throttle threshold, use movement or, when sprinting, the sprint clip if available. The
				// airborne test disables both. It normally requires a short time without support.
				// A forced launch skips that delay.
				throttle_magnitude = magnitude3d(&unit->throttle);
				use_movement_overlay = throttle_magnitude > k_movement_overlay_threshold;
				use_sprint_overlay = use_movement_overlay && unit_is_sprinting(user->unit_index);
				if (unit_is_airborne(user->unit_index))
				{
					use_movement_overlay = false;
					use_sprint_overlay = false;
				}
				if (use_sprint_overlay)
				{
					c_animation_in_graph animation_id = animation->overlay_get(_animation_sprint_overlay);

					if (animation_id.index == NONE)
					{
						use_sprint_overlay = false;
					}
				}

				// Update the old gait before deciding whether to keep it.
				if (animation_channel_has_animation(&weapon->movement_overlay))
				{
					bool should_clear;

					if (use_movement_overlay)
					{
						if (!use_sprint_overlay)
						{
							weapon->movement_overlay.rate = PIN(throttle_magnitude, k_movement_overlay_minimum_rate, 1.0f);
						}
						else
						{
							weapon->movement_overlay.rate = 1.0f;
						}
					}
					// The original tests sprinting again even though it requires movement.
					else if (use_sprint_overlay)
					{
						weapon->movement_overlay.rate = 1.0f;
					}
					animation->channel_update(&weapon->movement_overlay, NULL, 0);
					if (!use_movement_overlay && !use_sprint_overlay)
					{
						should_clear = true;
					}
					else
					{
						long current_set = weapon->movement_overlay.set_id;

						should_clear = use_sprint_overlay && current_set != _animation_sprint_overlay || !use_sprint_overlay &&
							current_set == _animation_sprint_overlay;
					}
					if (should_clear)
					{
						weapon->movement_overlay.clear();
						if (!use_movement_overlay && !use_sprint_overlay && weapon->animation.current_set == _animation_idle)
						{
							first_person_weapon_save_orientations(user_index, equipped_slot_index, k_pose_blend_seconds);
						}
					}
				}

				// Request a short blend even if the new gait fails to start.
				if ((use_movement_overlay || use_sprint_overlay) && !animation_channel_has_animation(&weapon->movement_overlay))
				{
					if (use_sprint_overlay)
					{
						weapon->animation.overlay_play_for_class(&weapon->movement_overlay, k_channel_usual_flags, weapon_class,
							_string_id_current, _animation_sprint_overlay);
						first_person_weapon_save_orientations(user_index, equipped_slot_index, k_short_pose_blend_seconds);
					}
					else if (use_movement_overlay)
					{
						weapon->animation.overlay_play_for_class(&weapon->movement_overlay, k_weapon_delayed_overlay_flags,
							weapon_class, _string_id_current, _animation_movement_overlay);
						first_person_weapon_save_orientations(user_index, equipped_slot_index, k_short_pose_blend_seconds);
					}
				}

				// Any tick outside the charge animation clears an existing charge overlay.
				// Only rebuilding the slot makes it available again.
				channel = &weapon->charged_overlay;
				if (animation_channel_has_animation(channel))
				{
					if (weapon->animation.current_set == _animation_first_person_charge)
					{
						real elapsed_seconds;

						weapon->animation.overlay_play_for_class(&weapon->charged_overlay, k_weapon_delayed_overlay_flags,
							weapon_class, _string_id_current, _animation_charge_overlay);
						elapsed_seconds = (weapon_object->charged_output_fraction + 1.0f) *
							g_game_time_globals->seconds_per_tick * k_charge_overlay_rate +
							weapon->charged_overlay.frame_position * (1.0f / k_animation_frames_per_second);
						weapon->charged_overlay.set_frame_position((real)fmod(elapsed_seconds,
							weapon->charged_overlay.get_duration()) * k_animation_frames_per_second);
					}
					else
					{
						channel->clear();
					}
				}

				// Recoil from barrel 0 settles back to zero in either hand.
				real_approach_with_acceleration(&weapon->overlays.recoil_weight, &weapon->overlays.recoil_velocity, 0.0f,
					g_game_time_globals->seconds_per_tick, k_recoil_return_speed, k_recoil_return_acceleration, false, 0.0f, 1.0f);
				if (weapon->overlays.recoil_weight == 1.0f)
				{
					weapon->overlays.recoil_velocity = 0.0f;
				}
				weapon->animation.blend_counters_update();

				// Random idle requires zero aim score, no zoom request and zero recoil and sway weights.
				if (player_control_get_aim_score(user_index) == 0.0f && player_control_requested_magnification_index(user_index) == NONE &&
					weapon->overlays.recoil_weight == 0.0f && user->sway.forward == 0.0f &&
					user->sway.left == 0.0f && user->sway.yaw == 0.0f &&
					user->sway.pitch == 0.0f)
				{
					if (weapon->animation.current_set == _animation_idle)
					{
						s_first_person_weapon_globals *globals =
							(s_first_person_weapon_globals *)g_globals_tag->player_settings;

						if (weapon->idle_delay_ticks == 0)
						{
							weapon->idle_delay_ticks = (short)game_time_seconds_to_ticks(random_real_between(&g_random_seeds->local_seed, NULL, 0,
								globals->idle_delay.lo, globals->idle_delay.hi));
						}
						if (++weapon->idle_ticks > weapon->idle_delay_ticks)
						{
							weapon->idle_delay_ticks = 0;
							if (random_next_real(&g_random_seeds->local_seed, NULL, 0) >= globals->idle_skip_threshold)
							{
								first_person_weapon_set_animation(user_index, equipped_slot_index, _animation_random_idle, true);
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
					if (weapon->animation.current_set == _animation_random_idle)
					{
						first_person_weapon_set_animation(user_index, equipped_slot_index, _animation_idle, true);
					}
				}
				if (TEST_FLAG(weapon->flags, _first_person_weapon_active_bit))
				{
					first_person_weapon_compute_nodes(user_index, equipped_slot_index);
				}
			}

			// Request the resources on the weapon's preload list again at regular intervals outside cutscenes.
			if (--weapon->resource_request_ticks <= 0 && !cutscene_is_playing())
			{
				first_person_weapon_request_resources(user_index, equipped_slot_index);
			}
		}

		// With both slots inactive, forget the last view angles, so that the next tick measures no turn.
		// The turn measured in this tick stays and still moves the sway in the next one.
		if (!TEST_FLAG(user->weapons[_unit_hand_primary].flags, _first_person_weapon_active_bit) &&
			!TEST_FLAG(user->weapons[_unit_hand_offhand].flags, _first_person_weapon_active_bit))
		{
			SET_FLAG(user->flags, _first_person_user_has_last_angles_bit, false);
		}
		if (user->overlay_blend.duration_ticks)
		{
			animation_blend_counter_advance((s_blend_counter *)&user->overlay_blend);
		}
	}
}

/* Copies each mapped model node's default pose into the corresponding animation graph entry
   in orientations. Leaves entries without a match unchanged. */
static __forceinline void first_person_orientations_set_default(s_render_model_tag_view const *render_model, long const *node_map,
	rigid_transform_scaled *orientations)
{
	short node_index;

	for (node_index = 0; node_index < render_model->node_count; node_index++)
	{
		s_render_model_node const *node = &render_model->nodes[node_index];
		short graph_node_index = (short)node_map[node_index];

		if (graph_node_index != NONE PORT_AND(!first_person_bone_hangs_on_parent(render_model, node_map, node_index)))
		{
			orientations[graph_node_index].rotation = node->default_rotation;
			orientations[graph_node_index].position = node->default_translation;
			orientations[graph_node_index].scale = 1.0f;
		}
	}
}

/* The sign of value selects the sway frame. The sample weight is abs(value) * weight. Zero skips the sample.
   Reads value again after setting the frame to match the original's code. */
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

// Builds weapon and arm matrices from model defaults and animations.
// Samples the ammunition display at full weight before blending with the saved pose.
// @retail 0x16760c
void __stdcall first_person_weapon_compute_nodes(long user_index, long equipped_slot_index)
{
	s_first_person_user *user = &first_person_users[user_index];
	s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];
	long weapon_index = weapon->weapon_index;

	if (weapon_index != NONE)
	{
		s_weapon_firing_view *weapon_object = (s_weapon_firing_view *)first_person_object_get(weapon_index);
		s_first_person_weapon_definition *definition =
			first_person_object_definition_get((s_object_common_datum *)weapon_object);
		long player_animation_index = first_person_representation_to_weapon_animation_index(user->representation_index);
		s_render_model_tag_view *weapon_model = (s_render_model_tag_view *)
			g_tag_instances[definition->player_animations[player_animation_index].render_model_index & k_tag_index_mask].bytes;
		s_render_model_tag_view *arms_model = (s_render_model_tag_view *)
			g_tag_instances[((s_first_person_globals_view *)g_globals_tag)->representations[
				user->representation_index].arms_render_model_index & k_tag_index_mask].bytes;
		s_animation_state *state = &weapon->animation;
		c_animation_channel channel;
		byte *orientations;
		transform4x3f root;
		long node_index;

		// A changed model can invalidate either node map.
		if (weapon->weapon_node_count != weapon_model->node_count || weapon->arms_node_count != arms_model->node_count)
		{
			first_person_weapon_rebuild(user_index, equipped_slot_index);
		}

		// Sampling, blending and matrix construction share the pose buffer. Each reads
		// a rotation, translation and scale per node, with the blend indexing the components.
		// Start unmapped nodes at identity and mapped nodes in the model pose.
		weapon->orientation_count = state->node_count_get();
		orientations = first_person_orientations + (equipped_slot_index + user_index * MAXIMUM_FIRST_PERSON_WEAPONS) *
			k_first_person_orientation_bytes;
		for (node_index = 0; node_index < weapon->orientation_count; node_index++)
		{
			((real_quaternion_transform *)orientations)[node_index] = *g_real_math_identity_transform;
		}
		first_person_orientations_set_default(weapon_model, weapon->weapon_node_map, (rigid_transform_scaled *)orientations);
		first_person_orientations_set_default(arms_model, weapon->arms_node_map, (rigid_transform_scaled *)orientations);

		if (animation_state_has_animation(state))
		{
			bool fade_in = true;
			s_animation *animation;
			real blend_time;

			// Sample the animation state, then apply animations driven by the weapon object.
			state->sample(0, 1.0f, NULL, (real_quaternion_transform *)orientations, 0, 0, weapon->orientation_count);
			object_apply_function_animations(weapon_index, (s_render_model_default_nodes *)weapon_model, state, 0,
				weapon->orientation_count, orientations);

			// Movement, charge, aim and sway share a single fade.
			animation = state->channels[_animation_channel_base].animation_channel_get_clip();
			if (animation && (animation->playback_flags & k_animation_fade_overlays))
				fade_in = false;
			blend_time = fade_in ? k_overlay_fade_in_seconds : k_overlay_fade_out_seconds;
			animation_blend_counter_set((s_blend_counter *)&user->overlay_blend, fade_in, blend_time);
			if (user->overlay_blend.duration_ticks)
			{
				real weight = animation_blend_get_weight((s_blend_counter *)&user->overlay_blend);

				if (weight > k_minimum_blend_weight)
				{
					bool aiming_channel_started;

					if (animation_channel_has_animation(&weapon->movement_overlay))
					{
						weapon->movement_overlay.sample(NULL, weight, NULL, weapon->orientation_count,
							(real_quaternion_transform *)orientations, 0, 0);
					}
					if (animation_channel_has_animation(&weapon->charged_overlay))
					{
						weapon->charged_overlay.sample(NULL, weight * (weapon_object->charged_output_fraction +
							k_charge_overlay_base_weight), NULL, weapon->orientation_count,
							(real_quaternion_transform *)orientations, 0, 0);
					}
					// channel_play takes both indices together as a clip reference.
					aiming_channel_started = false;
					if (weapon->overlays.aiming_animation_index != NONE &&
						state->channel_play(&channel, *(c_animation_in_graph *)&weapon->overlays.aiming_graph_index, 0))
					{
						channel.sample_aiming(user->sway.yaw, user->sway.last_angles.y, weight, NULL,
							weapon->orientation_count, (real_quaternion_transform *)orientations);
						aiming_channel_started = true;
					}
					if (weapon->overlays.sway_animation_index != NONE &&
						state->channel_play(&channel, *(c_animation_in_graph *)&weapon->overlays.sway_graph_index, 0))
					{
						// Starting the aiming channel skips the turning frames even if the clip
						// has no aiming screen (poses for different yaw and pitch angles).
						if (channel.animation_channel_get_clip()->frame_count >= k_sway_frame_count)
						{
							FIRST_PERSON_CHANNEL_SAMPLE_SWAY(channel, user->sway.forward, k_sway_forward_frame,
								k_sway_backward_frame, weight, weapon->orientation_count, orientations);
							FIRST_PERSON_CHANNEL_SAMPLE_SWAY(channel, user->sway.left, k_sway_left_frame, k_sway_right_frame,
								weight, weapon->orientation_count, orientations);
							if (!aiming_channel_started)
							{
								FIRST_PERSON_CHANNEL_SAMPLE_SWAY(channel, user->sway.yaw, k_sway_positive_yaw_frame,
									k_sway_negative_yaw_frame, weight, weapon->orientation_count, orientations);
								FIRST_PERSON_CHANNEL_SAMPLE_SWAY(channel, user->sway.pitch, k_sway_positive_pitch_frame,
									k_sway_negative_pitch_frame, weight, weapon->orientation_count, orientations);
							}
							if (weapon->overlays.recoil_weight > 0.0f)
							{
								channel.set_frame_position(k_sway_recoil_frame);
								channel.sample(NULL, weapon->overlays.recoil_weight * weight, NULL, weapon->orientation_count,
									(real_quaternion_transform *)orientations, 0, 0);
							}
						}
						else
						{
							weapon->overlays.sway_graph_index = NONE;
							weapon->overlays.sway_animation_index = NONE;
						}
					}
				}
			}

			// The ammo display is independent of the movement and aiming fade.
			// Its graph and animation indices also travel as one clip reference.
			if (weapon->overlays.ammo_animation_index != NONE &&
				state->channel_play(&channel, *(c_animation_in_graph *)&weapon->overlays.ammo_graph_index, 0))
			{
				s_animation *ammo_animation = channel.animation_channel_get_clip();
				long frame;

				// Loaded rounds select the frame. One weapon style blends toward the available reload count over five
				// ticks.
				if (definition->weapon_behavior_style == _weapon_style_blend_ammo_display &&
					(state->current_set == _animation_first_person_reload_empty ||
						state->current_set == _animation_first_person_reload_partial))
				{
					short rounds = weapon_object->magazines[k_ammo_display_magazine].rounds_loaded;
					short elapsed_reload_ticks = weapon_object->magazines[k_ammo_display_magazine].reload_reference_ticks -
						weapon_object->magazines[k_ammo_display_magazine].ticks;

					if (elapsed_reload_ticks >= k_reload_display_start_tick)
					{
						real display_ticks = (real)(elapsed_reload_ticks - k_reload_display_start_tick);
						real fraction = display_ticks * k_reload_display_fraction_per_tick;
						s_weapon_magazine_definition *magazine = definition->magazines;
						short maximum;
						short total;

						if (fraction > 1.0f)
						{
							fraction = 1.0f;
						}
						total = (short)weapon_get_total_rounds(k_ammo_display_magazine, weapon_index, false);
						maximum = magazine->rounds_loaded_maximum;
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
					short rounds = weapon_object->magazines[k_ammo_display_magazine].rounds_loaded;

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

			// Blend from the last saved pose toward the finished pose.
			if (TEST_FLAG(user->flags, _first_person_user_has_pose_bit) && state->pose_blend.duration_ticks)
			{
				state->orientations_blend((s_blend_orientation const *)(orientations + k_first_person_pose_bytes),
					(short)weapon->orientation_count,
					NULL, (s_blend_orientation *)orientations);
			}
		}

		// Build the node matrices relative to the view. Apply the root pose relative to the first person offset.
		SET_FLAG(user->flags, _first_person_user_has_pose_bit, true);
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

		// Only the primary weapon can shift the whole view.
		if (equipped_slot_index == _unit_hand_primary)
		{
			if (user->adjustment_node_index != NONE)
			{
				user->adjustment = weapon->nodes[user->adjustment_node_index];
				user->adjustment.position.x -= definition->first_person_offset.x;
				user->adjustment.position.y -= definition->first_person_offset.y;
				user->adjustment.position.z -= definition->first_person_offset.z;
				SET_FLAG(user->flags, _first_person_user_has_adjustment_bit, true);
			}
			else
			{
				SET_FLAG(user->flags, _first_person_user_has_adjustment_bit, false);
			}
		}
	}
}

CHECK_OFFSET(s_unit_record, animation_control_offset, 0x33e);

/* Moves the first person arms to grip a single weapon using the first marker in each paired group.
   The unit's grip fade blends the target position. unit_animation_hold_weapon uses the same fade for the unit's limbs.
   A successful bend applies the full target rotation. */
// @retail 0x168644
void first_person_arms_attach_to_weapon(long user_index, s_first_person_model *arms, s_first_person_model *weapon_model)
{
	s_first_person_user *user = &first_person_users[user_index];
	long unit_index = user->unit_index;

	if (unit_index != NONE && TEST_FLAG(user->weapons[_unit_hand_primary].flags, _first_person_weapon_active_bit) &&
		!TEST_FLAG(user->weapons[_unit_hand_offhand].flags, _first_person_weapon_active_bit) &&
		user->weapons[_unit_hand_primary].weapon_index != NONE &&
		!unit_is_dual_wielding(unit_index))
	{
		s_unit_record *unit = (s_unit_record *)first_person_object_get(unit_index);
		s_unit_animation_control *control = (s_unit_animation_control *)((byte *)unit + unit->animation_control_offset);
		s_animation_state *state = &user->weapons[_unit_hand_primary].animation;

		// The unit stores unsigned fade ticks. The blend code reads them as signed counters.
		if (animation_state_has_animation(state) &&
			control->fades[_fade_weapon_grip].duration_ticks)
		{
			real weight = animation_blend_get_weight((s_blend_counter *)&control->fades[_fade_weapon_grip]);

			if (!(k_minimum_blend_weight > (real)fabs(weight)))
			{
				s_graph_pair_iterator iterator;

				// The graph pairs each arm marker with a target on the weapon. Reset takes a pointer to the iterator's
				// first long.
				animation_marker_pair_iterator_reset((long *)&iterator);
				while (state->pairs_iterate(&iterator))
				{
					if (iterator.target_marker_name != NONE && iterator.target_marker_name != _string_id_none &&
						user->representation_index >= 0 &&
						user->representation_index < ((s_first_person_globals_view *)g_globals_tag)->representation_count)
					{
						long arms_render_model_index =
							((s_first_person_globals_view *)g_globals_tag)->representations[user->representation_index].arms_render_model_index;
						long player_animation_index = first_person_representation_to_weapon_animation_index(user->representation_index);
						long weapon_render_model_index =
							first_person_object_definition_get(first_person_object_get(user->weapons[_unit_hand_primary].weapon_index))->
								player_animations[player_animation_index].render_model_index;

						if (arms_render_model_index != NONE && weapon_render_model_index != NONE)
						{
							s_render_model_tag_view *arms_definition =
								(s_render_model_tag_view *)g_tag_instances[arms_render_model_index & k_tag_index_mask].bytes;

							// Resolve the pair against the arms and weapon models separately.
							long arms_group_index = render_model_marker_group_index(arms_render_model_index, iterator.marker_name);
							long weapon_group_index = render_model_marker_group_index(weapon_render_model_index, iterator.target_marker_name);

							if (arms_group_index != NONE && weapon_group_index != NONE)
							{
								s_render_model_marker_group *arms_group = &arms_definition->marker_groups[arms_group_index];
								s_render_model_marker_group *weapon_group = &((s_render_model_tag_view *)
									g_tag_instances[weapon_render_model_index & k_tag_index_mask].bytes)->marker_groups[weapon_group_index];

								/* Read this way to match the original's code. */
								long arms_marker_count = *(volatile long *)&arms_group->marker_count;

								if (arms_marker_count > 0 && weapon_group->marker_count > 0)
								{
									s_render_model_marker *weapon_marker = weapon_group->markers;
									s_render_model_marker *arms_marker = arms_group->markers;
									transform4x3f arms_matrix;
									transform4x3f weapon_matrix;

									// Move the arm toward the target by the current grip weight.
									matrix4x3_from_position_and_quaternion(&arms_matrix, &arms_marker->translation, &arms_marker->rotation);
									matrix4x3_from_position_and_quaternion(&weapon_matrix, &weapon_marker->translation,
										&weapon_marker->rotation);
									matrix4x3_concatenate(&weapon_model->nodes[weapon_marker->node_index],
										&weapon_matrix, &weapon_matrix);
									render_model_reach_marker_target(arms_render_model_index, arms_marker->node_index,
										arms->nodes, &arms_matrix,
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

// Builds the arms, active weapons and visible body in that order and returns the slot count.
// The user's world matrix comes from the camera with the weapon adjustment undone.
// The count includes the arms even if they don't fit. The grip adjustment needs room for two models.
// @retail 0x165f16
long __stdcall first_person_weapons_get_models(long user_index, long unit_index, long maximum_count,
	s_first_person_model *models)
{
	long count = 0;

	if (!campaign_modifier_is_active(_campaign_modifier_no_hud) && user_index != NONE)
	{
		s_first_person_user *user = &first_person_users[user_index];
		bool active = false;
		bool armed = false;
		long equipped_slot_index;

		// Check that this view still belongs to the unit with the equipped weapons.
		for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
		{
			s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

			active |= TEST_FLAG(weapon->flags, _first_person_weapon_active_bit);
			armed |= weapon->weapon_index != NONE;
		}
		if (active && armed && user->unit_index == unit_index && user->unit_index != NONE)
		{
			s_first_person_globals_view *globals = (s_first_person_globals_view *)g_globals_tag;

			if (user->representation_index >= 0 && user->representation_index < globals->representation_count)
			{
				s_first_person_representation *representation = &globals->representations[user->representation_index];
				long arms_render_model_index = representation->arms_render_model_index;
				long body_render_model_index = representation->body_render_model_index;
				long unit_node_count = 0;
				transform4x3f *unit_nodes = NULL;
				long unit_render_model_index = NONE;
				transform4x3f base;
				transform4x3f adjustment;
				s_first_person_model *model;

				// Find the unit pose that the body model may reuse.
				if (unit_index != NONE)
				{
					long model_index = ((s_object_definition *)
						first_person_object_definition_get(first_person_object_get(unit_index)))->model_tag_index;

					if (model_index != NONE)
					{
						long render_model_index = ((s_model_tag_view *)
							g_tag_instances[model_index & k_tag_index_mask].bytes)->render_model_index;

						if (render_model_index != NONE)
						{
							unit_render_model_index = render_model_index;
							unit_nodes = object_nodes_get(unit_index, &unit_node_count);
						}
					}
				}

				// Undo the weapon adjustment in camera space.
				matrix4x3_from_position_and_axes(&base, &g_render_view_storage.camera.position,
					&g_render_view_storage.camera.forward, &g_render_view_storage.camera.up);
				if (TEST_FLAG(user->flags, _first_person_user_has_adjustment_bit))
				{
					matrix4x3_invert(&user->adjustment, &adjustment);
					matrix4x3_concatenate(&base, &adjustment, &base);
				}
				user->matrix = base;

				// Both weapons share one arms slot, counted even if it cannot be built. The offhand writes last.
				count = k_first_person_arms_model_count;
				for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
				{
					s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

					if (TEST_FLAG(weapon->flags, _first_person_weapon_active_bit) && weapon->weapon_index != NONE &&
						maximum_count > k_first_person_arms_model_count &&
						TEST_FLAG(weapon->flags, _first_person_weapon_has_arms_node_map_bit) && arms_render_model_index != NONE)
					{
						first_person_model_build(arms_render_model_index, weapon->node_count, weapon->nodes, unit_index,
							k_arms_and_weapon_render_flags, &base,
							weapon->arms_node_map, models);
					}
				}

				// Append one model for each visible weapon that fits.
				model = &models[k_first_person_arms_model_count];
				for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
				{
					s_first_person_weapon *weapon = &user->weapons[equipped_slot_index];

					if (TEST_FLAG(weapon->flags, _first_person_weapon_active_bit) && weapon->weapon_index != NONE)
					{
						long player_animation_index = first_person_representation_to_weapon_animation_index(user->representation_index);
						long render_model_index = first_person_object_definition_get(first_person_object_get(weapon->weapon_index))->
							player_animations[player_animation_index].render_model_index;

						if (count < maximum_count && TEST_FLAG(weapon->flags, _first_person_weapon_has_node_map_bit) &&
							render_model_index != NONE)
						{
							transform4x3f *nodes = weapon->nodes;

							// The address below is weapon->weapon_node_map. Keep the map address relative to the node
							// array for the original compiler.
							first_person_model_build(render_model_index, NONE, nodes, weapon->weapon_index,
								k_arms_and_weapon_render_flags, &base,
								(long *)((byte *)nodes - ((byte *)weapon->nodes - (byte *)weapon->weapon_node_map)), model);
							count++;
							model++;
						}
					}
				}
				if (count < maximum_count && body_render_model_index != NONE && unit_render_model_index != NONE && unit_nodes)
				{
					s_render_model_tag_view *unit_model =
						(s_render_model_tag_view *)g_tag_instances[unit_render_model_index & k_tag_index_mask].bytes;
					s_render_model_tag_view *body =
						(s_render_model_tag_view *)g_tag_instances[body_render_model_index & k_tag_index_mask].bytes;

					// The body borrows the unit's pose only if the nodes agree. A model
					// can also hide the body until the camera tilts down far enough.
					if (body->node_count == unit_model->node_count &&
						body->node_compatibility_key == unit_model->node_compatibility_key &&
						(body->body_visibility_threshold == 0.0f ||
							body->body_visibility_threshold > g_render_view_storage.camera.forward.k))
					{
						first_person_model_build(body_render_model_index, unit_node_count, unit_nodes, unit_index,
							k_body_render_flags, NULL, NULL,
							&models[count]);
						count++;
					}
				}

				// As in the original, the grip can read both slots even when maximum_count is less than two.
				first_person_arms_attach_to_weapon(user_index, models, &models[k_first_person_arms_model_count]);
			}
		}
	}
	return count;
}
