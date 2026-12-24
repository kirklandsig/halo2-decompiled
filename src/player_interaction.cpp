// @flags /O2 /arch:SSE /Gr
/* What players do with the things around them: the choice of the object to use, take, enter or turn over,
   picking up weapons, ammunition and power-ups, and the loadouts carried from one level to the next. Also
   hands a player's action to its unit and takes players out of the game. */

#include "base_definitions.h"
#include "x87_round.h"
#include "segment_sphere.h"
#include "globals.h"
#include "sound_sources.h"
#include "real_math_types.h"
#include <string.h>
#include "object_iterator.h"
#include "unit_weapon_views.h"
#include "player_queries.h"
#include "online_presence_clear.h"

/* the players (g_player_records, 0x21c bytes each) */
struct s_tail_player
{
	short salt;
	word flags;
	byte identifier[0x10 - 4];
	long leave_time;
	byte machine_address[6];
	short machine_index;
	short machine_user;
	byte unknown1e[2];
	long machine_controller;
	long controller_index;
	short local_index;
	byte cluster_index[2];
	long unit_index;
	long previous_unit_index;
	byte unknown34[0x174 - 0x34];
	long last_shot_target_index;
	byte unknown178[0x21c - 0x178];
};

/* the object header data (g_object_headers, 12 bytes each) */
struct s_tail_object_header
{
	short salt;
	byte flags;
	byte type;
	byte unknown04[4];
	void *object;
};

/* the objects as the players code sees them */
struct s_tail_object
{
	byte unknown00[0xaa];
	byte type;
};

/* An object a player could interact with. The priority also tells what it is: 1 a weapon, 2 an ally to trade
   weapons with, 3 a control, 4 to 6 a seat by its kind, 7 a special weapon, 8 an overturned vehicle.
   For a weapon the flags are 1 to take it in the main hand or 2 to swap for it, 4 and 8 the same for the
   other hand; for a seat the flags and the next byte hold its index. */
struct s_target_candidate
{
	short priority;
	byte flags;
	byte unknown03;
	long object_index;
};

/* the part of g_local_player_assignments that tells who is dead */
struct s_player_census
{
	byte unknown00[4];
	bool all_without_units;
	bool any_available;
};

/* the view entries of g_player_control_globals (0x94 bytes from +0x14) */
struct s_view_entry
{
	byte unknown00[0x28];
	short weapon_set_identifier;
	byte unknown2a[0x8e - 0x2a];
	bool is_switch_held;
	bool is_switch_blocked;
	byte unknown90[0x94 - 0x90];

	/* a held switch button is blocked until it is let go, so that it does not change the weapon */
	__forceinline void clear_flags()
	{
		if (is_switch_held)
			is_switch_blocked = true;
		weapon_set_identifier = NONE;
	}
};

struct s_view_globals
{
	byte unknown00[0x14];
	s_view_entry entries[4];
};

struct s_object;
s_object *object_try_get_bounded(long object_index, dword type_mask);
point3f *object_get_world_position(long object_index, point3f *result);

static inline s_tail_player *tail_player_get(long player_index)
{
	return (s_tail_player *)g_player_records->data + (player_index & 0xffff);
}

static inline s_tail_object *tail_object_get(s_record_pool *pool, long object_index)
{
	return (s_tail_object *)((s_tail_object_header *)pool->data)[object_index & 0xffff].object;
}

void player_set_unit(long player_index, long unit_index);
void player_control_on_object_deleted(long datum_index);
void players_update_dead_flags(void);

bool __stdcall player_can_trade_weapons(long player_index, long object_index);
long __stdcall biped_choose_melee_target(long unit_index, long object_index, long previous_index);
bool game_is_team_hostile(short team_a, short team_b);
bool player_interaction_keep_better_target(long player_index, s_target_candidate *candidate, s_target_candidate *best);

/* the object fields player_interaction_consider_biped reads */
struct s_interaction_biped_view
{
	byte unknown00[0x10a];
	word unknown10a_0 : 1;
	word unknown10a_1 : 1;
	word is_body_depleted : 1;
	word unknown10a_3 : 1;
	word unknown10a_4 : 1;
	word unknown10a_5 : 1;
	word unknown10a_6 : 1;
	word unknown10a_7 : 1;
	word unknown10b_0 : 8;
	byte unknown10c[0x138 - 0x10c];
	short team;
};

// Compares an enemy with the current melee target, whose index follows the candidate pointed to by best.
// An ally who can trade weapons competes for the interaction instead. The pointers to parameters here
// and below are written this way to match the original's code.
// @retail 0x1515e0
void player_interaction_consider_biped(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_tail_player *player = tail_player_get(*player_reference);
	s_interaction_biped_view *object = (s_interaction_biped_view *)tail_object_get(g_object_headers, object_index);
	byte type = ((s_tail_object_header *)g_object_headers->data)[player->unit_index & 0xffff].type;
	if (((1 << type) & 1) && !TEST_FIELD_BIT(object->is_body_depleted))
	{
		if (game_is_team_hostile((short)*((char *)player + 0xc0), object->team))
			*(long *)((byte *)*best_reference + 8) = biped_choose_melee_target(player->unit_index, object_index, *(long *)((byte *)*best_reference + 8));
		else if (player_can_trade_weapons(*player_reference, object_index))
		{
			s_target_candidate candidate;
			memset(&candidate, 0, sizeof(candidate));
			candidate.priority = 2;
			candidate.object_index = object_index;
			player_interaction_keep_better_target(*player_reference, &candidate, *best_reference);
		}
	}
}

bool object_start_shield_overcharge(long unit_index);
bool object_heal(long unit_index);
void player_request_shield_overcharge_flash(long player_index);
void player_request_camouflage_flash(long player_index);
void player_request_healing_flash(long player_index);
bool player_powerup_add_time(long player_index, short effect, short ticks);
void __stdcall hud_message_show_item_pickup(long definition_index, long local_index);
void simulation_event_send_pickup_powerup(long unit_index, long definition_index);
void equipment_play_object_pickup_sound(long object_index);
void __stdcall object_request_deletion(long object_index);

/* game ticks in the given number of seconds, rounded */
static inline long game_seconds_to_ticks_round(real seconds)
{
	return real_to_long(g_game_time_globals->ticks_per_second * seconds);
}

