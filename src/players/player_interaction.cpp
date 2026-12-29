// @flags /O2 /arch:SSE /Gr
/* Chooses what players can use, take, enter or turn upright. Start at player_find_interaction_target
   and player_touch_nearby_items. A unit is a character on legs (a biped) or a vehicle.
   player_apply_unit_controls translates player input into unit controls. players_save_loadouts saves
   weapons and grenades for the next level, and unit_apply_loadout gives them to the player's new unit.
   Distributed clients, which leave the rules of a network game
   to the host, ask it for weapon pickups, seat entry and vehicle flips for local units. Synchronous
   clients, which run every tick themselves from the players' actions, handle these requests locally.
   players_add_visible_clusters collects visible regions of the level. players_rebind_to_controllers
   assigns local users and controllers after a save is loaded. A local user is one of the four player
   slots of this machine. Also tracks player settings, departures and deaths. */

#include "items.h"
#include "tag_groups.h"
#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "unit_record.h"
#include "x87_round.h"
#include "segment_sphere.h"
#include "globals.h"
#include "real_math_types.h"
#include "data_array.h"
#include "player_action.h"
#include "weapon_definition.h"
#include "projectile_datum.h"
#include "unit_control_input.h"
#include "object_lifecycle.h"
#include "object_placement_data.h"
#include "unit_requests.h"
#include <math.h>
#include <string.h>
#include "object_iterator.h"
#include "unit_weapon_views.h"
#include "player_queries.h"
#include "online_presence_clear.h"
#include "game_option_records.h"

#include "object_queries.h"
#include "simulation_entity_create.h"
#include "player_lifecycle.h"
#include "player_datum.h"
#include "campaign_players.h"
#include "player_control_view.h"
#include "player_interaction.h"
#include "bipeds.h"
#include "game_allegiances.h"
#include "damage.h"
#include "player_powerup_time.h"
#include "hud_prompts_and_item_messages.h"
#include "simulation_event_senders.h"
#include "equipment.h"
#include "object_deletion.h"
#include "vector_magnitudes.h"
#include "unit_object_type.h"
#include "unit_dual_wielding.h"
#include "unit_eye_position.h"
#include "devices.h"
#include "game_state_module_callbacks.h"
#include "simulation_world_and_updates.h"
#include "first_person_user_unit.h"
#include "game_engine_shared_rules.h"
#include "vehicle_overturn_test.h"
#include "weapons.h"
#include "resource_requests.h"
#include "game_loop.h"
#include "ai.h"
#include "ai_clumps.h"
#include "player_hints.h"
#include "map_tags_and_load_progress.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "player_on_foot.h"
#include "unit_facing_axes.h"
#include "creature_object_type.h"
#include "bit_vector.h"
#include "player_slots.h"
#include "port_differences.h"
#include "float_rounding.h"

enum
{
	k_no_weapon_objective = 0,
	_first_machine = 0,
	k_first_machine_flag = 1 << _first_machine,
	k_local_user_count = sizeof(g_local_player_assignments->players_by_user) / sizeof(long),
	_weapon_exempt_from_limit_bit = 4, /* in the weapon tag's flags */
	k_player_weapon_limit = 2,
	k_vitality_player_left_flag = 0x400, /* in the unit's vitality_flags_word */
	k_unit_shows_on_motion_sensor = 1 << _unit_shows_on_motion_sensor_bit, /* in the unit's state_flags */
	k_interaction_object_limit = 64,
	k_touch_object_limit = 16,
	k_interaction_skip_mask = k_object_garbage_flag | k_object_projectile_flag |
		k_object_sound_scenery_flag | k_object_creature_flag,
	k_interaction_check_distance_mask = k_object_weapon_flag | k_object_machine_flag | k_object_control_flag
};

#define k_item_touch_distance 0.3f
#define k_objective_extra_reach 0.1f
#define k_flip_extra_reach 0.2f
#define k_interaction_extra_reach 0.4f
#define k_interaction_search_margin 3.0f
#define k_charge_to_percent 100.0f
#define k_percent_to_charge 0.01f

// The weapon choice and switch button in a local user's s_player_control_action_state.
// Changing the selection while the switch button is down consumes that press.
// The switch fields use bool here to match the original's code. The gamepad state stores them as bytes.
struct s_weapon_selection_view
{
	byte unknown00[0x28];
	short weapon_set_identifier;
	byte unknown2a[0x8e - 0x2a];
	bool is_weapon_switch_held;
	bool is_switch_blocked;
	byte unknown90[0x94 - 0x90];

	__forceinline void reset_weapon_selection()
	{
		if (is_weapon_switch_held)
			is_switch_blocked = true;
		weapon_set_identifier = NONE;
	}
};

struct s_weapon_selection_globals
{
	byte unknown00[0x14];
	s_weapon_selection_view entries[k_local_user_count];
};
CHECK_SIZE(s_weapon_selection_view, 0x94);
CHECK_OFFSET(s_weapon_selection_globals, entries, 0x14);

// Look up a player record or an object by its pool slot. Callers cast an object to the record of its kind.
// The lookups use s_player_datum pointer arithmetic and the caller's object pool to match the original's code.
static inline s_player_datum *interaction_player_get(long player_index)
{
	return (s_player_datum *)g_player_records->data + (player_index & k_player_slot_mask);
}

static inline s_object_common_datum *interaction_object_get(s_record_pool *pool, long object_index)
{
	return ((s_object_header_datum *)pool->data)[object_index & k_object_pool_index_mask].object;
}

bool player_interaction_keep_better_target(long player_index, s_target_candidate *candidate, s_target_candidate *best);

// Considers a hostile biped for melee or a nonhostile biped for a weapon trade. best points to the first
// member of s_player_action_target, followed by the separate melee target index.
// The pointers to parameters here and below are written this way to match the original's code.
// @retail 0x1515e0
void player_interaction_consider_biped(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_player_datum *player = interaction_player_get(*player_reference);
	s_unit_record *biped = (s_unit_record *)interaction_object_get(g_object_headers, object_index);
	byte player_unit_type = ((s_object_header_datum *)g_object_headers->data)[player->unit_index & k_object_pool_index_mask].type;
	if (((1 << player_unit_type) & k_object_biped_flag) && !TEST_FIELD_BIT(biped->body_depleted))
	{
		if (game_is_team_hostile((short)player->team, biped->team))
			((s_player_action_target *)*best_reference)->melee_target_index =
				biped_choose_melee_target(player->unit_index, object_index,
					((s_player_action_target *)*best_reference)->melee_target_index);
		else if (player_can_trade_weapons(*player_reference, object_index))
		{
			s_target_candidate candidate;
			memset(&candidate, 0, sizeof(candidate));
			candidate.priority = _interaction_trade_weapons;
			candidate.object_index = object_index;
			player_interaction_keep_better_target(*player_reference, &candidate, *best_reference);
		}
	}
}

// Converts seconds to whole game ticks using the floating-point unit's rounding mode.
static inline long game_seconds_to_ticks_round(real seconds)
{
	return real_to_long(g_game_time_globals->ticks_per_second * seconds);
}

// Tries to apply a power-up and reports and consumes it on success.
// A failed effect leaves an available loose item in place. The caller still removes a carried item.
// @retail 0x151ea0
void player_activate_powerup(long player_index, long object_index)
{
	s_player_datum *player = interaction_player_get(player_index);
	s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
	s_object_common_datum *object = interaction_object_get(g_object_headers, object_index);
	s_pickup_equipment_tag *definition =
		(s_pickup_equipment_tag *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	long ticks = game_seconds_to_ticks_round(definition->duration_seconds);
	bool unavailable = false;
	if (header->flags & k_object_header_pending_deletion)
		unavailable = true;
	if ((short)ticks > 0 && !unavailable)
	{
		bool consumed = true;
		short kind = definition->kind;
		if (kind != _equipment_no_effect)
		{
			if (kind == _equipment_shield_overcharge)
			{
				consumed = object_start_shield_overcharge(player->unit_index);
				if (consumed)
					player_request_shield_overcharge_flash(player_index);
			}
			else if (kind == _equipment_healing)
			{
				consumed = object_heal(player->unit_index);
				if (consumed)
					player_request_healing_flash(player_index);
			}
			else
			{
				short effect;
				switch (kind)
				{
				case _equipment_camouflage:
					effect = s_player_datum::k_active_camouflage_effect;
					break;
				case _equipment_second_timed_effect:
					effect = s_player_datum::k_second_timed_effect;
					break;
				default:
					__assume(0);
				}
				consumed = player_powerup_add_time(player_index, effect, (short)ticks);
				if (consumed && effect == s_player_datum::k_active_camouflage_effect)
					player_request_camouflage_flash(player_index);
			}
		}

		// Report the pickup locally and, on a distributed host, to the controlling machine.
		if (consumed)
		{
			long definition_index = interaction_object_get(g_object_headers, object_index)->definition_index;
			hud_message_show_item_pickup(definition_index, player->user_index);
			simulation_event_send_pickup_powerup(player->unit_index, definition_index);
			if (player->user_index != NONE)
				equipment_play_object_pickup_sound(object_index);
			object_request_deletion(object_index);
		}
	}
}

// Copies the candidate over the best target if it is better, and returns true if it did.
// Higher priority wins. At equal priority the candidate must be nearer to the player's unit.
// @retail 0x151320
bool player_interaction_keep_better_target(long player_index, s_target_candidate *candidate, s_target_candidate *best)
{
	bool replace_best = false;
	point3f player_position;
	point3f best_position;
	point3f candidate_position;
	vector3f to_candidate;
	vector3f to_best;
	real candidate_distance_squared;
	real best_distance_squared;

	if (candidate->priority > best->priority)
	{
		replace_best = true;
	}
	else if (candidate->priority == best->priority)
	{
		object_get_world_position(interaction_player_get(player_index)->unit_index, &player_position);
		object_get_world_position(best->object_index, &best_position);
		object_get_world_position(candidate->object_index, &candidate_position);
		vector3d_from_points3d(&player_position, &candidate_position, &to_candidate);
		vector3d_from_points3d(&player_position, &best_position, &to_best);
		candidate_distance_squared = to_candidate.j * to_candidate.j + to_candidate.i * to_candidate.i +
			to_candidate.k * to_candidate.k;
		best_distance_squared = length_sq3f(&to_best);
		replace_best = candidate_distance_squared < best_distance_squared;
	}
	if (replace_best)
		*best = *candidate;
	return replace_best;
}

// Returns true if the target object still exists and its type is in the mask.
// The test is inline for player_interaction_pick_up_weapon to match the original's code.
// Other callers use player_interaction_target_has_type below.
static __forceinline bool player_candidate_has_type(s_target_candidate *candidate, dword type_mask)
{
	bool result = false;
	long object_index = candidate->object_index;

	if (object_try_get_bounded(object_index, NONE))
	{
		s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);

		result = (type_mask & (1 << header->type)) != 0;
	}
	return result;
}

