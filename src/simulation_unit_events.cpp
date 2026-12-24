// @flags /O2 /arch:SSE /Gr
/* SIMULATION_UNIT_EVENTS.CPP: the unit object type, the "game-engine-player" and
   "breakable-surface-group" entity definitions, and the simulation event
   definitions of vtables 0x4514e8, 0x4517a8, 0x4519f8 and 0x451ae0 */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "engine_peer.h"
#include "simulation_objects.h"
#include "object_types_21_1.h"
#include "entity_relevance.h"
#include "flags_writer.h"
#include "unit_requests.h"
#include <math.h>
#include <string.h>

c_breakable_surface_group_entity_definition g_simulation_entity_breakable_surface_group;
c_breakable_surface_damage_event_definition g_simulation_event_breakable_surface_damage;
c_damage_section_response_event_definition g_simulation_event_damage_section_response;

c_game_engine_player_entity_definition g_simulation_entity_game_engine_player;

c_vehicle_flip_event_definition g_simulation_event_vehicle_flip;
c_unit_exit_vehicle_event_definition g_simulation_event_unit_exit_vehicle;
c_unit_melee_damage_event_definition g_simulation_event_unit_melee_damage;

c_vehicle_trick_event_definition g_simulation_event_vehicle_trick;

c_damage_aftermath_event_definition g_simulation_event_damage_aftermath;
c_unit_type g_simulation_entity_unit;
c_unit_enter_vehicle_event_definition g_simulation_event_unit_enter_vehicle;
c_unit_board_vehicle_event_definition g_simulation_event_unit_board_vehicle;
c_unit_grenade_initiate_event_definition g_simulation_event_unit_grenade_initiate;
c_unit_grenade_release_event_definition g_simulation_event_unit_grenade_release;
c_unit_melee_initiate_event_definition g_simulation_event_unit_melee_initiate;
c_unit_pickup_event_definition g_simulation_event_unit_pickup;

#define OBJECT_HEADER(index) (&((s_object_header *)g_object_headers->data)[(index) & 0xFFFF])
#define OBJECT(index) (OBJECT_HEADER(index)->object)
#define UNIT_OBJECT(index) ((s_unit_object_view *)OBJECT(index))

/* the unit object, as this code sees it */
struct s_unit_object_view
{
	long definition_index;
	byte unknown04[0x16];
	short scenario_placement_index;
	byte unknown1c[8];
	long emblem_settings;
	byte unknown28[0xaf - 0x28];
	byte map_item_index;
	byte unknownb0[0x138 - 0xb0];
	short team_index;
	byte unknown13a[2];
	long controlling_player_index;
	byte unknown140[0x2a0 - 0x140];
	long replicated_vehicle_index;
	short replicated_seat_index;
	byte unknown2a6[2];
	long replicated_player_index;
	long replicated_actor_slot_index;
};

/* the identifier in one of the eight slot table slots, or NONE outside them */
static long slot_table_identifier(long slot)
{
	long id = NONE;

	if (slot >= 0 && slot < 8)
		id = g_breakable_surface_slot_tables.slot_identifiers[slot];
	return id;
}

/* the identifier in a slot, or NONE when there is no manager */
static long slot_identifier(short index)
{
	long id = NONE;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		id = g_multiplayer_match_state->slots[index];
	return id;
}

/* the identifier in a slot, or NONE when there is no manager */
static long slot_of(c_engine_peer *manager, short index)
{
	long id = NONE;

	if (manager)
		id = g_multiplayer_match_state->slots[index];
	return id;
}

static bool slot_matches(c_engine_peer *manager, short index, s_entity_slot *entity)
{
	bool result = false;

	if (manager)
	{
		long id = g_multiplayer_match_state->slots[index];

		if (id != NONE && ((entity->id ^ id) & 0x3ff) == 0)
			result = true;
	}
	return result;
}

static void long4_clear(s_long4 *value)
{
	value->a = 0;
	value->b = 0;
	value->c = 0;
	value->d = 0;
}

static void unit_state_clear(s_unit_entity_state *state)
{
	state->scenario_index = 0;
	state->definition_index = 0;
	*(long *)&state->map_item_index = 0;
	state->emblem_settings = 0;
	long4_clear(&state->colors_and_emblem);
	*(long *)&state->team_index = 0;
}

// ---- the unit object type ----

// @retail 0x9d200
long c_unit_type::v0()
{
	return 9;
}

// @retail 0x9d210
const char *c_unit_type::v1()
{
	return "unit";
}

// @retail 0x9d220
long c_unit_type::v2()
{
	return 0xf8;
}

// @retail 0x9d230
long c_unit_type::v3()
{
	return 0x24;
}

// @retail 0x9b940
long c_unit_type::v4()
{
	return 0x18;
}

// @retail 0x9d240
long c_unit_type::v5()
{
	return 0x5dcc3f;
}

// @retail 0x9dcf0
void c_unit_type::v9(long a, long b, long *size)
{
	*size = 0x91;
}

// @retail 0x9dd00
void c_unit_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	string_format_bounded(buffer, size, "unit creation: relevance=%5.3f", relevance);
}

// @retail 0x9df10
void c_unit_type::v11(long a, long b, long c)
{
	s_object_update_flags const *flags = (s_object_update_flags const *)b;
	dword update_flags = flags->flags;
	long result;
	flags->object_minimum_update_bits(&result, this);
	result += 0xe;
	if ((update_flags & 0x400) && result > 0x22)
		result = 0x22;
	if ((update_flags & 0x800) && result > 0x2c)
		result = 0x2c;
	if ((update_flags & 0x1000) && result > 0x29)
		result = 0x29;
	if ((update_flags & 0x2000) && result > 0x23)
		result = 0x23;
	if ((update_flags & 0x3c000) && result > 0x27)
		result = 0x27;
	if ((update_flags & 0x3c0000) && result > 0x32)
		result = 0x32;
	if ((update_flags & 0x16) && result > 0x28)
		result = 0x28;
	if (update_flags & 0x17)
	{
		if (result > 0x1f)
			result = 0x1f;
	}
	*(long *)c = result;
}

// @retail 0x9dea0
void c_unit_type::v21(s_entity *entity)
{
	s_unit_entity *unit = (s_unit_entity *)entity;
	s_unit_entity_data *data = unit->data;

	if (unit->object_index != NONE)
		*(long *)((byte *)OBJECT(unit->object_index) + 0xd4) = unit->entity_index;
	if (data->identifier != NONE)
	{
		long salt = (unsigned long)data->identifier >> 28;
		salt = (salt + 1) % 16;
		data->identifier = ((byte)salt << 28) | (data->identifier & 0x3ff);
	}
}

// @retail 0x9d280
void c_unit_type::v26(long index, long b, s_entity_state *state)
{
	s_unit_entity_state *unit_state = (s_unit_entity_state *)state;
	s_unit_object_view *first = UNIT_OBJECT(index);
	s_unit_object_view *object;

	memset(unit_state, 0, sizeof(*unit_state));

	object = UNIT_OBJECT(index);
	unit_state->definition_index = object->definition_index;
	unit_state->scenario_index = object->scenario_placement_index;
	unit_state->map_item_index = object->map_item_index;
	unit_state->emblem_settings = object->emblem_settings;

	memset(&unit_state->colors_and_emblem, 0, sizeof(unit_state->colors_and_emblem));
	if (first->controlling_player_index != NONE)
	{
		s_long4 *element = (s_long4 *)(g_player_records->data + (first->controlling_player_index & 0xffff) * 0x21c + 0x84);

		unit_state->colors_and_emblem = *element;
	}
	unit_state->team_index = first->team_index;
}

// @retail 0x9d250
bool c_unit_type::v28(long index)
{
	return !TEST_FIELD_BIT(OBJECT(index)->is_body_depleted);
}

// @retail 0x9dc90
bool c_unit_type::v32(long index)
{
	s_unit_object_view *object = UNIT_OBJECT(index);

	object->replicated_vehicle_index = NONE;
	object->replicated_seat_index = -1;
	object->replicated_player_index = NONE;
	object->replicated_actor_slot_index = NONE;
	return true;
}

// ---- the "game-engine-player" entity definition ----

// @retail 0x9ac70
long c_game_engine_player_entity_definition::v0()
{
	return 6;
}

// @retail 0x9ac80
const char *c_game_engine_player_entity_definition::v1()
{
	return "game-engine-player";
}

// @retail 0x9beb0
long c_game_engine_player_entity_definition::v2()
{
	return 0x38;
}

// @retail 0x9bec0
long c_game_engine_player_entity_definition::v3()
{
	return 2;
}

