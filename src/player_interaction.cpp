// @flags /O2 /arch:SSE /Gr
/* What players do with the things around them: the choice of the object to use, take, enter or turn over,
   picking up weapons, ammunition and power-ups, and the loadout carried from one level to the next. Also
   hands a player's action to its unit and takes players out of the game. */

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

#include "object_queries.h"
#include "simulation_entity_create.h"
#include "player_lifecycle.h"
#include "player_datum.h"
#if GAME_BUILD
#include "player_relocation.h"
#if GAME_BUILD
#include "campaign_players.h"
#endif
#endif
#include "player_control_view.h"
#include "player_interaction.h"
#include "biped_interactions.h"
#include "bipeds.h"
#include "game_allegiances.h"
#include "damage.h"
#include "player_powerup_time.h"
#include "hud_prompts_and_item_messages.h"
#include "simulation_event_senders.h"
#include "equipment.h"
#include "object_deletion.h"
#include "render_light_setup.h"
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
#include "player_hints.h"
#include "map_tags_and_load_progress.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "player_on_foot.h"
#include "unit_facing_axes.h"

// The HUD uses the same priorities to choose a prompt. Higher priorities win.
enum e_interaction_kind
{
	_interaction_none = 0,
	_interaction_weapon,
	_interaction_trade_weapons,
	_interaction_control,
	_interaction_first_seat_kind,
	_interaction_second_seat_kind,
	_interaction_third_seat_kind,
	_interaction_objective_weapon,
	_interaction_flip_vehicle
};

/* For a weapon, the flags tell which hand can take it or swap for it. */
enum e_interaction_weapon_flags
{
	k_interaction_pickup_flag = 1 << 0,
	k_interaction_swap_flag = 1 << 1,
	k_interaction_second_hand_pickup_flag = 1 << 2,
	k_interaction_second_hand_swap_flag = 1 << 3
};

enum
{
	_seat_rank_friendly_occupant = 1,
	_seat_rank_available = 2,
	_seat_rank_boarding = 3,
	k_item_carried_flag = 1,
	k_no_weapon_objective = 0,
	k_player_aiming_mode = 0,
	_first_machine = 0,
	k_first_machine_flag = 1 << _first_machine,
	k_local_user_count = sizeof(g_local_player_assignments->entries) / sizeof(long),
	_weapon_cannot_be_stowed_bit = 3,
	_weapon_exempt_from_limit_bit = 4,
	k_player_weapon_limit = 2,
	k_player_vehicle_ban_flag = 0x800,
	k_vitality_player_left_flag = 0x400,
	k_unit_motion_sensor_active = 0x40000000,
	_select_most_recent_weapon = 0,
	k_interaction_object_limit = 64,
	k_touch_object_limit = 16,
	k_interaction_skip_mask = k_object_garbage_flag | k_object_projectile_flag |
		k_object_sound_scenery_flag | k_object_creature_flag,
	k_interaction_check_distance_mask = k_object_weapon_flag | k_object_machine_flag | k_object_control_flag
};

#define k_object_iterator_signature 0x86868686
#define k_item_touch_distance 0.3f
#define k_objective_extra_reach 0.1f
#define k_flip_extra_reach 0.2f
#define k_interaction_extra_reach 0.4f
#define k_interaction_search_margin 3.0f
#define k_charge_to_percent 100.0f
#define k_percent_to_charge 0.01f

// The first part of s_player_action_target holds either weapon flags or a seat index.
struct s_target_candidate
{
	short priority;
	union
	{
		byte flags;
		short seat_index;
	};
	long object_index;
};
CHECK_SIZE(s_target_candidate, sizeof(s_player_action_target_reference));
CHECK_OFFSET(s_target_candidate, seat_index, 2);
CHECK_OFFSET(s_target_candidate, object_index, 4);

enum
{
	_equipment_none = 0,
	_equipment_no_effect = 1,
	_equipment_shield_overcharge = 2,
	_equipment_camouflage = 3,
	_equipment_second_timed_effect = 4,
	_equipment_healing = 5,
	_equipment_grenade = 6
};

struct s_pickup_equipment_tag
{
	byte unknown00[0x12c];
	short kind;
	short grenade_type;
	real duration_seconds;
};
CHECK_OFFSET(s_pickup_equipment_tag, kind, 0x12c);
CHECK_OFFSET(s_pickup_equipment_tag, grenade_type, 0x12e);
CHECK_OFFSET(s_pickup_equipment_tag, duration_seconds, 0x130);

struct s_player_census
{
	byte unknown00[4];
	bool all_without_units;
	bool any_player_dead;
};
CHECK_OFFSET(s_player_census, all_without_units, 4);
CHECK_OFFSET(s_player_census, any_player_dead, 5);

// Changing the selection while the switch button is down consumes that press.
struct s_weapon_selection_view
{
	byte unknown00[0x28];
	short weapon_set_identifier;
	byte unknown2a[0x8e - 0x2a];
	bool is_switch_held;
	bool is_switch_blocked;
	byte unknown90[0x94 - 0x90];