// Returns true if the target object still exists and its type is in the mask.
// The declaration keeps the type check out of line for callers that use this entry point.
__declspec(noinline) bool player_interaction_target_has_type(s_target_candidate *candidate, dword type_mask);

// Tells whether the object of a target still exists and is of one of the types in the mask.
// @retail 0x1518f0
bool player_interaction_target_has_type(s_target_candidate *candidate, dword type_mask)
{
	return player_candidate_has_type(candidate, type_mask);
}

// Invalidates the local user's weapon selection so the controls read both slots from the unit again.
// If the switch button is down, releasing it no longer switches weapons.
PRIVATE __forceinline void local_player_reset_weapon_selection(s_weapon_selection_globals *views, short index)
{
	views->entries[index].reset_weapon_selection();
}

// Makes the controls of a local player take their weapon choice from the unit again.
// @retail 0x1520f0
void player_reset_weapon_selection(long player_index)
{
	// Keep the original compiler's separate read of the local user index.
	s_player_datum const volatile *player = interaction_player_get(player_index);
	short local_index = player->user_index;

	if (local_index != NONE)
		local_player_reset_weapon_selection((s_weapon_selection_globals *)g_player_control_globals, local_index);
}

// Records whether any player is dead and whether all players are dead.
// A player waiting for an initial spawn still counts as alive. In the port, a kept unit is a campaign unit
// saved for a later spawn. After the initial spawn a player with only a kept unit counts as neither alive nor dead.
// @retail 0x152340
void players_update_dead_flags(void)
{
	s_local_player_assignments *census = g_local_player_assignments;
	s_record_pool_iterator iterator;
	s_player_datum *player;

	census->every_player_is_dead = true;
	census->any_player_dead = false;
	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != 0)
	{
		if (player->unit_index != NONE)
		{
			census->every_player_is_dead = false;
		}
		else if (player->flags_word & k_player_initial_spawn_flag)
		{
			census->every_player_is_dead = false;
		}
		// The port skips players with a kept unit. They still need a teammate to respawn beside.
		else PORT_IF(player->kept_unit_index == NONE)
		{
			census->any_player_dead = true;
		}
	}
}

// The weapons of an s_player_loadout, the two loadouts by campaign player model and the numbers used to fill them.
enum
{
	_loadout_primary,
	_loadout_spare,
	_loadout_offhand,
	k_loadout_weapons_when_seated = 2,
	k_default_representation = 0,
	k_alternate_representation = 1,
	k_empty_weapon_kind = 0,
	k_maximum_weapon_age = 0x7fffffff
};

// Returns the weapons and grenades saved for this player in the game options, or NULL if the player's key is not
// in the roster. The first starting location selects one of the player's two loadouts by its player model.
// The returned loadout can be invalid. unit_apply_loadout checks its valid flag.
// @retail 0x1529a0
s_player_loadout *player_get_saved_loadout(long player_index)
{
	s_player_datum *player = interaction_player_get(player_index);
	bool alternate = false;

	if (g_scenario->starting_location_count > 0 &&
		g_scenario->starting_locations[0].representation_index == k_alternate_representation)
		alternate = true;
	long i = 0;
	// The roster stores the player's key as a sequence of bytes.
	byte const *identifier = (byte const *)player->key;
	// From game_mode on, the running game has the layout of s_game_options, whose roster holds the loadouts.
	s_session_player *entry = ((s_game_options *)&g_current_game->game_mode)->players;
	s_player_loadout *result = 0;
	while (i < k_variant_player_limit)
	{
		long difference = memcmp(&entry->id, identifier, sizeof(entry->id));

		if (difference == 0)
		{
			result = &entry->loadouts[alternate ? k_alternate_representation : k_default_representation];
			break;
		}
		++i;
		++entry;
	}
	return result;
}

// Saves a weapon for the next level: its kind, its remaining charge as a whole percentage and its first
// magazine's rounds. The record keeps no tag index. The kind is the weapon's damage reporting type, the
// kind of damage that its hits report. Uses the first barrel's projectile or area
// damage, then melee if the type is missing or zero. Zero means empty. The first matching weapon is restored.
// @retail 0x152580
void weapon_save_loadout_state(long weapon_index, s_saved_weapon_state *state)
{
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)OBJECT_DATUM_AT(weapon_index);
	s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[weapon->definition_index & k_tag_index_mask].bytes;
	long weapon_kind = k_empty_weapon_kind;

	if (definition->barrel_count > 0)
	{
		s_weapon_barrel_definition *barrel = definition->barrels;

		if (barrel->projectile_definition_index != NONE)
		{
			weapon_kind = ((s_projectile_definition *)
				g_tag_instances[barrel->projectile_definition_index & k_tag_index_mask].bytes)->damage_reporting_type;
		}
		else if (barrel->area_damage_index != NONE)
		{
			weapon_kind = barrel->damage_reporting_type;
		}
	}
	if (!weapon_kind)
	{
		weapon_kind = definition->melee.damage_reporting_type;
	}
	state->weapon_kind = (short)weapon_kind;
	state->charge_percent = (short)real_to_long((1.0f - weapon->battery_used_fraction) * k_charge_to_percent);
	if (definition->magazine_count > 0)
	{
		state->rounds_unloaded = weapon->magazines[0].rounds_unloaded;
		state->rounds_loaded = weapon->magazines[0].rounds_loaded;
	}
}

struct s_horizontal_axes
{
	vector3f forward;
	vector3f left;
};

// Turns the horizontal part of the forward vector a quarter turn to the left.
static __forceinline void horizontal_left_set(real forward_i, real forward_j, vector3f *left)
{
	left->i = 0.0f - forward_j;
	left->j = forward_i;
	left->k = 0.0f;
}

// Builds horizontal forward and left unit vectors from forward, fallback or the default, in that order.
// @retail 0x1502e0
void vector3f_get_level_forward_and_left(vector3f const *forward, vector3f const *fallback, s_horizontal_axes *axes)
{
	axes->forward = *forward;
	axes->forward.k = 0.0f;
	if (vector3f_normalize_get_length(&axes->forward) == 0.0f)
	{
		axes->forward = *fallback;
		axes->forward.k = 0.0f;
		if (vector3f_normalize_get_length(&axes->forward) == g_math_real_zero)
		{
			axes->forward = *g_real_math_forward3d;
		}
	}
	horizontal_left_set(axes->forward.i, axes->forward.j, &axes->left);
}

// Clears local aim at a deleted object. For a biped or vehicle, also clears references to it as a
// current, previous or kept unit or last shot target. Losing a current unit updates the death flags.
// The game calls this through g_object_deletion_callback_table.
// @retail 0x152cf0
void __stdcall players_on_object_deleted(long object_index)
{
	if ((1 << interaction_object_get(g_object_headers, object_index)->object_type) & k_object_unit_mask)
	{
		s_record_pool_iterator iterator;
		s_player_datum *player;

		iterator.data = g_player_records;
		iterator.index = NONE;
		while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != 0)
		{
			if (player->unit_index == object_index)
			{
				s_player_datum *owner = interaction_player_get(iterator.datum_index);

				owner->previous_unit_index = owner->unit_index;
				player_set_unit(iterator.datum_index, NONE);
				players_update_dead_flags();
			}
			PORT_SET_IF(player->kept_unit_index == object_index, player->kept_unit_index, NONE);
			if (player->last_shot_target_index == object_index)
			{
				player->last_shot_target_index = NONE;
			}
			if (player->previous_unit_index == object_index)
			{
				player->previous_unit_index = NONE;
			}
		}
	}
	player_control_on_object_deleted(object_index);
}