// @retail 0x9ac90
long c_game_engine_player_entity_definition::v4()
{
	return 0xb;
}

// @retail 0x9edd0
void c_game_engine_player_entity_definition::v9(long a, long b, long *size)
{
	*size = 5;
}

// @retail 0x9aca0
void c_game_engine_player_entity_definition::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	string_format_bounded(buffer, size, "player creation: relevance=%5.3f", relevance);
}

// @retail 0x9ad20
void c_game_engine_player_entity_definition::v26(long a, dword *flags, long size, char *buffer)
{
	real relevance = 0.0f;
	long period = 0;
	simulation_entity_get_update_relevance(&relevance, (s_creation_request const *)a, (s_update_state const *)flags, &period);
	string_format_bounded(buffer, size, "player update: relevance=%5.3f: period=%d", relevance, period);
}

// @retail 0x9ad10
void c_game_engine_player_entity_definition::v11(long a, long b, long *size)
{
	*size = 0xb;
}

// @retail 0x9b8e0
bool c_game_engine_player_entity_definition::v16(s_float_holder *a, s_float_holder *b, long c)
{
	bool result = false;

	if (fabs(b->value - a->value) < 3.0518044e-5f)
		result = true;
	b->value = 0.0f;
	a->value = 0.0f;
	return result;
}

// @retail 0x9ad80
void c_game_engine_player_entity_definition::v18(s_entity_slot *entity, long b, short *slot)
{
	long index;

	for (index = 0; index < 16; index++)
	{
		if (slot_identifier(index) == entity->id)
			break;
	}
	*slot = (short)index;
}

// @retail 0x9afb0
bool c_game_engine_player_entity_definition::v19(long a, short *b, long c, long d)
{
	g_game_engine_table[g_multiplayer_match_state->engine_index]->p47(*b, c, d);
	return true;
}

// @retail 0x9aff0
bool c_game_engine_player_entity_definition::v20(s_entity_slot *entity, long b, long c, long d)
{
	bool result = false;
	long const &id = entity->id;
	c_engine_peer *manager = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long index;

	for (index = 0; index < 16; index++)
	{
		if (slot_of(manager, index) == id)
			break;
	}
	if (index != 16)
	{
		manager->p48(index, b, c, d);
		result = true;
	}
	return result;
}

// @retail 0x9b0a0
void c_game_engine_player_entity_definition::v21(s_entity_slot *entity)
{
	long index = 0;
	c_engine_peer *manager = g_game_engine_table[g_multiplayer_match_state->engine_index];

	for (; index < 16; index++)
	{
		long id = slot_of(manager, index);

		if (id != NONE && ((entity->id ^ id) & 0x3ff) == 0)
			break;
	}
	if (index != 16 && manager)
	{
		long *slot = &g_multiplayer_match_state->slots[(short)index];

		long local_0 = *slot;
		if (local_0 != NONE)
		{
			long id = entity->id;
			local_0 ^= id;
			if ((local_0 & 0x3ff) == 0)
				*slot = id;
		}
	}
}

// @retail 0x9aeb0
bool c_game_engine_player_entity_definition::v22(s_entity_slot *entity, long b, short *slot, long d, long e, long f)
{
	short index = *slot;

	if (slot_identifier(index) != NONE)
		g_multiplayer_match_state->slots[index] = NONE;
	g_multiplayer_match_state->slots[index] = entity->id;
	return true;
}

// @retail 0x9b180
bool c_game_engine_player_entity_definition::v23(s_entity_slot *entity, long b, long c, long d)
{
	bool result = false;
	long index = 0;
	c_engine_peer *manager = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long id = entity->id;

	for (; index < 16; index++)
	{
		if (slot_of(manager, index) == id)
			break;
	}
	if (index >= 0 && index < 16)
	{
		if (manager->p49(index, b, c, d))
			result = true;
	}
	return result;
}

// @retail 0x9af00
bool c_game_engine_player_entity_definition::v24(s_entity_slot *entity)
{
	bool result = false;
	long index = 0;
	s_mp_globals *local_0 = g_multiplayer_match_state;
	c_engine_peer *manager = g_game_engine_table[local_0->engine_index];
	long local_1 = entity->id;

	for (; index < 16; index++)
	{
		if (slot_of(manager, index) == local_1)
			break;
	}
	if (index != 16 && local_1 == slot_of(manager, index))
	{
		g_multiplayer_match_state->slots[(short)index] = NONE;
		result = true;
	}
	return result;
}

// ---- the "breakable-surface-group" entity definition ----

// @retail 0x9cd70
long c_breakable_surface_group_entity_definition::v0()
{
	return 8;
}

// @retail 0x9cd80
const char *c_breakable_surface_group_entity_definition::v1()
{
	return "breakable-surface-group";
}

// @retail 0x9cd90
long c_breakable_surface_group_entity_definition::v2()
{
	return 4;
}

// @retail 0x9cda0
void c_breakable_surface_group_entity_definition::v9(long a, long b, long *size)
{
	*size = 0x10;
}

// @retail 0x9cdb0
void c_breakable_surface_group_entity_definition::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	string_format_bounded(buffer, size, "breakable surface group creation: relevance=%5.3f", relevance);
}

// @retail 0x9ce30
void c_breakable_surface_group_entity_definition::v26(long a, dword *flags, long size, char *buffer)
{
	real relevance = 0.0f;
	long period = 0;
	simulation_entity_get_update_relevance(&relevance, (s_creation_request const *)a, (s_update_state const *)flags, &period);
	string_format_bounded(buffer, size, "breakable surface group update:relevance=%5.3f: period=%d", relevance, period);
}

// @retail 0x9ce20
void c_breakable_surface_group_entity_definition::v11(long a, long b, long *size)
{
	*size = 0x21;
}

// @retail 0x9cfd0
void c_breakable_surface_group_entity_definition::v18(s_entity_slot *entity, long b, short *slot)
{
	*slot = (short)entity->slot;
}

// @retail 0x9cff0
bool c_breakable_surface_group_entity_definition::v19(long a, long b, long c, long *d)
{
	*d = 0;
	return true;
}

// @retail 0x9d0a0
void c_breakable_surface_group_entity_definition::v21(s_entity_slot *entity)
{
	long slot = entity->slot;
	long id = slot_table_identifier(slot);

	if (id != NONE && ((entity->id ^ id) & 0x3ff) == 0)
		g_breakable_surface_slot_tables.slot_identifiers[slot] = entity->id;
}

// @retail 0x9d0e0
bool c_breakable_surface_group_entity_definition::v22(s_entity_slot *entity, long b, short *slot, long d, long e, long f)
{
	entity->slot = *slot;
	if (d)
		v23(entity, d, e, f);
	return true;
}

// @retail 0x9d1b0
bool c_breakable_surface_group_entity_definition::v24(s_entity_slot *entity)
{
	entity->slot = NONE;
	return true;
}

// @retail 0x9d1c0
bool c_breakable_surface_group_entity_definition::v25(s_entity_slot *entity)
{
	long slot = entity->slot;

	if (slot >= 0 && slot < 8)
	{
		if (slot_table_identifier(slot) != NONE)
			g_breakable_surface_slot_tables.slot_identifiers[slot] = NONE;
		g_breakable_surface_slot_tables.slot_identifiers[slot] = entity->id;
	}
	return true;
}

// ---- the event definitions ----

// @retail 0x9f9e0
const char *c_unit_melee_initiate_event_definition::v1()
{
	return "unit-melee-initiate";
}

// @retail 0x9f9f0
void c_unit_melee_initiate_event_definition::v6(void *a, long b, long *size)
{
	*size = 2;
}

// @retail 0x9fe20
const char *c_unit_pickup_event_definition::v1()
{
	return "unit-pickup";
}

// @retail 0x9fe40
void c_unit_pickup_event_definition::v6(void *a, long b, long *size)
{
	long result = 12;

	if (*((s_event_section_data *)a)->kind == 1)
		result = 0x1c;
	*size = result;
}

// @retail 0x9a5e0
long c_unit_grenade_release_event_definition::v0()
{
	return 0x16;
}

// @retail 0x9f330
const char *c_unit_grenade_release_event_definition::v1()
{
	return "unit-grenade-release";
}

// @retail 0x9f340
long c_unit_grenade_release_event_definition::v2()
{
	return 0x1c;
}

// @retail 0x9f350
void c_unit_grenade_release_event_definition::v6(void *a, long b, long *size)
{
	*size = 0x42;
}

// @retail 0x9fcf0
const char *c_vehicle_trick_event_definition::v1()
{
	return "vehicle-trick";
}