// Only available power-ups with a positive duration in ticks can be used. Kind 1 is reported and
// consumed without an effect. Other kinds stay in place if the shield, health or timed effect fails.
// @retail 0x151ea0
void player_activate_powerup(long player_index, long object_index)
{
	s_tail_player *player = tail_player_get(player_index);
	s_tail_object_header *header = (s_tail_object_header *)g_object_headers->data + (object_index & 0xffff);
	byte *object = (byte *)tail_object_get(g_object_headers, object_index);
	byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
	long ticks = game_seconds_to_ticks_round(*(real *)(definition + 0x130));
	bool unavailable = false;
	if (header->flags & 0x10)
		unavailable = true;
	if ((short)ticks > 0 && !unavailable)
	{
		bool proceed = true;
		short kind = *(short *)(definition + 0x12c);
		if (kind != 1)
		{
			if (kind == 2)
			{
				proceed = object_start_shield_overcharge(player->unit_index);
				if (proceed) player_request_shield_overcharge_flash(player_index);
			}
			else if (kind == 5)
			{
				proceed = object_heal(player->unit_index);
				if (proceed) player_request_healing_flash(player_index);
			}
			else
			{
				/* only kinds 3 and 4 remain here */
				short effect;
				switch (kind)
				{
				case 3: effect = 0; break;
				case 4: effect = 1; break;
				default: __assume(0);
				}
				proceed = player_powerup_add_time(player_index, effect, (short)ticks);
				if (proceed && effect == 0) player_request_camouflage_flash(player_index);
			}
		}
		if (proceed)
		{
			long definition_index = *(long *)tail_object_get(g_object_headers, object_index);
			hud_message_show_item_pickup(definition_index, player->local_index);
			simulation_event_send_pickup_powerup(player->unit_index, definition_index);
			if (player->local_index != NONE) equipment_play_object_pickup_sound(object_index);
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
		object_get_world_position(tail_player_get(player_index)->unit_index, &player_position);
		object_get_world_position(best->object_index, &best_position);
		object_get_world_position(candidate->object_index, &candidate_position);
		vector3d_from_points3d(&player_position, &candidate_position, &to_candidate);
		vector3d_from_points3d(&player_position, &best_position, &to_best);
		candidate_distance = to_candidate.j * to_candidate.j + to_candidate.i * to_candidate.i + to_candidate.k * to_candidate.k;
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
		s_tail_object_header *header = (s_tail_object_header *)g_object_headers->data + (object_index & 0xffff);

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

PRIVATE __forceinline void local_player_view_clear(s_view_globals *views, short index)
{
	views->entries[index].clear_flags();
}

// Makes the controls of a local player take their weapon choice from the unit again.
// @retail 0x1520f0
void player_reset_weapon_selection(long player_index)
{
	s_tail_player const volatile *player = tail_player_get(player_index);
	short local_index = player->local_index;

	if (local_index != NONE)
		local_player_view_clear((s_view_globals *)g_player_control_globals, local_index);
}

// Records whether all players are dead and whether any is; one that has not spawned yet is not dead.
// @retail 0x152340
void players_update_dead_flags(void)
{
	s_player_census *census = (s_player_census *)g_local_player_assignments;
	s_record_pool_iterator iterator;
	s_tail_player *player;

	census->all_without_units = true;
	census->any_available = false;
	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_tail_player *)data_iterator_next_inlined(&iterator)) != 0)
	{
		if (player->unit_index != NONE)
		{
			census->all_without_units = false;
		}
		else if (player->flags & 8)
		{
			census->all_without_units = false;
		}
		else
		{
			census->any_available = true;
		}
	}
}

/* the game options' players (16 of 0xe4 bytes at +0x2dc): an identifier
   and two sets of traits */
struct s_tail_traits
{
	byte unknown00[0x1c];
};

struct s_tail_options_player
{
	byte unknown00[0xe];
	byte identifier[12];
	byte unknown1a[0xac - 0x1a];
	s_tail_traits traits[2];
};

struct s_tail_options
{
	byte unknown00[0x2dc];
	s_tail_options_player players[16];
};

struct s_tail_scenario_entry
{
	byte unknown00[0x2c];
	short representation_index;
};

struct s_tail_scenario
{
	byte unknown00[0x100];
	long entry_count;
	s_tail_scenario_entry *entries;
};

struct s_tail_player_identifier
{
	byte unknown00[4];
	byte identifier[12];
};

// Finds the loadout that the game options hold for a player by its identifier, or NULL.
// @retail 0x1529a0
s_tail_traits *player_get_saved_loadout(long player_index)
{
	s_tail_player_identifier *player = (s_tail_player_identifier *)tail_player_get(player_index);
	bool alternate = false;

	if (((s_tail_scenario *)g_scenario)->entry_count > 0 && ((s_tail_scenario *)g_scenario)->entries[0].representation_index == 1)
		alternate = true;
	long i = 0;
	byte const *identifier = player->identifier;
	s_tail_options_player *entry = ((s_tail_options *)g_current_game_options)->players;
	s_tail_traits *result = 0;
	while (i < 16)
	{
		long difference = memcmp(entry->identifier, identifier, sizeof(entry->identifier));

		if (difference == 0)
		{
			result = &entry->traits[alternate ? 1 : 0];
			break;
		}
		++i;
		++entry;
	}
	return result;
}

/* a weapon and its tag as weapon_save_loadout_state reads them */
struct s_tail_unit
{
	long definition_index;
	byte unknown04[0x184 - 4];
	real heat;
	byte unknown188[0x22a - 0x188];
	short rounds_unloaded;
	short rounds_loaded;
};

struct s_tail_seat
{
	byte unknown00[0x88];
	byte damage_kind;
	byte unknown89[0x90 - 0x89];
	long munition_tag_index;
	byte unknown94[4];
	long damage_effect_index;
};

struct s_tail_unit_definition
{
	byte unknown00[0x1fc];
	byte melee_damage_kind;
	byte unknown1fd[0x2c0 - 0x1fd];
	long magazine_count;
	byte unknown2c4[0x2d0 - 0x2c4];
	long seat_count;
	s_tail_seat *seats;
};

struct s_tail_seat_definition
{
	byte unknown00[0x128];
	byte damage_kind;
};

struct s_tail_unit_state
{
	short weapon_kind;
	short rounds_unloaded;
	short rounds_loaded;
	short charge_percent;
};