// Returns true if the player may take a touched weapon without pressing a button.
// That needs a unit with no weapon to ready outside the offhand slot. Outside multiplayer, a unit with no spare
// that is not wielding two weapons also qualifies. The caller checks whether the main hand can add the weapon.
// @retail 0x150dd0
bool player_can_auto_pick_up_weapon(long player_index)
{
	s_player_datum *player = interaction_player_get(player_index);
	long controlled_unit = player->unit_index;
	if ((short)unit_find_next_weapon_slot(controlled_unit, NONE, NONE, _select_most_recent_weapon) == NONE)
		return true;
	else
	{
		if (g_current_game->game_mode != _game_mode_multiplayer)
		{
			long unit_index = player->unit_index;
			if (unit_find_unused_weapon(unit_index) == NONE && !unit_is_dual_wielding(unit_index))
				return true;
		}
		return false;
	}
}

// Gives the unit neutral controls that keep its present facing, aim and look goals while player input is off.
// @retail 0x150790
void unit_apply_idle_control(long unit_index)
{
	s_unit_control_input control;
	s_unit_record *unit = (s_unit_record *)interaction_object_get(g_object_headers, unit_index);
	unit_control_state_set_defaults(&control);
	control.desired_heading = unit->facing_goal;
	control.target_direction = unit->aim_goal;
	control.head_direction = unit->look_goal;
	unit_apply_control_state(unit_index, &control);
}

// Offers an operable control if the player aims at it from close by and from a usable side.
// The line of aim starts at the eyes and is one world unit long. It must enter the control's
// bounding sphere or start inside it.
// @retail 0x1516c0
void player_interaction_consider_control(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_player_datum *player = interaction_player_get(*player_reference);
	s_unit_record *unit = (s_unit_record *)interaction_object_get(g_object_headers, player->unit_index);
	s_object_common_datum *object = interaction_object_get(g_object_headers, object_index);
	point3f eye;
	unit_get_eye_position(player->unit_index, &eye);
	if (segment_intersects_sphere(&eye, &unit->aim_direction, &object->bounds_center, object->bounds_radius) &&
		control_is_usable_from_direction(object_index, &unit->aim_direction) && device_can_be_operated(object_index))
	{
		s_target_candidate candidate;
		memset(&candidate, 0, sizeof(candidate));
		candidate.priority = _interaction_control;
		candidate.object_index = object_index;
		player_interaction_keep_better_target(*player_reference, &candidate, *best_reference);
	}
}

// unit_get_weapon_pickup_options fills two pairs of answers in hand order. The first pair tells whether each hand
// can add the weapon and the second whether it can replace the weapon it holds.
enum { _pickup_add_pair, _pickup_replace_pair, k_pickup_pair_count };

struct s_pickup_hands
{
	bool primary;
	bool offhand;
};
CHECK_SIZE(s_pickup_hands, k_unit_hand_count * sizeof(bool));
CHECK_LAYOUT(k_pickup_pair_count * k_unit_hand_count == k_weapon_pickup_option_count);

// Offers a weapon in reach as a target, with the hands that may take it or swap for it.
// @retail 0x151780
void player_interaction_consider_weapon(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_player_datum *player = interaction_player_get(*player_reference);
	s_unit_record *unit = (s_unit_record *)interaction_object_get(g_object_headers, player->unit_index);
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)interaction_object_get(g_object_headers, object_index);
	s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[weapon->definition_index & k_tag_index_mask].bytes;
	bool objective = definition->objective_type != k_no_weapon_objective;
	real radius = unit->bounds_radius + (objective ? k_objective_extra_reach : 0.0f) + k_item_touch_distance;
	if (!(weapon->item_flags & k_item_carried_flag) && weapon->ignore_object_index != player->unit_index)
	{
		vector3f delta;
		vector3d_from_points3d(&unit->bounds_center, &((s_object_common_datum *)weapon)->bounds_center, &delta);
		real distance_squared = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
		s_pickup_hands hands[k_pickup_pair_count];
		if (distance_squared < radius * radius && unit_get_weapon_pickup_options(player->unit_index, object_index,
			&hands[_pickup_add_pair].primary))
		{
			s_pickup_hands add = hands[_pickup_add_pair];
			s_pickup_hands replace = hands[_pickup_replace_pair];
			long pickup_flags = 0;
			if (add.primary)
				pickup_flags = k_interaction_pickup_flag;
			else if (replace.primary)
				pickup_flags = k_interaction_swap_flag;
			if (add.offhand)
				pickup_flags |= (long)k_interaction_second_hand_pickup_flag;
			else if (replace.offhand)
				pickup_flags |= (long)k_interaction_second_hand_swap_flag;
			s_target_candidate candidate;
			memset(&candidate, 0, sizeof(candidate));
			candidate.object_index = object_index;
			candidate.flags = (byte)pickup_flags;
			candidate.priority = objective ? _interaction_objective_weapon : _interaction_weapon;
			player_interaction_keep_better_target(*player_reference, &candidate, *best_reference);
		}
	}
}

// Detaches the player from the unit, releases the user and controller slots and records the departure time.
// @retail 0x152df0
void player_leave_game(long player_index)
{
	long const *player_reference = &player_index;
	s_player_datum *player = interaction_player_get(*player_reference);
	long unit_index = player->unit_index;
	if (unit_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)interaction_object_get(g_object_headers, unit_index);
		word *flags = &unit->vitality_flags_word;
		*flags |= (long)k_vitality_player_left_flag;
		object_wake_with_parents(unit_index);
	}

	// Several replicated units can still refer to the departing player.
	if (g_current_game->simulation_mode == _simulation_distributed_client)
	{
		struct
		{
			s_unit_record *unit;
			s_object_table_cursor iterator;
		} state;
		state.iterator.signature = k_object_iterator_signature;
		state.iterator.type_mask = k_object_unit_mask;
		state.iterator.flags = 0;
		state.iterator.index = 0;
		state.iterator.object_index = NONE;
		while ((state.unit = (s_unit_record *)object_advance_walk(&state.iterator)) != 0)
		{
			if (state.unit->replicated_player_index == *player_reference)
				state.unit->replicated_player_index = NONE;
		}
	}

	// Detach the unit before releasing the user and controller slots.
	PORT_ONLY(campaign_release_kept_unit(*player_reference);)
	player_set_unit(*player_reference, NONE);
	player->previous_unit_index = NONE;
	// Read the flag through its address to match the original's code.
	if (*(byte const *)&g_simulation_initialized && !g_simulation_loading_game_state)
		simulation_world_remove_player((c_simulation_world_state *)g_simulation_shared_game, *player_reference);
	player->machine_index = NONE;
	memset(player->machine_address.bytes, 0, sizeof(player->machine_address));
	player->machine_user_index = NONE;
	player->machine_controller_index = NONE;
	s_player_datum *local_player = interaction_player_get(*player_reference);
	if (local_player->user_index != NONE)
	{
		player_control_set_unit(local_player->user_index, NONE);
		first_person_user_set_unit(NONE, local_player->user_index, NONE);
		s_local_player_assignments *globals = g_local_player_assignments;
		globals->players_by_user[local_player->user_index] = NONE;
		globals->user_count--;
		local_player->user_index = NONE;
	}
	s_player_datum *controller_player = interaction_player_get(*player_reference);
	if (controller_player->controller_index != NONE)
	{
		s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
		globals->controller_player_indices[controller_player->controller_index] = NONE;
		globals->bound_gamepad_count--;
		controller_player->controller_index = NONE;
	}

	// The player's record stays in the pool with the time of departure.
	player->flags_word |= (long)k_player_has_left_flag;
	player->leave_time = g_game_time_globals->game_time;
	player->flags_word &= ~(long)k_player_connected_flag;
	g_local_player_assignments->player_count--;
	game_engine_on_player_left(*player_reference);
}

// A vehicle's record up to its driving flags (s_vehicle_driving_flags in vehicle_ground_forces.h).
// The flip test is a one-bit field here to match the original's code.
struct s_interaction_vehicle : s_unit_record
{
	word : 6;
	word is_flipping : 1;
	word : 9;
};
CHECK_SIZE(s_interaction_vehicle, 0x34c);

// Offers a seat in an upright vehicle or a chance to turn an overturned one upright. The vehicle must have
// body vitality left. An entry ban or a charging or charged primary trigger in either hand rules out a seat.
// A nearby player can flip the vehicle if it has no driver and no flip is in progress.
static __forceinline void player_evaluate_vehicle_interaction(long object_index, long player_index,
	s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_player_datum *player = interaction_player_get(*player_reference);
	s_interaction_vehicle *vehicle = (s_interaction_vehicle *)interaction_object_get(g_object_headers, object_index);
	if (!TEST_FIELD_BIT(vehicle->body_depleted))
	{
		if (!vehicle_is_overturned(object_index))
		{
			long unit_index = player->unit_index;
			if (!unit_has_charging_or_charged_weapon(unit_index) && !(player->flags_word & k_player_vehicle_ban_flag))
			{
				long target_index = NONE;
				long seat_index = NONE;
				// The seat lookup fills the low short of the slot initialized to NONE.
				short rank = unit_get_enterable_seat(unit_index, object_index, &target_index, (short *)&seat_index);
				if (rank != _seat_rank_none)
				{
					s_target_candidate candidate;
					memset(&candidate, 0, sizeof(candidate));
					switch (rank)
					{
					case _seat_rank_friendly_occupant:
						candidate.priority = _interaction_friendly_occupied_seat;
						break;
					case _seat_rank_available:
						candidate.priority = _interaction_available_seat;
						break;
					case _seat_rank_boarding:
						candidate.priority = _interaction_boarding_seat;
						break;
					}
					candidate.object_index = target_index;
					candidate.seat_index = (short)seat_index;
					player_interaction_keep_better_target(*player_reference, &candidate, *best_reference);
				}
			}
		}
		else if (player->unit_index != NONE)
		{
			s_unit_record *unit = (s_unit_record *)interaction_object_get(g_object_headers, player->unit_index);
			if (!TEST_FIELD_BIT(vehicle->is_flipping) && vehicle->driver_index == NONE)
			{
				vector3f delta;
				vector3d_from_points3d(&unit->bounds_center, &vehicle->bounds_center, &delta);
				real radius = unit->bounds_radius + vehicle->bounds_radius + k_flip_extra_reach;
				real distance_squared = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				if (distance_squared < radius * radius)
				{
					s_target_candidate candidate;
					memset(&candidate, 0, sizeof(candidate));
					candidate.priority = _interaction_flip_vehicle;
					candidate.object_index = object_index;
					player_interaction_keep_better_target(*player_reference, &candidate, *best_reference);
				}
			}
		}
	}
}