// @retail 0x9b950
void c_event_definition::v6(void *a, long b, long *size)
{
	*size = 0;
}

// @retail 0x9fb90
long c_vehicle_flip_event_definition::v0()
{
	return 0x13;
}

// @retail 0x9fba0
const char *c_vehicle_flip_event_definition::v1()
{
	return "vehicle-flip";
}

// @retail 0x9f180
long c_unit_grenade_initiate_event_definition::v0()
{
	return 0xe;
}

// @retail 0x9f190
const char *c_unit_grenade_initiate_event_definition::v1()
{
	return "unit-grenade-initiate";
}

// @retail 0x9f1a0
void c_unit_grenade_initiate_event_definition::v6(void *a, long b, long *size)
{
	*size = 1;
}

// @retail 0x9eef0
const char *c_unit_board_vehicle_event_definition::v1()
{
	return "unit-board-vehicle";
}

// @retail 0x9ef00
void c_unit_board_vehicle_event_definition::v6(void *a, long b, long *size)
{
	*size = 0x20;
}

// @retail 0x9edc0
const char *c_unit_exit_vehicle_event_definition::v1()
{
	return "unit-exit-vehicle";
}

/* the unit object, as the vehicle events see it */
struct s_vehicle_event_unit_view
{
	byte unknown000[0x14];
	long parent_index;
	byte unknown018[0x1fc - 0x18];
	short seat_index;
};

/* an object header with its object type */
struct s_typed_object_header
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	void *object;
};

/* unit_request_by_type, src/unit_request_by_type.cpp */
bool unit_request_by_type(long unit_index, long type);

/* whether a unit has left the given seat of a vehicle */
// @retail 0x9ee20
bool c_unit_exit_vehicle_event_definition::v11(long a, long const *entities, long c, void const *data)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	long vehicle_index = simulation_entity_get_object(entities[1]);
	if (unit_index != NONE && vehicle_index != NONE)
	{
		s_record_pool *object_headers = g_object_headers;
		s_typed_object_header *headers = (s_typed_object_header *)object_headers->data;
		if (((1 << headers[unit_index & 0xffff].type) & 3) && ((1 << ((s_typed_object_header *)object_headers->data)[vehicle_index & 0xffff].type) & 3))
		{
			s_vehicle_event_unit_view *unit = (s_vehicle_event_unit_view *)OBJECT(unit_index);
			if (unit->parent_index != NONE && unit->parent_index == vehicle_index &&
				unit->seat_index != NONE && unit->seat_index == *(long const *)data)
			{
				unit_request_by_type(unit_index, 0x1d);
				result = true;
			}
		}
	}
	return result;
}

static inline long pin(long value, long lo, long hi)
{
	long result;
	if (value < lo)
		result = lo;
	else
	{
		result = hi;
		if (value <= 3)
			result = value;
	}
	return result;
}

/* vehicle_start_trick, src/vehicle_trick_start.cpp */
bool vehicle_start_trick(long unit_index, long trick);

static __forceinline void long_clamp_into(long &local_0, long arg_0, long arg_1, long arg_2)
{
	if (arg_0 < arg_1)
		local_0 = arg_1;
	else if (arg_0 > arg_2)
		local_0 = arg_2;
	else
		local_0 = arg_0;
}

// @retail 0x9fdb0
bool c_vehicle_trick_event_definition::v11(long a, long const *entities, long c, void const *data)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	if (unit_index != NONE && ((1 << ((s_typed_object_header *)g_object_headers->data)[unit_index & 0xffff].type) & 2))
	{
		long const &trick = *(long const *)data;
		long local_0;
		long_clamp_into(local_0, trick, 0, 3);
		if (local_0 == trick)
			result = vehicle_start_trick(unit_index, trick);
	}
	return result;
}

/* the data of the unit melee initiate and grenade initiate events */
struct s_unit_action_event_data
{
	short type;
};

/* the unit (or vehicle) object, as the unit action events see it */
struct s_event_unit_view
{
	s_object_view object;
	byte unknown10c[0x1fc - 0x10c];
	short seat_index;
	byte unknown1fe[0x23c - 0x1fe];
	byte grenade_type;
	byte current_grenade_type;
};

/* a unit definition's seat (0xb0 bytes) */
struct s_event_unit_seat
{
	union
	{
		dword flags;
		struct
		{
			dword flag0 : 1;
			dword flag1 : 1;
			dword flag2 : 1;
			dword flag3 : 1;
			dword flag4 : 1;
			dword flag5 : 1;
			dword flag6 : 1;
			dword flag7 : 1;
			dword flag8 : 1;
			dword flag9 : 1;
			dword flag10 : 1;
			dword boardable : 1;
		};
	};
	byte unknown04[0x3e - 4];
	short boarding_seat;
	byte unknown40[0xb0 - 0x40];
};

/* a unit definition, as the vehicle events see it */
struct s_event_unit_definition
{
	byte unknown000[0x1c8];
	long seat_count;
	s_event_unit_seat *seats;
};

#define TYPED_OBJECT_HEADER(index) ((s_typed_object_header *)(((index) & 0xffff) * sizeof(s_typed_object_header) + g_object_headers->data))
#define EVENT_UNIT_DEFINITION(object) ((s_event_unit_definition *)g_tag_instances[(object)->definition_index & 0xffff].bytes)

/* 0xe6fe0 (src/unit_action_status.cpp): whether a unit is performing an action */
bool unit_action_active(long unit_index, long action_type);
long unit_seat_find_seated_child(long unit_index, short seat_index);
/* vehicle_seat_can_take_unit: whether a unit can enter a vehicle's seat */
bool __stdcall vehicle_seat_can_take_unit(long unit_index, long vehicle_index, short seat_index, long *a, bool *b);

/* the request to enter a vehicle's seat (type 0x1c) */
struct s_unit_enter_seat_request
{
	long type;
	long vehicle_index;
	short seat_index;
	bool skips_entry_animation;
	bool forces_entry;
	byte unknown0c[0x20 - 0xc];
};

/* the request to throw a grenade (type 0x16) */
struct s_unit_grenade_request
{
	long type;
	bool initiate;
	bool release;
	byte unknown06[2];
	vector3f position;
	vector3f velocity;
};

/* the request to melee (type 0x1b) */
struct s_unit_melee_request
{
	long type;
	short melee_type;
	bool suppresses_hit_damage;
	byte unknown7;
	long target_index;
	byte unknown0c[0x20 - 0xc];
};

/* the request to flip a vehicle (type 0x21) */
struct s_unit_flip_request
{
	long type;
	long unit_index;
	byte unknown08[0x20 - 8];
};

/* the data of a grenade release event */
struct s_unit_grenade_release_event_data
{
	short type;
	vector3f position;
	vector3f velocity;
};

/* sets the grenade type a unit throws */
static inline void unit_set_grenade_type(long unit_index, short grenade_type)
{
	s_event_unit_view *unit = (s_event_unit_view *)OBJECT(unit_index);

	unit->current_grenade_type = (byte)grenade_type;
	unit->grenade_type = (byte)grenade_type;
}

// @retail 0x9ec50
bool c_unit_enter_vehicle_event_definition::v11(long a, long const *entities, long c, void const *data)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	long vehicle_index = simulation_entity_get_object(entities[1]);
	if (unit_index != NONE && vehicle_index != NONE)
	{
		s_typed_object_header *unit_header = TYPED_OBJECT_HEADER(unit_index);
		if (((1 << unit_header->type) & 3) && ((1 << TYPED_OBJECT_HEADER(vehicle_index)->type) & 3))
		{
			s_event_unit_view *unit = (s_event_unit_view *)OBJECT(unit_index);
			s_event_unit_view *vehicle = (s_event_unit_view *)OBJECT(vehicle_index);
			if (!TEST_FIELD_BIT(unit->object.is_body_depleted) && unit->object.parent_index == NONE && !TEST_FIELD_BIT(vehicle->object.is_body_depleted))
			{
				long const *seat_index = (long const *)data;
				if (*seat_index >= 0 && *seat_index < EVENT_UNIT_DEFINITION(&vehicle->object)->seat_count)
				{
					long unknown;
					bool unknown_flag;
					if (vehicle_seat_can_take_unit(unit_index, vehicle_index, (short)*seat_index, &unknown, &unknown_flag))
					{
						s_unit_enter_seat_request request;
						memset(&request, 0, sizeof(request));
						request.type = 0x1c;
						request.vehicle_index = vehicle_index;
						request.seat_index = (short)*seat_index;
						result = unit_request_dispatch(unit_index, (s_unit_request *)&request);
					}
				}
			}
		}
	}
	return result;
}