// Saves the first magazine's rounds and the percentage of charge left, rounded from (1 - heat) * 100.
// The first barrel's projectile supplies the damage kind, or the barrel does if it has only a damage
// effect. A missing or zero kind falls back to melee damage for weapon_create_from_loadout.
// @retail 0x152580
void weapon_save_loadout_state(long unit_index, s_tail_unit_state *state)
{
	s_tail_unit *unit = (s_tail_unit *)((s_tail_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	s_tail_unit_definition *definition = (s_tail_unit_definition *)g_tag_instances[unit->definition_index & 0xffff].bytes;
	long value = 0;

	if (definition->seat_count > 0)
	{
		s_tail_seat *seat = definition->seats;

		if (seat->munition_tag_index != NONE)
		{
			value = ((s_tail_seat_definition *)g_tag_instances[seat->munition_tag_index & 0xffff].bytes)->damage_kind;
		}
		else if (seat->damage_effect_index != NONE)
		{
			value = seat->damage_kind;
		}
	}
	if (!value)
	{
		value = definition->melee_damage_kind;
	}
	state->weapon_kind = (short)value;
	state->charge_percent = (short)real_to_long((1.0f - unit->heat) * 100.0f);
	if (definition->magazine_count > 0)
	{
		state->rounds_unloaded = unit->rounds_unloaded;
		state->rounds_loaded = unit->rounds_loaded;
	}
}

/* a horizontal forward vector and its left */
struct s_horizontal_axes
{
	vector3f forward;
	vector3f left;
};

real vector3f_normalize_get_length(vector3f *v);

static __forceinline void horizontal_left_set(real i, real j, vector3f *left)
{
	left->i = 0.0f - j;
	left->j = i;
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
	if ((1 << tail_object_get(g_object_headers, object_index)->type) & 3)
	{
		s_record_pool_iterator iterator;
		s_tail_player *player;

		iterator.data = g_player_records;
		iterator.index = NONE;
		while ((player = (s_tail_player *)data_iterator_next_inlined(&iterator)) != 0)
		{
			if (player->unit_index == object_index)
			{
				s_tail_player *owner = tail_player_get(iterator.datum_index);

				owner->previous_unit_index = owner->unit_index;
				player_set_unit(iterator.datum_index, NONE);
				players_update_dead_flags();
			}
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

short __stdcall unit_find_next_weapon_slot(long unit_index, long state_name, short slot, short direction);
long unit_find_unused_weapon(long unit_index);
bool unit_is_dual_wielding(long unit_index);

// Allows automatic pickup if no weapon can be readied in the main hand. Outside multiplayer, it also
// allows pickup if the unit has no spare weapon and is not wielding two weapons.
// @retail 0x150dd0
bool player_can_auto_pick_up_weapon(long player_index)
{
	s_tail_player *player = tail_player_get(player_index);
	long index = player->unit_index;
	if ((short)unit_find_next_weapon_slot(index, NONE, NONE, 0) == NONE)
		return true;
	else
	{
		if (g_current_game_options->state != 2)
		{
			long unit_index = player->unit_index;
			if (unit_find_unused_weapon(unit_index) == NONE && !unit_is_dual_wielding(unit_index))
				return true;
		}
		return false;
	}
}

struct s_player_motion_unit
{
	byte unknown00[0x150];
	vector3f facing_goal;
	vector3f aim_goal;
	byte unknown168[0x180 - 0x168];
	vector3f look_goal;
};

struct s_player_motion_control
{
	byte unknown00[0x28];
	vector3f facing_goal;
	vector3f aim_goal;
	vector3f look_goal;
	byte unknown4c[0x7c - 0x4c];
};

struct s_unit_control_input;
void unit_control_state_set_defaults(s_unit_control_input *state);
void unit_apply_control_state(long object_index, void *control);

// Gives the unit neutral controls that keep its present directions, while player input is off.
// @retail 0x150790
void unit_apply_idle_control(long unit_index)
{
	s_player_motion_control control;
	s_player_motion_unit *unit = (s_player_motion_unit *)tail_object_get(g_object_headers, unit_index);
	unit_control_state_set_defaults((s_unit_control_input *)&control);
	control.facing_goal = unit->facing_goal;
	control.aim_goal = unit->aim_goal;
	control.look_goal = unit->look_goal;
	unit_apply_control_state(unit_index, &control);
}

struct s_player_target_object
{
	byte unknown00[0x30];
	point3f position;
	real radius;
	byte unknown40[0x168 - 0x40];
	vector3f direction;
};

void unit_get_eye_position(long unit_index, point3f *position);
bool control_is_usable_from_direction(long control_index, vector3f const *direction);
bool device_can_be_operated(long device_index);

// Offers a control if the player's gaze intersects it from a usable side and the device can be operated.
// @retail 0x1516c0
void player_interaction_consider_control(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_tail_player *player = tail_player_get(*player_reference);
	s_player_target_object *unit = (s_player_target_object *)tail_object_get(g_object_headers, player->unit_index);
	s_player_target_object *object = (s_player_target_object *)tail_object_get(g_object_headers, object_index);
	point3f eye;
	unit_get_eye_position(player->unit_index, &eye);
	if (segment_intersects_sphere(&eye, &unit->direction, &object->position, object->radius) &&
		control_is_usable_from_direction(object_index, &unit->direction) && device_can_be_operated(object_index))
	{
		s_target_candidate candidate;
		memset(&candidate, 0, sizeof(candidate));
		candidate.priority = 3;
		candidate.object_index = object_index;
		player_interaction_keep_better_target(*player_reference, &candidate, *best_reference);
	}
}

struct s_player_pickup_object
{
	long definition_index;
	byte unknown04[0x30 - 4];
	point3f position;
	byte unknown3c[0x12c - 0x3c];
	dword flags;
	byte unknown130[0x14c - 0x130];
	long ignore_object_index;
};

struct s_player_pickup_definition
{
	byte unknown00[0x290];
	short type;
};

bool __stdcall unit_get_weapon_pickup_options(long unit_index, long weapon_index, bool *modes);

/* Two of the four answers of unit_get_weapon_pickup_options, for the main and the other hand. The first two
   answers say whether the hand can take the weapon, the last two whether it can swap for it. */
struct s_pickup_hands
{
	bool primary;
	bool secondary;
};

// Offers a weapon in reach as a target, with the hands that may take it or swap for it.
// @retail 0x151780
void player_interaction_consider_weapon(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_tail_player *player = tail_player_get(*player_reference);
	s_player_target_object *unit = (s_player_target_object *)tail_object_get(g_object_headers, player->unit_index);
	s_player_pickup_object *object = (s_player_pickup_object *)tail_object_get(g_object_headers, object_index);
	s_player_pickup_definition *definition = (s_player_pickup_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	bool special = definition->type != 0;
	real radius = unit->radius + (special ? 0.1f : 0.0f) + 0.3f;
	if (!(object->flags & 1) && object->ignore_object_index != player->unit_index)
	{
		vector3f delta;
		vector3d_from_points3d(&unit->position, &object->position, &delta);
		real distance = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
		s_pickup_hands hands[2];
		if (distance < radius * radius && unit_get_weapon_pickup_options(player->unit_index, object_index, &hands[0].primary))
		{
			s_pickup_hands first = hands[0];
			s_pickup_hands second = hands[1];
			long flags = 0;
			if (first.primary)
				flags = 1;
			else if (second.primary)
				flags = 2;
			if (first.secondary)
				flags |= 4;
			else if (second.secondary)
				flags |= 8;
			s_target_candidate candidate;
			memset(&candidate, 0, sizeof(candidate));
			candidate.object_index = object_index;
			candidate.flags = (byte)flags;
			candidate.priority = special ? 7 : 1;
			player_interaction_keep_better_target(*player_reference, &candidate, *best_reference);
		}
	}
}

struct s_player_removed_unit
{
	byte unknown00[0x10a];
	word flags;
	byte unknown10c[0x2a8 - 0x10c];
	long player_index;
};

/* the counts of players and the users, controllers and machines in g_local_player_assignments */
struct s_player_census_counts
{
	long count;
	byte unknown04[4];
	short user_count;
	short controller_count;
	long users[4];
	long controllers[4];
	dword machine_valid_mask;
	byte machine_addresses[16][6];
	bool local_machine_valid;
	byte local_machine_address[6];
	byte unknown97;
	long local_machine_index;
};

extern byte g_simulation_loading_game_state;

class c_simulation_world_state;
void simulation_world_remove_player(c_simulation_world_state *world, long player_index);
void object_wake_with_parents(long object_index);
void player_control_set_unit(long user_index, long unit_index);
void first_person_user_set_unit(long unit_index, long user_index, long character_index);
void game_engine_on_player_left(long player_index);

// Detaches the player from the unit, releases the user and controller slots and records the departure time.
// @retail 0x152df0
void player_leave_game(long player_index)
{
	long const *player_reference = &player_index;
	s_tail_player *player = tail_player_get(*player_reference);
	long unit_index = player->unit_index;
	if (unit_index != NONE)
	{
		s_player_removed_unit *unit = (s_player_removed_unit *)tail_object_get(g_object_headers, unit_index);
		word *flags = &unit->flags;
		*flags |= 0x400;
		object_wake_with_parents(unit_index);
	}
	if (g_current_game_options->mode == 4)
	{
		struct
		{
			s_player_removed_unit *unit;
			s_object_table_cursor iterator;
		} state;
		state.iterator.signature = 0x86868686;
		state.iterator.type_mask = 3;
		state.iterator.flags = 0;
		state.iterator.index = 0;
		state.iterator.object_index = NONE;
		while ((state.unit = (s_player_removed_unit *)object_advance_walk(&state.iterator)) != 0)
		{
			if (state.unit->player_index == *player_reference)
				state.unit->player_index = NONE;
		}
	}
	player_set_unit(*player_reference, NONE);
	player->previous_unit_index = NONE;
	/* the flag is read through its address; written this way to match the original's code */
	if (*(byte const *)&g_simulation_initialized && !g_simulation_loading_game_state)
		simulation_world_remove_player((c_simulation_world_state *)g_simulation_shared_game, *player_reference);
	player->machine_index = NONE;
	memset(player->machine_address, 0, sizeof(player->machine_address));
	player->machine_user = NONE;
	player->machine_controller = NONE;
	s_tail_player *local_player = tail_player_get(*player_reference);
	if (local_player->local_index != NONE)
	{
		player_control_set_unit(local_player->local_index, NONE);
		first_person_user_set_unit(NONE, local_player->local_index, NONE);
		s_player_census_counts *globals = (s_player_census_counts *)g_local_player_assignments;
		globals->users[local_player->local_index] = NONE;
		globals->user_count--;
		local_player->local_index = NONE;
	}
	s_tail_player *controller_player = tail_player_get(*player_reference);
	if (controller_player->controller_index != NONE)
	{
		s_player_census_counts *globals = (s_player_census_counts *)g_local_player_assignments;
		globals->controllers[controller_player->controller_index] = NONE;
		globals->controller_count--;
		controller_player->controller_index = NONE;
	}
	player->flags |= 2;
	player->leave_time = g_game_time_globals->game_time;
	player->flags &= ~1;
	((s_player_census_counts *)g_local_player_assignments)->count--;
	game_engine_on_player_left(*player_reference);
}

struct s_player_target_unit
{
	byte unknown00[0x30];
	point3f position;
	real radius;
	byte unknown40[0x10a - 0x40];
	word flag0 : 1;
	word flag1 : 1;
	word is_body_depleted : 1;
	word : 13;
	byte unknown10c[0x248 - 0x10c];
	long parent_index;
	byte unknown24c[0x348 - 0x24c];
	word flag348_0 : 1;
	word flag348_1 : 1;
	word flag348_2 : 1;
	word flag348_3 : 1;
	word flag348_4 : 1;
	word flag348_5 : 1;
	word is_flipping : 1;
	word : 9;
};

__declspec(noinline) bool vehicle_is_overturned(long object_index);
bool unit_is_charging_weapon(long unit_index);
short __stdcall unit_get_enterable_seat(long unit_index, long object_index, long *target_index, short *seat_index);

void player_interaction_consider_vehicle(long object_index, long player_index, s_target_candidate *best);

// Charging a weapon or having player flag 0x800 blocks seat entry here. An overturned vehicle instead
// offers a flip within 0.2 units beyond the combined radii if it has no parent and is not flipping.
static __forceinline void player_object_target_candidate_evaluate(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_tail_player *player = tail_player_get(*player_reference);
	s_player_target_unit *object = (s_player_target_unit *)tail_object_get(g_object_headers, object_index);
	if (!TEST_FIELD_BIT(object->is_body_depleted))
	{
		if (!vehicle_is_overturned(object_index))
		{
			long unit_index = player->unit_index;
			if (!unit_is_charging_weapon(unit_index) && !(player->flags & 0x800))
			{
				long target_index = NONE;
				long seat_index = NONE;
				short type = unit_get_enterable_seat(unit_index, object_index, &target_index, (short *)&seat_index);
				if (type)
				{
					s_target_candidate candidate;
					memset(&candidate, 0, sizeof(candidate));
					switch (type)
					{
					case 1: candidate.priority = 4; break;
					case 2: candidate.priority = 5; break;
					case 3: candidate.priority = 6; break;
					}
					candidate.object_index = target_index;
					*(short *)&candidate.flags = (short)seat_index;
					player_interaction_keep_better_target(*player_reference, &candidate, *best_reference);
				}
			}
		}
		else if (player->unit_index != NONE)
		{
			s_player_target_unit *unit = (s_player_target_unit *)tail_object_get(g_object_headers, player->unit_index);
			if (!TEST_FIELD_BIT(object->is_flipping) && object->parent_index == NONE)
			{
				vector3f delta;
				vector3d_from_points3d(&unit->position, &object->position, &delta);
				real radius = unit->radius + object->radius + 0.2f;
				real distance = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				if (distance < radius * radius)
				{
					s_target_candidate candidate;
					memset(&candidate, 0, sizeof(candidate));
					candidate.priority = 8;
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
	player_object_target_candidate_evaluate(object_index, player_index, best);
}

struct s_tail_transfer_options
{
	byte unknown00[0x2d4];
	s_tail_options_player players[16];
};

struct s_tail_transfer_unit
{
	byte unknown00[0x1fc];
	short seat_index;
	byte unknown1fe[0x212 - 0x1fe];
	char primary_slot;
	char secondary_slot;
	byte unknown214[4];
	long weapons[4];
	long weapon_times[4];
	byte unknown238[6];
	byte grenades[2];
};

struct s_tail_transfer_traits
{
	bool valid;
	byte unknown01;
	s_tail_unit_state weapons[3];
	byte grenades[2];
};

// The first scenario entry selects which loadout to update for the next level. Save the main, spare
// and off-hand weapons and grenades. Seated players keep only the two most recently readied weapons
// and their grenades. Clear the selected loadout for players without a unit.
// @retail 0x152660
void players_save_loadouts(s_tail_transfer_options *options)
{
	bool alternate = false;
	for (long i = 0; i < 16; i++)
		memcpy(options->players[i].traits, ((s_tail_options *)g_current_game_options)->players[i].traits, sizeof(options->players[i].traits));
	s_tail_scenario *scenario = (s_tail_scenario *)g_scenario;
	if (scenario->entry_count > 0 && scenario->entries[0].representation_index == 1)
		alternate = true;
	s_player_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	s_tail_player *player;
	while ((player = (s_tail_player *)data_iterator_next_inlined((s_record_pool_iterator *)&iterator.data)) != 0)
	{
		s_tail_transfer_traits *traits = 0;
		for (long i = 0; i < 16; i++)
		{
			long difference = memcmp(((s_tail_player_identifier *)player)->identifier, options->players[i].identifier, 12);
			if (difference == 0)
				traits = (s_tail_transfer_traits *)&options->players[i].traits[alternate ? 1 : 0];
		}
		if (traits)
		{
			long unit_index = player->unit_index;
			if (unit_index != NONE)
			{
				s_tail_transfer_unit *unit = (s_tail_transfer_unit *)tail_object_get(g_object_headers, unit_index);
				long primary = NONE;
				long secondary = NONE;
				long other = NONE;
				if (unit->seat_index != NONE)
				{
					for (long selection = 0; selection < 2; selection++)
					{
						long now = g_game_time_globals->game_time;
						long chosen = NONE;
						long shortest = 0x7fffffff;
						for (long slot = 0; slot < 4; slot++)
						{
							long age = now - unit->weapon_times[slot];
							long weapon = unit->weapons[slot];
							if (weapon != NONE && (!selection || weapon != primary) && age < shortest)
							{
								shortest = age;
								chosen = weapon;
							}
						}
						if (!selection)
							primary = chosen;
						else
							other = chosen;
					}
				}
				else
				{
					primary = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index);
					secondary = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->next_weapon_index);
					other = unit_find_unused_weapon(unit_index);
				}
				if (primary != NONE)
					weapon_save_loadout_state(primary, &traits->weapons[0]);
				else
					traits->weapons[0].weapon_kind = 0;
				if (secondary != NONE)
					weapon_save_loadout_state(secondary, &traits->weapons[2]);
				else
					traits->weapons[2].weapon_kind = 0;
				if (other != NONE)
					weapon_save_loadout_state(other, &traits->weapons[1]);
				else
					traits->weapons[1].weapon_kind = 0;
				traits->grenades[0] = unit->grenades[0];
				traits->grenades[1] = unit->grenades[1];
				traits->valid = true;
			}
			else
				memset(traits, 0, sizeof(*traits));
		}
	}
}

struct s_player_pickup_unit
{
	byte unknown00[0x14];
	long parent_index;
	byte unknown18[0x212 - 0x18];
	char held_slots[2];
	byte unknown214[2];
	char pending_slots[2];
	long weapons[4];
};

struct s_player_weapon_definition
{
	byte unknown00[0x12c];
	dword flags;
};

static __forceinline dword player_weapon_flags(s_tag_instance *tags, long weapon_index)
{
	s_player_pickup_object *weapon = (s_player_pickup_object *)tail_object_get(g_object_headers, weapon_index);
	return ((s_player_weapon_definition *)tags[weapon->definition_index & 0xffff].bytes)->flags;
}

long unit_inventory_weapon_index(long unit_index, short weapon_index);
bool weapon_can_dual_wield(long weapon_index);

// Riding blocks both hands. A held weapon with flag bit 3 blocks its hand. The two-weapon limit
// excludes weapons with bit 4 set. If the new weapon supports dual wielding, the limit also excludes
// the off-hand weapon when it is both held and selected for that hand.
// @retail 0x1509e0
void player_restrict_weapon_pickup_options(long player_index, long weapon_index, bool *modes)
{
	s_tail_player *player = tail_player_get(player_index);
	s_player_pickup_unit *unit = (s_player_pickup_unit *)tail_object_get(g_object_headers, player->unit_index);
	long held[2];
	long pending[2];
	long count = 0;
	for (long hand = 0; hand < 2; hand++)
	{
		held[hand] = unit_weapon_in_slot(unit_weapon_view_get(player->unit_index), ((s_player_pickup_unit *)tail_object_get(g_object_headers, player->unit_index))->held_slots[hand]);
		pending[hand] = unit_weapon_in_slot(unit_weapon_view_get(player->unit_index), ((s_player_pickup_unit *)tail_object_get(g_object_headers, player->unit_index))->pending_slots[hand]);
		if (held[hand] != NONE && (bool)((player_weapon_flags(g_tag_instances, held[hand]) >> 3) & 1))
		{
			modes[hand] = false;
			modes[hand + 2] = false;
		}
	}
	if (unit->parent_index != NONE)
	{
		for (long hand = 0; hand < 2; hand++)
		{
			modes[hand] = false;
			modes[hand + 2] = false;
		}
	}
	for (long slot = 0; slot < 4; slot++)
	{
		long held_weapon = unit->weapons[slot];
		if (held_weapon != NONE && !(bool)((player_weapon_flags(g_tag_instances, held_weapon) >> 4) & 1))
		{
			if (!weapon_can_dual_wield(weapon_index) || held_weapon != held[1] || held_weapon != pending[1])
				count++;
		}
	}
	if (count >= 2)
	{
		for (long hand = 0; hand < 2; hand++)
		{
			if (hand == 1)
			{
				if (held[hand] != NONE && !(bool)((player_weapon_flags(g_tag_instances, held[hand]) >> 4) & 1))
					modes[hand] = false;
			}
			else if (!(bool)((player_weapon_flags(g_tag_instances, weapon_index) >> 4) & 1))
			{
				modes[hand] = false;
				if (held[hand] != NONE && (bool)((player_weapon_flags(g_tag_instances, held[hand]) >> 4) & 1))
					modes[hand + 2] = false;
			}
		}
	}
}

#include "unit_requests.h"

/* asks a unit to pick up a weapon (request 0x14) */
static __forceinline bool unit_pickup_request(long unit_index, long weapon_index, short mode)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = 0x14;
	*(long *)request.arguments = weapon_index;
	*(short *)(request.arguments + 4) = mode;
	return unit_request_dispatch(unit_index, &request);
}

void simulation_event_request_vehicle_flip(long first, long second);
void simulation_event_request_weapon_drop(long index, short slot);
void simulation_event_request_weapon_put_away(long index, short slot);
bool __stdcall unit_put_away_hand_weapon(long unit_index, short hand, bool flag);
struct s_cluster_visibility_bits_view;
void cluster_get_visible_clusters(short index, s_cluster_visibility_bits_view const *table, dword *output);

// Makes the player turn over the target vehicle, or asks the host to; false if that is not the target.
// @retail 0x151c10
bool player_interaction_flip_vehicle(long player_index, s_target_candidate *candidate)
{
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	if (candidate->priority == 8 && player_interaction_target_has_type(candidate, 2))
	{
		if (g_current_game_options->mode == 4)
			simulation_event_request_vehicle_flip(player->unit_index, candidate->object_index);
		else
		{
			s_unit_request request;
			request.type = 0x21;
			*(long *)request.arguments = player->unit_index;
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
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	if (player->unit_index != NONE)
	{
		long hand = !primary;
		if (unit_weapon_in_slot(unit_weapon_view_get(player->unit_index), ((s_player_pickup_unit *)tail_object_get(g_object_headers, player->unit_index))->held_slots[hand]) != NONE)
		{
			if (g_current_game_options->mode == 4)
			{
				simulation_event_request_weapon_drop(player->unit_index, hand);
				result = true;
			}
			else
				result = unit_request_by_type(player->unit_index, primary ? 9 : 0x13);
		}
	}
	return result;
}

// Adds to the mask the clusters visible from where each player is, or from the local players only.
// @retail 0x150820
void players_add_visible_clusters(dword *bits, bool local_only)
{
    s_match_globals *table = g_loaded_level_section;
    s_record_pool_iterator iterator;
    iterator.data = g_player_records;
    iterator.index = NONE;
    s_tail_player *player;
    while ((player = (s_tail_player *)data_iterator_next_inlined(&iterator)) != 0)
    {
        if (local_only && player->local_index == NONE) continue;
        short cluster = *(short *)player->cluster_index;
        if (cluster != NONE)
        {
            dword cluster_bits[16];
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
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	if (player->unit_index != NONE)
	{
		long hand = !primary;
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(player->unit_index), ((s_player_pickup_unit *)tail_object_get(g_object_headers, player->unit_index))->held_slots[hand]);
		bool modes[4];
		if (weapon_index != NONE && unit_get_weapon_pickup_options(player->unit_index, weapon_index, modes) && modes[hand])
		{
			if (g_current_game_options->mode == 4)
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

void simulation_event_request_weapon_pickup(long index, long target, short value);
bool game_is_distributed_client(void);

// Makes the player's unit take the target weapon with the given hand, or asks the host to.
// @retail 0x151940
bool player_interaction_pick_up_weapon(long player_index, bool primary, s_target_candidate *candidate)
{
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	if ((candidate->priority == 1 || candidate->priority == 7) && player_candidate_has_type(candidate, 4))
	{
		long weapon_index = candidate->object_index;
		s_player_pickup_object *weapon = (s_player_pickup_object *)tail_object_get(g_object_headers, weapon_index);
		bool modes[4];
		if (*(long *)((byte *)weapon + 0x154) == NONE && unit_get_weapon_pickup_options(player->unit_index, weapon_index, modes))
		{
			short mode;
			if (primary)
			{
				if (modes[0]) mode = 3;
				else if (modes[2]) mode = 4;
				else goto done;
			}
			else
			{
				if (modes[1]) mode = 5;
				else if (modes[3]) mode = 6;
				else goto done;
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

void simulation_event_request_device_touch(long first, long second);
void simulation_event_request_vehicle_entry(long first, long second, short seat);
bool __stdcall vehicle_seat_can_take_unit(long unit_index, long vehicle_index, short seat_index, long *blocker_index, bool *grouped);
void device_touched_by_unit(long device_index, long unit_index);
bool ai_unit_is_friendly_player(long unit_index, long actor_index, bool notify);
void player_hint_on_device_use(long player_index);

// Requests control use, seat entry or a weapon trade. A blocked seat also returns true if a blocker
// is identified, even though the player does not enter. Distributed clients skip trades.
// @retail 0x151c90
bool player_interaction_use_target(long player_index, s_target_candidate *candidate)
{
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	switch (candidate->priority)
	{
	case 3:
		if (player_interaction_target_has_type(candidate, 0x380))
		{
			if (g_current_game_options->mode == 4)
				simulation_event_request_device_touch(player->unit_index, candidate->object_index);
			else
				device_touched_by_unit(candidate->object_index, player->unit_index);
			player_hint_on_device_use(player_index);
			result = true;
		}
		break;
	case 4:
	case 5:
	case 6:
		if (player_interaction_target_has_type(candidate, 3))
		{
			short seat = *(short *)&candidate->flags;
			if (seat >= 0)
			{
				long target = candidate->object_index;
				long definition = *(long *)tail_object_get(g_object_headers, target);
				byte *tag = g_tag_instances[definition & 0xffff].bytes;
				if (seat < *(long *)(tag + 0x1c8))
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
							request.type = 0x1c;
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
						byte *unit = (byte *)tail_object_get(g_object_headers, blocker);
						if (!game_is_distributed_client() && *(long *)(unit + 0x12c) != NONE)
							ai_unit_is_friendly_player(player->unit_index, *(long *)(unit + 0x12c), true);
						result = true;
					}
				}
			}
		}
		break;
	case 2:
		if (g_current_game_options->mode != 4)
		{
			s_unit_request request;
			request.type = 0x15;
			*(long *)request.arguments = player_index;
			result = unit_request_dispatch(candidate->object_index, &request);
		}
		break;
	}
	return result;
}

struct s_player_rebind_option
{
    bool active;
    byte unknown01;
    short local_index;
    long controller_index;
    byte unknown08[6];
    byte identifier[12];
    byte unknown1a[0xe4 - 0x1a];
};
void __stdcall first_person_weapon_rebuild(long user_index, long hand);

void __stdcall player_set_local_user(long player_index, long user_index);
void __stdcall player_update_controller_binding(long player_index, long controller_index);

// Matches loaded players to active options. Local players get first choice by identity, then by
// controller, then in any order. Any player can take a remaining option. Unmatched local players
// prefer their old user and controller slots, with connected controllers taking precedence.
// @retail 0x152f80
void __stdcall players_rebind_to_controllers(void *address, void *option_data)
{
    byte const *machine_address = (byte const *)address;
    s_player_rebind_option const *options = (s_player_rebind_option const *)option_data;
    long controllers[16];
    long users[16];
    long assigned[16];
    dword options_used = 0;
    dword users_used = 0;
    dword controllers_used = 0;
    for (long i = 0; i < 16; i++)
        controllers[i] = NONE;
    for (long i = 0; i < 16; i++)
    {
        assigned[i] = NONE;
        users[i] = NONE;
    }
    struct
    {
        s_tail_player *player;
        s_record_pool_iterator iterator;
    } state;
    state.iterator.data = g_player_records;
    for (long pass = 0; pass < 4; pass++)
    {
        state.iterator.index = NONE;
        while ((state.player = (s_tail_player *)data_iterator_next_inlined(&state.iterator)) != 0)
        {
            long index = (short)state.iterator.datum_index;
            if (assigned[index] != NONE) continue;
            for (long option = 0; option < 16; option++)
            {
                s_player_rebind_option const *entry = &options[option];
                if (!entry->active || (options_used & (1 << option))) continue;
                bool match;
                switch (pass)
                {
                case 0:
                    match = state.player->local_index != NONE && !memcmp(entry->identifier, state.player->identifier, 12);
                    break;
                case 1:
                    match = state.player->local_index != NONE && entry->controller_index == state.player->controller_index;
                    break;
                case 2:
                    match = state.player->local_index != NONE;
                    break;
                default:
                    match = true;
                    break;
                }
                if (!match) continue;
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
    state.iterator.index = NONE;
    while ((state.player = (s_tail_player *)data_iterator_next_inlined(&state.iterator)) != 0)
    {
        long index = (short)state.iterator.datum_index;
        if (assigned[index] != NONE || state.player->local_index == NONE) continue;
        long controller = NONE;
        long user = NONE;
        for (long pass = 0; pass < 3; pass++)
        {
            if (controller != NONE) break;
            for (long candidate = 0; candidate != NONE; candidate = controller_index_next(candidate))
            {
                if (!(controllers_used & (1 << candidate)) &&
                    (pass > 0 || candidate == state.player->controller_index) &&
                    (pass > 1 || g_input_globals.gamepads[(short)candidate]))
                {
                    controller = candidate;
                    break;
                }
            }
        }
        for (long pass = 0; pass < 2; pass++)
        {
            if (user != NONE) break;
            for (long candidate = 0; candidate < 4; candidate++)
            {
                if (!(users_used & (1 << candidate)) && (pass > 0 || candidate == state.player->local_index))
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
    s_player_census_counts *globals = (s_player_census_counts *)g_local_player_assignments;
    if (globals->local_machine_index != NONE)
    {
        state.iterator.index = NONE;
        while ((state.player = (s_tail_player *)data_iterator_next_inlined(&state.iterator)) != 0)
            if (state.player->local_index != NONE) memcpy(state.player->machine_address, machine_address, 6);
        memcpy(globals->local_machine_address, machine_address, 6);
        memcpy(globals->machine_addresses[globals->local_machine_index], machine_address, 6);
    }
    else
    {
        globals->local_machine_valid = true;
        memcpy(globals->local_machine_address, machine_address, 6);
        globals->local_machine_index = 0;
        globals->machine_valid_mask |= 1;
        memcpy(globals->machine_addresses[0], machine_address, 6);
    }
    state.iterator.data = g_player_records;
    state.iterator.index = NONE;
    while ((state.player = (s_tail_player *)data_iterator_next_inlined(&state.iterator)) != 0)
    {
        long index = (short)state.iterator.datum_index;
        if (state.player->local_index != NONE && (state.player->local_index != users[index] || state.player->controller_index != controllers[index]))
        {
            player_set_local_user(state.iterator.datum_index, NONE);
            player_update_controller_binding(state.iterator.datum_index, NONE);
            state.player->machine_user = NONE;
            state.player->machine_controller = NONE;
        }
    }
    state.iterator.data = g_player_records;
    state.iterator.index = NONE;
    s_tail_player *player;
    while ((player = (s_tail_player *)data_iterator_next_inlined(&state.iterator)) != 0)
    {
        long index = (short)state.iterator.datum_index;
        if (users[index] == NONE) continue;
        memcpy(player->machine_address, machine_address, 6);
        player->machine_index = (short)((s_player_census_counts *)g_local_player_assignments)->local_machine_index;
        if (player->local_index == NONE)
        {
            short user = (short)users[index];
            player->machine_user = user;
            player->machine_controller = controllers[index];
            player_set_local_user(state.iterator.datum_index, user);
            player_update_controller_binding(state.iterator.datum_index, player->machine_controller);
        }
        if (TEST_FIELD_BIT(g_player_slots[player->controller_index].signed_in)) *(long *)g_player_slots[player->controller_index].session_user_index = player->local_index;
    }
}

#include "data_array.h"
void __stdcall player_set_configuration(long player_index, dword const *configuration);

struct s_player_configuration_copy
{
    dword words[0x24];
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
        memcpy(&configuration, player + 0xd4, sizeof(configuration));
        player_set_configuration(iterator.datum_index, configuration.words);
    }
}


struct s_tag_iterator
{
    long unknown00, unknown04, datum_index, next_index, group_tag;
};
struct s_saved_weapon_state { short kind, rounds, total, depleted; };
struct s_effect_owner;
long cache_list_find_next(s_tag_iterator *iterator);
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *creation);

// Uses the first weapon tag whose first barrel or melee damage matches the saved kind, then restores
// rounds and charge. An empty slot (kind zero) returns NONE without setting failed. A missing tag or
// failed creation sets failed and returns NONE.
// @retail 0x152a50
long weapon_create_from_loadout(s_saved_weapon_state const *state, long owner_index, bool *failed)
{
    long const *owner_reference = &owner_index;
    bool *const *failed_reference = &failed;
    long result = NONE;
    if (state->kind != 0)
    {
        s_tag_iterator iterator;
        iterator.next_index = 0;
        iterator.group_tag = 0x77656170;
        long tag;
        while ((tag = cache_list_find_next(&iterator)) != NONE)
        {
            byte *definition = g_tag_instances[tag & 0xffff].bytes;
            if (*(long *)(definition + 0x2d0) > 0)
            {
                byte *seat = *(byte **)(definition + 0x2d4);
                long ammunition = *(long *)(seat + 0x90);
                if (ammunition != NONE)
                {
                    if (state->kind == (short)g_tag_instances[ammunition & 0xffff].bytes[0x128]) break;
                }
                else if (*(long *)(seat + 0x98) != NONE && state->kind == (short)seat[0x88]) break;
            }
            if (state->kind == (short)definition[0x1fc]) break;
        }
        if (tag != NONE)
        {
            byte creation[0xc4];
            object_placement_set_defaults(creation, tag, *owner_reference, NULL);
            result = object_new_from_placement(creation);
            if (result != NONE)
            {
                byte *object = (byte *)tail_object_get(g_object_headers, result);
                byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
                if (*(long *)(definition + 0x2c0) > 0)
                {
                    *(short *)(object + 0x22c) = state->total;
                    *(short *)(object + 0x22a) = state->rounds;
                }
                *(real *)(object + 0x184) = 1.0f - (real)state->depleted * 0.01f;
            }
            else **failed_reference = true;
        }
        else if (state->kind != 0) **failed_reference = true;
    }
    return result;
}



#include <math.h>
byte player_is_walking(long player_index);
void unit_snap_facing_to_axis(vector3f const *reference, vector3f const *direction, vector3f const *fallback,
    bool three_dimensional, vector3f *result, short *axis_index);

struct s_level_movement { real i; real j; };

// Snaps a walking player's facing along or across the movement direction. Recomputes the horizontal
// input to keep the same world direction and limits its length to one. The output always has zero lift.
// @retail 0x150400
void player_align_facing_to_movement(long player_index, vector3f const *forward, vector3f const *movement,
    vector3f *new_forward, vector3f *new_movement)
{
    vector3f const *const *local_41f0cc_2 = &forward;
    vector3f *const *new_forward_reference = &new_forward;
    vector3f *const *new_movement_reference = &new_movement;
    s_tail_player *player = tail_player_get(player_index);
    vector3f facing = *(*local_41f0cc_2);
    s_level_movement xy = *(s_level_movement const *)movement;
    if (player_is_walking(player_index))
    {
        byte *unit = (byte *)tail_object_get(g_object_headers, player->unit_index);
        s_horizontal_axes axes;
        vector3f_get_level_forward_and_left(*local_41f0cc_2, (vector3f const *)(unit + 0x70), &axes);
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
        unit_snap_facing_to_axis(&world, *local_41f0cc_2, (vector3f const *)(unit + 0x70), false, &facing, NULL);
        vector3f_get_level_forward_and_left(&facing, (vector3f const *)(unit + 0x70), &axes);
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



void __stdcall unit_strip_weapons(long unit_index);
bool __stdcall unit_give_weapon(long unit_index, long weapon_index, short mode);

// An invalid loadout leaves the unit unchanged and returns false. Otherwise replace its weapons and
// grenades. If a weapon cannot be created or given, the unit keeps the rest and the call returns false.
// @retail 0x152bf0
bool unit_apply_loadout(byte const *loadout, long unit_index)
{
    bool result = false;
    if (loadout[0])
    {
        byte *unit = (byte *)tail_object_get(g_object_headers, unit_index);
        unit_strip_weapons(unit_index);
        long primary, special, secondary;
        bool success;
        {
            bool failed = false;
            primary = weapon_create_from_loadout((s_saved_weapon_state *)(loadout + 2), unit_index, &failed);
            special = weapon_create_from_loadout((s_saved_weapon_state *)(loadout + 0x12), unit_index, &failed);
            secondary = weapon_create_from_loadout((s_saved_weapon_state *)(loadout + 0xa), unit_index, &failed);
            success = !failed;
        }
        for (long i = 0; i < 2; ++i)
        {
            /* The extra write matches the original's code. */
            unit[0x23e + i] = 0;
            unit[0x23e + i] = loadout[0x1a + i];
        }
        if (primary != NONE && !unit_give_weapon(unit_index, primary, 1))
        { object_request_deletion(primary); success = false; }
        if (secondary != NONE && !unit_give_weapon(unit_index, secondary, 1))
        { object_request_deletion(secondary); success = false; }
        if (special != NONE && !unit_give_weapon(unit_index, special, 7))
        { object_request_deletion(special); return false; }
        result = success;
    }
    return result;
}

bool unit_seat_transform_look_vector(long unit_index, vector3f *vector);

// Turns the action of a player into controls for its unit: directions, movement, triggers and weapons.
// @retail 0x1505f0
void player_apply_action_to_unit(long player_index, long unit_index, byte const *input)
{
    s_tail_player *player = tail_player_get(player_index);
    long unit = player->unit_index;
    long current_unit = player->unit_index;
#if GAME_BUILD
    /* The PC version keeps the cosine in double precision to match the original calculation. */
    double cos_second_angle = cos(*(real const *)(input + 8));
#else
    real cos_second_angle = (real)cos(*(real const *)(input + 8));
#endif
    vector3f facing;
    facing.i = (real)(cos(*(real const *)(input + 4)) * cos_second_angle);
    facing.j = (real)(sin(*(real const *)(input + 4)) * cos_second_angle);
    facing.k = (real)sin(*(real const *)(input + 8));
    if (current_unit != NONE) unit_seat_transform_look_vector(unit, &facing);
    vector3f forward_copy, projected_movement;
    player_align_facing_to_movement(player_index, &facing, (vector3f const *)(input + 0xc), &forward_copy, &projected_movement);
    byte control[0x7c];
    unit_control_state_set_defaults((s_unit_control_input *)control);
    *(dword *)(control + 0x10) = *(dword const *)input;
    *(vector3f *)(control + 0x34) = facing;
    *(vector3f *)(control + 0x40) = facing;
    *(vector3f *)(control + 0x28) = forward_copy;
    *(vector3f *)(control + 0x14) = projected_movement;
    *(real *)(control + 0x20) = *(real const *)(input + 0x14);
    *(real *)(control + 0x24) = *(real const *)(input + 0x18);
    *(dword *)(control + 6) = *(dword const *)(input + 0x1e);
    *(word *)(control + 0xa) = *(word const *)(input + 0x22);
    *(word *)(control + 0xc) = *(word const *)(input + 0x24);
    *(dword *)control = 0x06000086;
    *(word *)(control + 4) = 0;
    memcpy(control + 0x58, input + 0x34, 0x24);
    dword *flags = (dword *)((byte *)tail_object_get(g_object_headers, unit_index) + 0x134);
    if (input[0x58]) *flags |= 0x40000000;
    else *flags &= ~0x40000000;
    unit_apply_control_state(unit_index, control);
}



short __stdcall objects_search_by_radius(long, dword, void const *, point3f const *, real, long *, short);

// Finds the best thing near the player to use, take, enter or flip, and the enemy in melee reach. The output
// is an s_target_candidate followed by the index of that enemy. A player who rides finds nothing.
// @retail 0x151110
void __stdcall player_find_interaction_target(long player_index, void *output)
{
    s_tail_player *player = tail_player_get(player_index);
    /* Both clears match the original's code. */
    memset(output, 0, 12);
    memset(output, 0, 8);
    *(long *)((byte *)output + 4) = NONE;
    *(long *)((byte *)output + 8) = NONE;
    long unit_index = player->unit_index;
    if (unit_index == NONE) return;
    byte *unit = (byte *)tail_object_get(g_object_headers, unit_index);
    if (*(long *)(unit + 0x14) != NONE) return;
    struct s_region { real radius; point3f *center; } region;
    region.radius = *(real *)(unit + 0x3c) + 0.4f;
    region.center = (point3f *)(unit + 0x30);
    long objects[64];
    long count = objects_search_by_radius(0, 0xffffebcf, unit + 0x28, region.center, region.radius + 3.0f, objects, 64);
    for (long i = 0; i < count; ++i)
    {
        long object_index = objects[i];
        byte *object = (byte *)tail_object_get(g_object_headers, object_index);
        long type = *(signed char *)(object + 0xaa);
        dword mask = 1 << type;
        if (mask & 0x1430) continue;
        if (mask & 0x184)
        {
            real reach = *(real *)(object + 0x3c) + region.radius;
            real x = *(real *)(object + 0x30) - region.center->x;
            real y = *(real *)(object + 0x34) - region.center->y;
            real z = *(real *)(object + 0x38) - region.center->z;
            real distance = x * x;
            distance += z * z;
            distance += y * y;
            if (!(distance <= reach * reach)) continue;
        }
        s_target_candidate *best = (s_target_candidate *)output;
        switch (type)
        {
        case 2: player_interaction_consider_weapon(object_index, player_index, best); break;
        case 8: player_interaction_consider_control(object_index, player_index, best); break;
        case 1: player_interaction_consider_vehicle(object_index, player_index, best); break;
        case 0: player_interaction_consider_biped(object_index, player_index, best); break;
        default:
            {
                long child_index = *(long *)(object + 0x10);
                while (child_index != NONE && (unsigned long)count < 64)
                {
                    objects[count++] = child_index;
                    child_index = *(long *)((byte *)tail_object_get(g_object_headers, child_index) + 0xc);
                }
            }
            break;
        }
    }
}

bool __stdcall weapon_take_ammunition_from_object(long weapon_index, long other_index, long unit_index, long local_user, short *rounds);
bool __stdcall unit_pick_up_grenade(long unit_index, long grenade_index);
long unit_carried_item_index(long unit_index);
void game_engine_on_player_at_weapon(long object_index, long player_index);
void __stdcall hud_message_item_announce_quantity(long player_index, long definition_index, short count);
void __stdcall hud_message_item_announce_single(long definition_index, long player_index);

// Lets a player who touches an item take its rounds, or pick up the grenade, power-up or weapon.
// @retail 0x150e30
void __stdcall player_touch_item(long player_index, long object_index)
{
    s_record_pool *objects = g_object_headers;
    s_tail_player *player = tail_player_get(player_index);
    if (player->unit_index == NONE) return;
    byte *unit = (byte *)tail_object_get(objects, player->unit_index);
    byte *object = (byte *)tail_object_get(objects, object_index);
    bool parent_ok = false;
    if (*(long *)(object + 0x14) != NONE)
    {
        long parent_type = ((s_tail_object_header *)g_object_headers->data)[*(long *)(object + 0x14) & 0xffff].type;
        parent_ok = parent_type == 11 || parent_type == 7;
    }
    if (*(long *)(object + 0x14) != NONE && !parent_ok) return;
    if (*(long *)(object + 0x14c) == player->unit_index) return;
    vector3f delta;
    vector3d_from_points3d((point3f const *)(unit + 0x30), (point3f const *)(object + 0x30), &delta);
    real radius = *(real *)(unit + 0x3c) + 0.3f;
    if (!(delta.j * delta.j + delta.i * delta.i + delta.k * delta.k < radius * radius)) return;
    long weapon_index = NONE;
    short rounds;
    short i = 0;
    do
    {
        long current = *(signed char *)(unit + 0x212);
        current = current < 0 ? 0 : current;
        long slot = (current + i) % 4;
        weapon_index = *(long *)(unit + 0x218 + slot * 4);
        if (weapon_index != NONE && weapon_take_ammunition_from_object(weapon_index, object_index, player->unit_index, player->local_index, &rounds))
        {
            if (rounds > 0)
                hud_message_item_announce_quantity(player->local_index, *(long *)tail_object_get(g_object_headers, weapon_index), rounds);
            break;
        }
        ++i;
    } while (i < 4);
    s_object *pickup = object_try_get(object_index, 8);
    if (pickup)
    {
        byte *definition = g_tag_instances[*(long *)pickup & 0xffff].bytes;
        if (*(short *)(definition + 0x12c) == 6)
        {
            if (unit_pick_up_grenade(player->unit_index, object_index))
                hud_message_item_announce_single(*(long *)pickup, player->local_index);
        }
        else if (*(short *)(definition + 0x12c) != 0 && unit_carried_item_index(player->unit_index) == NONE && !game_is_distributed_client())
            player_activate_powerup(player_index, object_index);
    }
    byte type = ((s_tail_object_header *)g_object_headers->data)[object_index & 0xffff].type;
    if ((1 << type) & 4)
    {
        bool modes[4];
        if (unit_get_weapon_pickup_options(player->unit_index, object_index, modes) && modes[0] && player_can_auto_pick_up_weapon(player_index))
        {
            if (game_is_distributed_client())
                simulation_event_request_weapon_pickup(player->unit_index, object_index, 3);
            else
                unit_pickup_request(player->unit_index, object_index, 3);
        }
    }
    game_engine_on_player_at_weapon(object_index, player_index);
}


// Checks up to 16 nearby objects for weapons and equipment to touch. Children of crates and machines
// share that limit with the initial search results.
// @retail 0x1508e0
void __stdcall player_touch_nearby_items(long player_index)
{
    s_tail_player *player = tail_player_get(player_index);
    long objects[16];
    if (player->unit_index != NONE)
    {
        byte *unit = (byte *)tail_object_get(g_object_headers, player->unit_index);
        if (*(long *)(unit + 0x14) == NONE)
        {
            long count = objects_search_by_radius(0, 0x89c, unit + 0x28, (point3f *)(unit + 0x30),
                *(real *)(unit + 0x3c) + 0.3f, objects, 16);
            for (long i = 0; i < count; ++i)
            {
                long index = objects[i];
                byte *object = (byte *)tail_object_get(g_object_headers, index);
                long type = *(signed char *)(object + 0xaa);
                if (type >= 2 && type <= 3) player_touch_item(player_index, index);
                if (object[0xaa] == 11 || object[0xaa] == 7)
                {
                    long child = *(long *)(object + 0x10);
                    while (child != NONE && (unsigned long)count < 16)
                    {
                        objects[count++] = child;
                        child = *(long *)((byte *)tail_object_get(g_object_headers, child) + 0xc);
                    }
                }
            }
        }
    }
}