// Offers a seat in the vehicle or the chance to turn it upright. The search below calls it for each vehicle.
// @retail 0x151430
void player_interaction_consider_vehicle(long object_index, long player_index, s_target_candidate *best)
{
	player_evaluate_vehicle_interaction(object_index, player_index, best);
}

// Saves weapons and grenades for players whose IDs match the next level's roster. The first starting
// location selects the loadout. Riders keep their grenades, but only their two most recently readied weapons.
// The port falls back to the kept unit. A player without either unit loses the selected loadout.
// @retail 0x152660
void players_save_loadouts(s_game_options *options)
{
	// Preserve both loadouts before replacing the one for this starting location.
	bool alternate = false;
	for (long i = 0; i < k_variant_player_limit; i++)
		memcpy(options->players[i].loadouts, g_current_game->players[i].loadouts,
			sizeof(options->players[i].loadouts));
	s_loaded_scenario *scenario = g_scenario;
	if (scenario->starting_location_count > 0 &&
		scenario->starting_locations[0].representation_index == k_alternate_representation)
		alternate = true;

	// Match by identity because the order of the player records may have changed.
	// From data on, s_player_iterator has the layout of s_record_pool_iterator.
	s_player_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	s_player_datum *player;
	while ((player = (s_player_datum *)data_iterator_next_inlined((s_record_pool_iterator *)&iterator.data)) != 0)
	{
		s_player_loadout *loadout = 0;
		for (long i = 0; i < k_variant_player_limit; i++)
		{
			long difference = memcmp(player->key, &options->players[i].id, sizeof(player->key));
			if (difference == 0)
				loadout = &options->players[i].loadouts[alternate ? k_alternate_representation :
					k_default_representation];
		}
		if (loadout)
		{
			long unit_index = player->unit_index;
			// A player kept back as the level ends takes along what the kept unit carries.
			PORT_SET_IF(unit_index == NONE, unit_index, player->kept_unit_index);
			if (unit_index != NONE)
			{
				s_unit_record *unit = (s_unit_record *)interaction_object_get(g_object_headers, unit_index);
				long primary = NONE;
				long offhand = NONE;
				long spare = NONE;
				if (unit->parent_seat_index != NONE)
				{
					// Riders can have empty hands. Take the two most recently readied weapons, breaking ties by slot
					// order.
					for (long selection = 0; selection < k_loadout_weapons_when_seated; selection++)
					{
						long now = g_game_time_globals->game_time;
						long selected_weapon = NONE;
						long lowest_age = k_maximum_weapon_age;
						for (long slot = 0; slot < k_unit_weapon_slot_count; slot++)
						{
							long age = now - unit->last_weapon_ready_time[slot];
							long slot_weapon = unit->weapon_object_indices[slot];
							if (slot_weapon != NONE && (!selection || slot_weapon != primary) &&
								age < lowest_age)
							{
								lowest_age = age;
								selected_weapon = slot_weapon;
							}
						}
						if (!selection)
							primary = selected_weapon;
						else
							spare = selected_weapon;
					}
				}
				else
				{
					primary = unit_weapon_in_slot(unit_weapon_view_get(unit_index),
						unit_weapon_view_get(unit_index)->primary_weapon_slot);
					offhand = unit_weapon_in_slot(unit_weapon_view_get(unit_index),
						unit_weapon_view_get(unit_index)->secondary_weapon_slot);
					spare = unit_find_unused_weapon(unit_index);
				}

				// An empty kind clears a slot even if it still has old ammunition counts.
				if (primary != NONE)
					weapon_save_loadout_state(primary, &loadout->weapons[_loadout_primary]);
				else
					loadout->weapons[_loadout_primary].weapon_kind = k_empty_weapon_kind;
				if (offhand != NONE)
					weapon_save_loadout_state(offhand, &loadout->weapons[_loadout_offhand]);
				else
					loadout->weapons[_loadout_offhand].weapon_kind = k_empty_weapon_kind;
				if (spare != NONE)
					weapon_save_loadout_state(spare, &loadout->weapons[_loadout_spare]);
				else
					loadout->weapons[_loadout_spare].weapon_kind = k_empty_weapon_kind;

				// The grenade counts are copied as bytes.
				loadout->grenades[0] = ((byte *)unit->grenade_counts)[0];
				loadout->grenades[1] = ((byte *)unit->grenade_counts)[1];
				loadout->valid = true;
			}
			else
				memset(loadout, 0, sizeof(*loadout));
		}
	}
}

// Returns the flags in the tag of a weapon object.
static __forceinline dword player_weapon_flags(s_tag_instance *tags, long weapon_index)
{
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)interaction_object_get(g_object_headers, weapon_index);
	return ((s_weapon_definition *)tags[weapon->definition_index & k_tag_index_mask].bytes)->flags;
}

// Narrows pickup choices to what the player can carry. A unit attached to another object cannot take or swap weapons.
// options holds a yes or no for each _pickup_ choice of unit_object_type.h. The choices ruled out here become false.
// @retail 0x1509e0
void player_restrict_weapon_pickup_options(long player_index, long weapon_index, bool *options)
{
	s_player_datum *player = interaction_player_get(player_index);
	s_unit_record *unit = (s_unit_record *)interaction_object_get(g_object_headers, player->unit_index);
	long held[k_unit_hand_count];
	long pending[k_unit_hand_count];
	long weapons_toward_limit = 0;

	// A weapon that cannot be put away blocks both choices for its hand.
	for (long hand = 0; hand < k_unit_hand_count; hand++)
	{
		held[hand] = unit_weapon_in_slot(unit_weapon_view_get(player->unit_index),
			((s_unit_record *)interaction_object_get(g_object_headers, player->unit_index))->current_slots[hand]);
		pending[hand] = unit_weapon_in_slot(unit_weapon_view_get(player->unit_index),
			((s_unit_record *)interaction_object_get(g_object_headers, player->unit_index))->desired_slots[hand]);
		if (held[hand] != NONE && (bool)((player_weapon_flags(g_tag_instances,
			held[hand]) >> (long)_weapon_cannot_be_stowed_bit) & 1))
		{
			options[hand] = false;
			options[hand + (long)_pickup_replace_primary] = false;
		}
	}
	if (unit->parent_index != NONE)
	{
		for (long hand = 0; hand < k_unit_hand_count; hand++)
		{
			options[hand] = false;
			options[hand + (long)_pickup_replace_primary] = false;
		}
	}

	// For a dual-wieldable pickup, discount the offhand weapon only if it stays selected.
	for (long slot = 0; slot < k_unit_weapon_slot_count; slot++)
	{
		long inventory_weapon = unit->weapon_object_indices[slot];
		if (inventory_weapon != NONE && !(bool)((player_weapon_flags(g_tag_instances,
			inventory_weapon) >> (long)_weapon_exempt_from_limit_bit) & 1))
		{
			if (!weapon_can_dual_wield(weapon_index) || inventory_weapon != held[_unit_hand_offhand] ||
				inventory_weapon != pending[_unit_hand_offhand])
				weapons_toward_limit++;
		}
	}

	// At the limit, a primary weapon that counts must replace one that also counts.
	// The offhand can add a weapon only if it is empty or holds an exempt weapon.
	// The limit leaves the offhand's swap option unchanged.
	if (weapons_toward_limit >= k_player_weapon_limit)
	{
		for (long hand = 0; hand < k_unit_hand_count; hand++)
		{
			if (hand == _unit_hand_offhand)
			{
				if (held[hand] != NONE && !(bool)((player_weapon_flags(g_tag_instances,
					held[hand]) >> (long)_weapon_exempt_from_limit_bit) & 1))
					options[hand] = false;
			}
			else if (!(bool)((player_weapon_flags(g_tag_instances,
				weapon_index) >> (long)_weapon_exempt_from_limit_bit) & 1))
			{
				options[hand] = false;
				if (held[hand] != NONE && (bool)((player_weapon_flags(g_tag_instances,
					held[hand]) >> (long)_weapon_exempt_from_limit_bit) & 1))
					options[hand + (long)_pickup_replace_primary] = false;
			}
		}
	}
}

// Asks the unit to take a weapon and returns true if the unit accepts the request.
// mode is a _give_weapon_ value that selects the hand and whether to add or replace.
static __forceinline bool unit_pickup_request(long unit_index, long weapon_index, short mode)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = _unit_request_pickup_weapon;
	request.weapon_pickup.weapon_index = weapon_index;
	request.weapon_pickup.mode = mode;
	return unit_request_dispatch(unit_index, &request);
}