// @retail 0x9efa0
bool c_unit_board_vehicle_event_definition::v11(long a, long const *entities, long c, void const *data)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	if (unit_index != NONE)
	{
		s_event_unit_view *unit = (s_event_unit_view *)OBJECT(unit_index);
		long vehicle_index = simulation_entity_get_object(entities[1]);
		if (!TEST_FIELD_BIT(unit->object.is_body_depleted) && vehicle_index != NONE)
		{
			s_event_unit_view *vehicle = (s_event_unit_view *)OBJECT(vehicle_index);
			if ((1 << vehicle->object.type) & 2)
			{
				long const *seat_index = (long const *)data;
				if (*seat_index != NONE && !unit_action_active(unit_index, 0x1f))
				{
					s_event_unit_definition *definition = EVENT_UNIT_DEFINITION(&vehicle->object);
					if (*seat_index < definition->seat_count)
					{
						s_event_unit_seat *seat = &definition->seats[*seat_index];
						if (TEST_FIELD_BIT(seat->boardable) && seat->boarding_seat != NONE)
						{
							bool enter = false;
							if (unit->object.parent_index == NONE)
								enter = true;
							else if (unit->object.parent_index != vehicle_index || unit->seat_index != *seat_index)
							{
								unit_request_by_type(unit_index, 0x1e);
								enter = true;
							}
							if (!TEST_FIELD_BIT(vehicle->object.is_body_depleted) && enter)
							{
								long occupant = unit_seat_find_seated_child(vehicle_index, (short)*seat_index);
								if (occupant != NONE && occupant != unit_index)
									unit_request_by_type(occupant, 0x1e);
								s_unit_enter_seat_request request = { 0 };
								request.type = 0x1c;
								request.vehicle_index = vehicle_index;
								request.seat_index = (short)*seat_index;
								request.skips_entry_animation = false;
								request.forces_entry = false;
								unit_request_dispatch(unit_index, (s_unit_request *)&request);
							}
							if (unit->object.parent_index == vehicle_index && unit->seat_index == *seat_index)
							{
								unit_request_by_type(unit_index, 0x1f);
								result = true;
							}
						}
					}
				}
			}
		}
	}
	return result;
}

// @retail 0x9f270
bool c_unit_grenade_initiate_event_definition::v11(long a, long const *entities, long c, void const *data)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	if (unit_index == NONE)
	{
	}
	else
	{
		s_event_unit_view *unit = (s_event_unit_view *)OBJECT(unit_index);
		if (unit->object.type != 0)
		{
		}
		else if (TEST_FIELD_BIT(unit->object.is_body_depleted))
		{
		}
		else
		{
			s_unit_grenade_request request;
			unit_set_grenade_type(unit_index, ((s_unit_action_event_data const *)data)->type);
			memset(&request, 0, sizeof(request));
			request.type = 0x16;
			request.initiate = true;
			unit_request_dispatch(unit_index, (s_unit_request *)&request);
			result = true;
		}
	}
	return result;
}

// @retail 0x9f460
bool c_unit_grenade_release_event_definition::v11(long a, long const *entities, long c, void const *data)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	if (unit_index == NONE)
	{
	}
	else
	{
		s_event_unit_view *unit = (s_event_unit_view *)OBJECT(unit_index);
		if (unit->object.type != 0)
		{
		}
		else if (TEST_FIELD_BIT(unit->object.is_body_depleted))
		{
		}
		else
		{
			s_unit_grenade_release_event_data const *event = (s_unit_grenade_release_event_data const *)data;
			s_unit_grenade_request request;
			unit_set_grenade_type(unit_index, event->type);
			memset(&request, 0, sizeof(request));
			request.type = 0x16;
			request.release = true;
			request.position = event->position;
			request.velocity = event->velocity;
			unit_request_dispatch(unit_index, (s_unit_request *)&request);
			result = true;
		}
	}
	return result;
}

// @retail 0x9fac0
bool c_unit_melee_initiate_event_definition::v11(long a, long const *entities, long c, void const *data)
{
	long unit_index = simulation_entity_get_object(entities[0]);
	long target_index = simulation_entity_get_object(entities[1]);
	if (unit_index != NONE)
	{
		s_event_unit_view *unit = (s_event_unit_view *)OBJECT(unit_index);
		if (target_index != NONE && !((1 << ((s_typed_object_header *)g_object_headers->data)[target_index & 0xffff].type) & 3))
			target_index = NONE;
		if (unit->object.type == 0 && !TEST_FIELD_BIT(unit->object.is_body_depleted))
		{
			s_unit_melee_request request;
			memset(&request, 0, sizeof(request));
			request.type = 0x1b;
			request.melee_type = ((s_unit_action_event_data const *)data)->type;
			request.suppresses_hit_damage = true;
			request.target_index = target_index;
			unit_request_dispatch(unit_index, (s_unit_request *)&request);
		}
	}
	return false;
}

// @retail 0x9fbf0
bool c_vehicle_flip_event_definition::v11(long a, long const *entities, long c, void const *data)
{
	bool result = false;
	long vehicle_index = simulation_entity_get_object(entities[0]);
	long unit_index = simulation_entity_get_object(entities[1]);
	if (vehicle_index != NONE && unit_index != NONE)
	{
		s_typed_object_header *headers = (s_typed_object_header *)g_object_headers->data;
		if (!((1 << headers[vehicle_index & 0xffff].type) & 2)) goto done;
		{
			if (!((1 << headers[unit_index & 0xffff].type) & 3)) goto done;
			{
				s_typed_object_header *current_headers = (s_typed_object_header *)g_object_headers->data;
				if (!TEST_FIELD_BIT(((s_object_view *)OBJECT(unit_index))->is_body_depleted) &&
					!TEST_FIELD_BIT(((s_object_view *)current_headers[vehicle_index & 0xffff].object)->is_body_depleted))
				{
					s_unit_flip_request request;
					request.type = 0x21;
					request.unit_index = unit_index;
					result = unit_request_dispatch(vehicle_index, (s_unit_request *)&request);
				}
			}
		}
	}
done:
	return result;
}

// @retail 0x9f550
long c_unit_melee_damage_event_definition::v0()
{
	return 0x17;
}

// @retail 0x9f560
const char *c_unit_melee_damage_event_definition::v1()
{
	return "unit-melee-damage";
}

// @retail 0x9f570
void c_unit_melee_damage_event_definition::v6(void *a, long b, long *size)
{
	*size = 0x2a;
}

// @retail 0x9ebe0
const char *c_unit_enter_vehicle_event_definition::v1()
{
	return "unit-enter-vehicle";
}

// @retail 0x9ca40
const char *c_breakable_surface_damage_event_definition::v1()
{
	return "breakable-surface-damage";
}

// @retail 0x9ca50
long c_breakable_surface_damage_event_definition::v2()
{
	return 0x34;
}

// @retail 0x9ca60
void c_breakable_surface_damage_event_definition::v6(void *a, long b, long *size)
{
	*size = 0xa0;
}

// @retail 0xa51e0
real c_breakable_surface_damage_event_definition::v7(long a, long b, long c)
{
	return g_math_real_zero;
}

// @retail 0x9c7d0
const char *c_damage_section_response_event_definition::v1()
{
	return "damage-section-response";
}

// @retail 0x9c7e0
void c_damage_section_response_event_definition::v6(void *a, long b, long *size)
{
	*size = 9;
}

// @retail 0x9bea0
const char *c_damage_aftermath_event_definition::v1()
{
	return "damage-aftermath";
}

// @retail 0x9bee0
void c_damage_aftermath_event_definition::v6(void *a, long b, long *size)
{
	*size = 0x49;
}

// ---- the event descriptions, encodings and decodings ----

/* the data of the vehicle trick and the vehicle boarding events */
struct s_long_event_data
{
	long value;
};

/* the data of a damage section response event */
struct s_damage_section_response_event_data
{
	long section_index;
	long response_index;
	long kind;
};

// @retail 0x9fa00
void c_unit_melee_initiate_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "unit-melee-initiate: relevance=%5.3f", v7(a, b, c));
}

// @retail 0x9fa40
void c_unit_melee_initiate_event_definition::v9(long a, void const *data, s_bitstream *stream)
{
	stream_write_checked(stream, ((s_unit_action_event_data const *)data)->type, 2);
}

// @retail 0x9fa90
bool c_unit_melee_initiate_event_definition::v10(long a, void *data, s_bitstream *stream)
{
	s_unit_action_event_data *event = (s_unit_action_event_data *)data;
	event->type = (short)bitstream_read_number(stream, 2);
	if (event->type > 0 && event->type < 3)
		return true;
	return false;
}

