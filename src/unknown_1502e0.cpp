// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_1502E0.CPP: player helpers at the end of the players code (target
   candidates, the local players' view state, the players' census) */

#include "unknown_11c920.h"
#include "segment_sphere.h"
#include "globals.h"
#include "sound_sources.h"
#include "unknown_0259d0.h"
#include <string.h>
#include "object_iterator.h"
#include "unknown_1e1f20.h"
#include "player_queries.h"
#include "unknown_06c1d0.h"

/* the players (g_4e8c24, 0x21c bytes each) */
struct s_tail_player
{
	short salt;
	word flags;
	byte unknown04[0x10 - 4];
	long leave_time;
	byte machine_address[6];
	short machine_index;
	short machine_user;
	byte unknown1e[2];
	long machine_controller;
	long controller_index;
	short local_index;
	byte unknown2a[2];
	long unit_index;
	long previous_unit_index;
	byte unknown34[0x174 - 0x34];
	long object_index174;
	byte unknown178[0x21c - 0x178];
};

/* the object header data (g_4e0300, 12 bytes each) */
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

/* a candidate: its priority and its object */
struct s_target_candidate
{
	short priority;
	byte flags;
	byte unknown03;
	long object_index;
};

/* g_4e8c20 seen as the players' census */
struct s_player_census
{
	byte unknown00[4];
	bool all_without_units;
	bool any_available;
};

/* the view entries of g_4ed284 (0x94 bytes from +0x14) */
struct s_view_entry
{
	byte unknown00[0x28];
	short index28;
	byte unknown2a[0x8e - 0x2a];
	bool flag8e;
	bool flag8f;
	byte unknown90[0x94 - 0x90];

	__forceinline void clear_flags()
	{
		if (flag8e)
			flag8f = true;
		index28 = NONE;
	}
};

struct s_view_globals
{
	byte unknown00[0x14];
	s_view_entry entries[4];
};

struct s_object;
s_object *function_bae20(long object_index, dword type_mask);
point3f *function_b9dd0(long object_index, point3f *result);

static inline s_tail_player *tail_player_get(long player_index)
{
	return (s_tail_player *)g_4e8c24->data + (player_index & 0xffff);
}

static inline s_tail_object *tail_object_get(s_record_pool *pool, long object_index)
{
	return (s_tail_object *)((s_tail_object_header *)pool->data)[object_index & 0xffff].object;
}

void function_14cad0(long player_index, long unit_index);
void function_187a60(long datum_index);
void function_152340(void);

bool __stdcall function_e5470(long player_index, long object_index);
long __stdcall function_e5bc0(long unit_index, long object_index, long previous_index);
bool function_1df560(short team_a, short team_b);
bool function_151320(long player_index, s_target_candidate *candidate, s_target_candidate *best);

/* the object fields 0x1515e0 reads */
struct s_1515e0_object
{
	byte unknown00[0x10a];
	word unknown10a_0 : 1;
	word unknown10a_1 : 1;
	word unknown10a_2 : 1;
	word unknown10a_3 : 1;
	word unknown10a_4 : 1;
	word unknown10a_5 : 1;
	word unknown10a_6 : 1;
	word unknown10a_7 : 1;
	word unknown10b_0 : 8;
	byte unknown10c[0x138 - 0x10c];
	short team;
};

// @retail 0x1515e0
void function_1515e0(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_tail_player *player = tail_player_get(*player_reference);
	s_1515e0_object *object = (s_1515e0_object *)tail_object_get(g_4e0300, object_index);
	byte type = ((s_tail_object_header *)g_4e0300->data)[player->unit_index & 0xffff].type;
	if (((1 << type) & 1) && !TEST_FIELD_BIT(object->unknown10a_2))
	{
		if (function_1df560((short)*((char *)player + 0xc0), object->team))
			*(long *)((byte *)*best_reference + 8) = function_e5bc0(player->unit_index, object_index, *(long *)((byte *)*best_reference + 8));
		else if (function_e5470(*player_reference, object_index))
		{
			s_target_candidate candidate;
			memset(&candidate, 0, sizeof(candidate));
			candidate.priority = 2;
			candidate.object_index = object_index;
			function_151320(*player_reference, &candidate, *best_reference);
		}
	}
}

bool function_d6af0(long unit_index);
bool function_d6790(long unit_index);
void player_speed_request_14ea20(long player_index);
void player_speed_request_14eb10(long player_index);
void player_speed_request_14ec00(long player_index);
bool function_152000(long player_index, short effect, short ticks);
void __stdcall function_191fab(long definition_index, long local_index);
void function_a89c0(long unit_index, long definition_index);
void function_f8110(long object_index);
void __stdcall function_b8540(long object_index);

/* game ticks in the given number of seconds, rounded */
static inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks = g_510c54->field_2_3 * seconds;
	long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

// @retail 0x151ea0
void function_151ea0(long player_index, long object_index)
{
	s_tail_player *player = tail_player_get(player_index);
	s_tail_object_header *header = (s_tail_object_header *)g_4e0300->data + (object_index & 0xffff);
	byte *object = (byte *)tail_object_get(g_4e0300, object_index);
	byte *definition = g_4e3b44[*(long *)object & 0xffff].bytes;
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
				proceed = function_d6af0(player->unit_index);
				if (proceed) player_speed_request_14ea20(player_index);
			}
			else if (kind == 5)
			{
				proceed = function_d6790(player->unit_index);
				if (proceed) player_speed_request_14ec00(player_index);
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
				proceed = function_152000(player_index, effect, (short)ticks);
				if (proceed && effect == 0) player_speed_request_14eb10(player_index);
			}
		}
		if (proceed)
		{
			long definition_index = *(long *)tail_object_get(g_4e0300, object_index);
			function_191fab(definition_index, player->local_index);
			function_a89c0(player->unit_index, definition_index);
			if (player->local_index != NONE) function_f8110(object_index);
			function_b8540(object_index);
		}
	}
}

// @retail 0x151320
bool function_151320(long player_index, s_target_candidate *candidate, s_target_candidate *best)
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
		function_b9dd0(tail_player_get(player_index)->unit_index, &player_position);
		function_b9dd0(best->object_index, &best_position);
		function_b9dd0(candidate->object_index, &candidate_position);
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

	if (function_bae20(object_index, NONE))
	{
		s_tail_object_header *header = (s_tail_object_header *)g_4e0300->data + (object_index & 0xffff);

		result = (type_mask & (1 << header->type)) != 0;
	}
	return result;
}

__declspec(noinline) bool function_1518f0(s_target_candidate *candidate, dword type_mask);

// @retail 0x1518f0
bool function_1518f0(s_target_candidate *candidate, dword type_mask)
{
	return player_candidate_has_type(candidate, type_mask);
}

PRIVATE __forceinline void local_player_view_clear(s_view_globals *views, short index)
{
	views->entries[index].clear_flags();
}

// @retail 0x1520f0
void function_1520f0(long player_index)
{
	s_tail_player const volatile *player = tail_player_get(player_index);
	short local_index = player->local_index;

	if (local_index != NONE)
		local_player_view_clear((s_view_globals *)g_4ed284, local_index);
}