// Tries to turn the vehicle upright, through the host on a distributed client.
// Returns true if the flip offer still names a vehicle, even if the vehicle refuses
// or the client sends no request.
// @retail 0x151c10
bool player_interaction_flip_vehicle(long player_index, s_target_candidate *candidate)
{
	s_player_datum *player = interaction_player_get(player_index);
	bool result = false;
	if (candidate->priority == _interaction_flip_vehicle && player_interaction_target_has_type(candidate,
		k_object_vehicle_flag))
	{
		if (g_current_game->simulation_mode == _simulation_distributed_client)
			simulation_event_request_vehicle_flip(player->unit_index, candidate->object_index);
		else
		{
			s_unit_request request;
			request.type = _unit_request_vehicle_flip;
			request.vehicle_flip.flipper_index = player->unit_index;
			unit_request_dispatch(candidate->object_index, &request);
		}
		result = true;
	}
	return result;
}

// Returns true if the unit accepts the drop request or a distributed client tries to send it to the host.
// The client returns true even if the unit is not under local control and no request goes out.
// Returns false if the player has no unit or the chosen hand is empty.
// @retail 0x151b80
bool player_drop_hand_weapon(long player_index, bool primary)
{
	s_player_datum *player = interaction_player_get(player_index);
	bool result = false;
	if (player->unit_index != NONE)
	{
		// The primary hand occupies slot zero in the hand pair.
		long hand = !primary;
		if (unit_weapon_in_slot(unit_weapon_view_get(player->unit_index),
			((s_unit_record *)interaction_object_get(g_object_headers,
				player->unit_index))->current_slots[hand]) != NONE)
		{
			if (g_current_game->simulation_mode == _simulation_distributed_client)
			{
				simulation_event_request_weapon_drop(player->unit_index, hand);
				result = true;
			}
			else
				result = unit_request_by_type(player->unit_index, primary ? _unit_request_drop_weapon :
					_unit_request_offhand_drop_weapon);
		}
	}
	return result;
}

// Adds to the mask the level regions (clusters) potentially visible from each player's last known cluster.
// Uses the current door positions. With local_only, includes only local players.
// @retail 0x150820
void players_add_visible_clusters(dword *bits, bool local_only)
{
	s_structure_bsp_tag *section = g_loaded_level_section;
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	s_player_datum *player;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != 0)
	{
		if (local_only && player->user_index == NONE)
			continue;
		short cluster = player->cluster_index;
		if (cluster != NONE)
		{
			dword cluster_bits[k_game_cluster_mask_words];
			cluster_get_visible_clusters(cluster, (s_cluster_visibility_bits_view const *)section, cluster_bits);
			for (long word_index = ((section->cluster_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) - 1;
				word_index >= 0; --word_index)
				bits[word_index] |= cluster_bits[word_index];
		}
	}
}

// Tries to put away the chosen weapon. The pickup test treats the weapon already in that hand
// as a duplicate and rejects it. On button release, player_perform_action_requests then tries
// to drop the offhand weapon.
// @retail 0x151aa0
bool player_put_away_hand_weapon(long player_index, bool primary)
{
	s_player_datum *player = interaction_player_get(player_index);
	bool result = false;
	if (player->unit_index != NONE)
	{
		long hand = !primary;
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(player->unit_index),
			((s_unit_record *)interaction_object_get(g_object_headers, player->unit_index))->current_slots[hand]);
		bool options[k_weapon_pickup_option_count];
		if (weapon_index != NONE && unit_get_weapon_pickup_options(player->unit_index, weapon_index, options) &&
			options[hand])
		{
			if (g_current_game->simulation_mode == _simulation_distributed_client)
			{
				simulation_event_request_weapon_put_away(player->unit_index, hand);
				result = true;
			}
			else
				result = unit_put_away_hand_weapon(player->unit_index, hand, false) ? true : result;
		}
	}
	return result;
}

// Tries to take the offered weapon with the chosen hand, adding it if the hand can and otherwise swapping for it.
// First rechecks that nobody holds the weapon and that the hand can still take it.
// Returns true if the unit accepts or a distributed client attempts the request, even if it sends nothing.
// A failed pickup can still drop the old weapon or an incompatible offhand weapon.
// @retail 0x151940
bool player_interaction_pick_up_weapon(long player_index, bool primary, s_target_candidate *candidate)
{
	s_player_datum *player = interaction_player_get(player_index);
	bool result = false;
	if ((candidate->priority == _interaction_weapon || candidate->priority == _interaction_objective_weapon) &&
		player_candidate_has_type(candidate, k_object_weapon_flag))
	{
		long weapon_index = candidate->object_index;
		s_weapon_firing_view *weapon = (s_weapon_firing_view *)interaction_object_get(g_object_headers, weapon_index);
		bool options[k_weapon_pickup_option_count];
		if (weapon->unit_index == NONE && unit_get_weapon_pickup_options(player->unit_index, weapon_index, options))
		{
			short mode;
			if (primary)
			{
				if (options[_pickup_add_primary])
					mode = _give_weapon_primary;
				else if (options[_pickup_replace_primary])
					mode = _give_weapon_replace_primary;
				else
					goto done;
			}
			else
			{
				if (options[_pickup_add_offhand])
					mode = _give_weapon_offhand;
				else if (options[_pickup_replace_offhand])
					mode = _give_weapon_replace_offhand;
				else
					goto done;
			}
			/* The pragmas keep this call separate to match the original's code. */
#pragma inline_depth(0)
			if (game_is_distributed_client())
#pragma inline_depth()
			{
				simulation_event_request_weapon_pickup(player->unit_index, weapon_index, mode);
				result = true;
			}
			else if (unit_pickup_request(player->unit_index, weapon_index, mode))
				result = true;
		}
	}
done:
	return result;
}

// Uses the offered control, seat or weapon trade. Other offers do nothing and return false.
// Returns true for a control offer naming a device, an attempt to enter a seat or finding its occupant.
// A distributed client can return true without sending a request and returns false for trades.
// A trade succeeds here if the player gets the offered weapon, even if the other unit gets nothing.
// @retail 0x151c90
bool player_interaction_use_target(long player_index, s_target_candidate *candidate)
{
	s_player_datum *player = interaction_player_get(player_index);
	bool result = false;
	switch (candidate->priority)
	{
	case _interaction_control:
		if (player_interaction_target_has_type(candidate, k_object_device_mask))
		{
			if (g_current_game->simulation_mode == _simulation_distributed_client)
				simulation_event_request_device_touch(player->unit_index, candidate->object_index);
			else
				device_touched_by_unit(candidate->object_index, player->unit_index);
			player_hint_on_device_use(player_index);
			result = true;
		}
		break;
	case _interaction_friendly_occupied_seat:
	case _interaction_available_seat:
	case _interaction_boarding_seat:
		if (player_interaction_target_has_type(candidate, k_object_unit_mask))
		{
			short seat = candidate->seat_index;
			if (seat >= 0)
			{
				long target = candidate->object_index;
				long definition = interaction_object_get(g_object_headers, target)->definition_index;
				s_unit_definition *tag = (s_unit_definition *)g_tag_instances[definition & k_tag_index_mask].bytes;
				if (seat < tag->unit.seats.count)
				{
					long blocker = NONE;
					bool is_boarding_seat;
					if (vehicle_seat_can_take_unit(player->unit_index, target, seat, &blocker, &is_boarding_seat))
					{
						if (game_is_distributed_client())
							simulation_event_request_vehicle_entry(player->unit_index, candidate->object_index, seat);
						else
						{
							s_unit_request request;
							request.type = _unit_request_vehicle_entry;
							request.vehicle_entry.object_index = candidate->object_index;
							request.vehicle_entry.seat_index = seat;
							request.vehicle_entry.skips_entry_animation = false;
							request.vehicle_entry.forces_seat_entry = false;
							unit_request_dispatch(player->unit_index, &request);
						}
						result = true;
					}
					else if (blocker != NONE)
					{
						// Using an occupied seat can ask a friendly actor to give it up.
						s_unit_record *unit = (s_unit_record *)interaction_object_get(g_object_headers, blocker);
						if (!game_is_distributed_client() && unit->actor_index != NONE)
							ai_unit_is_friendly_player(player->unit_index, unit->actor_index, true);
						result = true;
					}
				}
			}
		}
		break;
	case _interaction_trade_weapons:
		if (g_current_game->simulation_mode != _simulation_distributed_client)
		{
			s_unit_request request;
			request.type = _unit_request_trade_weapons;
			request.weapon_trade.player_index = player_index;
			result = unit_request_dispatch(candidate->object_index, &request);
		}
		break;
	}
	return result;
}

enum
{
	_match_local_identity,
	_match_local_controller,
	_match_local_player,
	_match_any_player,
	k_match_pass_count,
	_prefer_previous_controller = 0,
	_prefer_connected_controller = 1,
	k_controller_pass_count = 3,
	_prefer_previous_user = 0,
	k_user_pass_count = 2
};