// @retail 0x9fe70
void c_unit_pickup_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "unit-pickup : relevance=%5.3f", v7(a, b, c));
}

// @retail 0x9f360
void c_unit_grenade_release_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "unit-grenade-release: relevance=%5.3f", v7(a, b, c));
}

// @retail 0x9fd00
void c_vehicle_trick_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "vehicle-trick: relevance=%5.3f", v7(a, b, c));
}

// @retail 0x9fd40
void c_vehicle_trick_event_definition::v9(long a, void const *data, s_bitstream *stream)
{
	stream_write_checked(stream, ((s_long_event_data const *)data)->value, 2);
}

// @retail 0x9fd90
bool c_vehicle_trick_event_definition::v10(long a, void *data, s_bitstream *stream)
{
	((s_long_event_data *)data)->value = bitstream_read_number(stream, 2);
	return true;
}

// @retail 0x9fbb0
void c_vehicle_flip_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "vehicle-flip relevance=%5.3f", v7(a, b, c));
}

// @retail 0x9f1b0
void c_unit_grenade_initiate_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "unit-grenade-initiate: relevance=%5.3f", v7(a, b, c));
}

// @retail 0x9f1f0
void c_unit_grenade_initiate_event_definition::v9(long a, void const *data, s_bitstream *stream)
{
	stream_write_checked(stream, ((s_unit_action_event_data const *)data)->type, 1);
}

// @retail 0x9f240
bool c_unit_grenade_initiate_event_definition::v10(long a, void *data, s_bitstream *stream)
{
	s_unit_action_event_data *event = (s_unit_action_event_data *)data;
	event->type = (short)bitstream_read_number(stream, 1);
	if (event->type >= 0 && event->type < 2)
		return true;
	return false;
}

// @retail 0x9ef10
void c_unit_board_vehicle_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "unit board vehicle: relevance=%5.3f", v7(a, b, c));
}

// @retail 0x9ef50
void c_unit_vehicle_event_definition::v9(long a, void const *data, s_bitstream *stream)
{
	stream_write_checked(stream, ((s_long_event_data const *)data)->value, 5);
}

// @retail 0x9ec30
bool c_unit_vehicle_event_definition::v10(long a, void *data, s_bitstream *stream)
{
	((s_long_event_data *)data)->value = bitstream_read_number(stream, 5);
	return true;
}

// @retail 0x9ede0
void c_unit_exit_vehicle_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "unit exit vehicle: relevance=%5.3f", v7(a, b, c));
}

// @retail 0x9f580
void c_unit_melee_damage_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "unit-melee-damage: relevance=%5.3f", v7(a, b, c));
}

// @retail 0x9ebf0
void c_unit_enter_vehicle_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "unit enter vehicle: relevance=%5.3f", v7(a, b, c));
}

// @retail 0x9ca70
void c_breakable_surface_damage_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "damage section response");
}

// @retail 0x9c7f0
void c_damage_section_response_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "damage section response: relevance=%5.3f", v7(a, b, c));
}

// @retail 0x9c830
void c_damage_section_response_event_definition::v9(long a, void const *data, s_bitstream *stream)
{
	s_damage_section_response_event_data const *event = (s_damage_section_response_event_data const *)data;
	stream_write_checked(stream, event->section_index, 4);
	stream_write_checked(stream, event->response_index, 4);
	stream_write_checked(stream, event->kind, 1);
}

// @retail 0x9c8e0
bool c_damage_section_response_event_definition::v10(long a, void *data, s_bitstream *stream)
{
	s_damage_section_response_event_data *event = (s_damage_section_response_event_data *)data;
	event->section_index = bitstream_read_number(stream, 4);
	event->response_index = bitstream_read_number(stream, 4);
	event->kind = bitstream_read_number(stream, 1);
	return true;
}

// ---- the encodings of the "game-engine-player" and "breakable-surface-group" entities ----

extern byte *g_breakable_surface_state;
byte *breakable_surface_intact_mask(long index);
long breakable_surface_is_intact(long index, long bit);

// @retail 0x9ae30
void c_game_engine_player_entity_definition::v12(long a, void const *data, long c, s_bitstream *stream)
{
	stream_write_checked(stream, *(short const *)data, 5);
}

// @retail 0x9ae80
bool c_game_engine_player_entity_definition::v13(long a, void *data, s_bitstream *stream)
{
	short *index = (short *)data;
	*index = (short)bitstream_read_number(stream, 5);
	if (*index >= 0 && *index < 16)
		return true;
	return false;
}

/* a game engine player's update (src/simulation_unit_events.cpp decodes it) */
struct s_game_engine_player_update
{
	byte team;
	byte unknown01[3];
	long respawn_ticks;
	byte death_position[12];
	real speed_multiplier;
	bool is_blocking_teleporter;
	byte unknown19;
	short remaining_life_count;
	long last_betrayer_index;
	short displayed_respawn_time;
	bool is_vehicle_entry_banned;
	bool is_active_in_game;
	bool is_sitting_out;
	byte unknown25;
	struct
	{
		bool valid;
		byte unknown01;
		short a[3];
		short b[3];
		short c;
	} connection_statistics;
};

void bitstream_write_flag(s_bitstream *stream, bool value);

// @retail 0x9b240
bool c_game_engine_player_entity_definition::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
	s_game_engine_player_update const *update = (s_game_engine_player_update const *)a5;
	s_bitstream *stream = (s_bitstream *)a7;
	bool result = false;
	s_flags_writer writer;
	flags_writer_initialize(&writer, stream, 0, 0xb, a2, a8);
	if (writer.space)
	{
		if (flags_writer_begin(&writer, 0, "respawn-timer-exists"))
		{
			stream_write_checked(stream, update->respawn_ticks, 16);
			bitstream_write_buffer(stream, update->death_position, 96);
		}
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 1, "speed-multiplier-exists"))
		{
			bitstream_write_number(stream, real_to_long(update->speed_multiplier * 32767.5f), 16);
		}
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 2, "waypoint-action-exists"))
			stream_write_checked(stream, (char)update->team, 3);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 3, "blocking-teleporter-exists"))
			bitstream_write_flag(stream, update->is_blocking_teleporter);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 4, "netdebug-exists"))
		{
			bitstream_write_flag(stream, update->connection_statistics.valid);
			if (update->connection_statistics.valid)
			{
				stream_write_checked(stream, (word)update->connection_statistics.a[0], 16);
				stream_write_checked(stream, (word)update->connection_statistics.a[1], 16);
				stream_write_checked(stream, (word)update->connection_statistics.a[2], 16);
			}
			stream_write_checked(stream, (word)update->connection_statistics.b[0], 16);
			stream_write_checked(stream, (word)update->connection_statistics.b[1], 16);
			stream_write_checked(stream, (word)update->connection_statistics.b[2], 16);
			stream_write_checked(stream, (word)update->connection_statistics.c, 7);
		}
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 5, "lives-remaining-exists"))
			stream_write_checked(stream, update->remaining_life_count + 1, 7);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 6, "last-betrayer-exists"))
			stream_write_checked(stream, update->last_betrayer_index + 1, 5);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 7, "respawn-timer-exists"))
			stream_write_checked(stream, (word)update->displayed_respawn_time, 10);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 8, "vehicle-entrance-ban-exists"))
			bitstream_write_flag(stream, update->is_vehicle_entry_banned);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 9, "active-in-game-exists"))
			bitstream_write_flag(stream, update->is_active_in_game);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 10, "sitting-out-exists"))
			bitstream_write_flag(stream, update->is_sitting_out);
		flags_writer_end(&writer);
		*(dword *)a3 |= writer.written;
		result = true;
	}
	return result;
}