// @retail 0x152340
void function_152340(void)
{
	s_player_census *census = (s_player_census *)g_4e8c20;
	s_record_pool_iterator iterator;
	s_tail_player *player;

	census->all_without_units = true;
	census->any_available = false;
	iterator.data = g_4e8c24;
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
	short value2c;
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

// @retail 0x1529a0
s_tail_traits *function_1529a0(long player_index)
{
	s_tail_player_identifier *player = (s_tail_player_identifier *)tail_player_get(player_index);
	bool alternate = false;

	if (((s_tail_scenario *)g_4e0350)->entry_count > 0 && ((s_tail_scenario *)g_4e0350)->entries[0].value2c == 1)
		alternate = true;
	long i = 0;
	byte const *identifier = player->identifier;
	s_tail_options_player *entry = ((s_tail_options *)g_4e6948)->players;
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

/* the units and their definitions as the census of 0x152580 reads them */
struct s_tail_unit
{
	long definition_index;
	byte unknown04[0x184 - 4];
	real value184;
	byte unknown188[0x22a - 0x188];
	short value22a;
	short value22c;
};

struct s_tail_seat
{
	byte unknown00[0x88];
	byte value88;
	byte unknown89[0x90 - 0x89];
	long tag90;
	byte unknown94[4];
	long tag98;
};

struct s_tail_unit_definition
{
	byte unknown00[0x1fc];
	byte value1fc;
	byte unknown1fd[0x2c0 - 0x1fd];
	long count2c0;
	byte unknown2c4[0x2d0 - 0x2c4];
	long seat_count;
	s_tail_seat *seats;
};

struct s_tail_seat_definition
{
	byte unknown00[0x128];
	byte value128;
};

struct s_tail_unit_state
{
	short value0;
	short value2;
	short value4;
	short value6;
};

// @retail 0x152580
void function_152580(long unit_index, s_tail_unit_state *state)
{
	s_tail_unit *unit = (s_tail_unit *)((s_tail_object_header *)g_4e0300->data)[unit_index & 0xffff].object;
	s_tail_unit_definition *definition = (s_tail_unit_definition *)g_4e3b44[unit->definition_index & 0xffff].bytes;
	long value = 0;
	real scaled;
	long rounded;

	if (definition->seat_count > 0)
	{
		s_tail_seat *seat = definition->seats;

		if (seat->tag90 != NONE)
		{
			value = ((s_tail_seat_definition *)g_4e3b44[seat->tag90 & 0xffff].bytes)->value128;
		}
		else if (seat->tag98 != NONE)
		{
			value = seat->value88;
		}
	}
	if (!value)
	{
		value = definition->value1fc;
	}
	state->value0 = (short)value;
	scaled = (1.0f - unit->value184) * 100.0f;
	__asm
	{
		fld scaled
		fistp rounded
	}
	state->value6 = (short)rounded;
	if (definition->count2c0 > 0)
	{
		state->value2 = unit->value22a;
		state->value4 = unit->value22c;
	}
}

/* a horizontal forward vector and its left */
struct s_horizontal_axes
{
	vector3f forward;
	vector3f left;
};

real function_30bf0(vector3f *v);

static __forceinline void horizontal_left_set(real i, real j, vector3f *left)
{
	left->i = 0.0f - j;
	left->j = i;
	left->k = 0.0f;
}

// @retail 0x1502e0
void function_1502e0(vector3f const *forward, vector3f const *fallback, s_horizontal_axes *axes)
{
	axes->forward = *forward;
	axes->forward.k = 0.0f;
	if (function_30bf0(&axes->forward) == 0.0f)
	{
		axes->forward = *fallback;
		axes->forward.k = 0.0f;
		if (function_30bf0(&axes->forward) == g_45dbd8)
		{
			axes->forward = *g_4687a8;
		}
	}
	horizontal_left_set(axes->forward.i, axes->forward.j, &axes->left);
}

/* an object is being deleted: the players forget it (one of the object
   deletion callbacks, g_468664) */
// @retail 0x152cf0
void __stdcall function_152cf0(long object_index)
{
	if ((1 << tail_object_get(g_4e0300, object_index)->type) & 3)
	{
		s_record_pool_iterator iterator;
		s_tail_player *player;

		iterator.data = g_4e8c24;
		iterator.index = NONE;
		while ((player = (s_tail_player *)data_iterator_next_inlined(&iterator)) != 0)
		{
			if (player->unit_index == object_index)
			{
				s_tail_player *owner = tail_player_get(iterator.datum_index);

				owner->previous_unit_index = owner->unit_index;
				function_14cad0(iterator.datum_index, NONE);
				function_152340();
			}
			if (player->object_index174 == object_index)
			{
				player->object_index174 = NONE;
			}
			if (player->previous_unit_index == object_index)
			{
				player->previous_unit_index = NONE;
			}
		}
	}
	function_187a60(object_index);
}

short __stdcall function_cdeb0(long unit_index, long state_name, short slot, short direction);
long function_cbe60(long unit_index);
bool function_cd660(long unit_index);

// @retail 0x150dd0
bool function_150dd0(long player_index)
{
	s_tail_player *player = tail_player_get(player_index);
	long index = player->unit_index;
	if ((short)function_cdeb0(index, NONE, NONE, 0) == NONE)
		return true;
	else
	{
		if (g_4e6948->state != 2)
		{
			long unit_index = player->unit_index;
			if (function_cbe60(unit_index) == NONE && !function_cd660(unit_index))
				return true;
		}
		return false;
	}
}

struct s_player_motion_unit
{
	byte unknown00[0x150];
	vector3f vector150;
	vector3f vector15c;
	byte unknown168[0x180 - 0x168];
	vector3f vector180;
};

struct s_player_motion_control
{
	byte unknown00[0x28];
	vector3f vector28;
	vector3f vector34;
	vector3f vector40;
	byte unknown4c[0x7c - 0x4c];
};

struct s_unit_state_c6ef0;
void function_c6ef0(s_unit_state_c6ef0 *state);
void function_c6de0(long object_index, void *control);

// @retail 0x150790
void function_150790(long unit_index)
{
	s_player_motion_control control;
	s_player_motion_unit *unit = (s_player_motion_unit *)tail_object_get(g_4e0300, unit_index);
	function_c6ef0((s_unit_state_c6ef0 *)&control);
	control.vector28 = unit->vector150;
	control.vector34 = unit->vector15c;
	control.vector40 = unit->vector180;
	function_c6de0(unit_index, &control);
}

struct s_player_target_object
{
	byte unknown00[0x30];
	point3f position;
	real radius;
	byte unknown40[0x168 - 0x40];
	vector3f direction;
};

void function_cafc0(long unit_index, point3f *position);
bool function_1078f0(long control_index, vector3f const *direction);
bool function_107870(long device_index);

// @retail 0x1516c0
void function_1516c0(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_tail_player *player = tail_player_get(*player_reference);
	s_player_target_object *unit = (s_player_target_object *)tail_object_get(g_4e0300, player->unit_index);
	s_player_target_object *object = (s_player_target_object *)tail_object_get(g_4e0300, object_index);
	point3f eye;
	function_cafc0(player->unit_index, &eye);
	if (function_11e5e0(&eye, &unit->direction, &object->position, object->radius) &&
		function_1078f0(object_index, &unit->direction) && function_107870(object_index))
	{
		s_target_candidate candidate;
		memset(&candidate, 0, sizeof(candidate));
		candidate.priority = 3;
		candidate.object_index = object_index;
		function_151320(*player_reference, &candidate, *best_reference);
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
	long field_14c;
};

struct s_player_pickup_definition
{
	byte unknown00[0x290];
	short type;
};

bool __stdcall function_cd7b0(long unit_index, long weapon_index, bool *modes);

/* two of the four answers of 0xcd7b0 */
struct s_pickup_hands
{
	bool primary;
	bool secondary;
};

// @retail 0x151780
void function_151780(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_tail_player *player = tail_player_get(*player_reference);
	s_player_target_object *unit = (s_player_target_object *)tail_object_get(g_4e0300, player->unit_index);
	s_player_pickup_object *object = (s_player_pickup_object *)tail_object_get(g_4e0300, object_index);
	s_player_pickup_definition *definition = (s_player_pickup_definition *)g_4e3b44[object->definition_index & 0xffff].bytes;
	bool special = definition->type != 0;
	real radius = unit->radius + (special ? 0.1f : 0.0f) + 0.3f;
	if (!(object->flags & 1) && object->field_14c != player->unit_index)
	{
		vector3f delta;
		vector3d_from_points3d(&unit->position, &object->position, &delta);
		real distance = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
		s_pickup_hands hands[2];
		if (distance < radius * radius && function_cd7b0(player->unit_index, object_index, &hands[0].primary))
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
			function_151320(*player_reference, &candidate, *best_reference);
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

extern byte g_4cf77b;

class c_class_6a600;
void function_69580(c_class_6a600 *world, long player_index);
void function_b7360(long object_index);
void player_control_set_unit(long user_index, long unit_index);
void function_1682bf(long unit_index, long user_index, long character_index);
void function_157de0(long player_index);

// @retail 0x152df0
void function_152df0(long player_index)
{
	long const *player_reference = &player_index;
	s_tail_player *player = tail_player_get(*player_reference);
	long unit_index = player->unit_index;
	if (unit_index != NONE)
	{
		s_player_removed_unit *unit = (s_player_removed_unit *)tail_object_get(g_4e0300, unit_index);
		word *flags = &unit->flags;
		*flags |= 0x400;
		function_b7360(unit_index);
	}
	if (g_4e6948->mode == 4)
	{
		struct
		{
			s_player_removed_unit *unit;
			s_type_f1af8e iterator;
		} state;
		state.iterator.signature = 0x86868686;
		state.iterator.type_mask = 3;
		state.iterator.flags = 0;
		state.iterator.index = 0;
		state.iterator.object_index = NONE;
		while ((state.unit = (s_player_removed_unit *)function_baeb0(&state.iterator)) != 0)
		{
			if (state.unit->player_index == *player_reference)
				state.unit->player_index = NONE;
		}
	}
	function_14cad0(*player_reference, NONE);
	player->previous_unit_index = NONE;
	/* read through its address: retail loads the flag after the previous_unit_index store */
	if (*(byte const *)&g_4cf770 && !g_4cf77b)
		function_69580((c_class_6a600 *)g_4cf77c, *player_reference);
	player->machine_index = NONE;
	memset(player->machine_address, 0, sizeof(player->machine_address));
	player->machine_user = NONE;
	player->machine_controller = NONE;
	s_tail_player *local_player = tail_player_get(*player_reference);
	if (local_player->local_index != NONE)
	{
		player_control_set_unit(local_player->local_index, NONE);
		function_1682bf(NONE, local_player->local_index, NONE);
		s_player_census_counts *globals = (s_player_census_counts *)g_4e8c20;
		globals->users[local_player->local_index] = NONE;
		globals->user_count--;
		local_player->local_index = NONE;
	}
	s_tail_player *controller_player = tail_player_get(*player_reference);
	if (controller_player->controller_index != NONE)
	{
		s_player_census_counts *globals = (s_player_census_counts *)g_4e8c20;
		globals->controllers[controller_player->controller_index] = NONE;
		globals->controller_count--;
		controller_player->controller_index = NONE;
	}
	player->flags |= 2;
	player->leave_time = g_510c54->game_time;
	player->flags &= ~1;
	((s_player_census_counts *)g_4e8c20)->count--;
	function_157de0(*player_reference);
}

struct s_player_target_unit
{
	byte unknown00[0x30];
	point3f position;
	real radius;
	byte unknown40[0x10a - 0x40];
	word flag0 : 1;
	word flag1 : 1;
	word flag2 : 1;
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
	word flag348_6 : 1;
	word : 9;
};

__declspec(noinline) bool function_f5dc0(long object_index);
bool function_cc0c0(long unit_index);
short __stdcall function_c8ef0(long unit_index, long object_index, long *target_index, short *seat_index);

void function_151430(long object_index, long player_index, s_target_candidate *best);

static __forceinline void player_object_target_candidate_evaluate(long object_index, long player_index, s_target_candidate *best)
{
	long const *player_reference = &player_index;
	s_target_candidate *const *best_reference = &best;
	s_tail_player *player = tail_player_get(*player_reference);
	s_player_target_unit *object = (s_player_target_unit *)tail_object_get(g_4e0300, object_index);
	if (!TEST_FIELD_BIT(object->flag2))
	{
		if (!function_f5dc0(object_index))
		{
			long unit_index = player->unit_index;
			if (!function_cc0c0(unit_index) && !(player->flags & 0x800))
			{
				long target_index = NONE;
				long seat_index = NONE;
				short type = function_c8ef0(unit_index, object_index, &target_index, (short *)&seat_index);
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
					function_151320(*player_reference, &candidate, *best_reference);
				}
			}
		}
		else if (player->unit_index != NONE)
		{
			s_player_target_unit *unit = (s_player_target_unit *)tail_object_get(g_4e0300, player->unit_index);
			if (!TEST_FIELD_BIT(object->flag348_6) && object->parent_index == NONE)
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
					function_151320(*player_reference, &candidate, *best_reference);
				}
			}
		}
	}
}

// @retail 0x151430
void function_151430(long object_index, long player_index, s_target_candidate *best)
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
/* copies each player's traits into the transfer options: the alternate traits when the scenario's first
   entry asks for them, then the unit's three weapons and its grenades */
// @retail 0x152660
void function_152660(s_tail_transfer_options *options)
{
	bool alternate = false;
	for (long i = 0; i < 16; i++)
		memcpy(options->players[i].traits, ((s_tail_options *)g_4e6948)->players[i].traits, sizeof(options->players[i].traits));
	s_tail_scenario *scenario = (s_tail_scenario *)g_4e0350;
	if (scenario->entry_count > 0 && scenario->entries[0].value2c == 1)
		alternate = true;
	s_player_iterator iterator;
	iterator.data = g_4e8c24;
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
				s_tail_transfer_unit *unit = (s_tail_transfer_unit *)tail_object_get(g_4e0300, unit_index);
				long primary = NONE;
				long secondary = NONE;
				long other = NONE;
				if (unit->seat_index != NONE)
				{
					for (long selection = 0; selection < 2; selection++)
					{
						long now = g_510c54->game_time;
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
					other = function_cbe60(unit_index);
				}
				if (primary != NONE)
					function_152580(primary, &traits->weapons[0]);
				else
					traits->weapons[0].value0 = 0;
				if (secondary != NONE)
					function_152580(secondary, &traits->weapons[2]);
				else
					traits->weapons[2].value0 = 0;
				if (other != NONE)
					function_152580(other, &traits->weapons[1]);
				else
					traits->weapons[1].value0 = 0;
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
	s_player_pickup_object *weapon = (s_player_pickup_object *)tail_object_get(g_4e0300, weapon_index);
	return ((s_player_weapon_definition *)tags[weapon->definition_index & 0xffff].bytes)->flags;
}

long function_cbd50(long unit_index, short weapon_index);
bool function_101640(long weapon_index);

// @retail 0x1509e0
void function_1509e0(long player_index, long weapon_index, bool *modes)
{
	s_tail_player *player = tail_player_get(player_index);
	s_player_pickup_unit *unit = (s_player_pickup_unit *)tail_object_get(g_4e0300, player->unit_index);
	long held[2];
	long pending[2];
	long count = 0;
	for (long hand = 0; hand < 2; hand++)
	{
		held[hand] = unit_weapon_in_slot(unit_weapon_view_get(player->unit_index), ((s_player_pickup_unit *)tail_object_get(g_4e0300, player->unit_index))->held_slots[hand]);
		pending[hand] = unit_weapon_in_slot(unit_weapon_view_get(player->unit_index), ((s_player_pickup_unit *)tail_object_get(g_4e0300, player->unit_index))->pending_slots[hand]);
		if (held[hand] != NONE && (bool)((player_weapon_flags(g_4e3b44, held[hand]) >> 3) & 1))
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
		if (held_weapon != NONE && !(bool)((player_weapon_flags(g_4e3b44, held_weapon) >> 4) & 1))
		{
			if (!function_101640(weapon_index) || held_weapon != held[1] || held_weapon != pending[1])
				count++;
		}
	}
	if (count >= 2)
	{
		for (long hand = 0; hand < 2; hand++)
		{
			if (hand == 1)
			{
				if (held[hand] != NONE && !(bool)((player_weapon_flags(g_4e3b44, held[hand]) >> 4) & 1))
					modes[hand] = false;
			}
			else if (!(bool)((player_weapon_flags(g_4e3b44, weapon_index) >> 4) & 1))
			{
				modes[hand] = false;
				if (held[hand] != NONE && (bool)((player_weapon_flags(g_4e3b44, held[hand]) >> 4) & 1))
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
	return function_e6900(unit_index, &request);
}

void function_a90e0(long first, long second);
void function_a9030(long index, short slot);
void function_a8f80(long index, short slot);
bool __stdcall function_cd4e0(long unit_index, short hand, bool flag);
struct s_16e150_bits;
void function_16de20(short index, s_16e150_bits const *table, dword *output);

// @retail 0x151c10
bool function_151c10(long player_index, s_target_candidate *candidate)
{
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	if (candidate->priority == 8 && function_1518f0(candidate, 2))
	{
		if (g_4e6948->mode == 4)
			function_a90e0(player->unit_index, candidate->object_index);
		else
		{
			s_unit_request request;
			request.type = 0x21;
			*(long *)request.arguments = player->unit_index;
			function_e6900(candidate->object_index, &request);
		}
		result = true;
	}
	return result;
}

// score 5 (was 5): the lookup reads the unit index again through the player getter, which gives every register of
// retail's; left is the first player address, `mov edx, [edx + 0x44] ... add edx, eax` where retail has
// `add eax, [edx + 0x44]; mov edx, eax` (the getter's sum is a shared temp). Earlier first lines: 5 (was 17); 17 (was 17).
// MiniMax C (11-06): no new form, no lower score; the unit index still lands in ESI where retail keeps it in EDI and the object table pointer lands in EDI where retail keeps ESI.
// MiniMax D (11-06): no new form, no lower score (17): the unit index still lands in esi where retail keeps it in
// edi and the object table pointer lands in edi where retail keeps esi; this round a read-only player, a read-only
// pickup unit, a byte, bool or short hand, the hand before the unit index test, the unit index in a local, the two
// slot tests nested, the else branch as an else-if, the mode comparison reversed, the mode in a local and the
// globals in a local all give 17, and the hand as a byte, bool or short and the unit index local give 44, 44, 38
// and 46.
// MiniMax B (11-06): no new form, no lower score; the whole body agrees with retail except the two
// callee-saved registers: retail keeps the unit index in EDI and the object table in ESI, this build
// keeps the index in ESI and the table in EDI, and the held-slot byte moves with them.
// MiniMax A (11-04, run 45): no new form, no lower score (17); the unit index still swaps registers with the object table.
// MiniMax H (11-04): no new form, no lower score; the unit index and the object table still swap registers.
// MiniMax E (11-05): no new form, no lower score; the unit index still lands in esi where retail keeps it in
// edi, and the object table pointer lands in edi where retail keeps esi.
// Logic and structure match; only the callee-saved registers differ: retail keeps player->unit_index in
// edi and the object data pointer in esi, this build uses esi and edi. Tried (scores): unit_index in a local
// (45), `hand` before the unit_index test (27), unit before hand (20), the held-weapon test through an
// inline helper (17), `short` hand (38), `long` slot (38), `!primary` inline in the index (44).
// Permuter (25 min on r654): best 12, only with a volatile read of the unit index; not kept.
// F352: Complete rejection returns / sole-exit rejection / exhaustive outcomes / retained-false
// dispatch outcomes, saved player receiver: 50/35/48/78; existing lookup at every player
// field: 46/46/46/71. All restored; saved unit/table EDI/ESI still reversed.
// M337: Returned availability owns unit and held-slot admission; bool/byte/short/long
// states with the original short slot [48, 68, 85, 80]; native signed-byte slot [46, 66, 81, 76].
// All restored; the saved unit-index and table/slot registers remain exchanged.
// Round 51 (m3 lane 15): mode arms swapped 27; `primary ? 0 : 1` hand 17; result declared before the player 35;
// e68c0 code from hand 60; unit index local inside the dispatch block 17; dispatch outcome in its own success flag
// copied to result (0x152bf0's matching form) 17. Diagnostic: 1-8 unused entry locals 17 each (not symbol numbering).
// Round 104: unit declared at entry 17; slot declared at entry 17; unit then result before player 35;
// read-only player/unit receivers 17 each; nested slot/weapon tests 17; held-slot array pointer 17;
// weapons array pointer 17. NOT kept: no byte match or gain; original body restored, EDI/ESI still exchanged.
// Round 359: byte result 44; signed-byte result 44; short result 60; long result 57; dispatch
// outcome accumulated 17; dispatch test sets success 67; weapon snapshot in valid-slot scope 17;
// unavailability result 67. NOT kept: no qualifying byte match or gain; original body restored.
// Round 78 (m3 lane 11, fast): a pool copy `s_record_pool *objects = g_4e0300;` declared first for the unit lookup 17; the
// player read at each use (no player local) 46 (the player index moves to EDX); the unit lookup written in place at both reads
// 17; the slot read in place through the pool copy and the weapon read through the global 17; the player at each use plus the
// pool copy 46.
// Round 172 (m3 lane 5, fast): the slot-to-weapon test through the existing 0xcbd50
// (`function_cbd50(player->unit_index, <fresh unit>->held_slots[hand]) != NONE`) 17 (identical code), with the `unit`
// local or the result in a named weapon local 17 (identical); `result = true` before the a9030 call 59 (146 bytes);
// `dword` hand 17 (identical); `unsigned short` hand 38 (139 bytes, movzx where the short hand has movsx); the held
// slot read at each use (no slot local) 42 (137 bytes). Diagnostics, reverted: with no unit-index use in either arm
// the table/slot web takes ESI (40), so in our build the unit index outranks it for ESI; one use removed from either
// arm 30/31, an extra slot use 45, an extra unit-index use 42, integer no-op tuples at the player lookup (`* 1`, `+
// 0`, `^ 0`, identity inline, identical code), volatile global reads at entry / after the player lookup 57/54 and the
// player index kept to the end 60 never move the pair, so reference counts do not decide it; the integer no-op probes
// fold before allocation, so tuple phase is untested (only one-step volatile probes, which did not flip it).
// Round 153 (m3 lane 7, fast): `primary == false` hand 17 (same code); the weapon read into a local by a ternary on the
// slot 17 (same code); the slot declared at function scope 17 (same code); `(short)hand` at the 0xa9030 call 17 (same
// code); the hand declared ahead of the result 48 (140 bytes). Re-measured: the unit index in a local declared after
// the result 46 (the player index then arrives in EDX), the unit index local inside the dispatch block 17, the mode
// arms swapped 27. Sibling 0x151aa0's retail passes its hand to 0xa8f80 in EBX, so EBX for the hand here is the
// callee's parameter register; only the ESI/EDI pair (unit index against table and slot) is open. A unit index local
// declared inside the tested block (first, or after the hand) and used for the lookup and both calls 17 (same code);
// used for the lookup only, the calls reading the field, 17 (same code).
// M3 lane 16 r117 (fast with 0x152bf0): LEAD, the unit lookup reading the index through the getter again
// (`tail_object_get(g_4e0300, tail_player_get(player_index)->unit_index)`, a hand reload, match-only) 5: every register is
// retail's (the second unit-index read merges late); left is the player address: that getter's `g_4e8c24->data` load is
// shared in EDX (`mov edx, [edx + 0x44] ... add edx, eax`) where retail folds it (`add eax, [edx + 0x44]; mov edx, eax`), so
// retail's second path does not go through the player table. On that lead: the player address written out 5, the second
// read written out 5, a const player 5, a unit-index local for the two calls 5, 0x151aa0's weapon snapshot in the slot test
// 5, both together and with an object header array local 5 each, the result declared first 27 (137 B), the hand after the
// unit 13, both calls through the getter too 46, an inline helper taking the player index 5 (one taking the player pointer
// 17: copied early); permuter (52 tries) 5. Also: the test through the getter with the player fetched inside 26 (137 B, the
// parameter in EDX), the test through the getter with the player local kept 27 (138 B), the unit fetched ahead of the test
// 27, a `long const &` unit index for every use 25 (137 B), only the calls through the getter 41 (142 B), only 0xa9030's 57
// (143 B), an object header array local 17 (same code).
// M3 lane 2 r86 (fast): the unit lookup through an index-only object getter that reads the object pool itself 17; the
// unit test held in a named bool 17; a unit-index local declared after the slot tests for the two calls 17; the test read
// through a `long const *` to the unit-index field 17; the lookup read through that pointer 17 (all the same code: a
// field pointer or local copy merges as early as the plain read). On the getter-reload lead: the second read as the
// player table's array element 5; 0 to 7 unused locals 5 each (the player add's operand order, retail index + data,
// lead data + index, does not follow the symbol count; it follows whether the player address is a shared temp).
// Round 91 (m3 lane 15, fast): the whole body in a forceinline helper taking the player pointer 17 (diagnostic, same
// code); the player getter written as a byte offset (`data + (index & 0xffff) * sizeof`) alone 17 (0x151aa0 43), with
// the getter reload of the unit index 5 (the player address still `mov edx, [edx + 0x44] ... add edx, eax`); the
// definition moved to the end of the file 17; the unit looked up in place at both uses, no unit local, 17.
// Diagnostic: a probe global store of 0, 1, -1 or 4 at entry leaves the unit index in ESI.
// M3 lane 16 r126 (fast with 0x14f820): the e68c0 code named before the mode test 17 (same code); the hand written as
// `!primary` at both uses (no hand local) 44 (143 B); the slot assigned inside the slot test 17 (same code); the e68c0 arm
// as an early return with the a9030 arm falling through 36; the a9030 arm returning true directly 27. Diagnostic: the
// `register` keyword on the slot 17 (ignored). Both of 0x14f820's retail calls are inlined in our build, with the
// getter-reload lead as well (0x14f820 2742 B there).
// M3 lane 7 r173 (fast, control 17): retail keeps the player in EDX untouched until the lookup's `mov edx, edi`, which
// reads as a second `player->unit_index` load merged only after allocation (the getter-reload lead's mechanism). Forms
// that might defer the merge without a second getter: the lookup's argument read as `*(dword *)&player->unit_index` 17;
// the object getter `__forceinline` (file-wide) 17; the player getter `__forceinline` 17, with the getter reload 5 (the
// player address still `mov edx, [edx + 0x44] ... add edx, eax`); the unit read by byte offsets (`*(char *)(unit + hand
// + 0x212)`, `((long *)(unit + 0x218))[slot]`) 17; a unit-index local for the test and both calls with the lookup
// reading `player->unit_index` 17; an object getter taking the index as `long const &` at the lookup 17; the lookup's
// argument as `*(long *)((byte *)player + 0x2c)` 17 (all the same code: each read merges as early as the plain one).
// M3 lane 10 r117 (fast): diagnostic, the lookup reading another player field (a separate load through the same player
// pointer) gives every retail register with retail's player address (13, only the changed field), so retail's lookup
// read is a load through the player pointer kept apart from the test's read; NONE, mode and code constants changed one
// at a time and either call's unit-index use removed never flip the pair. Forms: the slot read through the lookup in
// place with the weapon through the unit local (0xa9030's split) 17, the reverse 17; a second player pointer from the
// getter for the lookup, at the top, after the result or in the block, 5/5/5 (the getter-reload code); a plain or const
// copy of the player pointer, or a `long const &` to the field, for the lookup 17/17/17; test, lookup and call reads
// each through the player pointer or the getter in place, with the result before or after the player (14 forms), best
// 5 (lookup through the getter), the rest 26-68; the player fetched again ahead of the lookup 26 (parameter in EDX).
// M3 lane 6 r192 (fast with 0x152bf0), the lookup's unit-index read only: as `*(word const *)&player->unit_index` 38, every
// register retail's with retail's player address, left `movzx edx, di` for `mov edx, edi; and edx, 0xffff` (a narrow read
// stays a separate load until after allocation); `(word)` and `(short)` conversions 38/38 (same code); full-width reads as
// `(long)*(void *const *)&`, `*(unsigned long const *)&`, `*(int const *)&`, `*(&player->previous_unit_index - 1)` and
// `(&player->unit_index)[0]` 17 each (merged early); `(word)tail_player_get(player_index)->unit_index` 43.
// M3 lane 16 r138 (fast; control 17): the weapon test as `(slot == NONE ? NONE : unit->weapons[slot]) != NONE` 17; the
// unit through the shared unit_weapon_view_get with unit_weapon_in_slot(unit, (&unit->current_weapon_index)[hand]) 17;
// the mode test through the existing function_138880() 17 (inlined here, same code); the e68c0 code from the hand
// (`hand ? 0x13 : 9`) 60 (148 B); a forceinline hand-weapon helper taking the unit index and hand (lookup, slot and
// NONE-default weapon inside) 17 (all the same code). Re-measured: the getter-reload lead 5 (player address still
// `mov edx, [edx + 0x44] ... add edx, eax`).
// M3 lane 6 r201 (fast with 0x152bf0; control 17), forms that might keep the lookup's unit-index read apart from the
// test's until after allocation: the hand through an inline routine writing an out-parameter 17; an object getter that
// masks its own index parameter (`object_index &= 0xffff;`) 17; the slot and weapon through an inline routine writing a
// weapon out-parameter 17; the lookup's index through an inline routine writing an out-parameter 17; the index as an
// unsigned 16-bit bit-field view of the field 17, a signed one 38; as a truncated 64-bit read 17; as a one-member
// aggregate copied from the field 17; as a `memcpy` of the field into a local 17 (every 17 the same code: each is
// folded into the plain read before allocation); the unit through a getter returning NULL for NONE with the block
// under `if (unit)` 52 (144 B).
// M3 lane 12 r152 (fast with 0x152bf0; control 17): `s_tail_player *const &kept = player;` ahead of or after the result
// with the lookup reading `kept->unit_index` 17/17; the unit pointer bound to a `*const &` for the slot and weapon reads 17;
// the slot test through a `short const &` 17 (all the same code); a redundant `result = false;` at the top of the tested
// block 33 (140 B).
// The 5 form now on main (was 17), with stand-in SDK headers: the unit index passed to the object lookup is read again through
// `tail_player_get(player_index)`. That read is not folded into the test's, so the index is a register value of its
// own and the object table gets esi as in retail. Left: the first player address is formed as
// `mov edx, [edx + 0x44] ... add edx, eax` where retail has `add eax, [edx + 0x44]; mov edx, eax`.
// M3 lane 4 r232 (fast; control 5). Forms that drop the second getter call fall back to 17 with ESI/EDI exchanged: a
// block-local copy of the unit index bound by `long const &` for the lookup 17; a second player pointer bound by
// `*const &` 17; the lookup's read as `*(long *)((dword)player + 0x2c)` 17; an object-index local written through a
// `long &` in two steps 17; an entry local bound by `long const &` with the test and calls on the local and the lookup on
// the reference 46, the other way round 46. Second reads that keep the getter's sum shared stay at 5 with the same code:
// integer arithmetic with the index term first 5; the field offset folded into the index term 5; a players-array local
// for the player and the second read 5; an absolute-index local shared by both lookups 5; a block-local copy of the pool
// pointer 5. The second getter's index as `(word)player_index` 65 (151 B): an address whose tree differs stays a real
// second load, so the late merge needs the same tree and the shared sum comes with it.
// With stand-in SDK headers, 17 -> 5: the unit index passed to the object lookup is read again through
// M3 lane 15 r117 (fast with 0x151aa0; file control 5, 0x151aa0 43): the player getter written index-first
// (`(index & 0xffff) + (s_tail_player *)data`, file-wide) 5 (same code); the test through the getter with the player
// local declared in the block 26 (137 B); the unit lookup ahead of `hand` 13; guard-clause returns in place of the
// result local 44 (140 B); `NONE != player->unit_index` 5; `NONE != slot && NONE != unit->weapons[slot]` 5 (same code).
// Matched 0x151c10 and 0x151940 open the same way and fold the data load into the add; here the getter reload gives the
// data two uses at code generation, so it is loaded into EDX first.
// M3 lane 16 r163 (fast with 0x152bf0, MATCH; control 5): the lookup's index as a narrow read through the player with an
// explicit `& 0xffff` 38 (the entry is retail's; left `movzx edx, di`); a pool copy local for the first player address
// 5 (same code); the hand as `primary ? 0 : 1` 5 (same code); the getter-reload read narrowed (`*(word const *)&` of the
// getter's field) 43; the test through the getter with the lookup through the player 27 (138 B, a repeat).
// M3 lane 2 r123 (fast; control 5): the player bound as `s_tail_player *const &` to the getter's result 17 (plain reads)
// and 5 (with the getter reload, same code); the player as an `s_tail_player &` 17, with the getter reload 5 (same code);
// the first player address in the byte-offset spelling with the typed getter reload 5, the reverse 5, the reload as a
// byte-offset `long` read of +0x2c 5 (all the same code). Diagnostics, reverted at once: a compiler barrier intrinsic
// between the test and the lookup on the plain-read form 44 (139 B: retail's `add eax, [edx + 0x44]; mov edx, eax`
// opening returns, so retail keeps the player live for a second read, but here the two reads are never merged and the
// unit index takes ESI); a call of the existing empty 0x175f40 at the same place 17 (expanded to nothing before the
// early merge, same code as the plain read).
// M3 lane 14 r133 (fast with 0x151aa0, 43 each time; control 5): the first player as the array element
// `&((s_tail_player *)data)[index & 0xffff]` with the lookup's read through the getter 5 (same code); the slot and weapon
// test through an inline helper taking the unit index as `long const &` 17; on the 17 form `short hand = primary ? 0 : 1`
// 38 (139 B); the e68c0 arm as `if (call) result = true;` 65 (150 B); the lookup's getter assigned back into the player
// pointer inside the call argument 26 (137 B).
// M3 lane 1 r144 (fast; control 5, the plain-read form 17 with retail's opening `add eax, [edx + 0x44]; mov edx, eax`, so
// only the ESI/EDI pair is open there): the getter reload with the index masked twice 5 (same code); the unit fetched
// ahead of the hand with the mode arms negated and swapped 30; a unit-index local for the test and calls with the lookup
// reading the field, result declared first 35 (138 B); the plain-read lookup index masked again at the call 17 (same
// code); the unit index read through the getter into a local for the test and calls with the lookup through the getter
// again, no player local 46. Diagnostic: both of 0x14f820's calls kept out of line (an inline-depth pragma pair around
// them, reverted) 17, so our build's inlining of this function into 0x14f820 does not set the pair.
// M3 lane 14 r139 (H2M_FAST with 0x151aa0 and 0x152bf0; control 5, the plain-read form 17): on the plain-read form the
// lookup inside a conditional expression that repeats the unit test (`unit = index != NONE ? lookup : NULL`) 17; the
// lookup's index read through the address of the player local (`(*player_reference)->unit_index`) 17; an object getter
// taking its handle as a const reference of another integer type (a converted temporary) 17; the lookup's index through
// a const member accessor of the player record 17 (all four the same code as the plain read: each folds into the test's
// read before allocation). On the getter-reload form the first player fetched through a read of the player index
// parameter's own address 55 (144 B: the parameter then arrives on the stack). Diagnostics, reverted: an extra early
// use of the slot on the plain-read form 41 (142 B, the unit index keeps ESI and the slot moves to DX), so the slot's
// use count does not hand it ESI; every read through the getter with no player local re-measured 46 (all four reads
// merge early, the index in ESI): only a mix of the player local and the getter keeps the lookup's read apart. The
// sibling 0x151aa0 is one exchange off in the same way (retail player ESI, hand EDI): in both, retail's registers come
// only when the unit lookup's index read is a value of its own at allocation.
// M3 lane 3 r296 (H2M_FAST with 0x151aa0, 43 each time, and 0x152bf0, MATCH; control 5): diagnostics, not keepable: the
// compiler read/write barrier intrinsic after `result` 48 (142 B), at the head of the tested block 64 (150 B), right after
// the player 49 (142 B). Forms: the unit pointer typed const 5 (same code); `player` assigned again from the getter as
// its own statement ahead of the lookup, the lookup reading `player->unit_index`, 26 (137 B).
// M3 lane 4 r249 (h2m fast with 0x151aa0 and 0x152bf0; 0x151aa0 43, 0x152bf0 MATCH each time; control 5): on the getter-reload
// form the mode read into a `long mode` local 5 (same code); the weapon test as an early `return result;` inside the slot
// test 51 (143 B); `long hand = !primary;` declared at function scope after the result 28; the reload as `[0].unit_index` 5
// (same code); the e68c0 code as `hand ? 0x13 : 9` 54 (146 B).
// M3 lane 1 r157: HELD, a byte match not kept: the unit lookup's index read through a new file-local accessor that
// returns a one-member record by value (a long handle copied from unit_index) matches this function and 0x151aa0 (43) in
// the full check, 0 lost. The same one-member return-record device is held elsewhere for the user's ruling, so the body
// stays as it was.
// M3 lane 13 r145 (h2m fast with 0x152bf0, MATCH each time; control 5): `__assume(player->unit_index != NONE)` at the
// head of the tested block on the plain-read form 17, ahead of the hand 17, on the getter-reload form 5 (folded each
// time); the file's player getter with its data pointer in a local 5 (0x151ea0 then 13), with its result in a local 5;
// a pool copy for the unit lookup declared first 5, after the result 5; the unit lookup ahead of the hand 13 (repeat);
// on the getter-reload form the test and calls through a `long const &` to the field 11 (137 B), through a unit-index
// local re-bound by `long const &` 45. Diagnostic (a compiler barrier, not keepable): a unit-index local for the test
// and calls with a barrier ahead of the lookup's `player->unit_index` gives retail's whole entry (player address
// `add eax, [edx + 0x44]; mov edx, eax`, unit index EDI, object data ESI) at 10 (137 B): the lookup's read stays a real
// `mov edx, [edx + 0x2c]` ahead of the pool loads where retail has the late-merged `mov edx, edi` after them; barrier
// ahead of the hand 12, with the local declared in the block 10. So retail's lookup read is a separate load at
// allocation through the player local itself, not through a recomputed address. Recomputed second reads with
// shallower trees all give the getter-reload code (5, the player address still `mov edx, [edx + 0x44] ... add edx,
// eax`): a players-array local and a masked-index local shared by the player and the reload as `players[index]` 5, as
// `players + index` 5; the index local alone with the global's array at both 5; the index local for the player with the
// getter reload 5; the players local for the player with the getter reload 5.
// M3 lane 16 r181 (h2m fast; control 5): on the plain-read form (17) the code is retail's with only ESI/EDI exchanged
// (unit index against the pool-table/slot web; the opening is retail's there). `result = false;` again at the head of
// the tested block 33 (140 B) plain-read, 5 getter-reload (same code); the unit pointer read through a `const &` 17/5
// (same code each); both dispatch arms reading the unit index again through the getter, lookup plain 41 (142 B); a
// second named player local from the getter for the lookup 5 (the getter-reload code); the unit through the shared
// object getter in place of the file's 17/5 (same code each; 0x151aa0 43, 0x152bf0 MATCH).
// M3 lane 1 r164 (h2m fast with 0x151aa0 and 0x152bf0; control 5): on the plain-read form the allocator ranks the unit
// index 59 (five references once the lookup's read is merged with the test's) and gives it ESI first; the object data
// pointer (90) takes EDX because the player is dead by then, where retail's player stays live into the lookup block
// (its second read merged only after allocation) so the data takes ESI and the index EDI. Forms: the player typed as a
// pointer to const 5 (same code); the hand as a bool 42 (141 B); a second member name overlaying unit_index read for the
// lookup 17 (merged early like the plain read); the lookup and both calls through the getter with the test through the
// player 46; the result declared ahead of the player 27 (137 B).
// M3 lane 2 r160 (fast screen with 0x151aa0, 43 each time, and 0x152bf0, MATCH; control 5, the plain-read form 17). Ledger
// of the plain-read form: the unit index ranks 59 (entry block 32, lookup block 18, each call arm 6, -3 where it is
// live unreferenced) against 42 for the unit pointer and 42 for the slot, so it is coloured first and takes ESI; with
// the lookup's read a load of its own it would rank 32 and the slot would take ESI, as retail. Forms: a file-local
// getter of a player's unit taking the player pointer 17 (merged early); the hand declared ahead of the player at
// function scope with the plain lookup 51 (140 B); the plain lookup with both calls reading the unit index again
// through the player getter 41 (142 B); the plain lookup through a named object-header pointer 17; a unit-index local
// for the test and both calls with the lookup reading the field 17 (the last two the plain-read code).
// M3 lane 16 r200 (fast screen with 0x151aa0, 43 each time, and 0x152bf0, MATCH; control 5). Rank reading: on this body the
// player sum is one value shared by the player and the lookup's reload (live into the lookup block), so it is built in
// EDX; on the plain-read form the sum folds into the player index's own EAX value and the player is a copy (retail's
// opening) while the unit index ranks 59 against the slot's 42. Forms: the file's player getter spelled index-first 5,
// as `&array[index & 0xffff]` 5 (both the same code; 0x1508e0, 0x151940, 0x151c10 and 0x152bf0 stay matched); the guard
// through the getter with the lookup and both call arguments through the player 27 (138 B); the player fetched inside
// the guarded block with the guard through the getter 26 (137 B); the guard and the lookup through the getter with the
// call arguments through the player 64 (150 B).
// M3 lane 14 r167 (H2M_FAST with 0x151aa0, 43 each time, and 0x152bf0, MATCH; control 5): the player address built in
// two steps (`player = data; player += index & 0xffff;`) with the getter reload 5 (same code), with the plain-read
// lookup 17 (the plain-read code); `result` given false in an else arm of each test with no initial value, getter
// reload 49 (139 B), plain read 48 (140 B); 0xa9030's hand as `!primary` with the hand local only for the slot read 42
// (143 B).
// M3 lane 13 r170 (fast with 0x151aa0, 43 each time, and 0x152bf0, MATCH; control 5), on the getter-reload form: the slot
// typed `long` 35; the mode test as `!= 4` with the 0xe68c0 arm first 17; the hand typed `dword` 5 (same code); the
// 0xe68c0 result compared `!= false` 19 (141 B); the hand as `primary ? 0 : 1` 5 (same code). No lower score.
// M3 lane 1 r182 (fast screen with 0x152bf0, MATCH; control 5): a forced-ranking search over 16 single decisions finds
// nothing below 5 (the opening is the shared player sum, not a register choice). On the getter-reload form: the hand as
// `primary ^ 1` 41; as `1 - primary` 17 (139 B); the slot read with `!primary` in place and the hand local only for
// 0xa9030 42 (143 B); the slot and weapon tests nested 5 (same code); the hand declared first at function scope 52
// (141 B). No lower score.
// M3 lane 8 r253 (fast screen with every function of this file; control 5, the plain-read form 17): the file's object
// getter reading its own index parameter through its address, plain-read 17 and getter-reload 5 (the read is folded
// before the early merge either way, and matched 0x1509e0 falls to 349); the two parameters declared in the other
// order with both call lines changed, getter-reload 5 and plain-read 17 (same code; 0x152bf0 MATCH, 0x151aa0 43); the
// player record's unit index typed unsigned, getter-reload 5 and plain-read 17 (same code). No lower score.
// M3 lane 4 r276 (fast screen with 0x151aa0, 43 each time, and 0x152bf0, MATCH; control 5, the plain-read form 17). A
// const reference bound to a converted copy (the form that gave 0x7aec0 its extra candidate, a narrowed byte there)
// folds here when the copy has the field's width; on the plain-read form: the lookup's index through a `dword const &`
// bound to the field, declared in the block after the hand 17, ahead of the hand 17; through a `long const &` bound to
// `(long)(dword)` of the field 17; such a `dword const &` copy at function scope for the test and both calls with the
// lookup reading the field 17; the copy for the lookup and both calls with the test on the field 17 (all five the
// plain-read code); a `word const &` bound to the narrowed index 38 (the narrow read's code, `movzx edx, di`); a
// signed 64-bit copy bound by const reference and truncated at the lookup 90 (167 B, the copy stays in the frame), an
// unsigned one 60 (149 B); a `void *const &` bound to the index cast to a pointer 17 (folded).
// M3 lane 7 r245 (fast screen with 0x151aa0 and 0x152bf0; control 5, the plain-read form 17). Ledger of the plain-read
// form: the unit index ranks 59 (entry block +32, lookup block +18, each call arm +6, -3 unreferenced) over the slot's 42;
// on main the shared player sum is its own candidate (50, entry and lookup blocks), so the index sum is not computed in the
// player index's register and copied as retail does. Forms: the file's object getter indexing by `(word)object_index`, on
// main 43, on the plain-read form 38 (every register retail's, retail's opening: the lookup's read becomes a separate 16-bit
// load merged late into `movzx edx, di` where retail has `mov edx, edi; and edx, 0xffff`; 0x151aa0 64, 0x152bf0 41); the
// player getter indexing by `(word)player_index` 16 (140 B); the player declared bare and assigned after the result 27
// (137 B); the reload as `(&tail_player_get(player_index)->unit_index)[0]` 5 (same code).
// M3 lane 16 r207 (fast screen with 0x152bf0, MATCH; control 5): the lookup's index read through a 32-bit bit-field
// view of the field 17 (merged early: the plain-read code); the hand set by an if/else on `primary`, with the plain
// lookup 17 and with the getter reload 5 (same code each); on the getter-reload form the hand typed `byte` 42 (141 B),
// `short` 35 (139 B), `dword const` 5 (same code). No lower score.
// M3 lane 7 r248 (fast screen with 0x151aa0, 43 each time, 0x152bf0, MATCH, and 0x14f820, 701 at retail's 2740 B each
// time; control 5, the plain-read form 17). Ledger of the plain-read form re-read: the unit index 59 (entry block 4 units
// at 8 candidates, lookup block 2 at 9, each call arm 6, less 3) against 42 for the unit and 42 for the slot (4 units in
// the lookup block, 6 in the weapon block); a tie already goes to the slot, so the lookup block's one read is the whole
// gap. Forms on the plain-read form, 17 each with the plain-read code: the lookup's index through a file-local inline
// accessor returning the field widened to 64 bits and truncated at the call; read through a pointer to an enum type of
// the field's width; the weapon test through the existing 0xcbd50 (re-measured on today's 0x14f820, which keeps both
// calls in every form). The `__unaligned` qualifier on the lookup's read is refused by this compiler (C4235).
// Diagnostics, removed at once: the held handle-record accessor rebuilt three ways on today's main (a plain record
// filled and returned by value, one built by a constructor, the record as the object getter's by-value parameter)
// 17 / 17 / 17: each folds into the plain read, so the held form's exact spelling matters and none of these has it.
// M3 lane 13 r177 (fast screen with 0x151aa0, 43 each time, and 0x152bf0, MATCH; control 5): the lookup's index as
// `player[0].unit_index` 17 (the plain-read code); the getter reload assigned to a second player pointer inside the
// lookup's argument 5 (same code); plain read with the player fetched again after the weapon test for the two calls
// 41 (142 B); the test and both calls through the getter with the player fetched inside the block for the lookup 46;
// the getter reload with the lookup and the slot ahead of the hand 42 (143 B); a `long const` unit index read once
// for the test and the calls with the lookup reading the field 43. No lower score.
// B541: The initial player address still loads the data base separately. Named hand slot 69, primary weapon
// getter 68, per-hand slot to weapon lookup 69, two named weapon paths 68, completed weapon handle 55, eligible
// unit handle 48, completed slot getter 55, completed named-hand lookup 71, named hand on refreshed unit 69,
// player snapshot 89, snapshot for object lookup 127, object header snapshot 75, snapshot for dispatch 133.
// The shared player datum for dispatch, equipment, or both 5/5/5. Its unit field through the
// held player pointer 17. Runtime player stride for all reads, dispatch, or equipment 48/59/69.
// Optional inventory cell 37, from the shared player view 42. Carrying that cell to dispatch
// through the tail, shared, or pool-sized player record 49/49/48. The first add still uses EDX.
// The folded player-base add still differs. Slot/salt admission with a captured unit key scored
// 55, salt-first 54, reconstructing the dispatch key 74, with an independent equipment lookup 92.
// A two-word key copy for admission and lookup scored 67, for lookup and dispatch 86, for
// reconstructed admission and dispatch 58. Full-key admission with a saved header slot scored 48.
// A lookup supplying the owning key and returning occupancy, weapon, slot or cell scored
// 43/43/43/53. Returning the owner with a resolved unit, weapon or cell scored 66/43/38.
// Returning the armed unit and supplying its key scored 51. The player-base add still differs.
// An optional unit header from the held player or the second player lookup scored 49/51.
// An optional header slot scored 46/49, its byte displacement 50/53. Rebuilding the action
// key from the generation and the header address, slot, or displacement scored 119/63/88.
// The folded player-base add still differs.
// The player-array base still loads into EDX before the scaled index is added. Occupied hand after
// validation 66, hand cancelled on rejection 50, numbered action decoded to hand 67, deferred
// numbered action 70, deferred direct hand 52, three-way dispatch kind 94, combined command number
// 76, selected slot distance for direct hand 59, selected slot identity for both routes 89.
// Passing the player with an occupied weapon slot to dispatch scored 50. Reading the equipment's unit key
// through that same player scored 48, passing the admitted unit field to dispatch 75. Clearing the player
// or unit-field pointer on rejection scored 28/32. Carrying the player only to the direct or numbered
// action scored 37/28, or 66/65 with the unit field. The shared player lookup folds the base into EAX but
// puts the unit key in ESI.
// A pool-sized object header from the equipment lookup or the retained player scored 31/17, with the
// weapon-slot accessor 71/79. The retained player folds the base into EAX but takes the unit key in EDX.
// Its accepted unit field for dispatch or for lookup and dispatch scored 63/53, with the pool stride
// 54, also using the slot accessor 96. Reading the hand through a pool-sized header and its weapon
// through a fixed header scored 71, the reverse 93. Letting direct mode set success before its
// call scored 66/66 with two or one player lookups. Choosing the action number before the player
// and using it to select the hand scored 51/45, choosing it after unit admission 39/39.
// Active-slot array copies from the held player or the equipment lookup scored 62/63, named slot pairs 69/73.
// Carried-weapon copies after slot admission scored 101/104, both inventory arrays together 108/110.
// A unit/hand selection for equipment and dispatch, for equipment only, or built at entry scored 17/17/43.
// A unit/primary selection scored 17, unit/request after admission or at entry 39/46, player/hand 17/35.
// Taking the unsigned remainder for the player slot, the held or refreshed unit slot, or both slots scored 5/17/5/17.
// Subtracting the generation base at those same lookups scored 69/44/47/59. The remainder retained either the
// separate player-array load or the exchanged unit and table registers.
// Passing a missing owner as an empty slot to the indexed accessor scored 27/50 with one player
// lookup or 69/80 with two, for explicit or short-circuit action dispatch. Guarding the slot
// before fetching the inventory view gave the same four scores. A nullable inventory view scored
// 70/84 or 73/87. Carrying the admitted unit key to dispatch scored 54/60 by index, 71/74 by view.
// A selected held-slot member for the slot alone, also the direct hand, also the numbered action,
// or both action arguments scored 68/65/63/65 with one owner lookup, 66/65/68/68 with two.
// The 27-point forms fold the player base into EAX but save EBX and ESI before the unit guard.
// With the original unit as recipient, withdrawing it on an empty slot or weapon scored 42 with one or
// two player lookups, also 42 through the slot accessor. Completing the direct or queued action before
// withdrawing the recipient scored 54/62. Rejecting the absent unit before selecting the hand scored
// 49 by the two fields or 50 by the accessor with either lookup. Using the inventory end for an empty
// slot, an empty selected range, or an unoccupied weapon scored 59/59/59 with one player lookup and
// 60/60/61 with two. The one-lookup range forms fold the base into EAX but save the unit key in ESI.
// Native slot and generation members, as halfwords or packed fields, scored 38/17 for slot lookup,
// 56/51 when admitting both parts, 93/84 when assembling the dispatch key, 80/94 for both.
// Retaining the two-part recipient scored 101/94, passing the assembled key into lookup 56/63.
// Recording the released weapon, slot or inventory cell on success scored 76/84, 80/84, 73/81
// with one or two player lookups. Offering each to the action and clearing it on rejection scored
// 77/81, 82/84, 73/77. The native slot folds the player base but zero-extends DI at the equipment lookup.
// Recovering the player's ordinal from its record for the equipment getter, typed array, pool-generated
// handle or occupied-record lookup scored 137/120/159/154. Using the recovered ordinal, typed position
// or regenerated handle for dispatch scored 121/100/207. With a separate/held player lookup, the four-slot
// occupancy mask scored 154/153, visiting the selected inventory ordinal 73/70, the two-hand mask
// 120/121 and visiting the requested hand 79/79. The 70 folds the player base but saves the unit in ESI.
// Returning the unit key or player with the resolved inventory scored 17/43, with the object header 38/53,
// signed active slot 95/95, selected weapon 48/59, occupied cell 49/55, or weapon array and slot 69/74.
// With halfword/packed slot and generation fields, copying the full action key before admission scored
// 48/46, or after admission 42/17. Admitting both parts and using the slot for lookup scored 65/68,
// or using the full lookup key 71/68. A copied action key with the slot read from the player scored
// 38/17. The halfword slot gives the retail player address and EDI unit key but zero-extends DI.
// M3 lane 5 r287 (fast screen with 0x151aa0, 43 each time, and 0x152bf0, MATCH; control 5). Rank reading of the plain-read
// form (17): the unit index ranks 59 (entry block 32, lookup block 18, each call arm 6, -3 where it is live
// unreferenced) against 42 for the unit and the slot; without the lookup-block reference it would rank 41, under both,
// as retail's colouring needs. Read paths (test, lookup, a9030 call, e68c0 call; getter or player pointer): getter,
// getter, player, player 64 (150 B); getter, player, getter, getter 68 (154 B); player, getter, player, getter 54
// (142 B); player, getter, getter, player 54 (142 B); on main's form a `long` slot 35. No lower score.
// The first player address still loads the array base separately. Clearing or constructing a generation-free
// key locally or on return scored 64/72/64/72 with halfwords, 17/17/17/17 with packed fields. Removing
// the generation for both player and unit lookups scored 129/50. A by-value key in the object getter
// scored 38/17 using the halfword/packed slot, 17/17 masking the full key, 43/43 with a captured recipient.
// Returning both native fields for lookup, also for dispatch, or using the slot for lookup and the key for
// dispatch scored 17/17/42 with halfwords, 17/17/17 with packed fields. Binding the pool and unit handle
// after or before admission scored 17/45 locally, 17/44 on return, 17/43 dispatching through the player.
// Removing the stored generation in the object getter by subtraction or masking scored 64/64 with halfwords
// and 44/41 with packed fields. The halfword slot recovers the player address and EDI but zero-extends DI.
// The first player address still takes the array base into EDX. Reading the named player and header
// members from the pool by value scored 88/92/58 with a held player, all reads projected or a captured
// recipient. Borrowing the members scored 103/111 with the held player or recipient. A typed table and
// absolute slot scored 119/92 by value or 74 borrowing every member. Output parameters for the
// captured or independently resolved equipment owner scored 79/128. Choosing hand and request together,
// slot and request together, or resolving direct success before the event scored 59/62, 67/66,
// 131/109 with independent or held equipment lookup. Selecting the pool members at compile time
// scored 81/76/49 by value and 97/55 by reference. Requesting forced inlining for the value, captured value,
// borrowed and output-parameter projections scored 88/58/103/79. From the resolved player and header,
// member arguments scored 82/82 by value and 88/88 by reference with ordinary or explicit inlining.
// Compile-time members on those records scored 62/62 and 69/69. A common fixed-stride record
// getter taking the pool and full handle scored 5/17, or 5/17 taking storage and slot, with
// independent or held equipment lookup.
// M3 lane 4 r306 (fast screen with 0x151aa0, 43 each time, and 0x152bf0, MATCH; control 5, the plain-read form 17). The
// allocation view of main's form: the shared player sum is a candidate of its own, defined by the add itself, so the add
// is built in the player's register; retail's add is built in the index's register and copied, which only a sum used
// once gives. So the lookup's read has to go through the player local and still reach allocation unmerged. Forms that
// fix the read's position late, on the plain-read form: the index as `(&player->unit_index)[which]` with a block-local
// `long which = 0` 17; through an inline accessor taking the player and a constant position 17; through a member-pointer
// local 17 (all three the plain-read code: the constant reaches the read before the early merge). A two-member record
// (this handle and the previous unit's) copied by value out of an accessor 64 (152 B, the copy takes a frame). LEAD,
// HELD, not kept: the lookup's index through an accessor returning by value a two-view overlay of the handle (the full
// value and its two halves, an aggregate copy of the field) matches this function in the screen and in the fast check
// (0x152bf0 MATCH, 0x151aa0 43); only the full value is read, so it is the one-value record device that is the user's
// decision (retail shows no store and reload of the value), held as a patch. Control for the mechanism: the one-member
// record as an aggregate copy of the field matches the same way, the same record filled member by member gives 17, so
// the copy has to be an aggregate one.
// M3 lane 3 r353 (reduced-image screen with 0x152bf0 MATCH each run; control 5, the plain-read form 17). Instruction
// view of the two forms: with one getter call the pool's data load has a single use and folds into a two-address add
// on the index register, which is then copied into the player (retail's head); with the second getter call that load
// is shared first, the shared sum becomes a three-address add on a loaded base, and no later ranking decision changes
// it (a forced-ranking search of 24 single decisions on main's form: none below 5). So retail needs one getter call
// and a lookup read through the player that stays apart from the test's until after allocation. On the plain-read
// body: the lookup's read as an unsigned view of the field 17; the hand set through an inline taking its address,
// ahead of the lookup, 17; the read through a file-scope member pointer 17 (the three the plain-read code: each
// merges early); early returns in place of the result local 42 (140 B); diagnostic: a by-value two-view overlay of
// the handle with only its index half read 38 (the head and EDI are retail's, the lookup zero-extends DI). Body
// unchanged.
// M3 lane 3 r354 (reduced-image screen with 0x152bf0 MATCH and 0x151aa0 43 each run; control 5): on main's getter-reload
// form, the unit through the header's unit_weapon_view_get and the test as `unit_weapon_in_slot(unit,
// (&unit->current_weapon_index)[hand]) != NONE` 5 (same code); the hand computed ahead of the unit-index test 28; the
// slot as `char` 40 (137 B); matched 0x1509e0's slot-test idiom (`unit_weapon_in_slot(unit_weapon_view_get(
// player->unit_index), (pickup unit through the getter reload)->held_slots[hand]) != NONE`) 59 (154 B), with the two
// reads exchanged 88 (165 B). Body unchanged.
// M3 lane 11 r210 (reduced-image screen with 0x151aa0, 43 each run, and 0x152bf0, MATCH; control 5): no hand local, `!primary`
// at the slot read and at the 0xa9030 call, 42 (143 B); the mode test read into a bool right after the hand 5 (same
// code); the 0xe68c0 code named once beside the hand 30 (139 B); hand and code set together by an if/else on `primary`
// 65 (155 B), with the plain-read lookup 67 (155 B). Body unchanged.
// @retail 0x151b80
bool function_151b80(long player_index, bool primary)
{
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	if (player->unit_index != NONE)
	{
		long hand = !primary;
		s_player_pickup_unit *unit = (s_player_pickup_unit *)tail_object_get(g_4e0300, tail_player_get(player_index)->unit_index);
		short slot = unit->held_slots[hand];
		if (slot != NONE && unit->weapons[slot] != NONE)
		{
			if (g_4e6948->mode == 4)
			{
				function_a9030(player->unit_index, hand);
				result = true;
			}
			else
				result = function_e68c0(primary ? 9 : 0x13, player->unit_index);
		}
	}
	return result;
}

// @retail 0x150820
void function_150820(dword *bits, bool local_only)
{
    s_match_globals *table = g_4e0348;
    s_record_pool_iterator iterator;
    iterator.data = g_4e8c24;
    iterator.index = NONE;
    s_tail_player *player;
    while ((player = (s_tail_player *)data_iterator_next_inlined(&iterator)) != 0)
    {
        if (local_only && player->local_index == NONE) continue;
        short cluster = *(short *)player->unknown2a;
        if (cluster != NONE)
        {
            dword cluster_bits[16];
            function_16de20(cluster, (s_16e150_bits const *)table, cluster_bits);
            for (long word_index = ((table->list_count + 31) >> 5) - 1; word_index >= 0; --word_index)
                bits[word_index] |= cluster_bits[word_index];
        }
    }
}

// MiniMax E (11-20): no new form, no lower score (43): the plain body keeps retail's instruction sequence exactly and differs only in the register rotation; the getter reload at the lookup gives retail's registers (player esi, hand edi, unit index edx) but folds the player address into a lea (73), the reload at the unit test gives the same registers at 24 but folds the field address into the lea as well, and a unit-index local inside the block drops the player pointer altogether (77).
// score 43 (was 43): The four-byte frame and 210-byte extent agree. Player and hand occupy the opposite saved registers.
// Earlier score 43 (was 43): The 210-byte extent agrees. The saved player and hand are exchanged between ESI and EDI, and
// Frame and extent agree. The player, hand and first unit handle use different registers.
// Previously noted: The 210-byte extent agrees. The saved player and hand are exchanged between ESI and EDI, and
// the first unit-index load uses ECX instead of EDX.
// Earlier score 43 (was 43): The 210-byte extent still agrees. Retail uses ESI for the player, EDI for the hand and EDX for the unit index. This build assigns those values to EDI, ESI and ECX.
// Earlier score 43 (was 43): a one-step scratch rotation (ours ECX/EAX/EDX where retail has EDX/ECX/EAX) and the player/hand
// ESI/EDI exchange. LEAD (round 209, end of this note): the unit lookup reading the index again through the player
// getter leaves only the player address (aligned 3).
// MiniMax S (11-16): no new form, no lower score (43): the whole difference is still the one register rotation - retail keeps the player record in esi, the hand in edi and the unit index in edx, this build keeps them in edi, esi and ecx - and the two bodies are 210 bytes with the same instruction sequence; the hand's width, the declaration order and the hand test's spelling all leave the rotation where it is.
// MiniMax S (11-15): no new form, no lower score (43): the whole difference is still the one register rotation -
// retail keeps the player record in esi, the hand in edi and the unit index in edx, this build keeps them in edi,
// esi and ecx - and the two bodies are 210 bytes with the same instruction sequence; the hand test writes its result
// into al where retail writes into dl. This round the unit index read into a named local of its own for the test,
// the lookup and the two calls gives 80, the hand computed at entry before the player lookup gives 86 (200 bytes), the
// hand as a bool gives 89 (197 bytes) and the hand declared outside the block and assigned inside leaves the same
// code (43), so all four were restored; no declaration order, hand width or result spelling moves the rotation.
// MiniMax I (11-17): no new form, no lower score (43): the difference is still only the one register rotation - retail
// keeps the player in ESI, the unit index in EDX and the hand in EDI, this build keeps them in EDI, ECX and ESI - and the
// two bodies are 210 bytes with the same instruction sequence; no hand width, declaration order or result spelling tried
// before moves it, and the permuter has found nothing below 43.
// Earlier at 43: player and hand exchanged between ESI and EDI, with the scratch roles rotated (retail unit index
// EDX, primary ECX, hand EAX; ours ECX, EAX, EDX); 0x151b80 shows the same exchange.
// m3 lane 3 r250 (fast with 0x151b80/0xa8f80/0xcd4e0, control 43): `long hand = primary == false;` 43 (same code);
// `bool result;` declared first and assigned after the player lookup 43 (same code); hand passed as `(short)hand` to
// both calls and the modes index 69 (214 B); `long hand = 1; if (primary) hand = 0;` 45 (211 B); the cd4e0 arm as
// `else if (...) { result = true; }` re-measured 47.
// m3 lane 5 r185 (fast with 0x151b80/0xcd7b0/0xa8f80/0xcd4e0, control 43): the hand typed bool 89 (197 bytes); the
// weapon and 0xcd7b0 tests held in a named bool 43 (same code); `result = true;` ahead of the 0xa8f80 call 71 (215
// bytes); the `modes[hand]` test nested under the 0xcd7b0 test 43 (same code). Diagnostic: the names of player and hand
// exchanged 43 (same code: register choice is not name-driven here). A 2100 s fast annealing permuter run (seed 185,
// 175 tries) found none below 43.
// M3 lane 6 r180 (fast): the 0xcd4e0 arm as `else if (function_cd4e0(...)) result = true;` 47; no weapon local (the
// field read at the test and the 0xcd7b0 argument) 43 (same code); a guard return for a NONE unit index 80 (199
// bytes); the weapon as a NONE preset set under `if (slot != NONE)` with one test after 43 (same code); the first two
// together 47.
// MiniMax G (11-14): no new form, no lower score (43): the difference is still only the register rotation - retail keeps
// the player in esi, the hand in edi, the unit index in edx, the policy byte in cl and the scaled object index in ecx,
// this build keeps them in edi, esi, ecx, al and eax - and both bodies are 210 bytes with the same instruction sequence.
// New this round: the object lookup written as a four-byte entry array, ((long *)g_4e0300->data)[(player->unit_index &
// 0xffff) * 3 + 2], keeps the native AND32 mask and the scaled index but still puts the pool in edx and the scaled index
// in eax (43, 210 bytes); the shared player getter as an array index of the player table (43, same code); a pool copy
// declared first for the lookup (43, same code); a unit-index local for the test, the lookup and the call (43, same code);
// the hand as a conditional, a bool copy of the policy byte, a byte modes array and the modes array declared early (43
// each). F393's word ordinal is the only form that recovers every retail role - player esi, unit index edx, hand edi,
// policy byte cl, scaled index ecx - but it replaces the native mov eax, edx; and eax, 0xffff with movzx eax, dx, so the
// body is 206 bytes and scores 64; the 32-bit mask and the word ordinal cannot be combined, as the cast folds the mask
// away. The permuter ran 26 tries over 308 s (0.08 tries/s) and reported nothing better than the baseline 43.
// MiniMax E (11-14): no new form, no lower score (43): the length still matches retail's 210 bytes and every
// difference is the same pairwise register rotation (retail: player esi, hand edi, unit index edx, primary cl,
// sete al; ours: player edi, hand esi, unit index ecx, primary al, sete dl); the permuter ran 625 s over six tries
// and reported no better than the baseline 43, and no source form tried this round moves the rotation.
// MiniMax B (11-13): no new form, no lower score (43): the hand before the result (62), the result before the player (43), the unit pointer before the hand (70), the hand as an int (43) and the hand at the entry (86) all leave the register rotation - retail keeps the player in esi, the unit index in edx and the hand in edi, ours keeps them in edi, ecx and esi.
// MiniMax B (11-14): no new form, no lower score (43); the gap is still the one register rotation (retail keeps
// the player in esi, the hand in edi and the unit index in edx, ours keeps them in edi, esi and ecx) and both
// bodies are 210 bytes; a const player pointer, a unit-index local and the lookup moved above the hand all
// leave the code unchanged or worse.
// MiniMax S (11-11): no new form, no lower score (43): every difference is one clean pairwise register rotation (retail: player esi, hand edi, unit index edx, temp ecx; ours: player edi, hand esi, unit index ecx, temp edx).
// MiniMax D (11-08): the saved roles are exchanged - retail keeps the player record in esi
// MiniMax I (11-10): no new form, no lower score (43); every difference is one clean pairwise register
// rotation (retail: player esi, hand edi, unit index edx, temp ecx; ours: player edi, hand esi, unit index
// ecx, temp edx) and the permuter was killed at its time limit without reporting.
// MiniMax D (11-08): no lower score (43): the saved roles are exchanged - retail keeps the player record in esi
// and the hand in edi, ours keeps the player in edi and the hand in esi, and the unit index stays in ecx where
// retail reuses esi.
// MiniMax B (11-06): no new form, no lower score; the player pointer and the hand still swap ESI and EDI
// and the hand's comparison result still lands in DL where retail's lands in AL, and the unit index is in
// ECX where retail keeps it in EDX.
// MiniMax C (11-06): no new form, no lower score; the player pointer still lands in EDI where retail keeps it in ESI and the hand in ESI where retail keeps EDI.
// MiniMax G (11-06): no new form, no lower score; four ways of deriving the hand (the negation, a
// conditional, an int and a bool) and two declaration orders (the result before the player) all leave
// this body exactly as it was (43, and 89 for the bool hand): the player pointer and the hand still
// swap esi and edi, and the hand's comparison result still lands in dl where retail's lands in al.
// MiniMax D (11-04): no new form, no lower score; retail keeps the player in ESI and the hand in EDI and this
// build swaps them (the unit index takes ECX instead of EDX), and the permuter was killed before it reported.
// the walk found no difference in logic (same stores, calls, argument order, held_slots/weapons
// offsets, mode == 4 byte test, result kept in bl with its stack copy). Only the callee-saved pair is swapped:
// retail keeps the player in esi and the hand in edi (edi pushed late), ours the reverse, and the unit index and the
// `primary` temporary sit in ecx/edx and edx/al instead of edx and cl/eax. Tried: hand declared before the player
// (43), result declared first (43), `primary ? 0 : 1` / `primary == 0` (43), `primary ^ 1` (75), bool hand (89),
// hand after the unit lookup (70), unit_index cached in a local (43), modes declared at the top (43), the weapon and
// mode tests nested (47).
// Permuter (25 min on r654): best 16, only with a volatile read of the unit index and the held slot read as a
// char (a behaviour change); not kept.
// Round 45 (m3 lane 2, fast, base 43): `else if (function_cd4e0(...)) result = true;` 47; `!primary` at each use with
// no hand local 117 (236 bytes); the player fetched at each use 89 (220 bytes); the unit fetched at each use 43
// (same code); hand declared at function scope 43.
// Round 552: guarded command success/direct command/short-circuit result 47/95/87; all admission
// returns 108, absent-unit return 78, branch-owned result 106, success-default result 88, admission
// result before dispatch 101. All original calls, observations and executable body restored.
// NOT kept: no score gain or byte match.
// N345: Isolated player/hand/unit/held-slot/held-weapon/selector/parameter role names
// and the int hand-negation result: all eight 43. Original body and calls restored;
// ESI/EDI player/hand ownership still differs.
// F357: Canonical shared object/header lookup with mutable or read-only
// player/unit receivers: eight 43; existing player/object inline, forced and
// unhinted expansion policies: eight 43. Every other user keeps its score.
// NOT kept: no gain; original helpers, includes, receivers and complete body restored.
// F353: Native hand arm/default producers, original then actual mode/result storage names
// 43/45/45/43/43/45/45/43.
// NOT kept: no gain; original full body/helpers restored.
// Y559: Complementary final failure bool/byte/short/long, conditional then
// guarded command clearing: 85/85/87/89/73/73/87/89. NOT kept: no byte match;
// native ESI player/EDI hand and temporary entry registers remain.
// N345: Isolated player/hand/unit/held-slot/held-weapon/selector/parameter role names
// and the int hand-negation result: all eight 43. Original body and calls restored;
// ESI/EDI player/hand ownership still differs.
// M348: Hand unsigned-long/word/byte/signed-byte 43/81/89/89; positive result
// byte/signed-byte/short/long 92/92/90/91. NOT kept: no byte match;
// native player/hand homes remain. Original body and call tuples restored.
// M350: Immutable captured hand/slot/weapon values, seven subsets: 43 each;
// initialized four-byte mode output 86. Original body and calls restored;
// native ESI player/EDI hand ownership remains.
// F371: Selected-inventory guarded/default/paired/conditional result boundaries
// 43/43/43/43/43; existing complete slot selector without/with slot admission
// and with closed lookup scope 43/43/43. NOT kept: no gain or byte match;
// native player/hand ownership remains. Original body and APIs restored.
// Y567: One-return failed unit/slot/eligibility admissions, seven subsets
// and separately tested complete eligibility: 60/63/60/63/60/63/60/60. Original body restored;
// native player/hand and entry temporary ownership remain.
// P330: Terminal command success accumulated into bool/byte/short/long result,
// bitwise OR 95/97/95/98; logical OR 87/92/90/92. NOT kept: no match,
// changed entry allocation and shorter extent. Original result graph and full body restored.
// F373: Native query-return admission/failure in bool/byte/short/long,
// at the original call boundary: 43/43/43/43/43/43/43/43. NOT kept:
// no byte match; original body restored, player/hand ownership remains.
// F375: Actual selected-mode byte availability/failure after the query, bool/byte/short/long:
// 43/43/43/43/43/43/43/43. NOT kept: no byte match; original body restored.
// Saved player/hand ESI/EDI and entry temporary allocation still differ.
// N368: Selected slot at every use / actual char / int / entry short: 49/49/72/43;
// direct selected-weapon reads with direct/char/int/short slot: 49/49/72/43.
// NOT kept: ties or regressions; original short slot and weapon capture restored.
// Native ESI player/EDI hand and entry temporaries remain exchanged.
// DH372: Isolated mode-success/command-success/actual-command exits, then both success-exit
// pairs 90/86/110/112/110; sole-return common success in bool/byte/long 63/73/91.
// NOT kept: no byte match or gain; original body restored, saved player/hand roles remain.
// P332: Terminal game-mode equality/inequality producers at the original
// observation, bool/byte/short/long: eight 43 at 210 bytes. NOT kept:
// no byte match; original body and calls restored, player/hand homes remain.
// N374: Hand lifetime after slot/slot admission/weapon/query, selected slot
// indexed then conditional on primary: 70/70/70/70/81/82/104/86. Original selector,
// lifetimes and full body restored; NOT kept: unmatched shorter extents
// and native ESI-player/EDI-hand ownership remains.
// F393: Existing player/object getter masked native ordinal long/dword/int/word:
// 43/43/43/85/43/43/43/64. NOT kept: no byte match; original complete body/helpers restored;
// saved player/hand ESI/EDI and entry temporaries remain exchanged.
// Word object ordinal recovers saved roles but replaces native AND32 with MOVZX; 64 at 206/210 bytes.
// DH372: Isolated mode-success/command-success/actual-command exits, then both success-exit
// pairs 90/86/110/112/110; sole-return common success in bool/byte/long 63/73/91.
// NOT kept: no byte match or gain; original body restored, saved player/hand roles remain.
// Round 73 (m3 lane 11, fast): weapon test folded into the slot test as 0x151b80 has it 43; mode arms swapped 72
// (219 bytes); modes declared before the slot 43; weapon index declared with the hand 43; result set before the
// a8f80 call 71 (215 bytes). A dword load/store probe at entry, after the result, before or after the hand and
// before the unit lookup (87/84/81/79) never moves the player/unit-index homes: the swap is not a scratch rotation.
// Round 96 (m3 lane 12, fast): hand as short 81 (217 bytes), as char 89 (197 bytes); hand computed at entry before the player
// lookup 86 (200 bytes); modes declared ahead of the slot test 43 (same code). Diagnostics: `!primary` in place of the hand at the
// modes test 43 (CSE'd, same code), at the a8f80 call 89.
// Round 78 (m3 lane 11, fast): a pool copy declared first for the unit lookup 43; the slot read in place through the pool copy
// and the weapon read through the global, no unit pointer 43; a unit_index local for the test, the lookup and the 0xcd7b0
// argument with player->unit_index after the call 43; the weapon index as `slot != NONE ? unit->weapons[slot] : NONE` 43; the
// hand declared after the unit lookup 70 (207 bytes).
// Round 160 (m3 lane 6, fast over the file's markers with 0x14f820, 0xcd7b0, 0xa8f80 and 0xcd4e0): every difference is one
// rotation of the scratch registers (retail EDX/ECX/EAX for the unit index, the primary byte and the hand where ours has
// ECX/EAX/EDX) plus the ESI/EDI swap; 0x151b80 shows the same swap the other way round. The definition moved next to
// 0x151b80 43 (0x151b80 17, so not a source-order effect); a unit_index local for the test and the lookup 43, at every
// use 80 (203 bytes); the player as the address of the pool element 43; a 600 s permuter run (49 tries) none below 43;
// the weapon from the existing 0xcbd50 with the slot read from a fresh unit lookup (the form that took 0x1509e0 from 254
// to 215) 43.
// T77: Live unit-index field mutable/read-only references and field pointer, entry/guarded
// lifetimes 73/73/73/73/73; real held-slot/weapon array references and selected-weapon field
// reference 43/43/70. NOT kept: no native saved-role equality; original body restored.
// Round 172 (m3 lane 5, fast): the 0xcd7b0 test nested under `if (weapon_index != NONE)` with modes declared there 43
// (identical code). Re-measured: the weapon from 0xcbd50 with the slot read from the `unit` local 43 (identical to
// round 160's fresh-lookup form), `result = function_cd4e0(...)` 95, the initialized modes 86. Diagnostics, reverted:
// volatile reads at entry / after the player lookup 87/84 move neither the scratch rotation nor ESI/EDI; integer
// no-op probes at the player lookup fold away (identical code), so tuple phase is untested. No untried natural form
// is left that compiles differently: the notes above cover declaration orders, hand/slot/result types, result graphs,
// early exits, existing getters, pool copies, lifetimes and the permuter.
// MiniMax G (11-11): no new form, no lower score (43); the difference is a register rotation only - retail keeps
// the player in esi, the unit index in edx and the hand in edi, ours keeps them in edi, ecx and esi, and both
// bodies are 210 bytes; the hand as a conditional expression, the unit index in a local of its own and the modes
// array declared before the unit all leave the code as it was.
// Round 154 (m3 lane 7, fast; 0x151b80 17 each time unless noted). New: `long hand = 1 - primary;` 68; `result =
// result || function_cd4e0(...)` 87 (198 bytes); `result |= function_cd4e0(...)` 95 (193 bytes). Applied to 0x151aa0
// and 0x151b80 together (re-measures here, all listed for 0x151aa0): `primary ? 0 : 1` 43 (0x151b80 17), the result
// declared before the player 43 (0x151b80 35, 138 bytes), a unit_index local for the test and the lookup 43 (0x151b80
// 17). Diagnostic: one to four unused named locals change nothing (43). 0x151b80 shows the same ESI/EDI exchange the
// other way round (retail unit index in EDI, ours ESI). No other untried natural form found: declaration orders,
// hand/slot/result widths and spellings, result graphs, early exits, existing getters, pool copies, lifetimes, joint
// forms with 0x151b80 and permuter runs are all listed above.
// P437: Fixed player/unit receivers and primary/player inputs, separate mode-consumer and
// three-way admission scopes, and complete receiver/input binding graphs: 43 each. NOT kept:
// no native player/hand or scratch-register recovery; original whole body and call tuples restored.
// Round 178 (m3 lane 5, fast with 0x151b80/0x151940/0x151c10/0x14f820 and the callees; control 43, 0x151b80 17): the
// same two pairs are exchanged in both functions (here player/hand in ESI/EDI and slot/unit index in ECX/EDX; in 0x151b80
// slot/unit index in ESI/EDI), and our link-time inliner expands 0x151b80 into 0x14f820 where retail calls it, so retail's
// source is heavier than ours in a way the final code does not show. New forms, each on both functions: an unused middle
// candidate parameter as the family's other members have (the two declarations and two call lines in src/unknown_14b560.cpp
// changed for the trial and put back) 43 / 17 (same code); the unit as a byte pointer with the offsets the matched callees
// 0xa8f80/0xa9030 use 43 / 17 (same code); the held weapon through the existing 0xcbd50 with the slot read through a fresh
// lookup and no unit or slot local, watching 0x14f820 for the expansion, 43 / 17 (same code, 0x14f820 unchanged at 701, 2740
// bytes). Here only: every local declared at the function top and assigned in place, in six orders (player/result/hand/
// unit/slot/weapon/modes, hand first, hand last, unit and slot first, result first, reversed) 43 each (same code).
// Diagnostic, reverted: the unit index read through a dword lvalue at the three call arguments 43 / 17 (same code).
// Flags diagnostic, reverted (the one compiler-setting trial): this file built with /Ob1 leaves both functions as they are
// (43 / 17) and stops the 0x151b80 expansion in 0x14f820 (2636 bytes there against 2740, 775), so the exchange is not an
// effect of that expansion.
// P458: Initial unit/selected-slot presence outcomes, bool/byte/short/long:
// 43/43/43/43/43/43/43/43. NOT kept: native saved player/hand and entry scratch roles not recovered; original complete body restored.
// P495: Public selector char/byte/short/long with bool return 43/43/67/43;
// byte return 43/43/67/43. NOT kept: no byte match or native saved-role recovery;
// original Boolean contract, sole caller declaration, body and callee tuples restored.
// MiniMax B (11-14, run 75): no new form, no lower score (43); the whole difference is still one register rotation - retail keeps the player record
// in esi, the hand in edi and the unit index in edx, this build keeps them in edi, esi and ecx - and both bodies are 210 bytes. The rotation starts at
// the entry block: retail reuses edx (the pool data pointer's register) for the unit index and leaves ecx free for the policy byte, this build reuses
// ecx (the table's register) and takes the policy byte in al; no declaration order, hand width or result form moves it.
// P533: Player ordinal ingress dword/int/unsigned-int/word, Boolean then byte return:
// 43/43/43/84/43/43/43/84. NOT kept: no byte match; full-width mask and native
// saved player/hand roles remain. Original complete body and sole outside declaration restored.
// M3 lane 2 r92 (fast, control 43): the player as a const reference (`s_tail_player const &player`) 43; the unit as a
// const reference 43; the slot as `char const &slot` 49 (207 B); the unit lookup with the index masked into a local and
// the header array in a local first (0xce0c0's helper shape) 43; the hand from one read of `primary` through its address 43.
// P582: Original-site hand/signed held-slot/selected-weapon scalar memcpy, seven
// subsets, then complete scalar memmove: 43/43/43/43/43/43/43/170. NOT kept: no native ESI-player/EDI-hand equality;
// original producers, signed conversions, complete body and game-call tuples restored.
// M3 lane 4 r209 (fast with 0xcd7b0/0x151940/0x14f820/0xa8f80/0xcd4e0, control 43): the mode test through the existing
// `function_138880()` (0x151940's spelling) 48 (208 bytes: the call stays out of line here); the unit as an
// `s_unit_weapon_view *` with the slot weapon through `unit_weapon_in_slot(unit, (&unit->current_weapon_index)[hand])` 43
// (same code); the cd4e0 arm as `result = function_cd4e0(...) || result;` 87 (198 bytes); the unit pointer declared
// ahead of the hand and assigned after it 43 (same code). LEAD, 0x151b80's getter-reload lead (a hand reload,
// match-only): the unit lookup as `tail_object_get(g_4e0300, tail_player_get(player_index)->unit_index)` 73, but only
// 3 aligned rows differ: every register is retail's, left is the player address, `lea esi, [eax + edx]` where retail
// has `add eax, edx; mov esi, eax` (0x151b80's leftover on that lead as well). On it: the reload also at the cd7b0
// argument 18 (212 bytes, aligned 7); the reload only at cd7b0 70; only at the unit test 24 (aligned 10); at the lookup
// and the test 50; the result declared first 73; the unit_weapon_in_slot spelling 73 (same code); the player as a
// pointer to const 73 (same code); the hand computed after the unit lookup 75 (208 bytes). Also the unit test through
// the getter with the player fetched inside the block (0x151b80's 26 form) 18 (212 bytes, aligned 7). Every form on this
// lead turns the player address into a shared temp formed by `lea esi, [eax + edx]`.
// Earlier score 43 (was 43): MiniMax D (11-17): no new form, no lower score (43): the whole difference is still one register
// rotation - retail keeps the player record in esi, the hand in edi and the unit index in edx, this build keeps them in
// edi, esi and ecx - and both bodies are 210 bytes; the rotation starts at the entry block, where retail reuses edx (the
// pool data pointer's register) for the unit index and leaves ecx free for the policy byte, and this build reuses ecx (the
// table's register) and takes the policy byte in al, and no declaration order, hand width or result form in the list moves it.
// shared player pool getter 43; shared player pool getter for separate unit read 73; shared player pool
// getter at both player reads 73; shared ordinal for two player lookups 73; shared record displacement
// for two player lookups 73; direct object header index after separate player read 73; common success
// after dispatch with sole exit 63; common success after dispatch with failure return 106. NOT kept: the
// separate lookups recover those three registers but combine the player-address calculation into LEA and
// Earlier score worse. The shared success paths change the extent and regress. The original body was restored.
// MiniMax A (11-17): no new form tried this round, no lower score (43): a register rotation only (retail keeps the player in esi, the unit index in edx and the hand in edi, this build keeps them in edi, ecx and esi, and the primary byte follows in cl against al); the body, the length (210) and the calls agree.
// M3 lane 16 r136 (fast with 0x151b80/0xcd7b0/0xa8f80/0xcd4e0/0x14f820; control 43, aligned 64 rows): round 209's lead
// re-measured 73 (aligned 3: `lea esi, [eax + edx]` for retail's `add eax, edx; mov esi, eax`); the unit test through the
// getter with the player fetched in the block 18 (212 bytes, aligned 7). New: a unit_index local read through a second
// getter call ahead of / after the player 71 / 73 (208 bytes); the getter returning through a local, as `&players[index
// & 0xffff]`, as a byte offset times the record size, or forceinline 43 each (same code); an inline accessor for the
// player's unit index at every read or at the two late reads 60 (212 bytes), only at the test or only at the lookup 43
// (same code); the player local as `*const` or pointer to const 43 (same code); the body as a plain-inline helper taking
// (player, primary), (player, hand), (player index, primary) or (player reference, primary) 251/245/276/251 (the helper
// stays out of line), forceinline 43 (same code). A 45-form combination screen (the unit index through the player, a
// `long const *` declared after the player, a second getter call at the lookup, or a reference in the block; the hand
// before or after the unit or as `primary ? 0 : 1`; a held-slots or weapons pointer; the late arguments through the
// pointer; modes declared first; the cd4e0 arm as an if): best 73 with aligned 3 (the lead again), nothing lower than
// 43, no match. Every form that makes the player address a shared temp gets retail's registers with `lea`; every form
// that keeps it a plain local gets `add`/`mov` with the player/hand and unit-index/slot registers exchanged.
// Typed and byte base advances, normalized input with getter or typed advance, const indexed player, and unsigned
// player/object slot remainders all score 43. The typed base advance with independent unit lookup scores 73. NOT
// kept: it restores the saved-register roles but still folds the player add and move into LEA.
// Shared post-query unit-index refresh, with mode first, with an index reused from before the
// query (with or without mode first), with two const snapshots, and with the mode test first:
// six at 49. Separate lookup with shared refresh 75, also read through the getter at the
// query 40. NOT kept: the latter gains three, combines the player add and move into LEA,
// and mixes player lookups. The 210-byte starting body and its saved-register exchange remain.
// Full-width unsigned remainder at the object-header ordinal, extraction/parameter domain,
// typed subscript/byte stride and direct/named ordinal: 43 each. The player and hand
// still occupy EDI and ESI instead of ESI and EDI.
// NOT kept: the shared ordinal forms also take the matched pickup caller to 277 in preview.
// Round 264 (m3 lane 3, fast with 0x151b80 17, 0x14f820, 0x151940 and the callees; control 43): the cd4e0 arm as
// `else if (function_cd4e0(...)) result = true;` 47; `result = true;` ahead of the a8f80 call 71 (215 bytes); the mode
// test inverted with the cd4e0 arm first 72 (219 bytes); the hand as `bool` 89 (197 bytes); the hand set to 0 and then
// to 1 under `if (!primary)` 45 (211 bytes). Body unchanged.
// ESI player, EDX unit index and EDI hand still differ. Canonical object header table,
// canonical player displacement/indexed table/read-only displacement with either header
// lookup, and canonical displacement with a direct header read all score 43 at 210 bytes.
// The types and lookup source were restored.
// Two Boolean rows indexed by hand or selected by policy 43/88. Hand-pair field by policy or slot
// ordinal 88/78, post-query pair copy or reference 88/88, first-row reference 43, separate hand
// availability tests 78. NOT kept: neither workspace changes the saved player/hand allocation at
// 210 bytes. The shorter and longer variants regress. The opening body is restored.
// Integer player address converted at lookup 43, Integer player base advanced before conversion 43, Integer
// player address converted after unit admission 43, Integer player address used for every unit index read 43,
// Byte unit-header displacement before typed access 43, Integer unit-header address before typed access 43,
// Integer player address and separate unit-index lookup 73, Integer player and unit-header addresses 43. NOT
// kept: The separated player lookup recovers the saved registers but folds the player address into LEA and raises
// the score. The other seven address forms preserve the original allocation and tie.
// M3 lane 10 r131 (fast with 0x151b80 (17 throughout), 0x151940, 0x151c10, 0x14f820, 0xcd7b0, 0xa8f80, 0xcd4e0; control
// 43). Reading: retail triples the object index into a fresh register (`lea ecx, [eax + eax*2]`) and chains the pool
// base through EAX where ours triples in place and chains the base through EDX; both follow from which scratch
// registers are busy (retail: unit index EDX, primary CL, hand EAX copied to EDI at once), so the entry allocation is
// the one cause. Diagnostic, reverted: the object lookup's mask as 0xfffe 43 with the same registers (the pair is not
// tied by the two identical 0xffff masks). `long hand = !primary;` after the result and ahead of the unit-index test
// 61 (202 B); the lookup's unit index through `s_tail_player *const &owner = player` 43; the hand assigned through a
// reference bound to it 43; the weapon and 0xcd7b0 tests in a named bool read through a const reference 43; the
// held-slot and weapon arrays through named pointers 43 (all four the same code); the unit index through `long const
// &unit_index = player->unit_index` for the lookup and the 0xcd7b0 argument 73 (214 B).
// conditional hand enumerator 43; paired hand enumerator assignments 43; primary hand enumerator default 45;
// secondary hand enumerator default 45; conditional hand enumerator with captured eligibility unit 43; paired
// hand enumerator assignments with captured eligibility unit 43; primary hand enumerator default with captured
// eligibility unit 45; secondary hand enumerator default with captured eligibility unit 45.
// NOT kept: The conditional and paired assignments tie at 43. The explicit defaults add one byte and score 45.
// Sharing the eligibility unit index leaves both results unchanged. The original body is restored.
// Shared table and absolute slot with the player bound before the guard, before the hand,
// after the hand, or after the initial unit read: 32/28/28/71 with either player type.
// Indexed unit reads throughout 74/74, one unit index through the mode query 43/43.
// NOT kept: 32 folds the player address into the unit field address. The 28 forms add a
// unit reload before the query and grow to 213 bytes. The consistent forms tie or regress.
// Local word ordinal 64, word ordinal before hand 64, word ordinal after header table 64, word ordinal with
// captured prequery handle 64, separate admission with word ordinal 67, separate admission with full ordinal 18,
// word ordinal with signed-byte slot 67, separate admission with signed-byte slot 20. NOT kept: The word ordinal
// produces MOVZX. Separate admission restores the saved roles at 18 and 20 and folds the player add and move into
// LEA. It reloads the unit handle. The 18-point form grows to 212 bytes.
// unit-index field pointer 73, unit-index field reference 73, selected query output pointer 43, selected query
// output reference 43, indexed object header pointer 70, indexed object header reference 70, selected query
// output pointer after the call 43, nested query with selected output pointer before the call 43. NOT kept: The
// field aliases fold the unit field address into LEA and leave the saved registers exchanged. The header forms
// lengthen the body and the query output forms tie.
// Direct policy at the slot 93, at both commands 82, at the mode and commands 118, or at both array lookups 87.
// Selected mode as result 95, weapon presence refined into result 101, command-first result 95,
// or shared failure exit after command rejection 63. NOT kept: the best variant grows by nine bytes
// and retains the saved-register exchange.
// Typed player remainder 43, player byte-displacement remainder 43, typed remainder with shared unit index 43, byte
// displacement with shared unit index 43, both typed remainders 43, both byte displacements 43, named typed
// remainder 43, named byte-displacement remainder 43. NOT kept: All eight forms preserve the full-width mask and
// tie at 210 bytes. The player, hand and initial unit index keep their opening registers.
// M3 lane 1 r134 (fast with 0x151b80, 17 throughout; control 43, register-masked aligned 1: the hand's copy into its
// saved register sits ahead of the unit index's mask in retail and behind the `lea` in ours). One to seven dead
// initialised locals 43 each (same code: not a local-symbol-count state); a named unit_index local for the test, the
// lookup and the 0xcd7b0 argument, declared after or ahead of the result, 43 / 43 (same code); a true
// `__assume(player != NULL)` ahead of the result, after it or inside the block 43 each; `__assume(unit != NULL)` after
// the lookup 43; `__assume(hand == 0 || hand == 1)` 43 (all the same code). Reading across the two functions: in both
// the value live from the entry block and the block's own value exchange ESI and EDI against retail, but in opposite
// directions (here retail gives the entry-level player ESI and the hand EDI; in 0x151b80 it gives the entry-level
// unit index EDI and the slot ESI), so no single rule of "first value takes ESI" or of reference counts with one
// weight for nested blocks fits both; the unit index's scratch register (EDX in retail, ECX in ours) moves with it.
// M3 lane 14 r131 (fast with 0x151b80, 5 throughout; control 43): the hand as `short` 81 (217 B); `long const hand` 43
// (same code); a second player local fetched again in the block (`tail_player_get(player_index)`) for the lookup and the
// three call arguments, the guard through the first, 18 (212 B), and the guard through the getter with the player
// local fetched in the block 18 (same code): retail's player ESI / hand EDI / unit index EDX, but the player's add and
// move fold into `lea esi` and the unit index is read again after the guard (match-only lead); a block-local copy of
// the player (`owner = player`) 43 (the copy folds: only a second getter call moves the registers); the re-fetched
// player only for the two late arguments 87 (224 B); the guard, the lookup and the 0xcd7b0 argument through the getter
// with the late arguments through a block player 65 (214 B); the unit index read once through the getter into a named
// local (guard, lookup, 0xcd7b0 argument) with a block player for the late arguments 71 (210 B), with the result
// declared after it or the player fetched ahead of the hand 71/71, the 0xcd7b0 argument through the block player 70.
// Assignment in the admission test for initial unit, player, both, held slot, weapon, both
// inventory indices, unit receiver plus slot, or unit and inventory indices: 43 each.
// NOT kept: All eight tie at 210 bytes and keep the player and hand in the exchanged registers.
// MiniMax G (11-20), NOT kept at review: reading the unit index again through the player getter at the object lookup
// and at the 0xcd7b0 argument scores 18 (was 43) and gives the player ESI and the hand EDI, but it rereads a value the
// player local already holds (kept only with a byte match), so the code is main's. What is left is the player address folded
// into one LEA instead of retail's add and move, the unit index read a second time, and the policy byte in DL.
// M3 lane 11 r140 (H2M_FAST with 0x151b80, 5 throughout; control 43): one fewer use of the hand, to let the player outrank
// it for ESI: `!primary` in place of the hand only at the 0xcd4e0 argument 89 (200 B); only at the held-slot index 43
// (same code: CSE'd with the hand); at the 0xcd4e0 and 0xa8f80 arguments 82 (207 B); at the 0xcd4e0 argument and the
// modes index 89 (200 B); at the held-slot and modes indexes 43 (same code).
// Sequential query and availability result 105, conditional query declaration 43, direct policy output
// selection 88, complementary policy arms 77, command-mode assignment in the test 80, conditional command
// result 95, captured eligibility index with sequential results or conditional declaration 105/43. NOT kept:
// the declaration forms tie at 210 bytes; the other forms regress or change extent.
// MiniMax R (11-20): score 43 (was 43): no new form; the player still takes edi and the hand esi where retail takes the
// player esi and the hand edi, and the unit index still takes ecx where retail takes edx, so the whole body stays one
// register rotation off; the only form that gives retail's registers (18) rereads the unit index through the player
// getter and stays match-only.
// M3 lane 5 r222 (H2M_FAST, control 43): on the 73 lead (the lookup through the getter) every register is retail's and the
// only rows left are retail's `add eax, edx; mov esi, eax` folded into `lea esi, [eax + edx]` (the re-read merges the sum
// with the player). Forms from the const-reference family: the player read through `s_tail_player *const &kept = player`
// at every use on the 73 lead 73, at the guard only 73; the player bound as `s_tail_player *const &player =
// tail_player_get(player_index)` on the 73 lead 73, on main 43; the kept reference only at the two late reloads on main 43
// (all the same code as their bases: the reference folds).
// NOT kept (M3 review 11-21, MiniMax C 11-20): the unit index read again through the player getter at the object lookup
// and the 0xcd7b0 argument scores 18 (retail's player ESI, hand EDI, unit index EDX) but is a reread device, kept only
// with a byte match; left on it: the player address folded into one LEA, a second unit-index read, the policy byte in DL.
// M3 lane 8 r215 (h2m fast with 0x151b80 (5 throughout)/0xa8f80; control 43, register-masked aligned 6): diagnostics,
// restored at once: one extra unconditional use of the player (its pointer stored to a file-static after the hand) 74
// (216 B, masked 7: the player then takes ESI and the hand EDI, retail's roles, with the store's own rows left); the same
// extra use of the hand instead 74 (masked 7, no exchange). So the exchange is a one-reference ranking tie that the
// player loses by one, as 0x178c80's colour B does. Forms: the unit as a pointer to const 43 (same code); the arms' unit
// index read once into a local ahead of the mode test 49; a second player pointer for the two arms 43 (the copy folds).
// M3 lane 5 r228 (h2m fast with 0x151b80 (5 throughout); control 43): a redundant `result = false;` at the head of the
// unit block 69 (202 B), at the head of the slot block 68; a trivial forceinline (player) accessor for the unit index at
// the NONE test, the object lookup, the 0xcd7b0 argument or the 0xa8f80 argument 43 each (same code: no scratch rotation),
// at the 0xcd4e0 argument 60 (212 B); the hand typed `dword` 43; the player as a pointer to const 43; the hand or the unit
// pointer declared bare ahead of the player and assigned in the block 43/43 (all same code); the mode test's arms swapped
// (`!= 4` first) 72 (219 B).
// Slot and mode selections from the long hand ordinal, separately or together 83/78/99.
// Primary-entry-first equivalents 83/78/99, signed slot assigned in both arms 87, query-scoped mode selection 78.
// NOT kept: All forms grow past 210 bytes and retain the saved player/hand exchange.
// The four-byte frame and extent agree. Player EDI and hand ESI remain exchanged against retail.
// Primary-selected mode with compound/nested query 88/88; slot/mode selection and late hand 77/77.
// Secondary bool through both reads and late hand 88/88; late hand with byte slot 83/83.
// NOT kept: The 210-byte late-hand form puts the player in ESI but passes primary in a register and grows the frame to eight bytes. All forms raise the score.
// M3 lane 1 r157: HELD, a byte match not kept: the one-member handle record described in 0x151b80's note, used at this
// function's unit lookup, matches it (43 -> MATCH); held with 0x151b80 for the user's ruling, body unchanged.
// M3 lane 16 r200 (fast screen with 0x151b80, 5 each time, and 0x152bf0, MATCH; control 43). Rank reading: the hand (46) is
// coloured ahead of the player (27) and takes ESI, the unit index (50) takes ECX where retail has EDX; a forced-ranking
// search over 40 decisions gives 18 for the unit index in EDX alone and 29 for the hand in EDI alone, no match (two
// decisions apart). Forms: the 0xcd4e0 arm as `else if (...) result = true;` 47; the modes array at function scope 43;
// only the 0xcd7b0 argument re-read through the player getter 70; the hand as `primary ? 0 : 1` 43; the slot-to-weapon
// step through the existing 0xcbd50 43 (identical code).
// M3 lane 7 r244 (fast screen with 0x151b80 (5 throughout), 0x151940, 0x152bf0, 0x151c10; control 43). Ledger of the
// first cost pass: the unit-index value 50 (entry block 32, lookup block 18, argument block 4, less 4), the unit and the
// slot 44 each (lookup block 36, weapon block 8), the hand 46, the player 27 (entry 32, two late re-reads 12, less 17
// across the four blocks between). Retail's registers need the unit and the slot coloured ahead of the unit-index value
// (the slot then takes ECX and leaves it EDX) and the player ahead of the hand; with retail's own instructions in every
// block neither count moves. A rebuild of the held accessor form as a plain inline returning a one-member record 43
// (folded: the same ledger). Forms: the weapon read written at both uses with no weapon local 43; the three admission
// tests as nested ifs 43; the result declared ahead of the player 43; an early return on a missing unit 80 (199 B); the
// modes array declared with the hand 43 (the 43s are all the same code).
// M3 lane 14 r174 (fast screen with 0x151b80 (5 throughout), 0x151940, 0x14f820 and the callees; control 43). Ledger: the
// hand 46 (its definition block +36 at nine candidates) over the player 27 (entry +32, the two late reads +12, less 17
// across the four blocks between), so the hand takes ESI. The cd4e0 arm as an else block holding `if (...) result =
// true;` 47; the hand computed right after the player, ahead of the result, 62 (202 B); the slot and weapon index
// declared bare at the block top 43; the unit held as the generic object with the casts at its two reads 43; the hand
// declared with the result and assigned in the block 43.
// The two named hand slots selected before the pointer-based or handle-based weapon lookup gave 96/96. The
// current-weapon getter for primary with the two secondary lookup forms gave 104/104. Computing the hand after
// slot or policy selection gave 80/79. An indexed secondary slot or a secondary-only unit receiver gave 104/120.
// M3 lane 14 r180 (fast screen with 0x151b80 (5 throughout), 0x151940, 0x152bf0 and 0x151c10; control 43). Ledger: the
// hand's defining block counts nine referenced candidates, three of them zero-cost constants (the zero, the 0xffff
// mask and NONE), which gives the hand +36 there; the player is live but unreferenced in that block (-9). Forms: the
// hand declared after the unit lookup 70 (207 B); one `unit_index` local read once from the player and used at all
// five places 108 (181 B); the hand as a `bool` 89 (197 B); `result = true` ahead of the 0xa8f80 call 71 (215 B);
// both success arms as `return true` with `return result` at the end 112 (176 B).
// Selecting the query cell by branch or index and deriving its hand ordinal scored 85/82. Deriving the
// ordinal from the held-slot address before the query scored 83/80. Carrying the weapon or permission into
// a separate dispatch scored 61/61. Carrying the admitted hand or the returned mode cell scored 80/78.
// The four-byte opening frame and 210-byte extent still put the player in EDI and the hand in ESI.
// M3 lane GC r4 (12 untried fast trials with 0x151b80 5 and 0x151940/0x152bf0/0x151c10/0xa8f80/0xcd4e0 MATCH; control
// 43 at 210/210 B; body unchanged): 2-caller shared `player_hand_held_weapon(player, hand)` 43 (0x151b80 17), 2-caller
// shared `player_pickup_unit_get(player)` 43 (0x151b80 17), `((dword)player->unit_index << 16) >> 16` shift mask 43,
// real 2-field `unit_indices[2]` union (covering `unit_index` and `previous_unit_index`) read at `[0]` 43, existing
// `s_pickup_hands hands[2]` buffer 43, `function_cd4e0(...) != 0` ternary 43, and `unit_weapon_view_get` with
// `(&unit->current_weapon_index)[hand]` 43 (all same code); `~player->unit_index != 0` 74 (210 B), `unit_index + 1 !=
// 0` 70 (211 B), `slot >= 0` 46 (210 B), `~slot != 0` 76 (216 B), and `char slot` cast to `(short)` 49 (207 B).
// M3 lane 2 r198 (fast screen with 0x151b80 (5 throughout), 0x151940 and 0x152bf0; control 43). Block ledger: the entry
// block references eight candidates, the slot block nine; the unit-index value takes 32 + 18 + 4 less 4 (50) above the
// unit and the slot (44 each), and the hand 46 above the player 27 (32 + 6 + 6 less 17); a forced-ranking search over
// 40 single decisions: the unit-index value two places down 18, the hand in EDI 29, nothing else below 37. Forms: the
// modes array as `byte` 43; the weapon test as an outer `if (weapon_index != NONE)` holding the modes array and the
// call 43; `modes[hand]` as a nested test 43; the weapon as `slot != NONE ? unit->weapons[slot] : NONE` with one test
// 43; the slot and weapon tests in one condition, the weapon read at both uses 43 (all the same code).
// M3 lane GC r17 (10 untried fast trials with 0x151b80 5 and 0x151940/0x152bf0/0x151c10/0xa8f80/0xcd4e0 MATCH; control
// 43 at 210/210 B, +0x18; body unchanged): s_player_datum + s_player_object_header lookups 43, direct pool array
// indexing without tail_player_get/tail_object_get 43, s_tail_player &player reference 43, member unit_handle() on
// s_tail_player 43, inline tail_player_unit_get(player) 43, hand as (primary == 0 ? 1 : 0) 43, offset-first byte
// arithmetic in tail_player_get 43 (all identical code); result |= function_cd4e0(...) 95 (193 B), result =
// function_cd4e0(...) || result 87 (198 B), hand as 1 - (long)primary 68 (210 B).
// @retail 0x151aa0
bool function_151aa0(long player_index, bool primary)
{
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	if (player->unit_index != NONE)
	{
		long hand = !primary;
		s_player_pickup_unit *unit = (s_player_pickup_unit *)tail_object_get(g_4e0300, player->unit_index);
		short slot = unit->held_slots[hand];
		if (slot != NONE)
		{
			long weapon_index = unit->weapons[slot];
			bool modes[4];
			if (weapon_index != NONE && function_cd7b0(player->unit_index, weapon_index, modes) && modes[hand])
			{
				if (g_4e6948->mode == 4)
				{
					function_a8f80(player->unit_index, hand);
					result = true;
				}
				else
					result = function_cd4e0(player->unit_index, hand, false) ? true : result;
			}
		}
	}
	return result;
}

void function_a8f10(long index, long target, short value);
bool function_138880(void);

// @retail 0x151940
bool function_151940(long player_index, s_target_candidate *candidate, bool primary)
{
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	if ((candidate->priority == 1 || candidate->priority == 7) && player_candidate_has_type(candidate, 4))
	{
		long weapon_index = candidate->object_index;
		s_player_pickup_object *weapon = (s_player_pickup_object *)tail_object_get(g_4e0300, weapon_index);
		bool modes[4];
		if (*(long *)((byte *)weapon + 0x154) == NONE && function_cd7b0(player->unit_index, weapon_index, modes))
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
#pragma inline_depth(0)
			if (function_138880())
#pragma inline_depth()
			{
				function_a8f10(player->unit_index, weapon_index, mode);
				result = true;
			}
			else if (unit_pickup_request(player->unit_index, weapon_index, mode))
				result = true;
		}
	}
 done:
	return result;
}

void function_a9180(long first, long second);
void function_a9340(long first, long second, short seat);
bool __stdcall function_c92c0(long unit_index, long vehicle_index, short seat_index, long *blocker_index, bool *grouped);
void function_107840(long device_index, long unit_index);
bool function_1c9500(long unit_index, long actor_index, bool notify);
void function_1e8f60(long player_index);

// @retail 0x151c90
bool function_151c90(long player_index, s_target_candidate *candidate)
{
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	switch (candidate->priority)
	{
	case 3:
		if (function_1518f0(candidate, 0x380))
		{
			if (g_4e6948->mode == 4)
				function_a9180(player->unit_index, candidate->object_index);
			else
				function_107840(candidate->object_index, player->unit_index);
			function_1e8f60(player_index);
			result = true;
		}
		break;
	case 4:
	case 5:
	case 6:
		if (function_1518f0(candidate, 3))
		{
			short seat = *(short *)&candidate->flags;
			if (seat >= 0)
			{
				long target = candidate->object_index;
				long definition = *(long *)tail_object_get(g_4e0300, target);
				byte *tag = g_4e3b44[definition & 0xffff].bytes;
				if (seat < *(long *)(tag + 0x1c8))
				{
					long blocker = NONE;
					bool grouped;
					if (function_c92c0(player->unit_index, target, seat, &blocker, &grouped))
					{
						if (function_138880())
							function_a9340(player->unit_index, candidate->object_index, seat);
						else
						{
							s_unit_request request;
							request.type = 0x1c;
							request.type1c.object_index = candidate->object_index;
							request.type1c.seat_index = seat;
							request.type1c.unknowna = false;
							request.type1c.unknownb = false;
							function_e6900(player->unit_index, &request);
						}
						result = true;
					}
					else if (blocker != NONE)
					{
						byte *unit = (byte *)tail_object_get(g_4e0300, blocker);
						if (!function_138880() && *(long *)(unit + 0x12c) != NONE)
							function_1c9500(player->unit_index, *(long *)(unit + 0x12c), true);
						result = true;
					}
				}
			}
		}
		break;
	case 2:
		if (g_4e6948->mode != 4)
		{
			s_unit_request request;
			request.type = 0x15;
			*(long *)request.arguments = player_index;
			result = function_e6900(candidate->object_index, &request);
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
struct s_16658d_group;
extern s_16658d_group *g_4e9bc8;
void __stdcall function_167e86(long user_index, long hand);

void __stdcall player_set_local_user(long player_index, long user_index);
void __stdcall function_14f270(long player_index, long controller_index);

// MiniMax H (11-06, run 40): matches retail byte for byte. The binding pass keeps the player pointer in its own
// local instead of the traversal struct's member; that is what makes retail's order come out (the local_index
// test `cmp word ptr [esi+0x28], -1` before the address copy, and both player_set_local_user arguments pushed
// before the machine_user store).
// score 12 (was 12): retail's length (1992 bytes). The unbind arm calls player_set_local_user(index, NONE) and
// function_14f270(index, NONE), which LTCG expands as retail does, and 0x1682bf (inline on its definition) now
// expands inside it. Left: in the binding pass retail tests local_index (`cmp word ptr [esi+0x28], -1`) before
// the address copy and pushes both player_set_local_user arguments before the machine_user store; ours tests
// after the copy and stores between the pushes.
// Earlier 285 (was 587): frame 0xe4, 78 bytes short; mask/index homes, release expansion and late binding homes remain.
// The existing controller iterator restores the native memory cursor and pool reload (plain 285).
// Earlier 587 (was 628): the unbind in the second-to-last loop follows retail's expansion of 0x14f190/0x14f270's
// NONE arms (through freshly fetched player pointers), the machine fields come from s_player_census_counts, the
// iterator sits in a struct after a pointer (retail's frame 0xe4: a free slot at +0x24), and the arrays are filled
// by loops (the preamble matches retail instruction for instruction). Retail also expands 0x1682bf(NONE, user,
// NONE) here (0x1535b8-0x1535f2); ours calls it, as unknown_1682bf.cpp builds with /Ob1. Measured trial, not kept
// (a written-out copy stays only with a byte match): 0x1682bf's NONE arm written out here as a forceinline
// helper gives 497, so that inlined shape is the right one. Still differs: retail keeps iterator.index in memory
// in the second (controller/user choice) loop, ours keeps it in a register (retail +0x177: 8 more
// instructions there, so everything after is shifted); retail compares with immediate -1, ours sometimes keeps
// -1 in a register; the rebind arm passes `user` (short) from a register.
// Tried: iterator beside the free slot as separate locals (545), explicit `= {NONE...}` controllers (556),
// the three masks in all six declaration orders (543-559), `index` at function scope (545), the loop
// over two weapons as `for` with an index (555 unrolled) or as a helper (510, unrolled).
// N341: retained local-index short, controller/user loop admission and failure guards 587 each;
// real datum-iterator API 934; absolute cursor subscripts 586; subscript name 587.
// NOT kept: one-point cursor reduction; native mask/index homes and missing inline expansion remain.
// N343: Six semantic mask-home naming forms and independent traversal/pass home names 587 each.
// Original names and complete body restored; native mask/index homes, memory cursor and
// missing inline expansion remain. NOT kept: unmatched storage-only renaming.
// P295: Existing option/user/controller vector setters 618/543/663/576;
// complete test/set families 629/536/644/435. NOT kept: scalar masks become
// indexed word addresses with sar 5, absent in retail; original mask code restored.
// DH323: Actual controller/user/both output-array search accumulators, decoded
// then absolute ordinal 587/587/578/588/587/443; controller/user lvalues 587/587.
// NOT kept: native searches retain EAX/EBP results before final array stores;
// array workspaces shift mask/iterator homes despite 443 at 1898/1992 bytes.
// M344: Complete default-owned acceptance/rejection pass outcomes in bool/byte/short/long
// storage 668 each (1850/1992 bytes). NOT kept: outcome flags do not match and shorten
// the body; original switch, masks, traversal state, helpers and complete body restored.
// Y563: Eight existing pass-switch case orders, including 2/1/default/0: 587 each.
// Original Boolean result and mask/index homes persist; complete source restored.
// NOT kept: no gain or byte match; native memory cursor and inline expansion remain.
// N353: Existing controller iterator/user release/controller release subsets 1-7
// 285/587/285/587/285/587/285; complete release graph with a bounded controller loop 604.
// Keep only the existing controller iterator (plain 285, 1914/1992 bytes); release calls and bounded loop restored.
// DH340: Matching-pass short/word/int/dword carriers 618/618/285/286; controller-pass
// counterparts 297/299/285/288. NOT kept: no gain or byte match; native full-width
// pass declarations, retained controller iterator and complete body restored.
// DH349: Decoded ordinal short in matching/fallback/release/binding 451/591/359/280;
// all short 585; immutable full-width ordinals 285; option-mask last-use scope 288;
// shared full-width ordinal 285. NOT kept: five-point 280 below gate; native mask/index
// homes and release expansion remain. Original per-traversal full-width ordinals restored.
// DH351: Assignment workspace ends after fallback; nested option/mask endings
// 285/288/286/288; late user result on those scopes and separate search names
// 605/608/608/608. NOT kept: no gain; native mask/index homes and release expansion remain.
// DH353: Inner option ordinal int/dword/short/word 285/286/642/642;
// per-player declaration 285; ordinal/entry role names 285/285; complete indexed
// option view 596. NOT kept: no gain; original scalar masks and entry view restored.
// DH355: Decoded ordinal declared before matching/pass/fallback/release/binding
// traversal, then phase pairs/all four: 285/285/285/285/285/285/285/285. NOT kept: all tie;
// original scopes/body restored; native mask/index homes and release expansion remain.
// DH357: First matching-pass repeated option-user/controller/player-user captures,
// seven subsets then admitted-option user lifetime: 285/668/669/674/260/628/612/636.
// NOT kept: 260 combines tying/regressing parts, hoists separate pass tests and
// shortens away from retail; every field observation and full body restored.
// N384: Actual controller/user/option array role names, seven subsets and alternate complete
// names: 285 each. Original names and full body restored; mask/index homes and missing
// release expansion remain. NOT kept: no byte match or gain.
// AC536: Actual option/user/controller zero-mask initialization after array filling,
// seven subsets and entry declarations with chained late zero: 288/287/288/287/288/287/338/338.
// NOT kept: no equality or qualifying supported gain; original full body restored.
// B434: Failure-first release admission, enclosed binding/matching lifetimes and
// all seven subsets, then enclosed active-option acceptance: eight 285. NOT kept:
// no gain; native mask/index homes and release expansion remain; full body restored.
// DH359: Full-width signed option/user/controller masks, seven subsets 285 each;
// word option mask 297; existing release-helper inline/forced declarations 285/285.
// NOT kept: no gain; scalar homes and release expansion remain. All bodies and declarations restored.
// AC548: Option/user/controller mask lexical homes, subsets 1-7, then player ordinal on the retained controller iterator
// 285/285/285/285/285/285/285/285. NOT kept: no qualifying supported gain or byte match.
// Native mask/index homes, release expansion and late binding homes remain. Original complete body restored.
// N384: Actual controller/user/option array role names, seven subsets and alternate complete
// names: 285 each. Original names and full body restored; mask/index homes and missing
// release expansion remain. NOT kept: no byte match or gain.
// Round 73 (m3 lane 11, fast): unbind through the two existing calls 285 (same code as the hand-written arms, kept);
// inline on 0x1682bf 12 (kept). On 12: the bind call passing the stored machine_user field, with/without the user
// local 37/37; the local_index test taken into a bool before the copy 57; the machine_index store in both arms of
// that test 56; machine_controller stored before machine_user 13; the user local read before the copy 27; a 600 s
// permuter run (44 tries) none below 12. Renaming the per-player index local never moved its frame slot.
// Round 69 (m3 lane 14, fast): copy and machine_index in both arms of the local_index test 82 (2036 bytes, no head
// hoisting), bound arm first 105 (2035 bytes); no user local 12 (same code); the bind body under `users[index] != NONE`
// instead of `continue` 13. Diagnostics: the copy as a byte-array aggregate assignment 12 (same code), as dword+word 55;
// the test in a bool before the copy 57 (the cmp moves ahead of the copy as in retail, but `sete`/`test` remain).
// @retail 0x152f80
void __stdcall function_152f80(void *address, void *option_data)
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
    state.iterator.data = g_4e8c24;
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
                    match = state.player->local_index != NONE && !memcmp(entry->identifier, state.player->unknown04, 12);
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
                    (pass > 1 || g_4e61cc[(short)candidate]))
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
    s_player_census_counts *globals = (s_player_census_counts *)g_4e8c20;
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
    state.iterator.data = g_4e8c24;
    state.iterator.index = NONE;
    while ((state.player = (s_tail_player *)data_iterator_next_inlined(&state.iterator)) != 0)
    {
        long index = (short)state.iterator.datum_index;
        if (state.player->local_index != NONE && (state.player->local_index != users[index] || state.player->controller_index != controllers[index]))
        {
            player_set_local_user(state.iterator.datum_index, NONE);
            function_14f270(state.iterator.datum_index, NONE);
            state.player->machine_user = NONE;
            state.player->machine_controller = NONE;
        }
    }
    state.iterator.data = g_4e8c24;
    state.iterator.index = NONE;
    s_tail_player *player;
    while ((player = (s_tail_player *)data_iterator_next_inlined(&state.iterator)) != 0)
    {
        long index = (short)state.iterator.datum_index;
        if (users[index] == NONE) continue;
        memcpy(player->machine_address, machine_address, 6);
        player->machine_index = (short)((s_player_census_counts *)g_4e8c20)->local_machine_index;
        if (player->local_index == NONE)
        {
            short user = (short)users[index];
            player->machine_user = user;
            player->machine_controller = controllers[index];
            player_set_local_user(state.iterator.datum_index, user);
            function_14f270(state.iterator.datum_index, player->machine_controller);
        }
        if (TEST_FIELD_BIT(g_54e8e0[player->controller_index].flag4)) *(long *)g_54e8e0[player->controller_index].unknown004 = player->local_index;
    }
}

#include "data_array.h"
void __stdcall function_14be90(long player_index, dword const *configuration);

struct s_player_configuration_copy
{
    dword words[0x24];
};

// @retail 0x1523c0
void function_1523c0()
{
    s_record_pool *players = g_4e8c24;
    long index = NONE;
    for (;;)
    {
        long next = data_find_index(players, index + 1);
        if (next == NONE)
            break;
        byte *player = players->data + players->size * next;
        long datum = ((long)*(short const volatile *)player << 16) | next;
        s_player_configuration_copy configuration;
        index = next;
        memcpy(&configuration, player + 0xd4, sizeof(configuration));
        function_14be90(datum, configuration.words);
    }
}


struct s_tag_iterator
{
    long unknown00, unknown04, datum_index, next_index, group_tag;
};
struct s_loadout_state_152a50 { short kind, rounds, total, depleted; };
struct s_effect_owner;
long function_122c70(s_tag_iterator *iterator);
void function_b7930(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall function_b7b40(void *creation);

// @retail 0x152a50
long function_152a50(s_loadout_state_152a50 const *state, long owner_index, bool *failed)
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
        while ((tag = function_122c70(&iterator)) != NONE)
        {
            byte *definition = g_4e3b44[tag & 0xffff].bytes;
            if (*(long *)(definition + 0x2d0) > 0)
            {
                byte *seat = *(byte **)(definition + 0x2d4);
                long ammunition = *(long *)(seat + 0x90);
                if (ammunition != NONE)
                {
                    if (state->kind == (short)g_4e3b44[ammunition & 0xffff].bytes[0x128]) break;
                }
                else if (*(long *)(seat + 0x98) != NONE && state->kind == (short)seat[0x88]) break;
            }
            if (state->kind == (short)definition[0x1fc]) break;
        }
        if (tag != NONE)
        {
            byte creation[0xc4];
            function_b7930(creation, tag, *owner_reference, NULL);
            result = function_b7b40(creation);
            if (result != NONE)
            {
                byte *object = (byte *)tail_object_get(g_4e0300, result);
                byte *definition = g_4e3b44[*(long *)object & 0xffff].bytes;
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
byte function_150380(long player_index);
void function_e64e0(vector3f const *reference, vector3f const *direction, vector3f const *fallback,
    bool three_dimensional, vector3f *result, short *axis_index);

struct s_xy_150400 { real i; real j; };

// @retail 0x150400
void function_150400(long player_index, vector3f const *forward, vector3f const *movement,
    vector3f *new_forward, vector3f *new_movement)
{
    vector3f const *const *local_41f0cc_2 = &forward;
    vector3f *const *new_forward_reference = &new_forward;
    vector3f *const *new_movement_reference = &new_movement;
    s_tail_player *player = tail_player_get(player_index);
    vector3f facing = *(*local_41f0cc_2);
    s_xy_150400 xy = *(s_xy_150400 const *)movement;
    if (function_150380(player_index))
    {
        byte *unit = (byte *)tail_object_get(g_4e0300, player->unit_index);
        s_horizontal_axes axes;
        function_1502e0(*local_41f0cc_2, (vector3f const *)(unit + 0x70), &axes);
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
        function_e64e0(&world, *local_41f0cc_2, (vector3f const *)(unit + 0x70), false, &facing, NULL);
        function_1502e0(&facing, (vector3f const *)(unit + 0x70), &axes);
        xy.i = axes.forward.j * world.j + axes.forward.k * world.k + axes.forward.i * world.i;
        xy.j = axes.left.k * world.k + axes.left.j * world.j + axes.left.i * world.i;
        real square = xy.j * xy.j + xy.i * xy.i;
        if (square > 1.0f)
        {
            real inverse = 1.0f / (real)sqrt(square);
            xy.i *= inverse;
            xy.j *= inverse;
        }
    }
    **new_forward_reference = facing;
    (*new_movement_reference)->j = xy.j;
    (*new_movement_reference)->i = xy.i;
    (*new_movement_reference)->k = 0.0f;
}



void __stdcall function_ccff0(long unit_index);
bool __stdcall function_cd0c0(long unit_index, long weapon_index, short mode);

// @retail 0x152bf0
bool function_152bf0(byte const *loadout, long unit_index)
{
    bool result = false;
    if (loadout[0])
    {
        byte *unit = (byte *)tail_object_get(g_4e0300, unit_index);
        function_ccff0(unit_index);
        long primary, special, secondary;
        bool success;
        {
            bool failed = false;
            primary = function_152a50((s_loadout_state_152a50 *)(loadout + 2), unit_index, &failed);
            special = function_152a50((s_loadout_state_152a50 *)(loadout + 0x12), unit_index, &failed);
            secondary = function_152a50((s_loadout_state_152a50 *)(loadout + 0xa), unit_index, &failed);
            success = !failed;
        }
        for (long i = 0; i < 2; ++i)
        {
            unit[0x23e + i] = 0;
            unit[0x23e + i] = loadout[0x1a + i];
        }
        if (primary != NONE && !function_cd0c0(unit_index, primary, 1))
        { function_b8540(primary); success = false; }
        if (secondary != NONE && !function_cd0c0(unit_index, secondary, 1))
        { function_b8540(secondary); success = false; }
        if (special != NONE && !function_cd0c0(unit_index, special, 7))
        { function_b8540(special); return false; }
        result = success;
    }
    return result;
}

bool function_cb810(long unit_index, vector3f *vector);
// @retail 0x1505f0
void function_1505f0(long player_index, long unit_index, byte const *input)
{
    (void)&unit_index; (void)&input;
    s_tail_player *player = tail_player_get(player_index);
    long unit = player->unit_index;
    long current_unit = player->unit_index;
    real cos_second_angle = (real)cos(*(real const *)(input + 8));
    vector3f facing;
    facing.i = (real)(cos(*(real const *)(input + 4)) * cos_second_angle);
    facing.j = (real)(sin(*(real const *)(input + 4)) * cos_second_angle);
    facing.k = (real)sin(*(real const *)(input + 8));
    if (current_unit != NONE) function_cb810(unit, &facing);
    vector3f forward_copy, projected_movement;
    function_150400(player_index, &facing, (vector3f const *)(input + 0xc), &forward_copy, &projected_movement);
    byte control[0x7c];
    function_c6ef0((s_unit_state_c6ef0 *)control);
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
    dword *flags = (dword *)((byte *)tail_object_get(g_4e0300, unit_index) + 0x134);
    if (input[0x58]) *flags |= 0x40000000;
    else *flags &= ~0x40000000;
    function_c6de0(unit_index, control);
}



short __stdcall function_bb050(long, dword, void const *, point3f const *, real, long *, short);

// @retail 0x151110
void __stdcall function_151110(long player_index, void *output)
{
    s_tail_player *player = tail_player_get(player_index);
    memset(output, 0, 12);
    memset(output, 0, 8);
    *(long *)((byte *)output + 4) = NONE;
    *(long *)((byte *)output + 8) = NONE;
    long unit_index = player->unit_index;
    if (unit_index == NONE) return;
    byte *unit = (byte *)tail_object_get(g_4e0300, unit_index);
    if (*(long *)(unit + 0x14) != NONE) return;
    struct s_region { real radius; point3f *center; } region;
    region.radius = *(real *)(unit + 0x3c) + 0.4f;
    region.center = (point3f *)(unit + 0x30);
    long objects[64];
    long count = function_bb050(0, 0xffffebcf, unit + 0x28, region.center, region.radius + 3.0f, objects, 64);
    for (long i = 0; i < count; ++i)
    {
        long object_index = objects[i];
        byte *object = (byte *)tail_object_get(g_4e0300, object_index);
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
        case 2: function_151780(object_index, player_index, best); break;
        case 8: function_1516c0(object_index, player_index, best); break;
        case 1: function_151430(object_index, player_index, best); break;
        case 0: function_1515e0(object_index, player_index, best); break;
        default:
            {
                long child_index = *(long *)(object + 0x10);
                while (child_index != NONE && (unsigned long)count < 64)
                {
                    objects[count++] = child_index;
                    child_index = *(long *)((byte *)tail_object_get(g_4e0300, child_index) + 0xc);
                }
            }
            break;
        }
    }
}

bool __stdcall function_ffc60(long weapon_index, long other_index, long unit_index, long local_user, short *rounds);
bool __stdcall function_ccba0(long unit_index, long grenade_index);
long function_ccb80(long unit_index);
void function_15e8e0(long object_index, long player_index);
void __stdcall function_191ec4(long player_index, long definition_index, short count);
void __stdcall function_191e51(long definition_index, long player_index);

// @retail 0x150e30
void __stdcall function_150e30(long player_index, long object_index)
{
    s_record_pool *objects = g_4e0300;
    s_tail_player *player = tail_player_get(player_index);
    if (player->unit_index == NONE) return;
    byte *unit = (byte *)tail_object_get(objects, player->unit_index);
    byte *object = (byte *)tail_object_get(objects, object_index);
    bool parent_ok = false;
    if (*(long *)(object + 0x14) != NONE)
    {
        long parent_type = ((s_tail_object_header *)g_4e0300->data)[*(long *)(object + 0x14) & 0xffff].type;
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
        if (weapon_index != NONE && function_ffc60(weapon_index, object_index, player->unit_index, player->local_index, &rounds))
        {
            if (rounds > 0)
                function_191ec4(player->local_index, *(long *)tail_object_get(g_4e0300, weapon_index), rounds);
            break;
        }
        ++i;
    } while (i < 4);
    s_object *pickup = function_badc0(object_index, 8);
    if (pickup)
    {
        byte *definition = g_4e3b44[*(long *)pickup & 0xffff].bytes;
        if (*(short *)(definition + 0x12c) == 6)
        {
            if (function_ccba0(player->unit_index, object_index))
                function_191e51(*(long *)pickup, player->local_index);
        }
        else if (*(short *)(definition + 0x12c) != 0 && function_ccb80(player->unit_index) == NONE && !function_138880())
            function_151ea0(player_index, object_index);
    }
    byte type = ((s_tail_object_header *)g_4e0300->data)[object_index & 0xffff].type;
    if ((1 << type) & 4)
    {
        bool modes[4];
        if (function_cd7b0(player->unit_index, object_index, modes) && modes[0] && function_150dd0(player_index))
        {
            if (function_138880())
                function_a8f10(player->unit_index, object_index, 3);
            else
                unit_pickup_request(player->unit_index, object_index, 3);
        }
    }
    function_15e8e0(object_index, player_index);
}


// @retail 0x1508e0
void __stdcall function_1508e0(long player_index)
{
    s_tail_player *player = tail_player_get(player_index);
    long objects[16];
    if (player->unit_index != NONE)
    {
        byte *unit = (byte *)tail_object_get(g_4e0300, player->unit_index);
        if (*(long *)(unit + 0x14) == NONE)
        {
            long count = function_bb050(0, 0x89c, unit + 0x28, (point3f *)(unit + 0x30),
                *(real *)(unit + 0x3c) + 0.3f, objects, 16);
            for (long i = 0; i < count; ++i)
            {
                long index = objects[i];
                byte *object = (byte *)tail_object_get(g_4e0300, index);
                long type = *(signed char *)(object + 0xaa);
                if (type >= 2 && type <= 3) function_150e30(player_index, index);
                if (object[0xaa] == 11 || object[0xaa] == 7)
                {
                    long child = *(long *)(object + 0x10);
                    while (child != NONE && (unsigned long)count < 16)
                    {
                        objects[count++] = child;
                        child = *(long *)((byte *)tail_object_get(g_4e0300, child) + 0xc);
                    }
                }
            }
        }
    }
}