	__forceinline void clear_flags()
	{
		if (is_switch_held)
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

// Keep the typed player stride and the caller's choice of object pool in these lookups.
static inline s_player_datum *interaction_player_get(long player_index)
{
	return (s_player_datum *)g_player_records->data + (player_index & 0xffff);
}

static inline s_object_common_datum *interaction_object_get(s_record_pool *pool, long object_index)
{
	return ((s_object_header_datum *)pool->data)[object_index & 0xffff].object;
}

bool player_interaction_keep_better_target(long player_index, s_target_candidate *candidate, s_target_candidate *best);

// Compares an enemy with the current melee target, whose index follows the candidate pointed to by best.
// An ally who can trade weapons competes for the interaction instead. The pointers to parameters here
// and below are written this way to match the original's code.
// @retail 0x1515e0
void player_interaction_consider_biped(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_player_datum *player = interaction_player_get(*player_reference);
	s_unit_record *object = (s_unit_record *)interaction_object_get(g_object_headers, object_index);
	byte type = ((s_object_header_datum *)g_object_headers->data)[player->unit_index & 0xffff].type;
	if (((1 << type) & k_object_biped_flag) && !TEST_FIELD_BIT(object->body_depleted))
	{
		if (game_is_team_hostile((short)player->team, object->team))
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

static inline long game_seconds_to_ticks_round(real seconds)
{
	return real_to_long(g_game_time_globals->ticks_per_second * seconds);
}

// A failed effect leaves a loose power-up available. A carried item is removed by the caller.
// @retail 0x151ea0
void player_activate_powerup(long player_index, long object_index)
{
	s_player_datum *player = interaction_player_get(player_index);
	s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & 0xffff);
	s_object_common_datum *object = interaction_object_get(g_object_headers, object_index);
	s_pickup_equipment_tag *definition =
		(s_pickup_equipment_tag *)g_tag_instances[object->definition_index & 0xffff].bytes;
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

		// Only a successful pickup reaches the HUD and the other machines.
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

// Replaces the best target by the candidate if its priority is higher, or the same and it is nearer.
// @retail 0x151320
bool player_interaction_keep_better_target(long player_index, s_target_candidate *candidate, s_target_candidate *best)
{
	bool result = false;
	point3f player_position;
	point3f best_position;
	point3f candidate_position;
	vector3f to_candidate;
	vector3f to_best;
	real candidate_distance;
	real best_distance;

	if (candidate->priority > best->priority)
	{
		result = true;
	}
	else if (candidate->priority == best->priority)
	{
		object_get_world_position(interaction_player_get(player_index)->unit_index, &player_position);
		object_get_world_position(best->object_index, &best_position);
		object_get_world_position(candidate->object_index, &candidate_position);
		vector3d_from_points3d(&player_position, &candidate_position, &to_candidate);
		vector3d_from_points3d(&player_position, &best_position, &to_best);
		candidate_distance = to_candidate.j * to_candidate.j + to_candidate.i * to_candidate.i +
			to_candidate.k * to_candidate.k;
		best_distance = length_sq3f(&to_best);
		result = candidate_distance < best_distance;
	}
	if (result)
		*best = *candidate;
	return result;
}

static __forceinline bool player_candidate_has_type(s_target_candidate *candidate, dword type_mask)
{
	bool result = false;
	long object_index = candidate->object_index;

	if (object_try_get_bounded(object_index, NONE))
	{
		s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & 0xffff);

		result = (type_mask & (1 << header->type)) != 0;
	}
	return result;
}

__declspec(noinline) bool player_interaction_target_has_type(s_target_candidate *candidate, dword type_mask);

// Tells whether the object of a target still exists and is of one of the types in the mask.
// @retail 0x1518f0
bool player_interaction_target_has_type(s_target_candidate *candidate, dword type_mask)
{
	return player_candidate_has_type(candidate, type_mask);
}

PRIVATE __forceinline void local_player_view_clear(s_weapon_selection_globals *views, short index)
{
	views->entries[index].clear_flags();
}

// Makes the controls of a local player take their weapon choice from the unit again.
// @retail 0x1520f0
void player_reset_weapon_selection(long player_index)
{
	// Keep the original compiler's separate read of the local user index.
	s_player_datum const volatile *player = interaction_player_get(player_index);
	short local_index = player->user_index;

	if (local_index != NONE)
		local_player_view_clear((s_weapon_selection_globals *)g_player_control_globals, local_index);
}

// A player waiting for an initial spawn still counts as alive.
// @retail 0x152340
void players_update_dead_flags(void)
{
	s_player_census *census = (s_player_census *)g_local_player_assignments;
	s_record_pool_iterator iterator;
	s_player_datum *player;

	census->all_without_units = true;
	census->any_player_dead = false;
	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != 0)
	{
		if (player->unit_index != NONE)
		{
			census->all_without_units = false;
		}
		else if (player->flags_word & k_player_initial_spawn_flag)
		{
			census->all_without_units = false;
		}
#if GAME_BUILD
		else if (player->kept_unit_index != NONE)
		{
			// This player has not fallen, but only a living teammate can bring the player back.
		}
#endif
		else
		{
			census->any_player_dead = true;
		}
	}
}

enum
{
	_loadout_primary,
	_loadout_spare,
	_loadout_offhand,
	k_loadout_weapon_count,
	k_loadout_weapons_when_seated = 2,
	k_loadout_representation_count = 2,
	k_default_representation = 0,
	k_alternate_representation = 1,
	k_empty_weapon_kind = 0,
	k_maximum_weapon_age = 0x7fffffff,
	k_options_player_count = sizeof(g_current_game->players) / sizeof(s_game_options_player)
};

struct s_saved_weapon_state
{
	short weapon_kind;
	short rounds_unloaded;
	short rounds_loaded;
	short charge_percent;
};
CHECK_SIZE(s_saved_weapon_state, 8);

// Each player carries a separate loadout for each representation.
struct s_player_loadout
{
	byte valid;
	byte unknown01;
	s_saved_weapon_state weapons[k_loadout_weapon_count];
	byte grenades[k_unit_grenade_type_count];
};
CHECK_SIZE(s_player_loadout, 0x1c);
CHECK_OFFSET(s_player_loadout, weapons, 2);
CHECK_OFFSET(s_player_loadout, grenades, 0x1a);

struct s_player_loadout_options
{
	bool active;
	byte unknown01;
	short local_index;
	long controller_index;
	byte unknown08[sizeof(s_machine_address)];
	byte identifier[sizeof(((s_player_datum *)0)->key)];
	byte unknown1a[0xac - 0x1a];
	s_player_loadout loadouts[k_loadout_representation_count];
};
CHECK_OFFSET(s_player_loadout_options, identifier, 0xe);
CHECK_OFFSET(s_player_loadout_options, loadouts, 0xac);
CHECK_SIZE(s_player_loadout_options, sizeof(s_game_options_player));

struct s_game_loadout_options
{
	byte unknown00[0x2dc];
	s_player_loadout_options players[k_options_player_count];
};
CHECK_OFFSET(s_game_loadout_options, players, offsetof(s_current_game, players));

// Finds the loadout that the game options hold for a player by its identifier, or NULL.
// @retail 0x1529a0
s_player_loadout *player_get_saved_loadout(long player_index)
{
	s_player_datum *player = interaction_player_get(player_index);
	bool alternate = false;

	if (((s_scenario_starting_locations_view *)g_scenario)->starting_location_count > 0 &&
		((s_scenario_starting_locations_view *)g_scenario)->starting_locations[0].representation_index == k_alternate_representation)
		alternate = true;
	long i = 0;
	byte const *identifier = (byte const *)player->key;
	s_player_loadout_options *entry = ((s_game_loadout_options *)g_current_game)->players;
	s_player_loadout *result = 0;
	while (i < k_options_player_count)
	{
		long difference = memcmp(entry->identifier, identifier, sizeof(entry->identifier));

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

// A loadout checks the first barrel before falling back to the melee damage type.
struct s_loadout_barrel
{
	byte unknown00[0x88];
	byte damage_reporting_type;
	byte unknown89[0x90 - 0x89];
	long projectile_definition_index;
	byte unknown94[4];
	long area_damage_index;
};
CHECK_OFFSET(s_loadout_barrel, damage_reporting_type, 0x88);
CHECK_OFFSET(s_loadout_barrel, projectile_definition_index, 0x90);
CHECK_OFFSET(s_loadout_barrel, area_damage_index, 0x98);

// Save the first magazine and the remaining charge as a whole percentage.
// The first barrel's projectile supplies the damage kind, or the barrel does if it has only a damage
// effect. A missing or zero kind falls back to melee damage for weapon_create_from_loadout.
// @retail 0x152580
void weapon_save_loadout_state(long weapon_index, s_saved_weapon_state *state)
{
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)OBJECT_DATUM_AT(weapon_index);
	s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[weapon->definition_index & 0xffff].bytes;
	long weapon_kind = k_empty_weapon_kind;

	if (definition->barrel_count > 0)
	{
		s_loadout_barrel *barrel = (s_loadout_barrel *)definition->barrels;

		if (barrel->projectile_definition_index != NONE)
		{
			weapon_kind = ((s_projectile_definition *)
				g_tag_instances[barrel->projectile_definition_index & 0xffff].bytes)->damage_reporting_type;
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

static __forceinline void horizontal_left_set(real forward_i, real forward_j, vector3f *left)
{
	left->i = 0.0f - forward_j;
	left->j = forward_i;
	left->k = 0.0f;
}

// Flattens a direction to a level forward vector, or uses the fallback, and gives the left vector to it.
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

// For a deleted biped or vehicle, clears player references to it as a current unit, previous unit or
// last shot target. For any object, clears local aim at it. Listed in g_object_deletion_callback_table.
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
#if GAME_BUILD
			if (player->kept_unit_index == object_index)
				player->kept_unit_index = NONE;
#endif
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

// Allows automatic pickup if no weapon can be readied in the main hand. Outside multiplayer, it also
// allows pickup if the unit has no spare weapon and is not wielding two weapons.
// @retail 0x150dd0
bool player_can_auto_pick_up_weapon(long player_index)
{
	s_player_datum *player = interaction_player_get(player_index);
	long controlled_unit = player->unit_index;
	if ((short)unit_find_next_weapon_slot(controlled_unit, NONE, NONE, _select_most_recent_weapon) == NONE)
		return true;
	else
	{
		if (g_current_game->game_type != _game_state_multiplayer)
		{
			long unit_index = player->unit_index;
			if (unit_find_unused_weapon(unit_index) == NONE && !unit_is_dual_wielding(unit_index))
				return true;
		}
		return false;
	}
}

// Gives the unit neutral controls that keep its present directions, while player input is off.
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

// Offers a control if the player's gaze intersects it from a usable side and the device can be operated.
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

// The options are two pairs of answers in hand order, first for adding and then for replacing.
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
	s_weapon_firing_view *object = (s_weapon_firing_view *)interaction_object_get(g_object_headers, object_index);
	s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	bool objective = definition->objective_type != k_no_weapon_objective;
	real radius = unit->bounds_radius + (objective ? k_objective_extra_reach : 0.0f) + k_item_touch_distance;
	if (!(*(dword *)&object->item_flags & k_item_carried_flag) && object->ignore_object_index != player->unit_index)
	{
		vector3f delta;
		vector3d_from_points3d(&unit->bounds_center, &((s_object_common_datum *)object)->bounds_center, &delta);
		real distance = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
		s_pickup_hands hands[k_pickup_pair_count];
		if (distance < radius * radius && unit_get_weapon_pickup_options(player->unit_index, object_index,
			&hands[_pickup_add_pair].primary))
		{
			s_pickup_hands add = hands[_pickup_add_pair];
			s_pickup_hands replace = hands[_pickup_replace_pair];
			long flags = 0;
			if (add.primary)
				flags = k_interaction_pickup_flag;
			else if (replace.primary)
				flags = k_interaction_swap_flag;
			if (add.offhand)
				flags |= (long)k_interaction_second_hand_pickup_flag;
			else if (replace.offhand)
				flags |= (long)k_interaction_second_hand_swap_flag;
			s_target_candidate candidate;
			memset(&candidate, 0, sizeof(candidate));
			candidate.object_index = object_index;
			candidate.flags = (byte)flags;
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

	// Remove the player from the world before releasing the local controls.
#if GAME_BUILD
	campaign_release_kept_unit(*player_reference);
#endif
	player_set_unit(*player_reference, NONE);
	player->previous_unit_index = NONE;
	/* the flag is read through its address; written this way to match the original's code */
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
		s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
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

	// Keep the record and departure time after disconnecting the player.
	player->flags_word |= (long)k_player_has_left_flag;
	player->leave_time = g_game_time_globals->game_time;
	player->flags_word &= ~(long)k_player_connected_flag;
	((s_players_globals *)g_local_player_assignments)->player_count--;
	game_engine_on_player_left(*player_reference);
}

// Keep the flip test as a one-bit field for the original compiler.
struct s_interaction_vehicle : s_unit_record
{
	word : 6;
	word is_flipping : 1;
	word : 9;
};
CHECK_SIZE(s_interaction_vehicle, 0x34c);

// A charging weapon or a temporary entry ban rules out a seat. An overturned vehicle
// can still be flipped if it has no driver and a flip is not already in progress.
static __forceinline void player_evaluate_vehicle_interaction(long object_index, long player_index,
	s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_player_datum *player = interaction_player_get(*player_reference);
	s_interaction_vehicle *object = (s_interaction_vehicle *)interaction_object_get(g_object_headers, object_index);
	if (!TEST_FIELD_BIT(object->body_depleted))
	{
		if (!vehicle_is_overturned(object_index))
		{
			long unit_index = player->unit_index;
			if (!unit_is_charging_weapon(unit_index) && !(player->flags_word & k_player_vehicle_ban_flag))
			{
				long target_index = NONE;
				long seat_index = NONE;
				short rank = unit_get_enterable_seat(unit_index, object_index, &target_index, (short *)&seat_index);
				if (rank)
				{
					s_target_candidate candidate;
					memset(&candidate, 0, sizeof(candidate));
					switch (rank)
					{
					case _seat_rank_friendly_occupant:
						candidate.priority = _interaction_first_seat_kind;
						break;
					case _seat_rank_available:
						candidate.priority = _interaction_second_seat_kind;
						break;
					case _seat_rank_boarding:
						candidate.priority = _interaction_third_seat_kind;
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
			if (!TEST_FIELD_BIT(object->is_flipping) && object->driver_index == NONE)
			{
				vector3f delta;
				vector3d_from_points3d(&unit->bounds_center, &object->bounds_center, &delta);
				real radius = unit->bounds_radius + object->bounds_radius + k_flip_extra_reach;
				real distance = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				if (distance < radius * radius)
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

// Offers a vehicle as a target: to enter one of its seats, or to turn it over when it lies upside down.
// @retail 0x151430
void player_interaction_consider_vehicle(long object_index, long player_index, s_target_candidate *best)
{
	player_evaluate_vehicle_interaction(object_index, player_index, best);
}

struct s_tail_transfer_options
{
	byte unknown00[0x2d4];
	s_player_loadout_options players[k_options_player_count];
};
CHECK_OFFSET(s_tail_transfer_options, players, 0x2d4);

// The first starting location selects which loadout to update for the next level. Save the main, spare
// and off-hand weapons and grenades. Seated players keep only the two most recently readied weapons
// and their grenades. Clear the selected loadout for players without a unit.
// @retail 0x152660
void players_save_loadouts(s_tail_transfer_options *options)
{
	// Preserve both loadouts before replacing the one for this starting location.
	bool alternate = false;
	for (long i = 0; i < k_options_player_count; i++)
		memcpy(options->players[i].loadouts, ((s_game_loadout_options *)g_current_game)->players[i].loadouts,
			sizeof(options->players[i].loadouts));
	s_scenario_starting_locations_view *scenario = (s_scenario_starting_locations_view *)g_scenario;
	if (scenario->starting_location_count > 0 &&
		scenario->starting_locations[0].representation_index == k_alternate_representation)
		alternate = true;

	// Match by identity because the order of the player records may have changed.
	s_player_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	s_player_datum *player;
	while ((player = (s_player_datum *)data_iterator_next_inlined((s_record_pool_iterator *)&iterator.data)) != 0)
	{
		s_player_loadout *loadout = 0;
		for (long i = 0; i < k_options_player_count; i++)
		{
			long difference = memcmp(player->key, options->players[i].identifier, sizeof(player->key));
			if (difference == 0)
				loadout = &options->players[i].loadouts[alternate ? k_alternate_representation :
					k_default_representation];
		}
		if (loadout)
		{
			long unit_index = player->unit_index;
#if GAME_BUILD // a player kept back as the level ends takes along what the kept unit carries
			if (unit_index == NONE)
				unit_index = ((s_player_datum *)player)->kept_unit_index;
#endif
			if (unit_index != NONE)
			{
				s_unit_record *unit = (s_unit_record *)interaction_object_get(g_object_headers, unit_index);
				long primary = NONE;
				long offhand = NONE;
				long spare = NONE;
				if (unit->parent_seat_index != NONE)
				{
					// A rider can have both hands empty. Recover the last two distinct weapons.
					for (long selection = 0; selection < k_loadout_weapons_when_seated; selection++)
					{
						long now = g_game_time_globals->game_time;
						long chosen = NONE;
						long shortest = k_maximum_weapon_age;
						for (long slot = 0; slot < k_unit_weapon_slot_count; slot++)
						{
							long age = now - unit->last_weapon_ready_time[slot];
							long weapon = unit->weapon_object_indices[slot];
							if (weapon != NONE && (!selection || weapon != primary) && age < shortest)
							{
								shortest = age;
								chosen = weapon;
							}
						}
						if (!selection)
							primary = chosen;
						else
							spare = chosen;
					}
				}
				else
				{
					primary = unit_weapon_in_slot(unit_weapon_view_get(unit_index),
						unit_weapon_view_get(unit_index)->current_weapon_index);
					offhand = unit_weapon_in_slot(unit_weapon_view_get(unit_index),
						unit_weapon_view_get(unit_index)->secondary_weapon_index);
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
				loadout->grenades[0] = ((byte *)unit->grenade_counts)[0];
				loadout->grenades[1] = ((byte *)unit->grenade_counts)[1];
				loadout->valid = true;
			}
			else
				memset(loadout, 0, sizeof(*loadout));
		}
	}
}

static __forceinline dword player_weapon_flags(s_tag_instance *tags, long weapon_index)
{
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)interaction_object_get(g_object_headers, weapon_index);
	return ((s_weapon_definition *)tags[weapon->definition_index & 0xffff].bytes)->flags;
}

// Narrow the unit's choices to what the player can carry. A rider cannot take or swap a weapon.
// @retail 0x1509e0
void player_restrict_weapon_pickup_options(long player_index, long weapon_index, bool *options)
{
	s_player_datum *player = interaction_player_get(player_index);
	s_unit_record *unit = (s_unit_record *)interaction_object_get(g_object_headers, player->unit_index);
	long held[k_unit_hand_count];
	long pending[k_unit_hand_count];
	long count = 0;

	// A weapon that cannot be put away blocks both choices for its hand.
	for (long hand = 0; hand < k_unit_hand_count; hand++)
	{
		held[hand] = unit_weapon_in_slot(unit_weapon_view_get(player->unit_index),
			((s_unit_record *)interaction_object_get(g_object_headers, player->unit_index))->current_weapon_indices[hand]);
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
		long held_weapon = unit->weapon_object_indices[slot];
		if (held_weapon != NONE && !(bool)((player_weapon_flags(g_tag_instances,
			held_weapon) >> (long)_weapon_exempt_from_limit_bit) & 1))
		{
			if (!weapon_can_dual_wield(weapon_index) || held_weapon != held[_unit_hand_offhand] ||
				held_weapon != pending[_unit_hand_offhand])
				count++;
		}
	}

	// At the limit a swap may still free a slot.
	if (count >= k_player_weapon_limit)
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

static __forceinline bool unit_pickup_request(long unit_index, long weapon_index, short mode)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = _unit_request_pickup_weapon;
	request.weapon_pickup.weapon_index = weapon_index;
	request.weapon_pickup.mode = mode;
	return unit_request_dispatch(unit_index, &request);
}

// Makes the player turn over the target vehicle, or asks the host to; false if that is not the target.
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

// Makes the player's unit drop the weapon in one hand, or asks the host to; false if the hand is empty.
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
			((s_unit_record *)interaction_object_get(g_object_headers, player->unit_index))->current_weapon_indices[hand]) != NONE)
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

// Adds to the mask the clusters visible from where each player is, or from the local players only.
// @retail 0x150820
void players_add_visible_clusters(dword *bits, bool local_only)
{
	s_structure_bsp_tag *table = g_loaded_level_section;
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
			cluster_get_visible_clusters(cluster, (s_cluster_visibility_bits_view const *)table, cluster_bits);
			for (long word_index = ((table->list_count + 31) >> 5) - 1; word_index >= 0; --word_index)
				bits[word_index] |= cluster_bits[word_index];
		}
	}
}

// Makes the player's unit put away the weapon in one hand if it may, or asks the host to.
// @retail 0x151aa0
bool player_put_away_hand_weapon(long player_index, bool primary)
{
	s_player_datum *player = interaction_player_get(player_index);
	bool result = false;
	if (player->unit_index != NONE)
	{
		long hand = !primary;
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(player->unit_index),
			((s_unit_record *)interaction_object_get(g_object_headers, player->unit_index))->current_weapon_indices[hand]);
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

// Makes the player's unit take the target weapon with the given hand, or asks the host to.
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

// Requests control use, seat entry or a weapon trade. A blocked seat also returns true if a blocker
// is identified, even though the player does not enter. Distributed clients skip trades.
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
	case _interaction_first_seat_kind:
	case _interaction_second_seat_kind:
	case _interaction_third_seat_kind:
		if (player_interaction_target_has_type(candidate, k_object_unit_mask))
		{
			short seat = candidate->seat_index;
			if (seat >= 0)
			{
				long target = candidate->object_index;
				long definition = interaction_object_get(g_object_headers, target)->definition_index;
				s_unit_definition *tag = (s_unit_definition *)g_tag_instances[definition & 0xffff].bytes;
				if (seat < tag->unit.seats.count)
				{
					long blocker = NONE;
					bool grouped;
					if (vehicle_seat_can_take_unit(player->unit_index, target, seat, &blocker, &grouped))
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

// Matches loaded players to active options. Local players get first choice by identity, then by
// controller, then in any order. Any player can take a remaining option. Unmatched local players
// prefer their old user and controller slots, with connected controllers taking precedence.
// @retail 0x152f80
void __stdcall players_rebind_to_controllers(void *address, void *option_data)
{
	byte const *machine_address = (byte const *)address;
	s_player_loadout_options const *options = (s_player_loadout_options const *)option_data;
	long controllers[k_options_player_count];
	long users[k_options_player_count];
	long assigned[k_options_player_count];
	dword options_used = 0;
	dword users_used = 0;
	dword controllers_used = 0;
	for (long i = 0; i < k_options_player_count; i++)
		controllers[i] = NONE;
	for (long i = 0; i < k_options_player_count; i++)
	{
		assigned[i] = NONE;
		users[i] = NONE;
	}
	struct
	{
		s_player_datum *player;
		s_record_pool_iterator iterator;
	} state;
	state.iterator.data = g_player_records;

	// Reserve the closest matches first. Each option can be claimed once.
	for (long pass = 0; pass < k_match_pass_count; pass++)
	{
		state.iterator.index = NONE;
		while ((state.player = (s_player_datum *)data_iterator_next_inlined(&state.iterator)) != 0)
		{
			long index = (short)state.iterator.datum_index;
			if (assigned[index] != NONE)
				continue;
			for (long option = 0; option < k_options_player_count; option++)
			{
				s_player_loadout_options const *entry = &options[option];
				if (!entry->active || (options_used & (1 << option)))
					continue;
				bool match;
				switch (pass)
				{
				case _match_local_identity:
					match = state.player->user_index != NONE && !memcmp(entry->identifier, state.player->key,
						sizeof(state.player->key));
					break;
				case _match_local_controller:
					match = state.player->user_index != NONE &&
						entry->controller_index == state.player->controller_index;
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
				users[index] = entry->local_index;
				assigned[index] = option;
				controllers[index] = entry->controller_index;
				options_used |= 1 << option;
				users_used |= 1 << entry->local_index;
				controllers_used |= 1 << entry->controller_index;
				break;
			}
		}
	}

	// Find free controllers and local user slots for the remaining local players.
	state.iterator.index = NONE;
	while ((state.player = (s_player_datum *)data_iterator_next_inlined(&state.iterator)) != 0)
	{
		long index = (short)state.iterator.datum_index;
		if (assigned[index] != NONE || state.player->user_index == NONE)
			continue;
		long controller = NONE;
		long user = NONE;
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
		controllers[index] = controller;
		users[index] = user;
		users_used |= 1 << user;
		controllers_used |= 1 << controller;
	}

	// Update the address under the old machine index, or create the first machine.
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
		if (state.player->user_index != NONE && (state.player->user_index != users[index] ||
			state.player->controller_index != controllers[index]))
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
		if (users[index] == NONE)
			continue;
		memcpy(player->machine_address.bytes, machine_address, sizeof(s_machine_address));
		player->machine_index = (short)((s_players_globals *)g_local_player_assignments)->local_machine_index;
		if (player->user_index == NONE)
		{
			short user = (short)users[index];
			player->machine_user_index = user;
			player->machine_controller_index = controllers[index];
			player_set_local_user(state.iterator.datum_index, user);
			player_update_controller_binding(state.iterator.datum_index, player->machine_controller_index);
		}
		if (TEST_FIELD_BIT(g_player_slots[player->controller_index].signed_in))
			*(long *)g_player_slots[player->controller_index].session_user_index = player->user_index;
	}
}

struct s_player_configuration_copy
{
	dword words[sizeof(s_player_settings_block) / sizeof(dword)];
};

// Applies to every player its own stored configuration once more; called after the teams in play change.
// @retail 0x1523c0
void players_reapply_configurations()
{
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	byte *player;
	while ((player = data_iterator_next_inlined(&iterator)) != NULL)
	{
		s_player_configuration_copy configuration;
		memcpy(&configuration, &((s_player_datum *)player)->submitted_settings, sizeof(configuration));
		player_set_configuration(iterator.datum_index, configuration.words);
	}
}

struct s_tag_iterator
{
	long unknown00;
	long unknown04;
	long datum_index;
	long next_index;
	long group_tag;
};

// Uses the first weapon tag whose first barrel or melee damage matches the saved kind, then restores
// rounds and charge. An empty slot (kind zero) returns NONE without setting failed. A missing tag or
// failed creation sets failed and returns NONE.
// @retail 0x152a50
long weapon_create_from_loadout(s_saved_weapon_state const *state, long owner_index, bool *failed)
{
	// Taking the addresses keeps the original compiler's stack arguments.
	long const *owner_reference = &owner_index;
	bool *const *failed_reference = &failed;
	long result = NONE;
	if (state->weapon_kind != k_empty_weapon_kind)
	{
		// The save stores a damage type, so more than one tag can match.
		s_tag_iterator iterator;
		iterator.next_index = 0;
		iterator.group_tag = _tag_code_weapon;
		long tag;
		while ((tag = cache_list_find_next(&iterator)) != NONE)
		{
			s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[tag & 0xffff].bytes;
			if (definition->barrel_count > 0)
			{
				s_loadout_barrel *barrel = (s_loadout_barrel *)definition->barrels;
				long projectile_index = barrel->projectile_definition_index;
				if (projectile_index != NONE)
				{
					if (state->weapon_kind == (short)((s_projectile_definition *)
						g_tag_instances[projectile_index & 0xffff].bytes)->damage_reporting_type)
						break;
				}
				else if (barrel->area_damage_index != NONE && state->weapon_kind == (short)barrel->damage_reporting_type)
					break;
			}
			if (state->weapon_kind == (short)definition->melee.damage_reporting_type)
				break;
		}

		// Restore ammunition and charge after the weapon has its default inventory.
		if (tag != NONE)
		{
			byte creation[sizeof(s_object_placement_data)];
			object_placement_set_defaults(creation, tag, *owner_reference, NULL);
			result = object_new_from_placement(creation);
			if (result != NONE)
			{
				s_weapon_firing_view *weapon = (s_weapon_firing_view *)interaction_object_get(g_object_headers, result);
				s_weapon_definition *definition =
					(s_weapon_definition *)g_tag_instances[weapon->definition_index & 0xffff].bytes;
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
	return result;
}

struct s_level_movement
{
	real i;
	real j;
};

// Snaps a walking player's facing along or across the movement direction. Recomputes the horizontal
// input to keep the same world direction and limits its length to one. The output always has zero lift.
// @retail 0x150400
void player_align_facing_to_movement(long player_index, vector3f const *forward, vector3f const *movement,
	vector3f *new_forward, vector3f *new_movement)
{
	// Keep the parameter addresses so the original compiler uses the same stack slots.
	vector3f const *const *forward_reference = &forward;
	vector3f *const *new_forward_reference = &new_forward;
	vector3f *const *new_movement_reference = &new_movement;
	s_player_datum *player = interaction_player_get(player_index);
	vector3f facing = *(*forward_reference);
	s_level_movement xy = *(s_level_movement const *)movement;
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
		xy.i = axes.forward.j * world.j + axes.forward.k * world.k + axes.forward.i * world.i;
		xy.j = axes.left.k * world.k + axes.left.j * world.j + axes.left.i * world.i;
		real square = xy.j * xy.j + xy.i * xy.i;
		if (square > 1.0f)
		{
#if GAME_BUILD
			/* The PC version keeps the scale in double precision to match the original calculation. */
			double inverse = 1.0 / sqrt(square);
#else
			real inverse = 1.0f / (real)sqrt(square);
#endif
			xy.i *= inverse;
			xy.j *= inverse;
		}
	}
	**new_forward_reference = facing;
	(*new_movement_reference)->j = xy.j;
	(*new_movement_reference)->i = xy.i;
	(*new_movement_reference)->k = 0.0f;
}

// An invalid loadout leaves the unit unchanged and returns false. Otherwise replace its weapons and
// grenades. If a weapon cannot be created or given, the unit keeps the rest and the call returns false.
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

// A seated player aims relative to the seat. Walking can change the facing without changing the aim.
// @retail 0x1505f0
void player_apply_action_to_unit(long player_index, long unit_index, s_player_action const *input)
{
	s_player_datum *player = interaction_player_get(player_index);

	// Keep the two reads separate for the original compiler.
	long unit = player->unit_index;
	long current_unit = player->unit_index;

#if GAME_BUILD
	/* The PC version keeps the cosine in double precision to match the original calculation. */
	double cos_pitch = cos(input->facing_pitch);
#else
	real cos_pitch = (real)cos(input->facing_pitch);
#endif
	vector3f facing;
	facing.i = (real)(cos(input->facing_yaw) * cos_pitch);
	facing.j = (real)(sin(input->facing_yaw) * cos_pitch);
	facing.k = (real)sin(input->facing_pitch);
	if (current_unit != NONE)
		unit_seat_transform_look_vector(unit, &facing);

	// Only the two horizontal throttle components enter the projection.
	vector3f forward_copy, projected_movement;
	player_align_facing_to_movement(player_index, &facing, (vector3f const *)&input->throttle_i, &forward_copy,
		&projected_movement);

	s_unit_control_input control;
	unit_control_state_set_defaults(&control);
	control.buttons = input->buttons;
	control.target_direction = facing;
	control.head_direction = facing;
	control.desired_heading = forward_copy;
	control.throttle = projected_movement;

	// Transfer the pressures as floats and the selections as packed words.
	*(real *)&control.main_fire_pull = input->main_weapon_pressure;
	*(real *)&control.offhand_fire_pull = input->offhand_weapon_pressure;
	*(dword *)&control.weapons = *(dword const *)&input->desired_weapons;
	*(word *)&control.grenade_index = *(word const *)&input->next_grenade_index;
	*(word *)&control.magnification_step = input->zoom_bits;
	*(dword *)&control.name = _animation_mode_default;
	*(word *)&control.aiming_mode = k_player_aiming_mode;
	memcpy(&control.tail, &input->target_object_index, sizeof(control.tail));

	dword *flags = &((s_unit_record *)interaction_object_get(g_object_headers, unit_index))->state_flags;
	if (input->motion_sensor_active)
		*flags |= (long)k_unit_motion_sensor_active;
	else
		*flags &= ~(long)k_unit_motion_sensor_active;
	unit_apply_control_state(unit_index, &control);
}

// Finds the best thing near the player to use, take, enter or flip, and the enemy in melee reach. The output
// is an s_target_candidate followed by the index of that enemy. A player who rides finds nothing.
// @retail 0x151110
void __stdcall player_find_interaction_target(long player_index, void *output)
{
	s_player_datum *player = interaction_player_get(player_index);
	/* Both clears match the original's code. */
	memset(output, 0, sizeof(s_player_action_target));
	memset(output, 0, sizeof(s_target_candidate));
	((s_target_candidate *)output)->object_index = NONE;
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
	long count = objects_search_by_radius(0, k_object_interaction_mask, &unit->location, region.center,
		region.radius + k_interaction_search_margin, objects, k_interaction_object_limit);
	for (long i = 0; i < count; ++i)
	{
		long object_index = objects[i];
		s_object_common_datum *object = interaction_object_get(g_object_headers, object_index);
		long type = object->type;
		dword mask = 1 << type;
		if (mask & k_interaction_skip_mask)
			continue;

		// A weapon or device must overlap the smaller interaction sphere.
		if (mask & k_interaction_check_distance_mask)
		{
			real reach = object->bounds_radius + region.radius;
			real x = object->bounds_center.x - region.center->x;
			real y = object->bounds_center.y - region.center->y;
			real z = object->bounds_center.z - region.center->z;
			real distance = x * x;
			distance += z * z;
			distance += y * y;
			if (!(distance <= reach * reach))
				continue;
		}
		s_target_candidate *best = (s_target_candidate *)output;
		switch (type)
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
				// Include attached objects in the same walk and keep the original limit.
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

// Lets a player who touches an item take its rounds, or pick up the grenade, power-up or weapon.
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
	bool parent_ok = false;
	if (object->parent_index != NONE)
	{
		long parent_type = ((s_object_header_datum *)g_object_headers->data)[object->parent_index & 0xffff].type;
		parent_ok = parent_type == _object_kind_crate || parent_type == _object_kind_machine;
	}
	if (object->parent_index != NONE && !parent_ok)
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
	short rounds;
	short i = 0;
	do
	{
		long current = unit->weapon_slots[_unit_hand_primary];
		current = current < 0 ? 0 : current;
		long slot = (current + i) % (long)k_unit_weapon_slot_count;
		weapon_index = unit->weapon_object_indices[slot];
		if (weapon_index != NONE && weapon_take_ammunition_from_object(weapon_index, object_index,
			player->unit_index, player->user_index, &rounds))
		{
			if (rounds > 0)
				hud_message_item_announce_quantity(player->user_index, interaction_object_get(g_object_headers,
					weapon_index)->definition_index, rounds);
			break;
		}
		++i;
	} while (i < k_unit_weapon_slot_count);

	// Grenades have their own inventory. Only the authority consumes a power-up.
	s_object_common_datum *pickup = (s_object_common_datum *)object_try_get(object_index, k_object_equipment_flag);
	if (pickup)
	{
		s_pickup_equipment_tag *definition =
			(s_pickup_equipment_tag *)g_tag_instances[pickup->definition_index & 0xffff].bytes;
		if (definition->kind == _equipment_grenade)
		{
			if (unit_pick_up_grenade(player->unit_index, object_index))
				hud_message_item_announce_single(pickup->definition_index, player->user_index);
		}
		else if (definition->kind != _equipment_none && unit_carried_item_index(player->unit_index) == NONE &&
			!game_is_distributed_client())
			player_activate_powerup(player_index, object_index);
	}

	// Automatic pickup can add a primary weapon but never swaps one out.
	byte type = ((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff].type;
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
	game_engine_on_player_at_weapon(object_index, player_index);
}

// Checks up to 16 nearby objects for weapons and equipment to touch. Children of crates and machines
// share that limit with the initial search results.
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
			long count = objects_search_by_radius(0, k_object_items_machines_crates_mask, &unit->location,
				&unit->bounds_center,
				unit->bounds_radius + k_item_touch_distance, objects, k_touch_object_limit);
			for (long i = 0; i < count; ++i)
			{
				long index = objects[i];
				s_object_common_datum *object = interaction_object_get(g_object_headers, index);
				long type = object->type;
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