// @retail 0x9b710
bool c_game_engine_player_entity_definition::v15(long a, dword *flags, long c, void *data, s_bitstream *stream)
{
	s_game_engine_player_update *update = (s_game_engine_player_update *)data;
	dword update_flags = 0;
	if (bitstream_read_flag(stream))
	{
		update->respawn_ticks = bitstream_read_number(stream, 16);
		bitstream_read_buffer(stream, update->death_position, 96);
		update_flags = 1;
	}
	if (bitstream_read_flag(stream))
	{
		update->speed_multiplier = event_dequantize_real(bitstream_read_number(stream, 16), 0xffff, 0.0f, 2.0f);
		update_flags |= 2;
	}
	if (bitstream_read_flag(stream))
	{
		update->team = (byte)bitstream_read_number(stream, 3);
		update_flags |= 4;
	}
	if (bitstream_read_flag(stream))
	{
		update->is_blocking_teleporter = bitstream_read_flag(stream);
		update_flags |= 8;
	}
	if (bitstream_read_flag(stream))
	{
		memset(&update->connection_statistics, 0, sizeof(update->connection_statistics));
		update->connection_statistics.valid = bitstream_read_flag(stream);
		if (update->connection_statistics.valid)
		{
			update->connection_statistics.a[0] = (short)bitstream_read_number(stream, 16);
			update->connection_statistics.a[1] = (short)bitstream_read_number(stream, 16);
			update->connection_statistics.a[2] = (short)bitstream_read_number(stream, 16);
		}
		update->connection_statistics.b[0] = (short)bitstream_read_number(stream, 16);
		update->connection_statistics.b[1] = (short)bitstream_read_number(stream, 16);
		update->connection_statistics.b[2] = (short)bitstream_read_number(stream, 16);
		update->connection_statistics.c = (short)bitstream_read_number(stream, 7);
		update_flags |= 0x10;
	}
	if (bitstream_read_flag(stream))
	{
		update->remaining_life_count = (short)(bitstream_read_number(stream, 7) - 1);
		update_flags |= 0x20;
	}
	if (bitstream_read_flag(stream))
	{
		update->last_betrayer_index = bitstream_read_number(stream, 5) - 1;
		update_flags |= 0x40;
	}
	if (bitstream_read_flag(stream))
	{
		update->displayed_respawn_time = (short)bitstream_read_number(stream, 10);
		update_flags |= 0x80;
	}
	if (bitstream_read_flag(stream))
	{
		update->is_vehicle_entry_banned = bitstream_read_flag(stream);
		update_flags |= 0x100;
	}
	if (bitstream_read_flag(stream))
	{
		update->is_active_in_game = bitstream_read_flag(stream);
		update_flags |= 0x200;
	}
	if (bitstream_read_flag(stream))
	{
		update->is_sitting_out = bitstream_read_flag(stream);
		update_flags |= 0x400;
	}
	*flags = update_flags;
	return (bool)update_flags;
}

// @retail 0x9ce90
void c_breakable_surface_group_entity_definition::v12(long a, void const *data, long c, s_bitstream *stream)
{
	bitstream_write_buffer(stream, data, 16);
}

// @retail 0x9ceb0
bool c_breakable_surface_group_entity_definition::v13(long a, void *data, s_bitstream *stream)
{
	bitstream_read_buffer(stream, data, 16);
	if (stream->bit_position <= stream->size_in_bytes * 8 && *(short *)data != -1)
		return true;
	return false;
}

// @retail 0x9cef0
bool c_breakable_surface_group_entity_definition::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
	s_bitstream *stream = (s_bitstream *)a7;
	s_flags_writer writer;
	flags_writer_initialize(&writer, stream, 0, 1, a2, a8);
	bool result = false;
	if (writer.space)
	{
		if (flags_writer_begin(&writer, 0, "surface-group-update-exists"))
			bitstream_write_buffer(stream, (void const *)a5, 32);
		flags_writer_end(&writer);
		*(dword *)a3 |= writer.written;
		result = true;
	}
	return result;
}

// @retail 0x9cfa0
bool c_breakable_surface_group_entity_definition::v15(long a, dword *flags, long c, void *data, s_bitstream *stream)
{
	if (bitstream_read_flag(stream))
	{
		bitstream_read_buffer(stream, data, 32);
		*flags |= 1;
	}
	return true;
}

// @retail 0x9d000
bool c_breakable_surface_group_entity_definition::v20(s_entity_slot *entity, dword *flags, long c, dword *mask)
{
	if (*flags & 1)
	{
		dword old_mask = *mask;
		long const &local_4 = entity->slot;
		long i = 0;
		long index = local_4 * 32;
		long *local_1 = (long *)((byte *)g_breakable_surface_slot_tables.slot_pairs + (local_4 << 8) + 4);
		for (; i < 32; i++, local_1 += 2, index++)
		{
			if (index != NONE && index < 0x100)
			{
				long local_2 = local_1[-1];
				long local_3 = *local_1;
				if (local_2 != NONE || local_3 != local_2)
				{
					if (!(byte)breakable_surface_is_intact(local_2, local_3))
					{
						dword local_0 = *mask;
						*mask = local_0 | (1 << i);
					}
					else
					{
						dword local_0 = *mask;
						*mask = local_0 & ~(1 << i);
					}
				}
			}
		}
		if (old_mask != *mask)
			*flags |= 1;
	}
	return true;
}

// @retail 0x9d110
bool c_breakable_surface_group_entity_definition::v23(s_entity_slot *entity, long b, long c, long d)
{
	dword *mask = (dword *)d;
	for (long i = 0; i < 32; i++)
	{
		if (*mask & (1 << i))
		{
			long index = entity->slot * 32 + i;
			if (index != NONE && index < 0x100)
			{
				long bsp = g_breakable_surface_slot_tables.slot_pairs[index].a;
				long bit = g_breakable_surface_slot_tables.slot_pairs[index].b;
				if (bsp != NONE || bit != bsp)
				{
					if ((byte)breakable_surface_is_intact(bsp, bit) && *g_breakable_surface_state)
					{
						dword *bits = (dword *)breakable_surface_intact_mask(bsp);
						bits[bit >> 5] &= ~(1 << (bit & 31));
					}
				}
			}
		}
	}
	return true;
}

/* the scenario's block of object names the events refer to by index */
struct s_event_scenario_view
{
	byte unknown000[0x3d8];
	long object_name_count;
	long *object_names;
};

/* reads the index of an object name, and returns that name or NONE */
__forceinline long event_read_scenario_object_name(s_bitstream *stream)
{
	long result = NONE;
	long index = bitstream_read_number(stream, 9) - 1;
	if (index != NONE)
	{
		s_event_scenario_view *scenario = (s_event_scenario_view *)g_scenario;
		result = NONE;
		if (scenario && scenario->object_name_count > 0)
		{
			if ((index < 0 ? 0 : (index > scenario->object_name_count - 1 ? scenario->object_name_count - 1 : index)) == index)
				result = scenario->object_names[index];
		}
	}
	return result;
}

struct s_unit_pickup_event_data
{
	short type;
	long object_name;
	byte extra[2];
};

struct s_unit_melee_damage_event_data
{
	long object_name;
	long damage_type;
	long material;
	long response;
	byte location[2];
	real scale;
	byte region;
};

void scenario_object_name_encode(long object_name, s_bitstream *stream);

// @retail 0x9feb0
void c_unit_pickup_event_definition::v9(long a, void const *data, s_bitstream *stream)
{
	s_unit_pickup_event_data const *event = (s_unit_pickup_event_data const *)data;
	stream_write_checked(stream, event->type, 3);
	scenario_object_name_encode(event->object_name, stream);
	if (event->type == 1)
		bitstream_write_buffer(stream, event->extra, 16);
}

// @retail 0x9f5c0
void c_unit_melee_damage_event_definition::v9(long a, void const *data, s_bitstream *stream)
{
	s_unit_melee_damage_event_data const *event = (s_unit_melee_damage_event_data const *)data;
	scenario_object_name_encode(event->object_name, stream);
	stream_write_bit(stream, event->damage_type != NONE);
	if (event->damage_type != NONE)
	{
		stream_write_checked(stream, event->damage_type, 8);
		stream_write_bit(stream, event->material != NONE);
		if (event->material != NONE)
			stream_write_checked(stream, event->material, 10);
		stream_write_checked(stream, event->response, 17);
	}
	bitstream_write_buffer(stream, event->location, 16);
	bitstream_write_number(stream, real_to_long(event->scale * 255.0f), 8);
	stream_write_checked(stream, event->region, 8);
}

real __fastcall direction_unpack_unit_vector(dword index, vector3f *direction);
void bitstream_write_direction(s_bitstream *stream, vector3f const *direction);

static inline void event_write_direction(s_bitstream *stream, vector3f const *direction)
{
	bitstream_write_direction(stream, direction);
}

void simulation_write_position(s_bitstream *stream, real const *position, long bits, bool keep_inside);
void simulation_read_position(s_bitstream *stream, real *position, long bits);

struct s_surface_damage_event_data
{
	long instance_index;
	long intact_bit_index;
	long collision_surface_index;
	byte payload[8];
	bool no_direction;
	vector3f direction;
	vector3f position;
	long object_name;
};

