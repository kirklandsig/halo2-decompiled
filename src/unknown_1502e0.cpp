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

// score 0 (was 5): matches retail since m3 lane 6 r304 (the form is the last note above the marker). Earlier line: the
// lookup reads the unit index again through the player getter, which gives every register of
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
// M3 lane 6 r300: lane 4 r306's held handle-overlay form also keeps this function a call at 0x14f820's first site
// (retail's choice there; main's form expands), so it changes this function's inline cost as well as its registers.
// Other spellings measured for that site: the hand as `primary ? 0 : 1` 5 (same code, still expanded there); the unit
// index read through the player getter at both calls 46 (still expanded). Body unchanged; the form stays held as the
// user's decision.
// M3 lane 5 r307 (reduced-image screen with 0x151aa0 and 0x152bf0, both MATCH; control 5): the player getter and the
// getter reload as a file-local macro (no inline return temporary) 5; the file's player getter taking its index as `long
// const &` (file-wide) 5; on the getter-reload form, the unit looked up in place at the slot read and again at the weapon
// read 5, the unit declared bare at the top of the tested block and assigned after the hand 5 (the four the same code);
// the mode test negated with the e68c0 arm first 17. Body unchanged.
// M3 lane 14 r212 (reduced-image screen with 0x151aa0 and 0x152bf0, both MATCH; control 5): a pool local for the reload
// lookup declared at the function's top 5 (same code); the hand as `primary ^ 1` 41; the player pointer fetched again
// as a statement ahead of the lookup, the lookup reading it, 26 (137 B); only the 0xe68c0 call's unit index through
// the getter reload 54 (142 B); the hand preset 0 and set by `if (!primary)` 45 (141 B). Body unchanged.
// M3 lane 12 r244 (reduced-image screen with 0x151aa0 and 0x152bf0, both MATCH each run; control 5): the slot and weapon
// test through the existing header helper that reads a unit's hand slot and the weapon in it (taking the pool, the unit
// index and the hand): the unit index read from the player 17 (the plain-read code), through the getter reload 5 (same
// code as main), that with `!primary` at the helper and the 0xa9030 call (no hand local) 42 (143 B), with a `short` hand
// 35 (139 B); the helper on the plain read with only the 0xa9030 call's index through the getter reload 57 (143 B). Body
// unchanged.
// M3 lane 6 r304 (reduced-image screen with 0x151aa0 and 0x152bf0, both MATCH each run; control 5): MATCH with the
// slot and weapon test written as matched 0x151aa0 writes it, `unit_weapon_in_slot(unit_weapon_view_get(player->
// unit_index), ((s_player_pickup_unit *)tail_object_get(g_4e0300, player->unit_index))->held_slots[hand]) != NONE`,
// every unit-index read through the player (no getter reload, no unit or slot local); MATCH in the fast and plain
// checks. Both reads through unit_weapon_view_get (the slot as `(&view->current_weapon_index)[hand]`) also MATCH;
// the 0x151aa0 form with the slot's unit index through the getter reload 59 (154 B). With either match 0x14f820 calls
// this function at both of its sites, as retail does.
// @retail 0x151b80
bool function_151b80(long player_index, bool primary)
{
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	if (player->unit_index != NONE)
	{
		long hand = !primary;
		if (unit_weapon_in_slot(unit_weapon_view_get(player->unit_index), ((s_player_pickup_unit *)tail_object_get(g_4e0300, player->unit_index))->held_slots[hand]) != NONE)
		{
			if (g_4e6948->mode == 4)
			{
				function_a9030(player->unit_index, hand);
				result = true;
			}
			else
				result = function_e68c0(player->unit_index, primary ? 9 : 0x13);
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

// @retail 0x151aa0
bool function_151aa0(long player_index, bool primary)
{
	s_tail_player *player = tail_player_get(player_index);
	bool result = false;
	if (player->unit_index != NONE)
	{
		long hand = !primary;
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(player->unit_index), ((s_player_pickup_unit *)tail_object_get(g_4e0300, player->unit_index))->held_slots[hand]);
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
	return result;
}

void function_a8f10(long index, long target, short value);
bool function_138880(void);

// @retail 0x151940
bool function_151940(long player_index, bool primary, s_target_candidate *candidate)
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
#if GAME_BUILD
            double inverse = 1.0 / sqrt(square); /* retail keeps the root and its inverse on the float unit */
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
#if GAME_BUILD
    double cos_second_angle = cos(*(real const *)(input + 8)); /* retail keeps it on the float unit */
#else
    real cos_second_angle = (real)cos(*(real const *)(input + 8));
#endif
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