// Assigns users and controllers after loading a save. signed_in_players holds the s_session_player entries
// from player_slots_list_local_players. Local players match these entries first by identity, then controller,
// then entry order. Anyone can take leftovers.
// Unmatched locals prefer their old slots, with connected controllers taking precedence.
// @retail 0x152f80
void __stdcall players_rebind_to_controllers(void *local_machine_address, void *signed_in_players)
{
	byte const *machine_address = (byte const *)local_machine_address;
	s_session_player const *signed_in_entries = (s_session_player const *)signed_in_players;
	long controller_by_player[k_variant_player_limit];
	long user_by_player[k_variant_player_limit];
	long entry_by_player[k_variant_player_limit];
	dword entries_used = 0;
	dword users_used = 0;
	dword controllers_used = 0;
	for (long i = 0; i < k_variant_player_limit; i++)
		controller_by_player[i] = NONE;
	for (long i = 0; i < k_variant_player_limit; i++)
	{
		entry_by_player[i] = NONE;
		user_by_player[i] = NONE;
	}
	struct
	{
		s_player_datum *player;
		s_record_pool_iterator iterator;
	} state;
	state.iterator.data = g_player_records;

	// Reserve the closest matches first. Each entry can be claimed once.
	for (long pass = 0; pass < k_match_pass_count; pass++)
	{
		state.iterator.index = NONE;
		while ((state.player = (s_player_datum *)data_iterator_next_inlined(&state.iterator)) != 0)
		{
			long index = (short)state.iterator.datum_index;
			if (entry_by_player[index] != NONE)
				continue;
			for (long entry_index = 0; entry_index < k_variant_player_limit; entry_index++)
			{
				s_session_player const *entry = &signed_in_entries[entry_index];
				if (!entry->active || (entries_used & (1 << entry_index)))
					continue;
				bool match;
				switch (pass)
				{
				case _match_local_identity:
					match = state.player->user_index != NONE && !memcmp(&entry->id, state.player->key,
						sizeof(state.player->key));
					break;
				case _match_local_controller:
					match = state.player->user_index != NONE &&
						entry->controller == state.player->controller_index;
					break;
				case _match_local_player:
					match = state.player->user_index != NONE;
					break;
				default:
					match = true;
					break;
				}
				if (!match)
					continue;
				user_by_player[index] = entry->machine_user_index;
				entry_by_player[index] = entry_index;
				controller_by_player[index] = entry->controller;
				entries_used |= 1 << entry_index;
				users_used |= 1 << entry->machine_user_index;
				controllers_used |= 1 << entry->controller;
				break;
			}
		}
	}

	// Find free controllers and local user slots for the remaining local players.
	state.iterator.index = NONE;
	while ((state.player = (s_player_datum *)data_iterator_next_inlined(&state.iterator)) != 0)
	{
		long index = (short)state.iterator.datum_index;
		if (entry_by_player[index] != NONE || state.player->user_index == NONE)
			continue;
		long controller = NONE;
		long user = NONE;
		// Prefer the previous controller if connected, then any connected one, then a free slot.
		for (long pass = 0; pass < k_controller_pass_count; pass++)
		{
			if (controller != NONE)
				break;
			for (long candidate = 0; candidate != NONE; candidate = controller_index_next(candidate))
			{
				if (!(controllers_used & (1 << candidate)) &&
					(pass > _prefer_previous_controller || candidate == state.player->controller_index) &&
					(pass > _prefer_connected_controller || g_input_globals.gamepads[(short)candidate]))
				{
					controller = candidate;
					break;
				}
			}
		}
		// The local user can keep the same slot even when the controller changes.
		for (long pass = 0; pass < k_user_pass_count; pass++)
		{
			if (user != NONE)
				break;
			for (long candidate = 0; candidate < k_local_user_count; candidate++)
			{
				if (!(users_used & (1 << candidate)) && (pass > _prefer_previous_user ||
					candidate == state.player->user_index))
				{
					user = candidate;
					break;
				}
			}
		}
		controller_by_player[index] = controller;
		user_by_player[index] = user;
		users_used |= 1 << user;
		controllers_used |= 1 << controller;
	}

	// Update the local address at the old index, or slot zero if none.
	s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
	if (globals->local_machine_index != NONE)
	{
		state.iterator.index = NONE;
		while ((state.player = (s_player_datum *)data_iterator_next_inlined(&state.iterator)) != 0)
			if (state.player->user_index != NONE)
				memcpy(state.player->machine_address.bytes, machine_address, sizeof(s_machine_address));
		memcpy(globals->local_machine_address.bytes, machine_address, sizeof(s_machine_address));
		memcpy(globals->machine_addresses[globals->local_machine_index].bytes, machine_address,
			sizeof(s_machine_address));
	}
	else
	{
		globals->local_machine_valid = true;
		memcpy(globals->local_machine_address.bytes, machine_address, sizeof(s_machine_address));
		globals->local_machine_index = _first_machine;
		globals->machine_valid_mask |= (long)k_first_machine_flag;
		memcpy(globals->machine_addresses[_first_machine].bytes, machine_address, sizeof(s_machine_address));
	}

	// Free changed bindings before assigning them to another player.
	state.iterator.data = g_player_records;
	state.iterator.index = NONE;
	while ((state.player = (s_player_datum *)data_iterator_next_inlined(&state.iterator)) != 0)
	{
		long index = (short)state.iterator.datum_index;
		if (state.player->user_index != NONE && (state.player->user_index != user_by_player[index] ||
			state.player->controller_index != controller_by_player[index]))
		{
			player_set_local_user(state.iterator.datum_index, NONE);
			player_update_controller_binding(state.iterator.datum_index, NONE);
			state.player->machine_user_index = NONE;
			state.player->machine_controller_index = NONE;
		}
	}

	// Publish the new bindings to the players and signed-in controller slots.
	state.iterator.data = g_player_records;
	state.iterator.index = NONE;
	s_player_datum *player;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&state.iterator)) != 0)
	{
		long index = (short)state.iterator.datum_index;
		if (user_by_player[index] == NONE)
			continue;
		memcpy(player->machine_address.bytes, machine_address, sizeof(s_machine_address));
		// This reads the pointer again for each assigned user, although globals already holds it,
		// to match the original's code. The binding calls below can run between the reads.
		player->machine_index = (short)((s_players_globals *)g_local_player_assignments)->local_machine_index;
		if (player->user_index == NONE)
		{
			short user = (short)user_by_player[index];
			player->machine_user_index = user;
			player->machine_controller_index = controller_by_player[index];
			player_set_local_user(state.iterator.datum_index, user);
			player_update_controller_binding(state.iterator.datum_index, player->machine_controller_index);
		}
		// The cast follows the slot lookup to match the original's address calculation.
		if (TEST_FIELD_BIT(g_player_slots[player->controller_index].signed_in))
			((s_player_slot_view *)&g_player_slots[player->controller_index])->session_user_index = player->user_index;
	}
}

// Reapplies each player's stored configuration after the teams in play change.
// A change of team can kill the player's unit.
// @retail 0x1523c0
void players_reapply_configurations()
{
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	// The pool iterator returns the bytes of each player record.
	byte *player;
	while ((player = data_iterator_next_inlined(&iterator)) != NULL)
	{
		s_player_settings_block configuration;
		memcpy(&configuration, &((s_player_datum *)player)->submitted_settings, sizeof(configuration));
		player_set_configuration(iterator.datum_index, &configuration);
	}
}

// Creates the first weapon matching the saved first-barrel or melee damage type
// and returns its index. Restores charge and first-magazine rounds, if any.
// Returns NONE for an empty slot (kind zero) or failure. Only failure sets failed.
// @retail 0x152a50
long weapon_create_from_loadout(s_saved_weapon_state const *state, long owner_index, bool *failed)
{
	// Taking the addresses keeps the original compiler's stack arguments.
	long const *owner_reference = &owner_index;
	bool *const *failed_reference = &failed;
	long weapon_index = NONE;
	if (state->weapon_kind != k_empty_weapon_kind)
	{
		// The save stores a damage type, so more than one tag can match.
		s_tag_iterator iterator;
		iterator.next_index = 0;
		iterator.group_tag = _tag_code_weapon;
		long weapon_tag_index;
		while ((weapon_tag_index = cache_list_find_next(&iterator)) != NONE)
		{
			s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[weapon_tag_index & k_tag_index_mask].bytes;
			if (definition->barrel_count > 0)
			{
				s_weapon_barrel_definition *barrel = definition->barrels;
				long projectile_index = barrel->projectile_definition_index;
				if (projectile_index != NONE)
				{
					if (state->weapon_kind == (short)((s_projectile_definition *)
						g_tag_instances[projectile_index & k_tag_index_mask].bytes)->damage_reporting_type)
						break;
				}
				else if (barrel->area_damage_index != NONE && state->weapon_kind == (short)barrel->damage_reporting_type)
					break;
			}
			if (state->weapon_kind == (short)definition->melee.damage_reporting_type)
				break;
		}

		// Restore ammunition and charge after the weapon has its default inventory.
		if (weapon_tag_index != NONE)
		{
			byte creation[sizeof(s_object_placement_data)];
			object_placement_set_defaults(creation, weapon_tag_index, *owner_reference, NULL);
			weapon_index = object_new_from_placement(creation);
			if (weapon_index != NONE)
			{
				s_weapon_firing_view *weapon =
					(s_weapon_firing_view *)interaction_object_get(g_object_headers, weapon_index);
				s_weapon_definition *definition =
					(s_weapon_definition *)g_tag_instances[weapon->definition_index & k_tag_index_mask].bytes;
				if (definition->magazine_count > 0)
				{
					weapon->magazines[0].rounds_loaded = state->rounds_loaded;
					weapon->magazines[0].rounds_unloaded = state->rounds_unloaded;
				}
				weapon->battery_used_fraction = 1.0f - (real)state->charge_percent * k_percent_to_charge;
			}
			else
				**failed_reference = true;
		}
		else if (state->weapon_kind != k_empty_weapon_kind)
			**failed_reference = true;
	}
	return weapon_index;
}