// @retail 0x9ca90
void c_breakable_surface_damage_event_definition::v9(long a, void const *data, s_bitstream *stream)
{
	s_surface_damage_event_data const *event = (s_surface_damage_event_data const *)data;
	stream_write_checked(stream, event->instance_index + 1, 10);
	stream_write_checked(stream, event->intact_bit_index + 1, 8);
	stream_write_checked(stream, event->collision_surface_index + 1, 17);
	bitstream_write_buffer(stream, event->payload, 64);
	stream_write_bit(stream, event->no_direction);
	if (!event->no_direction)
		bitstream_write_direction(stream, &event->direction);
	real const *local_0 = &event->position.i;
	real const *const *local_1 = &local_0;
	simulation_write_position(stream, *local_1, 13, false);
	scenario_object_name_encode(event->object_name, stream);
}

// @retail 0x9f3a0
void c_unit_grenade_release_event_definition::v9(long a, void const *data, s_bitstream *stream)
{
	s_unit_grenade_release_event_data const *event = (s_unit_grenade_release_event_data const *)data;
	stream_write_checked(stream, event->type, 1);
	real const *local_0 = &event->position.i;
	real const *const *local_1 = &local_0;
	simulation_write_position(stream, *local_1, 16, false);
	bitstream_write_direction(stream, &event->velocity);
}

// @retail 0x9f410
bool c_unit_grenade_release_event_definition::v10(long a, void *data, s_bitstream *stream)
{
	s_unit_grenade_release_event_data *event = (s_unit_grenade_release_event_data *)data;
	event->type = (short)bitstream_read_number(stream, 1);
	simulation_read_position(stream, &event->position.i, 16);
	dword direction = bitstream_read_number(stream, 17);
	direction_unpack_unit_vector(direction, &event->velocity);
	if (event->type >= 0 && event->type < 2)
		return true;
	return false;
}

static inline long event_scenario_object_name(long index)
{
	s_event_scenario_view *scenario = (s_event_scenario_view *)g_scenario;
	long result = NONE;
	if (scenario && scenario->object_name_count > 0)
	{
		if ((index < 0 ? 0 : (index > scenario->object_name_count - 1 ? scenario->object_name_count - 1 : index)) == index)
			result = scenario->object_names[index];
	}
	return result;
}

// @retail 0x9cbc0
bool c_breakable_surface_damage_event_definition::v10(long a, void *data, s_bitstream *stream)
{
	s_surface_damage_event_data *event = (s_surface_damage_event_data *)data;
	event->instance_index = bitstream_read_number(stream, 10) - 1;
	event->intact_bit_index = bitstream_read_number(stream, 8) - 1;
	event->collision_surface_index = bitstream_read_number(stream, 17) - 1;
	bitstream_read_buffer(stream, event->payload, 64);
	event->no_direction = bitstream_read_flag(stream);
	if (!event->no_direction)
	{
		dword direction = bitstream_read_number(stream, 17);
		direction_unpack_unit_vector(direction, &event->direction);
	}
	else
		event->direction = *g_real_math_up3d;
	simulation_read_position(stream, &event->position.i, 13);
	long object_name = NONE;
	long index = bitstream_read_number(stream, 9) - 1;
	if (index != NONE)
		object_name = event_scenario_object_name(index);
	event->object_name = object_name;
	return true;
}

#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= (1 << (bit))) : ((flags) &= ~(1 << (bit))))

/* the data of a damage aftermath event */
struct s_damage_aftermath_event_data
{
	long object_name;
	long unknown04;
	short damage_type;
	bool has_direction;
	byte unknown0b;
	vector3f direction;
	real damage_scale;
	real player_effect_scale;
	union
	{
		dword flags;
		struct
		{
			dword flag0 : 1;
			dword was_shield_depleted : 1;
			dword is_area_damage : 1;
			dword has_base_damage : 1;
			dword is_friendly_fire : 1;
			dword suppresses_reactions : 1;
			dword is_instant_kill : 1;
			dword hit_lethal_region : 1;
			dword flag8 : 1;
			dword is_outside_blast : 1;
		};
	};
	real shield_damage;
	real body_damage;
	short hit_location_index;
	short hit_node_index;
	long reaction_type;
	byte damage_kind_and_modifier;
};

// @retail 0x9bf30
void c_damage_aftermath_event_definition::v9(long a, void const *data, s_bitstream *stream)
{
	s_damage_aftermath_event_data const *event = (s_damage_aftermath_event_data const *)data;
	scenario_object_name_encode(event->object_name, stream);
	stream_write_checked(stream, event->damage_type + 1, 5);
	stream_write_bit(stream, event->has_direction);
	if (event->has_direction)
		event_write_direction(stream, &event->direction);
	bitstream_write_number(stream, real_to_long(event->damage_scale * 15.5f), 5);
	bitstream_write_number(stream, real_to_long(event->player_effect_scale * 15.5f), 5);
	stream_write_bit(stream, TEST_FIELD_BIT(event->was_shield_depleted));
	stream_write_bit(stream, TEST_FIELD_BIT(event->is_area_damage));
	stream_write_bit(stream, TEST_FIELD_BIT(event->has_base_damage));
	stream_write_bit(stream, TEST_FIELD_BIT(event->is_friendly_fire));
	stream_write_bit(stream, TEST_FIELD_BIT(event->suppresses_reactions));
	stream_write_bit(stream, TEST_FIELD_BIT(event->is_instant_kill));
	stream_write_bit(stream, TEST_FIELD_BIT(event->is_outside_blast));
	stream_write_bit(stream, TEST_FIELD_BIT(event->hit_lethal_region));
	bitstream_write_number(stream, real_to_long(event->body_damage * (127.0f / 9.0f)), 7);
	bitstream_write_number(stream, real_to_long(event->shield_damage * 21.0f), 6);
	stream_write_checked(stream, event->hit_location_index + 1, 4);
	stream_write_checked(stream, event->hit_node_index + 1, 8);
	stream_write_checked(stream, event->reaction_type, 3);
	stream_write_checked(stream, event->damage_kind_and_modifier, 8);
}

static __forceinline real damage_event_dequantize_real(long arg_0, long arg_1, real arg_2, real arg_3)
{
	real local_0;
	if (arg_0 == 0)
		local_0 = arg_2;
	else if (arg_0 >= arg_1)
		local_0 = arg_3;
	else
		local_0 = (arg_2 * (arg_1 - arg_0) + arg_3 * arg_0) / arg_1;
	return local_0;
}

// @retail 0x9c350
bool c_damage_aftermath_event_definition::v10(long a, void *data, s_bitstream *stream)
{
	s_damage_aftermath_event_data *event = (s_damage_aftermath_event_data *)data;
	event->object_name = event_read_scenario_object_name(stream);
	event->damage_type = (short)(bitstream_read_number(stream, 5) - 1);
	event->unknown04 = 0;
	event->has_direction = bitstream_read_flag(stream);
	if (event->has_direction)
	{
		dword direction = bitstream_read_number(stream, 17);
		direction_unpack_unit_vector(direction, &event->direction);
	}
	else
		event->direction = *g_real_math_zero_vector3d;
	event->damage_scale = damage_event_dequantize_real(bitstream_read_number(stream, 5), 31, 0.0f, 2.0f);
	event->player_effect_scale = damage_event_dequantize_real(bitstream_read_number(stream, 5), 31, 0.0f, 2.0f);
	event->flags = 0;
	SET_FLAG(event->flags, 1, bitstream_read_flag(stream));
	SET_FLAG(event->flags, 2, bitstream_read_flag(stream));
	SET_FLAG(event->flags, 3, bitstream_read_flag(stream));
	SET_FLAG(event->flags, 4, bitstream_read_flag(stream));
	SET_FLAG(event->flags, 5, bitstream_read_flag(stream));
	SET_FLAG(event->flags, 6, bitstream_read_flag(stream));
	SET_FLAG(event->flags, 9, bitstream_read_flag(stream));
	SET_FLAG(event->flags, 7, bitstream_read_flag(stream));
	event->body_damage = event_dequantize_real(bitstream_read_number(stream, 7), 127, 0.0f, 9.0f);
	event->shield_damage = event_dequantize_real(bitstream_read_number(stream, 6), 63, 0.0f, 3.0f);
	event->hit_location_index = (short)(bitstream_read_number(stream, 4) - 1);
	event->hit_node_index = (short)(bitstream_read_number(stream, 8) - 1);
	event->reaction_type = bitstream_read_number(stream, 3);
	event->damage_kind_and_modifier = (byte)bitstream_read_number(stream, 8);
	return true;
}