// Chooses the facing of a walking player's body and measures the movement input along that facing.
// forward is the aim. movement holds the input along the level part of the aim (i) and to its left (j).
// The body faces forward, backward or sideways relative to travel, depending on the aim. At rest it
// faces the level part of the aim, or keeps its current facing if that part is too short to normalize.
// new_forward receives this facing. new_movement receives the same travel along the new facing (i) and
// to its left (j), limited to length one. A player who is not walking keeps the aim and the input.
// The k of new_movement is always zero.
// @retail 0x150400
void player_align_facing_to_movement(long player_index, vector3f const *forward, vector3f const *movement,
	vector3f *new_forward, vector3f *new_movement)
{
	// Taking the parameter addresses preserves the stack slots to match the original's code.
	vector3f const *const *forward_reference = &forward;
	vector3f *const *new_forward_reference = &new_forward;
	vector3f *const *new_movement_reference = &new_movement;
	s_player_datum *player = interaction_player_get(player_index);
	vector3f facing = *(*forward_reference);
	point2f xy = movement->xy;
	if (player_is_walking(player_index))
	{
		s_object_common_datum *unit = interaction_object_get(g_object_headers, player->unit_index);
		s_horizontal_axes axes;
		vector3f_get_level_forward_and_left(*forward_reference, &unit->forward, &axes);
		vector3f const *axis_forward = &axes.forward;
		vector3f const *axis_left = &axes.left;
		real move_i = movement->i;
		vector3f world;
		world.i = axis_forward->i * move_i;
		world.j = axis_forward->j * move_i;
		world.k = axis_forward->k * move_i;
		real move_j = movement->j;
		world.i += axis_left->i * move_j;
		world.j += axis_left->j * move_j;
		world.k += axis_left->k * move_j;
		unit_snap_facing_to_axis(&world, *forward_reference, &unit->forward, false, &facing, NULL);
		vector3f_get_level_forward_and_left(&facing, &unit->forward, &axes);
		xy.x = axes.forward.j * world.j + axes.forward.k * world.k + axes.forward.i * world.i;
		xy.y = axes.left.k * world.k + axes.left.j * world.j + axes.left.i * world.i;
		real square = xy.y * xy.y + xy.x * xy.x;
		if (square > 1.0f)
		{
			unrounded_real inverse = 1.0f / (unrounded_real)sqrt(square);
			xy.x *= inverse;
			xy.y *= inverse;
		}
	}
	**new_forward_reference = facing;
	(*new_movement_reference)->j = xy.y;
	(*new_movement_reference)->i = xy.x;
	(*new_movement_reference)->k = 0.0f;
}

// Replaces the unit's weapons and grenades with a saved loadout and returns true if every specified weapon
// arrives. An invalid loadout returns false without changing the unit. A weapon failure returns false but
// leaves successful transfers in place until the spawn code replaces the partial loadout with the
// scenario's starting profile, if available.
// @retail 0x152bf0
bool unit_apply_loadout(s_player_loadout const *loadout, long unit_index)
{
	bool result = false;
	if (loadout->valid)
	{
		s_unit_record *unit = (s_unit_record *)interaction_object_get(g_object_headers, unit_index);
		unit_strip_weapons(unit_index);
		long primary, offhand, spare;
		bool success;
		{
			bool failed = false;
			primary = weapon_create_from_loadout(&loadout->weapons[_loadout_primary], unit_index, &failed);
			offhand = weapon_create_from_loadout(&loadout->weapons[_loadout_offhand], unit_index, &failed);
			spare = weapon_create_from_loadout(&loadout->weapons[_loadout_spare], unit_index, &failed);
			success = !failed;
		}
		for (long i = 0; i < k_unit_grenade_type_count; ++i)
		{
			/* The extra write matches the original's code. */
			((byte *)unit->grenade_counts)[i] = 0;
			((byte *)unit->grenade_counts)[i] = loadout->grenades[i];
		}
		// Fill the main inventory before trying to equip the second hand.
		if (primary != NONE && !unit_give_weapon(unit_index, primary, _give_weapon_best_immediate))
		{
			object_request_deletion(primary);
			success = false;
		}
		if (spare != NONE && !unit_give_weapon(unit_index, spare, _give_weapon_best_immediate))
		{
			object_request_deletion(spare);
			success = false;
		}
		if (offhand != NONE && !unit_give_weapon(unit_index, offhand, _give_weapon_offhand_immediate))
		{
			object_request_deletion(offhand);
			return false;
		}
		result = success;
	}
	return result;
}

// Turns the player's action into unit controls. Player-controlled riders aim relative
// to the parent's up axis except in third-person seats. Walking can turn facing independently of aim.
// @retail 0x1505f0
void player_apply_unit_controls(long player_index, long unit_index, s_player_action const *input)
{
	s_player_datum *player = interaction_player_get(player_index);

	// The unit index is read twice to match the original's code.
	long controlled_unit_index = player->unit_index;
	long player_unit_index = player->unit_index;

	unrounded_real cos_pitch = (unrounded_real)cos(input->facing_pitch);
	vector3f facing;
	facing.i = (real)(cos(input->facing_yaw) * cos_pitch);
	facing.j = (real)(sin(input->facing_yaw) * cos_pitch);
	facing.k = (real)sin(input->facing_pitch);
	if (player_unit_index != NONE)
		unit_seat_transform_look_vector(controlled_unit_index, &facing);

	// The cast reads throttle_i and throttle_j as a vector. Only these two horizontal components enter the projection.
	vector3f desired_heading, projected_movement;
	player_align_facing_to_movement(player_index, &facing, (vector3f const *)&input->throttle_i, &desired_heading,
		&projected_movement);

	s_unit_control_input control;
	unit_control_state_set_defaults(&control);
	control.buttons = input->buttons;
	control.target_direction = facing;
	control.head_direction = facing;
	control.desired_heading = desired_heading;
	control.throttle = projected_movement;

	// The control record carries the bits of each pressure in a long.
	*(real *)&control.main_fire_pull = input->main_weapon_pressure;
	*(real *)&control.offhand_fire_pull = input->offhand_weapon_pressure;
	control.weapons = input->desired_weapons;
	control.grenade_index = input->next_grenade_index;
	control.magnification_step = input->desired_zoom_level;
	control.stance_name = _animation_mode_default;
	control.aiming_mode = _unit_aim_default;

	// The action keeps its aim target in the layout of s_unit_aim_target.
	memcpy(&control.aim_target, &input->target_object_index, sizeof(control.aim_target));

	dword *flags = &((s_unit_record *)interaction_object_get(g_object_headers, unit_index))->state_flags;
	if (input->shows_on_motion_sensor)
		*flags |= (long)k_unit_shows_on_motion_sensor;
	else
		*flags &= ~(long)k_unit_shows_on_motion_sensor;
	unit_apply_control_state(unit_index, &control);
}

// Finds the best nearby object to use, take, enter or flip and a separate enemy in melee reach.
// The reference in s_player_action_target holds an s_target_candidate, followed by the melee target index.
// Both indices are NONE if the player has no unit or the unit is attached to another object.
// @retail 0x151110
void __stdcall player_find_interaction_target(long player_index, void *output)
{
	s_player_datum *player = interaction_player_get(player_index);
	/* Both clears match the original's code. */
	memset(output, 0, sizeof(s_player_action_target));
	memset(output, 0, sizeof(s_target_candidate));
	((s_player_action_target *)output)->reference.index = NONE;
	((s_player_action_target *)output)->melee_target_index = NONE;
	long unit_index = player->unit_index;
	if (unit_index == NONE)
		return;
	s_object_common_datum *unit = interaction_object_get(g_object_headers, unit_index);
	if (unit->parent_index != NONE)
		return;

	// Search past arm's reach to include vehicles and melee targets.
	struct s_region
	{
		real radius;
		point3f *center;
	} region;
	region.radius = unit->bounds_radius + k_interaction_extra_reach;
	region.center = &unit->bounds_center;
	long objects[k_interaction_object_limit];
	long count = objects_search_by_radius(k_object_search_all_partitions, k_object_interaction_mask, &unit->location,
		region.center, region.radius + k_interaction_search_margin, objects, k_interaction_object_limit);
	for (long i = 0; i < count; ++i)
	{
		long object_index = objects[i];
		s_object_common_datum *object = interaction_object_get(g_object_headers, object_index);
		long object_kind = object->signed_object_type;
		dword type_mask = 1 << object_kind;
		if (type_mask & k_interaction_skip_mask)
			continue;

		// Weapons, machines and controls must overlap the smaller interaction sphere.
		if (type_mask & k_interaction_check_distance_mask)
		{
			real reach = object->bounds_radius + region.radius;
			real x = object->bounds_center.x - region.center->x;
			real y = object->bounds_center.y - region.center->y;
			real z = object->bounds_center.z - region.center->z;
			real distance_squared = x * x;
			distance_squared += z * z;
			distance_squared += y * y;
			if (!(distance_squared <= reach * reach))
				continue;
		}
		s_target_candidate *best = (s_target_candidate *)output;
		switch (object_kind)
		{
		case _object_kind_weapon:
			player_interaction_consider_weapon(object_index, player_index, best);
			break;
		case _object_kind_control:
			player_interaction_consider_control(object_index, player_index, best);
			break;
		case _object_kind_vehicle:
			player_interaction_consider_vehicle(object_index, player_index, best);
			break;
		case _object_kind_biped:
			player_interaction_consider_biped(object_index, player_index, best);
			break;
		default:
			{
				// Equipment, scenery, machines, light fixtures and crates offer nothing themselves.
				// Add the objects attached to them to this walk, up to k_interaction_object_limit in all.
				long child_index = object->first_child_index;
				while (child_index != NONE && (unsigned long)count < k_interaction_object_limit)
				{
					objects[count++] = child_index;
					child_index = interaction_object_get(g_object_headers, child_index)->next_sibling_index;
				}
			}
			break;
		}
	}
}