// @retail 0x9ff20
bool c_unit_pickup_event_definition::v10(long a, void *data, s_bitstream *stream)
{
	s_unit_pickup_event_data *event = (s_unit_pickup_event_data *)data;
	event->type = (short)bitstream_read_number(stream, 3);
	event->object_name = event_read_scenario_object_name(stream);
	if (event->type == 1)
		bitstream_read_buffer(stream, event->extra, 16);
	return true;
}

// @retail 0x9f780
bool c_unit_melee_damage_event_definition::v10(long a, void *data, s_bitstream *stream)
{
	s_unit_melee_damage_event_data *event = (s_unit_melee_damage_event_data *)data;
	event->object_name = event_read_scenario_object_name(stream);
	if (bitstream_read_flag(stream))
	{
		event->damage_type = bitstream_read_number(stream, 8);
		if (bitstream_read_flag(stream))
		{
			event->material = bitstream_read_number(stream, 10);
			event->response = bitstream_read_number(stream, 17);
		}
		else
		{
			event->material = NONE;
			event->response = bitstream_read_number(stream, 17);
		}
	}
	else
	{
		event->damage_type = NONE;
		event->material = NONE;
		event->response = NONE;
	}
	bitstream_read_buffer(stream, event->location, 16);
	event->scale = event_dequantize_real(bitstream_read_number(stream, 8), 255, 0.0f, 1.0f);
	event->region = (byte)bitstream_read_number(stream, 8);
	return true;
}

// @retail 0x9bef0
void c_damage_aftermath_event_definition::v8(long a, long b, long c, long size, char *buffer)
{
	string_format_bounded(buffer, size, "damage aftermath: relevance=%5.3f", v7(a, b, c));
}

struct s_unit_update_record_weapon
{
	long definition_index;
	short objective_index;
	short loaded_round_count;
	short reserve_round_count;
	byte field_a[2];
	real heat;
};

struct s_unit_update_record
{
	byte field_0[0x90];
	short controlling_player_index;
	short actor_slot_index;
	long vehicle_entity_index;
	short seat_index;
	byte field_9a[2];
	real desired_aim_x;
	real desired_aim_y;
	real desired_aim_z;
	long requested_loadout;
	s_unit_update_record_weapon weapons[4];
	short grenade_counts;
	byte has_active_camouflage;
	byte field_ef;
	real camouflage_strength;
	real camouflage_fade_rate;
};

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

static __forceinline long unit_get_weapon_in_slot(long arg_0, short arg_1)
{
	long local_0 = NONE;
	if (arg_1 != NONE)
	{
		byte *local_1 = (byte *)((s_object_header *)g_object_headers->data)[arg_0 & 0xffff].object;
		local_0 = ((long *)(local_1 + 0x218))[arg_1];
	}
	return local_0;
}

/* copies each requested unit field that changed into the update record and returns the mask of what changed */
// @retail 0x9d450
long c_unit_type::v27(long arg_0, long arg_1, long arg_2, long arg_3)
{
	s_unit_update_record *local_2 = (s_unit_update_record *)arg_3;
	long local_18 = (arg_0 & 0xffff) * 12;
	byte *local_1 = *(byte **)(local_18 + (long)g_object_headers->data + 8);
	dword local_3 = (dword)arg_1;
	long local_4 = simulation_object_collect_changes(arg_0, local_3 & 0x3ff, arg_3, this);
	if (local_3 & 0x400)
	{
		long local_5 = *(long *)(local_1 + 0x13c);
		short local_7 = *(short *)(local_1 + 0x130);
		short local_6 = NONE;
		if (local_5 != NONE)
			local_6 = *(short *)(local_1 + 0x13c);
		if (local_6 == NONE || local_7 == NONE)
		{
			if (local_2->controlling_player_index != local_6 || local_2->actor_slot_index != local_7)
			{
				local_2->controlling_player_index = local_6;
				local_2->actor_slot_index = local_7;
				local_4 |= 0x400;
			}
		}
	}
	if (local_3 & 0x800)
	{
		long local_5 = NONE;
		short local_6 = NONE;
		long local_7 = *(long *)(local_1 + 0x14);
		if (local_7 != NONE)
		{
			short local_8 = *(short *)(local_1 + 0x1fc);
			if (local_8 != NONE)
			{
				local_5 = simulation_object_get_owned_entity(local_7);
				if (local_5 != NONE)
					local_6 = local_8;
			}
		}
		if (local_2->vehicle_entity_index != local_5 || local_2->seat_index != local_6)
		{
			local_2->vehicle_entity_index = local_5;
			local_2->seat_index = local_6;
			local_4 |= 0x800;
		}
	}
	if (local_3 & 0x1000)
	{
		if (!(fabs(local_2->desired_aim_x - *(real *)(local_1 + 0x15c)) < 0.0001f &&
			fabs(local_2->desired_aim_y - *(real *)(local_1 + 0x160)) < 0.0001f &&
			fabs(local_2->desired_aim_z - *(real *)(local_1 + 0x164)) < 0.0001f))
		{
			local_2->desired_aim_x = *(real *)(local_1 + 0x15c);
			local_2->desired_aim_y = *(real *)(local_1 + 0x160);
			local_2->desired_aim_z = *(real *)(local_1 + 0x164);
			local_4 |= 0x1000;
		}
	}
	if ((local_3 & 0x2000) && memcmp(&local_2->requested_loadout, local_1 + 0x214, sizeof(long)))
	{
		local_2->requested_loadout = *(long *)(local_1 + 0x214);
		local_4 |= 0x2000;
	}
	long local_5 = 0;
	for (long local_16 = 4; local_16 > 0; local_16--)
	{
		if ((local_3 & (1 << (local_5 + 14))) || (local_3 & (1 << (local_5 + 18))))
		{
			long local_8 = unit_get_weapon_in_slot(arg_0, (short)local_5);
			long local_9 = NONE;
			short local_10 = NONE;
			long local_11 = 0;
			long local_12 = 0;
			real local_13 = 0.0f;
			if (local_8 != NONE)
			{
				byte *local_14 = (byte *)((s_object_header *)g_object_headers->data)[local_8 & 0xffff].object;
				local_9 = *(long *)local_14;
				local_10 = *(short *)(local_14 + 0x17e);
				local_13 = *(real *)(local_14 + 0x184);
				byte *local_15 = g_tag_instances[local_9 & 0xffff].bytes;
				if (*(long *)(local_15 + 0x2c0) > 0)
				{
					local_11 = *(short *)(local_14 + 0x22c);
					local_12 = *(short *)(local_14 + 0x22a);
				}
			}
			if ((local_3 & (1 << (local_5 + 14))) && (local_2->weapons[local_5].definition_index != local_9 || local_2->weapons[local_5].objective_index != local_10))
			{
				local_2->weapons[local_5].definition_index = local_9;
				local_2->weapons[local_5].objective_index = local_10;
				local_4 |= 1 << (local_5 + 14);
			}
			if ((local_3 & (1 << (local_5 + 18))) && (local_2->weapons[local_5].loaded_round_count != local_11 || local_2->weapons[local_5].reserve_round_count != local_12 || local_2->weapons[local_5].heat != local_13))
			{
				local_2->weapons[local_5].loaded_round_count = (short)local_11;
				local_2->weapons[local_5].reserve_round_count = (short)local_12;
				local_2->weapons[local_5].heat = local_13;
				local_4 |= 1 << (local_5 + 18);
			}
		}
		local_5++;
	}
	if ((local_3 & 0x400000) && memcmp(&local_2->grenade_counts, local_1 + 0x23e, sizeof(short)))
	{
		local_2->grenade_counts = *(short *)(local_1 + 0x23e);
		local_4 |= 0x400000;
	}
	if (local_3 & 0x800000)
	{
		bool local_8 = false;
		bool local_9 = false;
		bool local_10 = false;
		real local_5 = PIN(*(real *)(local_1 + 0x2b0), 0.0f, 1.0f);
		real local_6 = PIN(*(real *)(local_1 + 0x2b8), 0.0f, 1.0f);
		byte local_7 = (byte)((*(dword *)(local_1 + 0x134) >> 3) & 1);
		if (local_2->has_active_camouflage != local_7)
		{
			local_2->has_active_camouflage = local_7;
			local_8 = true;
		}
		if (local_2->camouflage_strength != local_5)
		{
			local_2->camouflage_strength = local_5;
			local_9 = true;
		}
		if (local_2->camouflage_fade_rate != local_6)
		{
			local_2->camouflage_fade_rate = local_6;
			local_10 = true;
		}
		if (local_8 || local_9 || local_10)
			local_4 |= 0x800000;
	}
	return local_4;
}