// Tries to take ammunition, then a grenade, power-up or weapon from the touched item.
// Distributed clients request only weapon pickups and leave the rest to the host.
// @retail 0x150e30
void __stdcall player_touch_item(long player_index, long object_index)
{
	s_record_pool *objects = g_object_headers;
	s_player_datum *player = interaction_player_get(player_index);
	if (player->unit_index == NONE)
		return;
	s_unit_record *unit = (s_unit_record *)interaction_object_get(objects, player->unit_index);
	s_object_common_datum *object = interaction_object_get(objects, object_index);

	// An item on a crate or machine is still available. Ignore one the unit just dropped.
	// All items share the weapon's field for the unit that dropped them.
	bool on_crate_or_machine = false;
	if (object->parent_index != NONE)
	{
		long parent_type = ((s_object_header_datum *)g_object_headers->data)[object->parent_index & k_object_pool_index_mask].type;
		on_crate_or_machine = parent_type == _object_kind_crate || parent_type == _object_kind_machine;
	}
	if (object->parent_index != NONE && !on_crate_or_machine)
		return;
	if (((s_weapon_firing_view *)object)->ignore_object_index == player->unit_index)
		return;
	vector3f delta;
	vector3d_from_points3d(&unit->bounds_center, &object->bounds_center, &delta);
	real radius = unit->bounds_radius + k_item_touch_distance;
	if (!(delta.j * delta.j + delta.i * delta.i + delta.k * delta.k < radius * radius))
		return;

	// Try to refill the current weapon first, then wrap around the inventory.
	long weapon_index = NONE;
	short rounds_taken;
	short slot_offset = 0;
	do
	{
		long first_slot = unit->weapon_slots[_unit_hand_primary];
		first_slot = first_slot < 0 ? 0 : first_slot;
		long slot = (first_slot + slot_offset) % (long)k_unit_weapon_slot_count;
		weapon_index = unit->weapon_object_indices[slot];
		if (weapon_index != NONE && weapon_take_ammunition_from_object(weapon_index, object_index,
			player->unit_index, player->user_index, &rounds_taken))
		{
			if (rounds_taken > 0)
				hud_message_item_announce_quantity(player->user_index, interaction_object_get(g_object_headers,
					weapon_index)->definition_index, rounds_taken);
			break;
		}
		++slot_offset;
	} while (slot_offset < k_unit_weapon_slot_count);

	// Grenades have their own inventory. Distributed clients leave power-ups to the host.
	s_object_common_datum *pickup = (s_object_common_datum *)object_try_get(object_index, k_object_equipment_flag);
	if (pickup)
	{
		s_pickup_equipment_tag *definition =
			(s_pickup_equipment_tag *)g_tag_instances[pickup->definition_index & k_tag_index_mask].bytes;
		if (definition->kind == _equipment_grenade)
		{
			if (unit_pick_up_grenade(player->unit_index, object_index))
				hud_message_item_announce_single(pickup->definition_index, player->user_index);
		}
		else if (definition->kind != _equipment_none && unit_carried_item_index(player->unit_index) == NONE &&
			!game_is_distributed_client())
			player_activate_powerup(player_index, object_index);
	}

	// Automatic pickup can add but never swap a primary weapon. It can request a drop of the offhand weapon.
	byte type = ((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].type;
	if ((1 << type) & k_object_weapon_flag)
	{
		bool options[k_weapon_pickup_option_count];
		if (unit_get_weapon_pickup_options(player->unit_index, object_index, options) &&
			options[_pickup_add_primary] && player_can_auto_pick_up_weapon(player_index))
		{
			if (game_is_distributed_client())
				simulation_event_request_weapon_pickup(player->unit_index, object_index, _give_weapon_primary);
			else
				unit_pickup_request(player->unit_index, object_index, _give_weapon_primary);
		}
	}

	// Even without a pickup, an active multiplayer engine reports contact with an objective weapon or restarts
	// an ordinary weapon's cleanup timer.
	game_engine_on_player_at_weapon(object_index, player_index);
}

// Tries to collect weapons, ammunition and equipment by touch while the player's unit has no parent.
// The search includes objects without collision. Children of crates and machines share the 16-object limit.
// @retail 0x1508e0
void __stdcall player_touch_nearby_items(long player_index)
{
	s_player_datum *player = interaction_player_get(player_index);
	long objects[k_touch_object_limit];
	if (player->unit_index != NONE)
	{
		s_object_common_datum *unit = interaction_object_get(g_object_headers, player->unit_index);
		if (unit->parent_index == NONE)
		{
			long count = objects_search_by_radius(k_object_search_all_partitions, k_object_items_machines_crates_mask,
				&unit->location, &unit->bounds_center,
				unit->bounds_radius + k_item_touch_distance, objects, k_touch_object_limit);
			for (long i = 0; i < count; ++i)
			{
				long index = objects[i];
				s_object_common_datum *object = interaction_object_get(g_object_headers, index);
				long type = object->signed_object_type;
				if (type >= _object_kind_weapon && type <= _object_kind_equipment)
					player_touch_item(player_index, index);
				if (object->object_type == _object_kind_crate || object->object_type == _object_kind_machine)
				{
					long child = object->first_child_index;
					while (child != NONE && (unsigned long)count < k_touch_object_limit)
					{
						objects[count++] = child;
						child = interaction_object_get(g_object_headers, child)->next_sibling_index;
					}
				}
			}
		}
	}
}

#define k_weapon_trade_distance 1.0f
#define k_weapon_trade_aim_cosine 0.8f

#define OBJECT_HEADER_GET(index) (&((s_object_header_datum *)g_object_headers->data)[(index) & k_object_pool_index_mask])
#define UNIT_RECORD_FROM_HEADER(index) ((s_unit_record *)OBJECT_HEADER_GET(index)->object)

/* Returns the unit record for a weapon trade check.
   The unused local_header matches the original's code. */
PRIVATE inline s_unit_record *trading_unit_get(long object_index)
{
	s_unit_record *object = UNIT_RECORD_FROM_HEADER(object_index);
	s_object_header_datum *local_header = OBJECT_HEADER_GET(object_index);

	return object;
}

// Read the primary hand's weapon as unit_get_current_weapon does.
// unit_weapon_in_slot takes a view of the same hand slots and weapon indices as s_unit_record.
// The repeated evaluation of the unit index and unused local_header match the original's code.
#define TRADING_UNIT_WEAPON(unit_index_expr, out_weapon) \
	do \
	{ \
		s_unit_weapon_view *local_unit = (s_unit_weapon_view *)UNIT_RECORD_FROM_HEADER(unit_index_expr); \
		s_object_header_datum *local_header = OBJECT_HEADER_GET(unit_index_expr); \
		(out_weapon) = unit_weapon_in_slot(local_unit, local_unit->primary_weapon_slot); \
	} while (0)

// Returns true if the player and an AI unit qualify for a primary weapon trade offer. The caller rules out enemies.
// Both must be able to take the other's weapon. Even a failed check can request weapon animations.
// The trade itself can still fail or transfer only one weapon.
// @retail 0xe5470
bool __stdcall player_can_trade_weapons(long player_index, long unit_index)
{
	bool result = false;

	if (trading_unit_get(unit_index)->actor_index != NONE)
	{
		s_player_datum *player = (s_player_datum *)g_player_records->data + (player_index & k_player_slot_mask);
		long unit_weapon_index;
		long player_weapon_index;

		TRADING_UNIT_WEAPON(unit_index, unit_weapon_index);
		TRADING_UNIT_WEAPON(player->unit_index, player_weapon_index);

		if (unit_weapon_index != NONE && player_weapon_index != NONE)
		{
			point3f player_position;
			point3f unit_position;
			vector3f direction;
			real distance;

			// The heads must be less than one world unit apart. A missing head marker uses the first model node.
			unit_locate_head(player->unit_index, &player_position);
			unit_locate_head(unit_index, &unit_position);
			vector3d_from_points3d(&player_position, &unit_position, &direction);
			distance = vector3f_normalize_get_length(&direction);
			if (distance > 0.0f && distance < k_weapon_trade_distance)
			{
				vector3f aim;

				// Aim within about 37 degrees of the actor's head.
				unit_get_aim_direction(player->unit_index, &aim);
				if (dot3f(&direction, &aim) > k_weapon_trade_aim_cosine)
				{
					vector3f forward;

					// The player must stand in front of the actor.
					object_get_facing_vector(unit_index, &forward);
					if (dot3f(&forward, &direction) < 0.0f)
					{
						bool pickup_options[k_weapon_pickup_option_count];

						// Each must accept the other's weapon in the primary hand.
						if (unit_get_weapon_pickup_options(unit_index, player_weapon_index, pickup_options) &&
							pickup_options[_pickup_replace_primary] &&
							unit_get_weapon_pickup_options(player->unit_index, unit_weapon_index, pickup_options) &&
							pickup_options[_pickup_replace_primary])
						{
							result = true;
						}
					}
				}
			}
		}
	}
	return result;
}
