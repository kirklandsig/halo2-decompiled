// @flags /O2 /arch:SSE /Gr
/* Network games keep units, players and groups of breakable surfaces in sync through entity updates
   and events for unit actions, vehicles, damage, pickups and blocked teleporters.
   Start with c_unit_type::collect_object_changes at the end, which finds what changed in a unit. For players and
   surface groups, follow collect_state_changes, write_update, read_update and apply_update. For an event, follow
   encode, decode and apply. The headers unit_player_and_surface_entities.h and event_definitions.h describe these methods.
   simulation_unit_entity_update.cpp has the rest of the unit's methods. simulation_damage_events_apply.cpp
   applies the damage events and handles pickup and blocked teleporter messages. */

#include "simulation_types.h"
#include "simulation_entity_identifier.h"
#include "object_tag_definitions.h"
#include "player_datum.h"
#include "weapons.h"
#include <limits.h>
#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "player_update_fields.h"
#include "weapon_definition.h"
#include "unit_record.h"
#include "x87_round.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "simulation_objects.h"
#include "unit_player_and_surface_entities.h"
#include "entity_relevance.h"
#include "flags_writer.h"
#include "unit_requests.h"
#include <math.h>
#include <string.h>

#include "simulation_unit_events.h"
#include "damage_report.h"
#include "simulation_event_dispatch_and_controls.h"
#include "simulation_entity_object.h"
#include "simulation_relevance.h"
#include "string_format.h"
#include "vehicle_trick_start.h"
#include "unit_action_status.h"
#include "units.h"
#include "unit_object_type.h"
#include "breakable_surface_state.h"
#include "breakable_surface_groups.h"
#include "bitstream_vectors.h"
#include "bit_vector.h"
#include "simulation_player_control_encoding.h"
#include "bitstream_reading_and_writing.h"
#include "simulation_position_encoding.h"
#include "value_limits.h"
#include "port_differences.h"

// The creation mask selects which pending updates may accompany unit creation. The sender estimates the cost
// of creation and of an update for each group of fields in bits. Update estimates include presence bits.
// An update can take fewer bits. For example, a unit without a vehicle sends no vehicle identifier or seat.
enum
{
	k_unit_creation_mask = 0x5dcc3f,
	k_unit_creation_bits = 0x91,
	k_unit_weapon_types_mask = 0x3c000,
	k_unit_weapon_states_mask = 0x3c0000,
	k_control_update_bits = 0x22,
	k_vehicle_update_bits = 0x2c,
	k_aim_update_bits = 0x29,
	k_weapon_set_update_bits = 0x23,
	k_weapon_type_update_bits = 0x27,
	k_weapon_state_update_bits = 0x32,
	k_grenade_update_bits = 0x28,
	k_camouflage_update_bits = 0x1f
};

#define k_melee_scale_factor 255.0f
#define k_aim_component_tolerance 0.0001f

// The sizes of the fields in a player update.
enum
{
	k_player_slot_bits = 5,
	k_death_marker_duration_bits = 16,
	k_death_position_bits = sizeof(point3f) * CHAR_BIT,
	k_speed_multiplier_bits = 16,
	k_speed_multiplier_maximum = 0xffff,
	k_waypoint_action_bits = 3,
	k_connection_sample_bits = 16,
	k_loss_percent_bits = 7,
	k_remaining_lives_bits = 7,
	k_respawn_seconds_bits = 10
};

#define k_speed_multiplier_step 3.0518044e-5f
#define k_speed_multiplier_scale 32767.5f
#define k_maximum_speed_multiplier 2.0f

// Breakable surfaces travel in groups of 32, one bit for each slot in g_breakable_surface_slot_tables.
enum
{
	k_surface_group_index_bits = sizeof(short) * CHAR_BIT,
	k_surface_group_update_flag = 1,
	k_surface_group_byte_shift = 8  // 32 slots of 8 bytes
};
CHECK_SIZE(s_breakable_surface_slot, 8);

// These constants give the estimated event sizes, the widths of individual fields in bits
// and the largest values the fields can carry. An estimate can differ from the number of bits written.
// For example, the melee damage estimate omits the extra indices for a breakable surface.
enum
{
	k_melee_action_bits = 2,
	k_melee_suppress_hit_damage = 1,
	k_melee_action_limit = 3,
	k_pickup_type_bits = 3,
	k_pickup_rounds_bits = 16,
	k_pickup_base_bits = 12,
	k_pickup_ammunition_bits = 0x1c,
	k_grenade_type_bits = 1,
	k_grenade_release_bits = 0x42,
	k_grenade_position_bits = 16,
	// As in the original, estimate_bits counts zero bits for the two that encode writes.
	k_vehicle_trick_bits = 2,
	_vehicle_trick_loop = 3,
	// The estimate for boarding is 32 bits, but encode writes only the five-bit seat index.
	k_vehicle_board_bits = 0x20,
	k_melee_damage_bits = 0x2a,
	k_surface_damage_bits = 0xa0,
	k_section_response_bits = 9,
	k_section_index_bits = 4,
	k_section_response_index_bits = 4,
	k_damage_aftermath_bits = 0x49,
	k_damage_scale_bits = 5,
	k_damage_scale_maximum = 31,
	k_body_damage_bits = 7,
	k_body_damage_maximum = 127,
	k_shield_damage_bits = 6,
	k_shield_damage_maximum = 63,
	k_reaction_animation_bits = 4,
	k_hit_node_bits = 8,
	k_reaction_type_bits = 3,
	k_damage_kind_bits = 8,
	k_melee_scale_bits = 8,
	k_melee_scale_maximum = 255,
	k_melee_material_bits = 16,
	k_breakable_index_bits = 8,
	k_instance_index_bits = 10,
	k_collision_surface_bits = 17,
	k_surface_location_bits = 64,
	k_surface_position_bits = 13
};

/* The state of a multiplayer player as write_update and read_update see it. The host builds the same bytes as
   s_replicated_player_state and the client applies them as s_player_update.
   The packet rate is the channel's limit. The received rate counts bits acknowledged by the other machine.
   A kibibit is 1024 bits.
   The codec reads the death position as bytes, respawn_seconds as ten unsigned bits and the statistics one by one.
   The bits of an update stand for the fields in player_update_fields.h.
   Bit 0 covers the death marker's position and lifetime.
   Bit 1 sets the speed multiplier from 0 to 2. Bit 2 carries the three-bit waypoint action.
   Bits 3 and 4 cover teleporter blocking and connection statistics. Bit 5 gives the remaining lives
   or -1. Bit 6 identifies the first recorded betrayer or NONE. Bit 7 gives the displayed respawn time.
   Bits 8 through 10 say whether the player cannot enter vehicles, is connected or has respawn held.
   Unlike s_replicated_player_state and s_player_update, the codec reads the countdown as a short
   and handles each connection sample separately. */
struct s_game_engine_player_update
{
	byte waypoint_action;
	byte unknown01[3];
	long death_marker_duration_ticks;
	byte death_position[sizeof(point3f)];
	real speed_scale;
	bool has_teleporter_warning;
	byte unknown19;
	short remaining_life_count;
	long betrayer_slot_index;
	short respawn_seconds;
	bool has_vehicle_entry_ban;
	bool connected;
	bool respawn_held;
	byte unknown25;
	struct
	{
		bool has_optional_samples;
		byte unknown01;
		short optional_samples[3];
		short delay_milliseconds;
		short packets_per_second_tenths;
		short received_kibibits_per_second_tenths;
		short loss_percent;
	} connection_statistics;
};
CHECK_SIZE(s_game_engine_player_update, 0x38);
CHECK_OFFSET(s_game_engine_player_update, speed_scale, 0x14);
CHECK_OFFSET(s_game_engine_player_update, connection_statistics, 0x26);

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

/* The object lookup ignores the salt, the high word that distinguishes successive uses of a slot. */
#define OBJECT_HEADER(index) (&((s_simulation_object_header *)g_object_headers->data)[(index) & k_object_pool_index_mask])
#define OBJECT(index) (OBJECT_HEADER(index)->object)
#define UNIT_OBJECT(index) (((s_unit_header *)g_object_headers->data)[(index) & k_object_pool_index_mask].unit)

/* Returns the entity identifier of a group of breakable surfaces, or NONE outside groups 0 to 7. */
static long surface_group_identifier(long slot)
{
	long id = NONE;

	if (slot >= 0 && slot < s_breakable_surface_slot_tables::k_surface_group_count)
		id = g_breakable_surface_slot_tables.slot_identifiers[slot];
	return id;
}

/* Returns the entity identifier in the slot of a player, 0 to 15, or NONE without a multiplayer engine. */
static long player_entity_identifier(short index)
{
	long id = NONE;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		id = g_multiplayer_match_state->slots[index];
	return id;
}

/* Returns the entity identifier in the slot of a player, or NONE if manager, the current engine, is null. */
static long player_entity_for_engine(c_game_engine_interface *manager, short index)
{
	long id = NONE;

	if (manager)
		id = g_multiplayer_match_state->slots[index];
	return id;
}

// Returns the entity type for a biped.
// Every entity type begins with its name and sizes. The estimate methods write a size in bits with which the sender
// plans its packets, and the describe methods write a line of text for reports.

// @retail 0x9d200
long c_unit_type::get_entity_type()
{
	return _simulation_entity_unit;
}

// @retail 0x9d210
const char *c_unit_type::get_name()
{
	return "unit";
}

// @retail 0x9d220
long c_unit_type::get_state_size()
{
	return sizeof(s_unit_entity_update);
}

// @retail 0x9d230
long c_unit_type::get_creation_data_size()
{
	return sizeof(s_unit_entity_state);
}

// @retail 0x9b940
long c_unit_type::get_update_field_count()
{
	return k_object_update_field_count + k_unit_extra_field_count;
}

// Returns the mask of fields that can accompany unit creation. These include the death flag, transform,
// velocities, control, vehicle and seat, and both grenade counts. For weapon slots 0 through 2, the mask
// includes the weapon definition, objective index, ammunition and battery use.
// The mask uses the field numbers in simulation_object_state.h and simulation_objects.h.
// @retail 0x9d240
long c_unit_type::get_creation_update_mask()
{
	return k_unit_creation_mask;
}

// Writes the estimated cost in bits of sending the unit's creation data.
// @retail 0x9dcf0
void c_unit_type::estimate_creation_bits(long entity, long observers, long *bits)
{
	*bits = k_unit_creation_bits;
}

// Reports how much this unit matters to the receiving players. A fixed creation weight skips
// the distance check and leaves the reported relevance at -1.
// @retail 0x9dd00
void c_unit_type::describe_creation(s_creation_request *request, long observers, long buffer_size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->entity_type];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, buffer_size, "unit creation: relevance=%5.3f", relevance);
}

// Estimates the smallest update by adding 14 unit presence bits to the shared object estimate, then
// taking the smaller sizes for selected groups. With no shared fields selected the result stays at 14.
// The caller passes the address of the bit count as a long.
// @retail 0x9df10
void c_unit_type::estimate_update_bits(long entity, long pending_update, long bits_address)
{
	s_object_update_flags const *flags = (s_object_update_flags const *)pending_update;
	dword update_flags = flags->flags;
	long result;
	flags->object_minimum_update_bits(&result, this);
	result += k_unit_extra_field_count;
	if ((update_flags & k_unit_control_flag) && result > k_control_update_bits)
		result = k_control_update_bits;
	if ((update_flags & k_unit_vehicle_flag) && result > k_vehicle_update_bits)
		result = k_vehicle_update_bits;
	if ((update_flags & k_unit_aim_flag) && result > k_aim_update_bits)
		result = k_aim_update_bits;
	if ((update_flags & k_unit_update_weapon_set) && result > k_weapon_set_update_bits)
		result = k_weapon_set_update_bits;
	if ((update_flags & k_unit_weapon_types_mask) && result > k_weapon_type_update_bits)
		result = k_weapon_type_update_bits;
	if ((update_flags & k_unit_weapon_states_mask) && result > k_weapon_state_update_bits)
		result = k_weapon_state_update_bits;
	// As in the original, these two tests use the field numbers as masks where the others use the flags.
	if ((update_flags & k_unit_grenades_field) && result > k_grenade_update_bits)
		result = k_grenade_update_bits;
	if (update_flags & k_unit_camouflage_field)
	{
		if (result > k_camouflage_update_bits)
			result = k_camouflage_update_bits;
	}
	*(long *)bits_address = result;
}

// Stores the new identifier in the unit. All entities get the next salt at the same time, so the vehicle in
// the state gets it too.
// @retail 0x9dea0
void c_unit_type::on_identifier_changed(s_simulation_entity *entity)
{
	s_simulation_entity *unit = entity;
	s_unit_entity_update *update = unit->unit_state;

	if (unit->object_index != NONE)
		OBJECT(unit->object_index)->network_entity_index = unit->identifier;
	if (update->vehicle_entity_index != NONE)
	{
		long salt = (unsigned long)update->vehicle_entity_index >> k_entity_salt_shift;
		salt = (salt + 1) % k_entity_salt_count;
		update->vehicle_entity_index = ((byte)salt << k_entity_salt_shift) | (update->vehicle_entity_index & k_entity_index_mask);
	}
}

// Fills in the unit's creation data from the object and its controlling player. The object supplies
// emblem_settings even without a player. The player's separate appearance stays zero in that case.
// @retail 0x9d280
void c_unit_type::fill_creation_data(long object_index, long data_size, s_object_creation_data *state)
{
	s_unit_entity_state *unit_state = (s_unit_entity_state *)state;
	s_unit_record *unit = UNIT_OBJECT(object_index);
	s_unit_record *object;

	memset(unit_state, 0, sizeof(*unit_state));

	// The second lookup after clearing the state matches the original's code.
	object = UNIT_OBJECT(object_index);
	unit_state->definition_index = object->definition_index;
	unit_state->scenario_index = object->scenario_placement_index;
	unit_state->map_item_index = object->map_item_index;
	unit_state->emblem_settings = object->emblem_settings;

	memset(&unit_state->appearance, 0, sizeof(unit_state->appearance));
	if (unit->controlling_player != NONE)
	{
		s_player_appearance *appearance = (s_player_appearance *)PLAYER_DATUM_AT(unit->controlling_player)->appearance;

		unit_state->appearance = *appearance;
	}
	unit_state->team_index = unit->team;
}

// Tells whether a joining machine has to wait for the unit. It does not wait for a dead one.
// @retail 0x9d250
bool c_unit_type::object_required_for_join(long object_index)
{
	return !TEST_FIELD_BIT(OBJECT(object_index)->body_depleted);
}

// Clears the controller and seat assigned by the host and always returns true.
// This lets the game reuse the object.
// @retail 0x9dc90
bool c_unit_type::accept_object(long object_index)
{
	s_unit_record *object = UNIT_OBJECT(object_index);

	object->replicated_parent_index = NONE;
	object->replicated_seat_index = NONE;
	object->replicated_player_index = NONE;
	object->replicated_actor_slot_index = NONE;
	return true;
}

// Returns the multiplayer player type. Each slot in g_multiplayer_match_state holds a player's entity identifier.

// @retail 0x9ac70
long c_game_engine_player_entity_definition::get_entity_type()
{
	return _simulation_entity_game_engine_player;
}

// @retail 0x9ac80
const char *c_game_engine_player_entity_definition::get_name()
{
	return "game-engine-player";
}

// @retail 0x9beb0
long c_game_engine_player_entity_definition::get_state_size()
{
	return sizeof(s_game_engine_player_update);
}

// @retail 0x9bec0
long c_game_engine_player_entity_definition::get_creation_data_size()
{
	return sizeof(short);
}

// @retail 0x9ac90
long c_game_engine_player_entity_definition::get_update_field_count()
{
	return k_player_update_field_count;
}

// @retail 0x9edd0
void c_game_engine_player_entity_definition::estimate_creation_bits(long entity, long observers, long *bits)
{
	*bits = k_player_slot_bits;
}

// Reports the relevance of creating this player for the receiving machines, or -1 for a fixed weight.
// @retail 0x9aca0
void c_game_engine_player_entity_definition::describe_creation(s_creation_request *request, long observers, long buffer_size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->entity_type];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, buffer_size, "player creation: relevance=%5.3f", relevance);
}

// Reports the relevance of a player update and the interval in milliseconds, both -1 for fixed priority.
// @retail 0x9ad20
void c_game_engine_player_entity_definition::describe_update(long request, dword *update, long buffer_size, char *buffer)
{
	real relevance = 0.0f;
	long period = 0;
	simulation_entity_get_update_relevance(&relevance, (s_creation_request const *)request, (s_update_state const *)update, &period);
	string_format_bounded(buffer, buffer_size, "player update: relevance=%5.3f: period=%d", relevance, period);
}

// Counts one presence bit per player field for the smallest update.
// @retail 0x9ad10
void c_game_engine_player_entity_definition::estimate_update_bits(long entity, long pending_update, long *bits)
{
	*bits = k_player_update_field_count;
}

// Returns true if the two speed multipliers differ by less than one step of their 16-bit encoding
// over the range 0 to 2. Ignores all other fields and clears both multipliers regardless of the result.
// @retail 0x9b8e0
bool c_game_engine_player_entity_definition::compare_states(s_game_engine_player_update *first, s_game_engine_player_update *second, long unused)
{
	bool result = false;

	if (fabs(second->speed_scale - first->speed_scale) < k_speed_multiplier_step)
		result = true;
	second->speed_scale = 0.0f;
	first->speed_scale = 0.0f;
	return result;
}

// Writes the slot of the player that owns the entity, or 16 if none does.
// @retail 0x9ad80
void c_game_engine_player_entity_definition::capture_creation_data(s_entity_slot *entity, long data_size, short *slot)
{
	long index;

	for (index = 0; index < k_variant_player_limit; index++)
	{
		if (player_entity_identifier(index) == entity->id)
			break;
	}
	*slot = (short)index;
}

// Asks the game engine to initialize this player's state and always returns true.
// @retail 0x9afb0
bool c_game_engine_player_entity_definition::initialize_state(long data_size, short *creation, long state_size, long state)
{
	g_game_engine_table[g_multiplayer_match_state->engine_index]->initialize_player_state(*creation, state_size, (real *)state);
	return true;
}

// Collects the requested player changes and returns true if a player slot holds this entity.
// The engine compares the requested fields with the player and replaces the mask with the fields
// it writes to the state. The mask can be empty on success.
// @retail 0x9aff0
bool c_game_engine_player_entity_definition::collect_state_changes(s_entity_slot *entity, long flags_address, long state_size, long state)
{
	bool result = false;
	long const &id = entity->id;
	c_game_engine_interface *manager = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long index;

	for (index = 0; index < k_variant_player_limit; index++)
	{
		if (player_entity_for_engine(manager, index) == id)
			break;
	}
	if (index != k_variant_player_limit)
	{
		manager->build_player_update(index, (dword *)flags_address, state_size, (s_replicated_player_state *)state);
		result = true;
	}
	return result;
}

// Gives the player whose entity has the same index the new identifier.
// @retail 0x9b0a0
void c_game_engine_player_entity_definition::on_identifier_changed(s_entity_slot *entity)
{
	long index = 0;
	c_game_engine_interface *manager = g_game_engine_table[g_multiplayer_match_state->engine_index];

	for (; index < k_variant_player_limit; index++)
	{
		long id = player_entity_for_engine(manager, index);

		if (id != NONE && ((entity->id ^ id) & k_entity_index_mask) == 0)
			break;
	}
	if (index != k_variant_player_limit && manager)
	{
		long *slot = &g_multiplayer_match_state->slots[(short)index];

		long slot_id = *slot;
		if (slot_id != NONE)
		{
			long id = entity->id;
			slot_id ^= id;
			if ((slot_id & k_entity_index_mask) == 0)
				*slot = id;
		}
	}
}

// Replaces the entity identifier in the player slot supplied by the sender and always returns true.
// @retail 0x9aeb0
bool c_game_engine_player_entity_definition::create_in_game(s_entity_slot *entity, long data_size, short *slot, long flags, long state_size, long state)
{
	short index = *slot;

	if (player_entity_identifier(index) != NONE)
		g_multiplayer_match_state->slots[index] = NONE;
	g_multiplayer_match_state->slots[index] = entity->id;
	return true;
}

// Applies the update to the player who owns the entity and returns true if the engine accepts it.
// Returns false if no player slot holds the entity.
// @retail 0x9b180
bool c_game_engine_player_entity_definition::apply_update(s_entity_slot *entity, long flags, long state_size, long state)
{
	bool result = false;
	long index = 0;
	c_game_engine_interface *manager = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long id = entity->id;

	for (; index < k_variant_player_limit; index++)
	{
		if (player_entity_for_engine(manager, index) == id)
			break;
	}
	if (index >= 0 && index < k_variant_player_limit)
	{
		if (manager->apply_player_update(index, flags, state_size, (s_player_update *)state))
			result = true;
	}
	return result;
}

// Clears the player's entity identifier and returns true if it finds the player's slot.
// Returns false if no player has this entity.
// @retail 0x9af00
bool c_game_engine_player_entity_definition::remove_from_game(s_entity_slot *entity)
{
	bool result = false;
	long index = 0;
	s_multiplayer_match_state *match_state = g_multiplayer_match_state;
	c_game_engine_interface *manager = g_game_engine_table[match_state->engine_index];
	long entity_id = entity->id;

	for (; index < k_variant_player_limit; index++)
	{
		if (player_entity_for_engine(manager, index) == entity_id)
			break;
	}
	if (index != k_variant_player_limit && entity_id == player_entity_for_engine(manager, index))
	{
		g_multiplayer_match_state->slots[(short)index] = NONE;
		result = true;
	}
	return result;
}

// Returns the entity type for a group of 32 breakable surfaces. Each group has one entry in
// g_breakable_surface_slot_tables.slot_identifiers.

// @retail 0x9cd70
long c_breakable_surface_group_entity_definition::get_entity_type()
{
	return _simulation_entity_breakable_surface_group;
}

// @retail 0x9cd80
const char *c_breakable_surface_group_entity_definition::get_name()
{
	return "breakable-surface-group";
}

// @retail 0x9cd90
long c_breakable_surface_group_entity_definition::get_state_size()
{
	return sizeof(dword);
}

// @retail 0x9cda0
void c_breakable_surface_group_entity_definition::estimate_creation_bits(long entity, long observers, long *bits)
{
	*bits = k_surface_group_index_bits;
}

// Reports the relevance of creating this surface group for the receiving machines, or -1 for a fixed weight.
// @retail 0x9cdb0
void c_breakable_surface_group_entity_definition::describe_creation(s_creation_request *request, long observers, long buffer_size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->entity_type];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, buffer_size, "breakable surface group creation: relevance=%5.3f", relevance);
}

// Reports the relevance of a surface group update and the interval in milliseconds, both -1 for fixed priority.
// @retail 0x9ce30
void c_breakable_surface_group_entity_definition::describe_update(long request, dword *update, long buffer_size, char *buffer)
{
	real relevance = 0.0f;
	long period = 0;
	simulation_entity_get_update_relevance(&relevance, (s_creation_request const *)request, (s_update_state const *)update, &period);
	string_format_bounded(buffer, buffer_size, "breakable surface group update:relevance=%5.3f: period=%d", relevance, period);
}

// Counts one presence bit and one bit per surface for the group's mask.
// @retail 0x9ce20
void c_breakable_surface_group_entity_definition::estimate_update_bits(long entity, long pending_update, long *bits)
{
	*bits = s_breakable_surface_slot_tables::k_surface_group_size + 1;
}

// Copies the group number into the creation data.
// @retail 0x9cfd0
void c_breakable_surface_group_entity_definition::capture_creation_data(s_entity_slot *entity, long data_size, short *slot)
{
	*slot = (short)entity->slot;
}

// Initializes the group's mask with all surfaces intact and always returns true.
// @retail 0x9cff0
bool c_breakable_surface_group_entity_definition::initialize_state(long data_size, long creation, long state_size, long *state)
{
	*state = 0;
	return true;
}

// Gives the group the new identifier if its entity has the same index.
// @retail 0x9d0a0
void c_breakable_surface_group_entity_definition::on_identifier_changed(s_entity_slot *entity)
{
	long slot = entity->slot;
	long id = surface_group_identifier(slot);

	if (id != NONE && ((entity->id ^ id) & k_entity_index_mask) == 0)
		g_breakable_surface_slot_tables.slot_identifiers[slot] = entity->id;
}

// Stores the group number in the entity and always returns true.
// If the creation includes an update, applies its mask of broken surfaces.
// @retail 0x9d0e0
bool c_breakable_surface_group_entity_definition::create_in_game(s_entity_slot *entity, long data_size, short *slot, long flags, long state_size, long state)
{
	entity->slot = *slot;
	if (flags)
		apply_update(entity, flags, state_size, state);
	return true;
}

// Clears the entity's group number and always returns true.
// @retail 0x9d1b0
bool c_breakable_surface_group_entity_definition::remove_from_game(s_entity_slot *entity)
{
	entity->slot = NONE;
	return true;
}

// Registers the entity as the one for its group and always returns true. Group numbers other than 0 through 7
// have no place in the table and are ignored.
// @retail 0x9d1c0
bool c_breakable_surface_group_entity_definition::accept_on_host_change(s_entity_slot *entity)
{
	long slot = entity->slot;

	if (slot >= 0 && slot < s_breakable_surface_slot_tables::k_surface_group_count)
	{
		if (surface_group_identifier(slot) != NONE)
			g_breakable_surface_slot_tables.slot_identifiers[slot] = NONE;
		g_breakable_surface_slot_tables.slot_identifiers[slot] = entity->id;
	}
	return true;
}

/* Vehicle tricks and the events for entering, leaving and boarding a vehicle each carry one value. */
struct s_vehicle_event_data
{
	union
	{
		long trick;
		long seat_index;
	};
};

// The sender asks an event for its size in bits (estimate_bits) and then writes it (encode). The receiver reads it
// (decode) and carries it out (apply). For events that name entities, apply looks up their objects in order.
// A surface damage event names no entities. Its payload identifies the surface.

// @retail 0x9f9e0
const char *c_unit_melee_initiate_event_definition::get_event_name()
{
	return "unit-melee-initiate";
}

// @retail 0x9f9f0
void c_unit_melee_initiate_event_definition::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_melee_action_bits;
}

// @retail 0x9fe20
const char *c_unit_pickup_event_definition::get_event_name()
{
	return "unit-pickup";
}

// Writes the estimated pickup size to bits. A pickup takes 12 bits, plus 16 bits for the
// number of rounds if the unit takes ammunition.
// @retail 0x9fe40
void c_unit_pickup_event_definition::estimate_bits(void *queued_event, long context, long *bits)
{
	long result = k_pickup_base_bits;
	s_unit_pickup_event_data const *pickup = (s_unit_pickup_event_data const *)((s_replication_event_node *)queued_event)->data;
	if (pickup->type == _unit_takes_ammunition)
		result = k_pickup_ammunition_bits;
	*bits = result;
}

// @retail 0x9a5e0
long c_unit_grenade_release_event_definition::event_type()
{
	return _simulation_event_grenade_release;
}

// @retail 0x9f330
const char *c_unit_grenade_release_event_definition::get_event_name()
{
	return "unit-grenade-release";
}

// @retail 0x9f340
long c_unit_grenade_release_event_definition::payload_size()
{
	return sizeof(s_unit_grenade_release_event_data);
}

// @retail 0x9f350
void c_unit_grenade_release_event_definition::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_grenade_release_bits;
}

// @retail 0x9fcf0
const char *c_vehicle_trick_event_definition::get_event_name()
{
	return "vehicle-trick";
}

// @retail 0x9b950
void c_event_definition::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = 0;
}

// @retail 0x9fb90
long c_vehicle_flip_event_definition::event_type()
{
	return _simulation_event_vehicle_flip;
}

// @retail 0x9fba0
const char *c_vehicle_flip_event_definition::get_event_name()
{
	return "vehicle-flip";
}

// @retail 0x9f180
long c_unit_grenade_initiate_event_definition::event_type()
{
	return _simulation_event_grenade_start;
}

// @retail 0x9f190
const char *c_unit_grenade_initiate_event_definition::get_event_name()
{
	return "unit-grenade-initiate";
}

// @retail 0x9f1a0
void c_unit_grenade_initiate_event_definition::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_grenade_type_bits;
}

// @retail 0x9eef0
const char *c_unit_board_vehicle_event_definition::get_event_name()
{
	return "unit-board-vehicle";
}

// @retail 0x9ef00
void c_unit_board_vehicle_event_definition::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_vehicle_board_bits;
}

// @retail 0x9edc0
const char *c_unit_exit_vehicle_event_definition::get_event_name()
{
	return "unit-exit-vehicle";
}

// Requests that a unit leave a vehicle and returns true once it issues the request.
// The unit must still occupy the vehicle and seat named by the sender. It can refuse the request.
// @retail 0x9ee20
bool c_unit_exit_vehicle_event_definition::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	long vehicle_index = simulation_entity_get_object(entities[1]);
	if (unit_index != NONE && vehicle_index != NONE)
	{
		s_record_pool *object_headers = g_object_headers;
		s_object_header_datum *headers = (s_object_header_datum *)object_headers->data;
		if (((1 << headers[unit_index & k_object_pool_index_mask].type) & k_object_unit_mask) &&
			((1 << ((s_object_header_datum *)object_headers->data)[vehicle_index & k_object_pool_index_mask].type) & k_object_unit_mask))
		{
			s_unit_record *unit = UNIT_OBJECT(unit_index);
			if (unit->parent_index != NONE && unit->parent_index == vehicle_index &&
				unit->parent_seat_index != NONE && unit->parent_seat_index == ((s_vehicle_event_data const *)payload)->seat_index)
			{
				unit_request_by_type(unit_index, _unit_request_vehicle_exit);
				result = true;
			}
		}
	}
	return result;
}

// Stores value in result, moved into the range from minimum to maximum.
static __forceinline void long_clamp_into(long &result, long value, long minimum, long maximum)
{
	if (value < minimum)
		result = minimum;
	else if (value > maximum)
		result = maximum;
	else
		result = value;
}

// Sets the vehicle's trick, resets its timer and returns true for a vehicle with a trick number from 0 to 3.
// Zero ends the trick, 1 rolls left, 2 rolls right and 3 makes the vehicle loop.
// Returns false for any other number or if the entity does not identify a vehicle.
// @retail 0x9fdb0
bool c_vehicle_trick_event_definition::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long vehicle_index = simulation_entity_get_object(entities[0]);
	if (vehicle_index != NONE && ((1 << ((s_object_header_datum *)g_object_headers->data)[vehicle_index & k_object_pool_index_mask].type) & k_object_vehicle_flag))
	{
		long const &trick = ((s_vehicle_event_data const *)payload)->trick;
		long clamped_trick;
		long_clamp_into(clamped_trick, trick, 0, _vehicle_trick_loop);
		if (clamped_trick == trick)
			result = vehicle_start_trick(vehicle_index, trick);
	}
	return result;
}

// The object's entry in the object table, which has its type.
#define TYPED_OBJECT_HEADER(index) ((s_object_header_datum *)(((index) & k_object_pool_index_mask) * sizeof(s_object_header_datum) + g_object_headers->data))
#define EVENT_UNIT_DEFINITION(object) ((s_unit_definition *)g_tag_instances[(object)->definition_index & k_tag_index_mask].bytes)

// Selects the grenade that the unit is about to throw.
static inline void unit_set_grenade_type(long unit_index, short grenade_type)
{
	s_unit_record *unit = UNIT_OBJECT(unit_index);

	unit->next_grenade_index = (byte)grenade_type;
	unit->current_grenade_index = (byte)grenade_type;
}

// Requests that a unit enter a vehicle seat and returns true if the request handler accepts entry.
// The unit must have no parent, both objects must be alive and the seat must accept the unit.
// @retail 0x9ec50
bool c_unit_enter_vehicle_event_definition::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	long vehicle_index = simulation_entity_get_object(entities[1]);
	if (unit_index != NONE && vehicle_index != NONE)
	{
		s_object_header_datum *unit_header = TYPED_OBJECT_HEADER(unit_index);
		if (((1 << unit_header->type) & k_object_unit_mask) && ((1 << TYPED_OBJECT_HEADER(vehicle_index)->type) & k_object_unit_mask))
		{
			s_unit_record *unit = UNIT_OBJECT(unit_index);
			s_unit_record *vehicle = UNIT_OBJECT(vehicle_index);
			if (!TEST_FIELD_BIT(unit->body_depleted) && unit->parent_index == NONE &&
				!TEST_FIELD_BIT(vehicle->body_depleted))
			{
				long const *seat_index = &((s_vehicle_event_data const *)payload)->seat_index;
				if (*seat_index >= 0 && *seat_index < EVENT_UNIT_DEFINITION(vehicle)->unit.seats.count)
				{
					long blocker_index;
					bool is_boarding_seat;
					if (vehicle_seat_can_take_unit(unit_index, vehicle_index, (short)*seat_index, &blocker_index, &is_boarding_seat))
					{
						s_unit_request request;
						memset(&request, 0, sizeof(request));
						request.type = _unit_request_vehicle_entry;
						request.vehicle_entry.object_index = vehicle_index;
						request.vehicle_entry.seat_index = (short)*seat_index;
						result = unit_request_dispatch(unit_index, &request);
					}
				}
			}
		}
	}
	return result;
}

// Requests that a unit board a vehicle and returns true once it issues the boarding request, even if boarding fails.
// Boarding means attacking the rider from a seat on the outside. The unit must occupy the seat named by the event.
// If necessary, first asks another occupant to leave that seat immediately and the unit to enter it.
// @retail 0x9efa0
bool c_unit_board_vehicle_event_definition::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	// The message can name any object here. The other vehicle events look at its type.
	if (unit_index != NONE PORT_AND((1 << TYPED_OBJECT_HEADER(unit_index)->type) & k_object_unit_mask))
	{
		s_unit_record *unit = UNIT_OBJECT(unit_index);
		long vehicle_index = simulation_entity_get_object(entities[1]);
		if (!TEST_FIELD_BIT(unit->body_depleted) && vehicle_index != NONE)
		{
			s_unit_record *vehicle = UNIT_OBJECT(vehicle_index);
			if ((1 << vehicle->signed_object_type) & k_object_vehicle_flag)
			{
				// The boarding seat must have a target seat.
				long const *seat_index = &((s_vehicle_event_data const *)payload)->seat_index;
				if (*seat_index != NONE && !unit_action_active(unit_index, _unit_request_vehicle_board))
				{
					s_unit_definition *definition = EVENT_UNIT_DEFINITION(vehicle);
					if (*seat_index < definition->unit.seats.count)
					{
						s_unit_seat_definition *seat = &((s_unit_seat_definition *)definition->unit.seats.address)[*seat_index];
						if (TEST_FIELD_BIT(seat->flags.is_boarding_seat) && seat->boarding_target_seat != NONE)
						{
							// A rider in the right seat skips entry.
							bool enter = false;
							if (unit->parent_index == NONE)
								enter = true;
							else if (unit->parent_index != vehicle_index || unit->parent_seat_index != *seat_index)
							{
								unit_request_by_type(unit_index, _unit_request_vehicle_exit_immediate);
								enter = true;
							}
							if (!TEST_FIELD_BIT(vehicle->body_depleted) && enter)
							{
								long occupant = unit_seat_find_seated_child(vehicle_index, (short)*seat_index);
								if (occupant != NONE && occupant != unit_index)
									unit_request_by_type(occupant, _unit_request_vehicle_exit_immediate);
								s_unit_request request = { 0 };
								request.type = _unit_request_vehicle_entry;
								request.vehicle_entry.object_index = vehicle_index;
								request.vehicle_entry.seat_index = (short)*seat_index;
								request.vehicle_entry.skips_entry_animation = false;
								request.vehicle_entry.forces_seat_entry = false;
								unit_request_dispatch(unit_index, &request);
							}
							// The unit must occupy the seat before boarding.
							if (unit->parent_index == vehicle_index && unit->parent_seat_index == *seat_index)
							{
								unit_request_by_type(unit_index, _unit_request_vehicle_board);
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

// Requests the grenade throw animation and returns true once it sends the request to a living biped.
// The biped can refuse the request. The grenade itself comes with the release event.
// The empty branches match the original's code.
// @retail 0x9f270
bool c_unit_grenade_initiate_event_definition::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	if (unit_index == NONE)
	{
	}
	else
	{
		s_unit_record *unit = UNIT_OBJECT(unit_index);
		if (unit->signed_object_type != _object_kind_biped)
		{
		}
		else if (TEST_FIELD_BIT(unit->body_depleted))
		{
		}
		else
		{
			s_unit_request request;
			unit_set_grenade_type(unit_index, ((s_unit_action_event_data const *)payload)->type);
			memset(&request, 0, sizeof(request));
			request.type = _unit_request_throw_grenade;
			// Start the animation but leave the throw to the release event.
			request.throw_grenade.cancel = true;
			unit_request_dispatch(unit_index, &request);
			result = true;
		}
	}
	return result;
}

// Requests immediate grenade release from a living biped and returns true once it issues the request.
// The request supplies the origin and direction. The biped can refuse it.
// The empty branches match the original's code.
// @retail 0x9f460
bool c_unit_grenade_release_event_definition::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	if (unit_index == NONE)
	{
	}
	else
	{
		s_unit_record *unit = UNIT_OBJECT(unit_index);
		if (unit->signed_object_type != _object_kind_biped)
		{
		}
		else if (TEST_FIELD_BIT(unit->body_depleted))
		{
		}
		else
		{
			s_unit_grenade_release_event_data const *event = (s_unit_grenade_release_event_data const *)payload;
			s_unit_request request;
			unit_set_grenade_type(unit_index, event->type);
			memset(&request, 0, sizeof(request));
			request.type = _unit_request_throw_grenade;
			request.throw_grenade.immediate = true;
			request.throw_grenade.origin = event->position;
			request.throw_grenade.direction = event->direction;
			unit_request_dispatch(unit_index, &request);
			result = true;
		}
	}
	return result;
}

// Requests a melee attack by a living biped and always returns false. The caller ignores the result.
// The target can be another biped or a vehicle. Any other target becomes NONE.
// A separate melee damage event deals the damage.
// @retail 0x9fac0
bool c_unit_melee_initiate_event_definition::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	long unit_index = simulation_entity_get_object(entities[0]);
	long target_index = simulation_entity_get_object(entities[1]);
	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_OBJECT(unit_index);
		if (target_index != NONE &&
			!((1 << ((s_object_header_datum *)g_object_headers->data)[target_index & k_object_pool_index_mask].type) & k_object_unit_mask))
			target_index = NONE;
		if (unit->signed_object_type == _object_kind_biped && !TEST_FIELD_BIT(unit->body_depleted))
		{
			s_unit_request request;
			memset(&request, 0, sizeof(request));
			request.type = _unit_request_melee_attack;
			request.melee_attack.mode = ((s_unit_action_event_data const *)payload)->type;
			request.melee_attack.suppress_hit_damage = k_melee_suppress_hit_damage;
			request.melee_attack.target_index = target_index;
			unit_request_dispatch(unit_index, &request);
		}
	}
	return false;
}

// Requests a vehicle flip for a unit and returns true if the request handler accepts it.
// Both the vehicle and the unit must be alive. The vehicle receives _unit_request_vehicle_flip.
// @retail 0x9fbf0
bool c_vehicle_flip_event_definition::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long vehicle_index = simulation_entity_get_object(entities[0]);
	long unit_index = simulation_entity_get_object(entities[1]);
	if (vehicle_index != NONE && unit_index != NONE)
	{
		s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
		if (!((1 << headers[vehicle_index & k_object_pool_index_mask].type) & k_object_vehicle_flag))
			goto done;
		{
			if (!((1 << headers[unit_index & k_object_pool_index_mask].type) & k_object_unit_mask))
				goto done;
			{
				s_object_header_datum *current_headers = (s_object_header_datum *)g_object_headers->data;
				if (!TEST_FIELD_BIT(OBJECT(unit_index)->body_depleted) &&
					!TEST_FIELD_BIT(current_headers[vehicle_index & k_object_pool_index_mask].object->body_depleted))
				{
					s_unit_request request;
					request.type = _unit_request_vehicle_flip;
					request.vehicle_flip.flipper_index = unit_index;
					result = unit_request_dispatch(vehicle_index, &request);
				}
			}
		}
	}
done:
	return result;
}

// Identifies the event that deals melee damage, separate from the request to start the attack.
// @retail 0x9f550
long c_unit_melee_damage_event_definition::event_type()
{
	return _simulation_event_melee_damage;
}

// @retail 0x9f560
const char *c_unit_melee_damage_event_definition::get_event_name()
{
	return "unit-melee-damage";
}

// @retail 0x9f570
void c_unit_melee_damage_event_definition::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_melee_damage_bits;
}

// @retail 0x9ebe0
const char *c_unit_enter_vehicle_event_definition::get_event_name()
{
	return "unit-enter-vehicle";
}

// @retail 0x9ca40
const char *c_breakable_surface_damage_event_definition::get_event_name()
{
	return "breakable-surface-damage";
}

// @retail 0x9ca50
long c_breakable_surface_damage_event_definition::payload_size()
{
	return sizeof(s_surface_damage_event_data);
}

// @retail 0x9ca60
void c_breakable_surface_damage_event_definition::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_surface_damage_bits;
}

// Returns zero for the relevance of every surface damage event.
// When the sender uses relevance to set priority, zero gives the event its minimum priority.
// @retail 0xa51e0
real c_breakable_surface_damage_event_definition::relevance(long queued_event, long context, long maximum_distance_bits)
{
	return g_math_real_zero;
}

// @retail 0x9c7d0
const char *c_damage_section_response_event_definition::get_event_name()
{
	return "damage-section-response";
}

// @retail 0x9c7e0
void c_damage_section_response_event_definition::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_section_response_bits;
}

// @retail 0x9bea0
const char *c_damage_aftermath_event_definition::get_event_name()
{
	return "damage-aftermath";
}

// @retail 0x9bee0
void c_damage_aftermath_event_definition::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_damage_aftermath_bits;
}

// Writes the melee attack event's name and its relevance to the receiver into the report buffer.
// Most other describe methods do the same for their events. When priority varies with relevance,
// the dispatcher uses this score to choose a priority between the event's minimum and maximum.
// @retail 0x9fa00
void c_unit_melee_initiate_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "unit-melee-initiate: relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// Writes the kind of melee attack, a normal strike or a lunge.
// @retail 0x9fa40
void c_unit_melee_initiate_event_definition::encode(long data_size, void const *payload, s_bitstream *stream)
{
	stream_write_checked(stream, ((s_unit_action_event_data const *)payload)->type, k_melee_action_bits);
}

// Reads the attack and accepts only a normal strike or a lunge.
// @retail 0x9fa90
bool c_unit_melee_initiate_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_unit_action_event_data *event = (s_unit_action_event_data *)payload;
	event->type = (short)bitstream_read_number(stream, k_melee_action_bits);
	if (event->type > 0 && event->type < k_melee_action_limit)
		return true;
	return false;
}

// @retail 0x9fe70
void c_unit_pickup_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "unit-pickup : relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0x9f360
void c_unit_grenade_release_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "unit-grenade-release: relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0x9fd00
void c_vehicle_trick_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "vehicle-trick: relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// Writes the trick number for the vehicle.
// @retail 0x9fd40
void c_vehicle_trick_event_definition::encode(long data_size, void const *payload, s_bitstream *stream)
{
	stream_write_checked(stream, ((s_vehicle_event_data const *)payload)->trick, k_vehicle_trick_bits);
}

// Reads the two-bit trick number and always returns true. All four values are accepted.
// @retail 0x9fd90
bool c_vehicle_trick_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	((s_vehicle_event_data *)payload)->trick = bitstream_read_number(stream, k_vehicle_trick_bits);
	return true;
}

// @retail 0x9fbb0
void c_vehicle_flip_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "vehicle-flip relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0x9f1b0
void c_unit_grenade_initiate_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "unit-grenade-initiate: relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// Writes the type of grenade the unit is about to throw.
// @retail 0x9f1f0
void c_unit_grenade_initiate_event_definition::encode(long data_size, void const *payload, s_bitstream *stream)
{
	stream_write_checked(stream, ((s_unit_action_event_data const *)payload)->type, k_grenade_type_bits);
}

// Reads the grenade type and returns true for a type the unit can carry.
// @retail 0x9f240
bool c_unit_grenade_initiate_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_unit_action_event_data *event = (s_unit_action_event_data *)payload;
	event->type = (short)bitstream_read_number(stream, k_grenade_type_bits);
	if (event->type >= 0 && event->type < k_unit_grenade_type_count)
		return true;
	return false;
}

// @retail 0x9ef10
void c_unit_board_vehicle_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "unit board vehicle: relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// Writes the seat index shared by the vehicle events.
// @retail 0x9ef50
void c_unit_vehicle_event_definition::encode(long data_size, void const *payload, s_bitstream *stream)
{
	stream_write_checked(stream, ((s_vehicle_event_data const *)payload)->seat_index, k_unit_seat_bits);
}

// Reads the seat index and always returns true. The vehicle event checks the seat when applied.
// @retail 0x9ec30
bool c_unit_vehicle_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	((s_vehicle_event_data *)payload)->seat_index = bitstream_read_number(stream, k_unit_seat_bits);
	return true;
}

// @retail 0x9ede0
void c_unit_exit_vehicle_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "unit exit vehicle: relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0x9f580
void c_unit_melee_damage_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "unit-melee-damage: relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0x9ebf0
void c_unit_enter_vehicle_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "unit enter vehicle: relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0x9ca70
void c_breakable_surface_damage_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	// As in the original, a broken surface is reported as a damage section response.
	// The description names the wrong event and omits relevance.
	string_format_bounded(buffer, buffer_size, "damage section response");
}

// @retail 0x9c7f0
void c_damage_section_response_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "damage section response: relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// Writes the damaged section and the index and kind of its response.
// @retail 0x9c830
void c_damage_section_response_event_definition::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_damage_section_response_event_data const *event = (s_damage_section_response_event_data const *)payload;
	stream_write_checked(stream, event->section_index, k_section_index_bits);
	stream_write_checked(stream, event->response_index, k_section_response_index_bits);
	stream_write_checked(stream, event->kind, 1);
}

// Reads the damaged section, response index and response kind and always returns true.
// @retail 0x9c8e0
bool c_damage_section_response_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_damage_section_response_event_data *event = (s_damage_section_response_event_data *)payload;
	event->section_index = bitstream_read_number(stream, k_section_index_bits);
	event->response_index = bitstream_read_number(stream, k_section_response_index_bits);
	event->kind = bitstream_read_number(stream, 1);
	return true;
}

// Writes the slot of the player this entity represents.
// @retail 0x9ae30
void c_game_engine_player_entity_definition::write_creation_data(long data_size, short const *player_slot, long observers, s_bitstream *stream)
{
	stream_write_checked(stream, *player_slot, k_player_slot_bits);
}

// Reads the player slot and returns true only for slots 0 through 15.
// @retail 0x9ae80
bool c_game_engine_player_entity_definition::read_creation_data(long data_size, void *creation, s_bitstream *stream)
{
	short *index = (short *)creation;
	*index = (short)bitstream_read_number(stream, k_player_slot_bits);
	if (*index >= 0 && *index < k_variant_player_limit)
		return true;
	return false;
}

// Writes the requested fields that fit and returns true if the stream has room for all presence bits
// and the caller's reserved bits. Adds the flags of the fields written to written_flags.
// The result can be true even if no requested field fits.
// @retail 0x9b240
bool c_game_engine_player_entity_definition::write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	s_game_engine_player_update const *update = (s_game_engine_player_update const *)state;
	s_bitstream *stream = (s_bitstream *)output_stream;
	bool result = false;
	s_flags_writer writer;
	flags_writer_initialize(&writer, stream, 0, k_player_update_field_count, requested_flags, reserved_bits);
	if (writer.space)
	{
		// As in the original, the death marker and the separate respawn countdown share a diagnostic name.
		if (flags_writer_begin(&writer, k_player_death_marker_field, "respawn-timer-exists"))
		{
			stream_write_checked(stream, update->death_marker_duration_ticks, k_death_marker_duration_bits);
			bitstream_write_buffer(stream, update->death_position, k_death_position_bits);
		}
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_player_speed_multiplier_field, "speed-multiplier-exists"))
		{
			bitstream_write_number(stream, real_to_long(update->speed_scale * k_speed_multiplier_scale), k_speed_multiplier_bits);
		}
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_player_waypoint_action_field, "waypoint-action-exists"))
			stream_write_checked(stream, (char)update->waypoint_action, k_waypoint_action_bits);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_player_teleporter_warning_field, "blocking-teleporter-exists"))
			bitstream_write_flag(stream, update->has_teleporter_warning);
		flags_writer_end(&writer);

		// Only the first three samples depend on the validity bit.
		if (flags_writer_begin(&writer, k_player_connection_statistics_field, "netdebug-exists"))
		{
			bitstream_write_flag(stream, update->connection_statistics.has_optional_samples);
			if (update->connection_statistics.has_optional_samples)
			{
				stream_write_checked(stream, (word)update->connection_statistics.optional_samples[0], k_connection_sample_bits);
				stream_write_checked(stream, (word)update->connection_statistics.optional_samples[1], k_connection_sample_bits);
				stream_write_checked(stream, (word)update->connection_statistics.optional_samples[2], k_connection_sample_bits);
			}
			stream_write_checked(stream, (word)update->connection_statistics.delay_milliseconds, k_connection_sample_bits);
			stream_write_checked(stream, (word)update->connection_statistics.packets_per_second_tenths, k_connection_sample_bits);
			stream_write_checked(stream, (word)update->connection_statistics.received_kibibits_per_second_tenths, k_connection_sample_bits);
			stream_write_checked(stream, (word)update->connection_statistics.loss_percent, k_loss_percent_bits);
		}
		flags_writer_end(&writer);

		// Lives and the betrayer slot reserve zero for NONE.
		if (flags_writer_begin(&writer, k_player_lives_field, "lives-remaining-exists"))
			stream_write_checked(stream, update->remaining_life_count + 1, k_remaining_lives_bits);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_player_betrayer_field, "last-betrayer-exists"))
			stream_write_checked(stream, update->betrayer_slot_index + 1, k_player_slot_bits);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_player_respawn_seconds_field, "respawn-timer-exists"))
			stream_write_checked(stream, (word)update->respawn_seconds, k_respawn_seconds_bits);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_player_vehicle_ban_field, "vehicle-entrance-ban-exists"))
			bitstream_write_flag(stream, update->has_vehicle_entry_ban);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_player_connected_field, "active-in-game-exists"))
			bitstream_write_flag(stream, update->connected);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_player_respawn_hold_field, "sitting-out-exists"))
			bitstream_write_flag(stream, update->respawn_held);
		flags_writer_end(&writer);
		*written_flags |= writer.written;
		result = true;
	}
	return result;
}

// Reads the player update and returns true if at least one field is present.
// Sets the flags to identify exactly the fields it reads.
// @retail 0x9b710
bool c_game_engine_player_entity_definition::read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream)
{
	s_game_engine_player_update *update = (s_game_engine_player_update *)state;
	dword update_flags = 0;
	// The death marker carries its own lifetime in ticks.
	if (bitstream_read_flag(stream))
	{
		update->death_marker_duration_ticks = bitstream_read_number(stream, k_death_marker_duration_bits);
		bitstream_read_buffer(stream, update->death_position, k_death_position_bits);
		update_flags = 1 << k_player_death_marker_field;
	}
	if (bitstream_read_flag(stream))
	{
		update->speed_scale = event_dequantize_real(bitstream_read_number(stream, k_speed_multiplier_bits),
			k_speed_multiplier_maximum, 0.0f, k_maximum_speed_multiplier);
		update_flags |= 1 << k_player_speed_multiplier_field;
	}
	if (bitstream_read_flag(stream))
	{
		update->waypoint_action = (byte)bitstream_read_number(stream, k_waypoint_action_bits);
		update_flags |= 1 << k_player_waypoint_action_field;
	}
	if (bitstream_read_flag(stream))
	{
		update->has_teleporter_warning = bitstream_read_flag(stream);
		update_flags |= 1 << k_player_teleporter_warning_field;
	}
	// Omitted samples stay zero in the connection report.
	if (bitstream_read_flag(stream))
	{
		memset(&update->connection_statistics, 0, sizeof(update->connection_statistics));
		update->connection_statistics.has_optional_samples = bitstream_read_flag(stream);
		if (update->connection_statistics.has_optional_samples)
		{
			update->connection_statistics.optional_samples[0] = (short)bitstream_read_number(stream, k_connection_sample_bits);
			update->connection_statistics.optional_samples[1] = (short)bitstream_read_number(stream, k_connection_sample_bits);
			update->connection_statistics.optional_samples[2] = (short)bitstream_read_number(stream, k_connection_sample_bits);
		}
		update->connection_statistics.delay_milliseconds = (short)bitstream_read_number(stream, k_connection_sample_bits);
		update->connection_statistics.packets_per_second_tenths = (short)bitstream_read_number(stream, k_connection_sample_bits);
		update->connection_statistics.received_kibibits_per_second_tenths = (short)bitstream_read_number(stream, k_connection_sample_bits);
		update->connection_statistics.loss_percent = (short)bitstream_read_number(stream, k_loss_percent_bits);
		update_flags |= 1 << k_player_connection_statistics_field;
	}
	// Lives and the betrayer slot both use zero for NONE.
	if (bitstream_read_flag(stream))
	{
		update->remaining_life_count = (short)(bitstream_read_number(stream, k_remaining_lives_bits) - 1);
		update_flags |= 1 << k_player_lives_field;
	}
	if (bitstream_read_flag(stream))
	{
		update->betrayer_slot_index = bitstream_read_number(stream, k_player_slot_bits) - 1;
		update_flags |= 1 << k_player_betrayer_field;
	}
	if (bitstream_read_flag(stream))
	{
		update->respawn_seconds = (short)bitstream_read_number(stream, k_respawn_seconds_bits);
		update_flags |= 1 << k_player_respawn_seconds_field;
	}
	if (bitstream_read_flag(stream))
	{
		update->has_vehicle_entry_ban = bitstream_read_flag(stream);
		update_flags |= 1 << k_player_vehicle_ban_field;
	}
	if (bitstream_read_flag(stream))
	{
		update->connected = bitstream_read_flag(stream);
		update_flags |= 1 << k_player_connected_field;
	}
	if (bitstream_read_flag(stream))
	{
		update->respawn_held = bitstream_read_flag(stream);
		update_flags |= 1 << k_player_respawn_hold_field;
	}
	*flags = update_flags;
	return (bool)update_flags;
}

// Writes the group number that tells the receiver which 32 surface slots the mask describes.
// @retail 0x9ce90
void c_breakable_surface_group_entity_definition::write_creation_data(long data_size, void const *creation, long observers, s_bitstream *stream)
{
	bitstream_write_buffer(stream, creation, k_surface_group_index_bits);
}

// Reads the new group number and returns true if the stream contains the whole number and it is not NONE.
// The PC version also requires a group number from 0 through 7.
// @retail 0x9ceb0
bool c_breakable_surface_group_entity_definition::read_creation_data(long data_size, short *group_index, s_bitstream *stream)
{
	bitstream_read_buffer(stream, group_index, k_surface_group_index_bits);
	// The loops in collect_state_changes and apply_update let some surface numbers below zero through.
	PORT_RETURN_IF(*group_index < 0 || *group_index >= s_breakable_surface_slot_tables::k_surface_group_count, false);
	if (stream->bit_position <= stream->size_in_bytes * CHAR_BIT && *group_index != NONE)
		return true;
	return false;
}

// Writes the requested mask of broken surfaces if it fits and returns true if the presence bit
// and the caller's reserved bits fit. The result can be true even when the mask does not fit.
// @retail 0x9cef0
bool c_breakable_surface_group_entity_definition::write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	s_bitstream *stream = (s_bitstream *)output_stream;
	s_flags_writer writer;
	flags_writer_initialize(&writer, stream, 0, 1, requested_flags, reserved_bits);
	bool result = false;
	if (writer.space)
	{
		if (flags_writer_begin(&writer, 0, "surface-group-update-exists"))
			bitstream_write_buffer(stream, (void const *)state, s_breakable_surface_slot_tables::k_surface_group_size);
		flags_writer_end(&writer);
		*written_flags |= writer.written;
		result = true;
	}
	return result;
}

// Reads the group's update and always returns true.
// Reads the mask of broken surfaces and sets its flag only if the mask is present.
// @retail 0x9cfa0
bool c_breakable_surface_group_entity_definition::read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream)
{
	if (bitstream_read_flag(stream))
	{
		bitstream_read_buffer(stream, state, s_breakable_surface_slot_tables::k_surface_group_size);
		*flags |= k_surface_group_update_flag;
	}
	return true;
}

// Updates the group's mask when requested and always returns true. Sets a bit for each broken surface
// and clears it for each intact one. A slot stands for no surface when both its numbers are NONE.
// The request flag stays set even when no bit changes.
// @retail 0x9d000
bool c_breakable_surface_group_entity_definition::collect_state_changes(s_entity_slot *entity, dword *flags, long state_size, dword *mask)
{
	if (*flags & k_surface_group_update_flag)
	{
		dword old_mask = *mask;
		long const &group_index = entity->slot;
		long i = 0;
		long index = group_index * s_breakable_surface_slot_tables::k_surface_group_size;
		// surface_bit_index points to slot_pairs[index].breakable_index. The preceding long is
		// slot_pairs[index].instance_index. Each step advances to the next pair.
		// The byte stride keeps the two group offsets separate to match the original's code.
		long *surface_bit_index = (long *)((byte *)g_breakable_surface_slot_tables.slot_pairs
			+ (group_index << k_surface_group_byte_shift) + (long)offsetof(s_breakable_surface_slot, breakable_index));
		for (; i < s_breakable_surface_slot_tables::k_surface_group_size;
			i++, surface_bit_index += (long)(sizeof(s_breakable_surface_slot) / sizeof(long)), index++)
		{
			if (index != NONE && index < s_breakable_surface_slot_tables::k_surface_slot_count)
			{
				long instance_index = surface_bit_index[-1];  // the instance_index of the same slot
				long surface_bit = *surface_bit_index;
				if (instance_index != NONE || surface_bit != instance_index)
				{
					if (!(byte)breakable_surface_is_intact(instance_index, surface_bit))
					{
						dword current_mask = *mask;
						*mask = current_mask | (1 << i);
					}
					else
					{
						dword current_mask = *mask;
						*mask = current_mask & ~(1 << i);
					}
				}
			}
		}
		if (old_mask != *mask)
			*flags |= k_surface_group_update_flag;
	}
	return true;
}

// Breaks the surfaces selected by the mask without effects and always returns true.
// If breakable surfaces are turned off, it leaves them intact.
// @retail 0x9d110
bool c_breakable_surface_group_entity_definition::apply_update(s_entity_slot *entity, long flags, long state_size, long state)
{
	dword *mask = (dword *)state;
	for (long i = 0; i < s_breakable_surface_slot_tables::k_surface_group_size; i++)
	{
		if (*mask & (1 << i))
		{
			long index = entity->slot * s_breakable_surface_slot_tables::k_surface_group_size + i;
			if (index != NONE && index < s_breakable_surface_slot_tables::k_surface_slot_count)
			{
				long instance_index = g_breakable_surface_slot_tables.slot_pairs[index].instance_index;
				long bit = g_breakable_surface_slot_tables.slot_pairs[index].breakable_index;
				if (instance_index != NONE || bit != instance_index)
				{
					if ((byte)breakable_surface_is_intact(instance_index, bit) &&
						((s_breakable_surface_state *)g_breakable_surface_state)->breaking_enabled)
					{
						dword *bits = (dword *)breakable_surface_intact_mask(instance_index);
						bits[bit >> k_bit_vector_dword_shift] &= ~(1 << (bit & k_bit_vector_dword_mask));
					}
				}
			}
		}
	}
	return true;
}

/* Reads a tag index, which is sent as its place in the scenario's list plus one. Returns NONE for 0 or a place
   outside the list. */
__forceinline long event_read_scenario_definition(s_bitstream *stream)
{
	long result = NONE;
	long index = bitstream_read_number(stream, k_scenario_definition_index_bits) - 1;
	if (index != NONE)
	{
		s_scenario_definition_list *scenario = (s_scenario_definition_list *)g_scenario;
		result = NONE;
		if (scenario && scenario->definition_count > 0)
		{
			if ((index < 0 ? 0 : (index > scenario->definition_count - 1 ? scenario->definition_count - 1 : index)) == index)
				result = scenario->definition_indices[index];
		}
	}
	return result;
}

// Writes the pickup type and item definition. Only an ammunition pickup carries a round count.
// @retail 0x9feb0
void c_unit_pickup_event_definition::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_unit_pickup_event_data const *event = (s_unit_pickup_event_data const *)payload;
	stream_write_checked(stream, event->type, k_pickup_type_bits);
	scenario_definition_index_encode(event->item_definition_index, stream);
	if (event->type == _unit_takes_ammunition)
		bitstream_write_buffer(stream, event->rounds_bytes, k_pickup_rounds_bits);
}

// Writes a melee hit. A hit on a breakable surface always includes the collision surface index.
// A placed copy of geometry, called an instance, has its own surface numbers.
// Only a hit on such a copy also needs the instance index.
// @retail 0x9f5c0
void c_unit_melee_damage_event_definition::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_unit_melee_damage_event_data const *event = (s_unit_melee_damage_event_data const *)payload;
	scenario_definition_index_encode(event->damage_definition_index, stream);
	stream_write_bit(stream, event->breakable_index != NONE);
	if (event->breakable_index != NONE)
	{
		stream_write_checked(stream, event->breakable_index, k_breakable_index_bits);
		stream_write_bit(stream, event->instance_index != NONE);
		if (event->instance_index != NONE)
			stream_write_checked(stream, event->instance_index, k_instance_index_bits);
		stream_write_checked(stream, event->collision_surface_index, k_collision_surface_bits);
	}
	bitstream_write_buffer(stream, event->material_index_bytes, k_melee_material_bits);
	bitstream_write_number(stream, real_to_long(event->scale * k_melee_scale_factor), k_melee_scale_bits);
	stream_write_checked(stream, event->kind_and_modifier, k_damage_kind_bits);
}

// Writes which surface was damaged, by what and from where. Adding one reserves zero for NONE in each surface
// index. The pointer to a pointer matches the original's code.
// @retail 0x9ca90
void c_breakable_surface_damage_event_definition::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_surface_damage_event_data const *event = (s_surface_damage_event_data const *)payload;
	stream_write_checked(stream, event->instance_index + 1, k_instance_index_bits);
	stream_write_checked(stream, event->breakable_index + 1, k_breakable_index_bits);
	stream_write_checked(stream, event->collision_surface_index + 1, k_collision_surface_bits);
	bitstream_write_buffer(stream, event->location_bytes, k_surface_location_bits);
	stream_write_bit(stream, event->no_direction);
	if (!event->no_direction)
		bitstream_write_direction(stream, &event->direction);
	real const *components = &event->origin.i;
	real const *const *components_reference = &components;
	simulation_write_position(stream, *components_reference, k_surface_position_bits, false);
	scenario_definition_index_encode(event->damage_definition_index, stream);
}

// Writes the grenade type, position and direction. The extra pointer to the position matches the original's code.
// @retail 0x9f3a0
void c_unit_grenade_release_event_definition::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_unit_grenade_release_event_data const *event = (s_unit_grenade_release_event_data const *)payload;
	stream_write_checked(stream, event->type, k_grenade_type_bits);
	real const *components = &event->position.x;
	real const *const *components_reference = &components;
	simulation_write_position(stream, *components_reference, k_grenade_position_bits, false);
	bitstream_write_direction(stream, &event->direction);
}

// Reads the grenade's release and returns true for a valid grenade type.
// @retail 0x9f410
bool c_unit_grenade_release_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_unit_grenade_release_event_data *event = (s_unit_grenade_release_event_data *)payload;
	event->type = (short)bitstream_read_number(stream, k_grenade_type_bits);
	simulation_read_position(stream, &event->position.x, k_grenade_position_bits);
	dword direction = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(direction, &event->direction);
	if (event->type >= 0 && event->type < k_unit_grenade_type_count)
		return true;
	return false;
}

/* Returns the tag index at a place in the scenario's list, or NONE outside it. */
static inline long event_scenario_definition(long index)
{
	s_scenario_definition_list *scenario = (s_scenario_definition_list *)g_scenario;
	long result = NONE;
	if (scenario && scenario->definition_count > 0)
	{
		if ((index < 0 ? 0 : (index > scenario->definition_count - 1 ? scenario->definition_count - 1 : index)) == index)
			result = scenario->definition_indices[index];
	}
	return result;
}

// Reads the damage to a surface and always returns true. The direction is straight up when the sender omits it.
// @retail 0x9cbc0
bool c_breakable_surface_damage_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_surface_damage_event_data *event = (s_surface_damage_event_data *)payload;
	event->instance_index = bitstream_read_number(stream, k_instance_index_bits) - 1;
	event->breakable_index = bitstream_read_number(stream, k_breakable_index_bits) - 1;
	event->collision_surface_index = bitstream_read_number(stream, k_collision_surface_bits) - 1;
	bitstream_read_buffer(stream, event->location_bytes, k_surface_location_bits);
	event->no_direction = bitstream_read_flag(stream);
	if (!event->no_direction)
	{
		dword direction = bitstream_read_number(stream, k_direction_bits);
		direction_unpack_unit_vector(direction, &event->direction);
	}
	else
		event->direction = *g_real_math_up3d;
	simulation_read_position(stream, &event->origin.i, k_surface_position_bits);
	long damage_definition_index = NONE;
	long index = bitstream_read_number(stream, k_scenario_definition_index_bits) - 1;
	if (index != NONE)
		damage_definition_index = event_scenario_definition(index);
	event->damage_definition_index = damage_definition_index;
	return true;
}

#define k_damage_scale_factor 15.5f
#define k_quantized_body_damage_limit 127.0f
#define k_shield_damage_factor 21.0f

enum
{
	_aftermath_was_shield_depleted_bit = 1,
	_aftermath_is_area_damage_bit = 2,
	_aftermath_suppresses_reactions_bit = 5,
	_aftermath_hit_lethal_region_bit = 7,
	_aftermath_is_outside_blast_bit = 9
};

#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= (1 << (bit))) : ((flags) &= ~(1 << (bit))))

// Writes the damage and the reaction that other machines have to show. The scales go from 0 to 2 in 5 bits, the
// body damage from 0 to 9 in 7 bits and the shield damage from 0 to 3 in 6 bits.
// @retail 0x9bf30
void c_damage_aftermath_event_definition::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_damage_aftermath_event_data const *event = (s_damage_aftermath_event_data const *)payload;
	scenario_definition_index_encode(event->damage_definition_index, stream);
	stream_write_checked(stream, event->attacker_slot_index + 1, k_player_slot_bits);
	stream_write_bit(stream, event->has_direction);
	if (event->has_direction)
		bitstream_write_direction(stream, &event->direction);
	bitstream_write_number(stream, real_to_long(event->damage_scale * k_damage_scale_factor), k_damage_scale_bits);
	bitstream_write_number(stream, real_to_long(event->player_effect_scale * k_damage_scale_factor), k_damage_scale_bits);
	stream_write_bit(stream, TEST_FIELD_BIT(event->was_shield_depleted));
	stream_write_bit(stream, TEST_FIELD_BIT(event->is_area_damage));
	stream_write_bit(stream, TEST_FIELD_BIT(event->has_base_damage));
	stream_write_bit(stream, TEST_FIELD_BIT(event->is_nonhostile));
	stream_write_bit(stream, TEST_FIELD_BIT(event->suppresses_reactions));
	stream_write_bit(stream, TEST_FIELD_BIT(event->is_instant_kill));
	stream_write_bit(stream, TEST_FIELD_BIT(event->is_outside_blast));
	stream_write_bit(stream, TEST_FIELD_BIT(event->hit_lethal_region));
	bitstream_write_number(stream, real_to_long(event->body_damage * (k_quantized_body_damage_limit / k_body_damage_limit)), k_body_damage_bits);
	bitstream_write_number(stream, real_to_long(event->shield_damage * k_shield_damage_factor), k_shield_damage_bits);
	stream_write_checked(stream, event->reaction_animation_index + 1, k_reaction_animation_bits);
	stream_write_checked(stream, event->hit_node_index + 1, k_hit_node_bits);
	stream_write_checked(stream, event->reaction_type, k_reaction_type_bits);
	stream_write_checked(stream, event->damage_kind_and_modifier, k_damage_kind_bits);
}

/* Turns a number from 0 to maximum back into the value it stands for between minimum_value and maximum_value.
   This separate copy of event_dequantize_real matches the original's code. */
static __forceinline real damage_event_dequantize_real(long value, long maximum, real minimum_value, real maximum_value)
{
	real result;
	if (value == 0)
		result = minimum_value;
	else if (value >= maximum)
		result = maximum_value;
	else
		result = (minimum_value * (maximum - value) + maximum_value * value) / maximum;
	return result;
}

// Reads the damage and the reaction and always returns true. A missing direction becomes a zero vector.
// The flags arrive in the same order as sent, with is_outside_blast before hit_lethal_region.
// @retail 0x9c350
bool c_damage_aftermath_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_damage_aftermath_event_data *event = (s_damage_aftermath_event_data *)payload;
	event->damage_definition_index = event_read_scenario_definition(stream);
	event->attacker_slot_index = (short)(bitstream_read_number(stream, k_player_slot_bits) - 1);
	event->unused_zero = 0;
	event->has_direction = bitstream_read_flag(stream);
	if (event->has_direction)
	{
		dword direction = bitstream_read_number(stream, k_direction_bits);
		direction_unpack_unit_vector(direction, &event->direction);
	}
	else
		event->direction = *g_real_math_zero_vector3d;

	event->damage_scale = damage_event_dequantize_real(bitstream_read_number(stream, k_damage_scale_bits),
		k_damage_scale_maximum, 0.0f, k_damage_scale_limit);
	event->player_effect_scale = damage_event_dequantize_real(bitstream_read_number(stream, k_damage_scale_bits),
		k_damage_scale_maximum, 0.0f, k_damage_scale_limit);

	event->flags = 0;
	SET_FLAG(event->flags, _aftermath_was_shield_depleted_bit, bitstream_read_flag(stream));
	SET_FLAG(event->flags, _aftermath_is_area_damage_bit, bitstream_read_flag(stream));
	SET_FLAG(event->flags, _damage_report_positive_base_damage_bit, bitstream_read_flag(stream));
	SET_FLAG(event->flags, _damage_report_nonhostile_bit, bitstream_read_flag(stream));
	SET_FLAG(event->flags, _aftermath_suppresses_reactions_bit, bitstream_read_flag(stream));
	SET_FLAG(event->flags, _damage_report_killed_outright_bit, bitstream_read_flag(stream));
	SET_FLAG(event->flags, _aftermath_is_outside_blast_bit, bitstream_read_flag(stream));
	SET_FLAG(event->flags, _aftermath_hit_lethal_region_bit, bitstream_read_flag(stream));

	event->body_damage = event_dequantize_real(bitstream_read_number(stream, k_body_damage_bits),
		k_body_damage_maximum, 0.0f, k_body_damage_limit);
	event->shield_damage = event_dequantize_real(bitstream_read_number(stream, k_shield_damage_bits),
		k_shield_damage_maximum, 0.0f, k_shield_damage_limit);
	event->reaction_animation_index = (short)(bitstream_read_number(stream, k_reaction_animation_bits) - 1);
	event->hit_node_index = (short)(bitstream_read_number(stream, k_hit_node_bits) - 1);
	event->reaction_type = bitstream_read_number(stream, k_reaction_type_bits);
	event->damage_kind_and_modifier = (byte)bitstream_read_number(stream, k_damage_kind_bits);
	return true;
}

// Reads the pickup and always returns true. Only ammunition supplies a round count.
// @retail 0x9ff20
bool c_unit_pickup_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_unit_pickup_event_data *event = (s_unit_pickup_event_data *)payload;
	event->type = (short)bitstream_read_number(stream, k_pickup_type_bits);
	event->item_definition_index = event_read_scenario_definition(stream);
	if (event->type == _unit_takes_ammunition)
		bitstream_read_buffer(stream, event->rounds_bytes, k_pickup_rounds_bits);
	return true;
}

// Reads a melee hit and always returns true. Without a breakable surface all three surface indices become NONE.
// A hit on the structure itself leaves only the instance index at NONE. Both branches spell out the collision
// surface read to match the original's code. Only one runs.
// @retail 0x9f780
bool c_unit_melee_damage_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_unit_melee_damage_event_data *event = (s_unit_melee_damage_event_data *)payload;
	event->damage_definition_index = event_read_scenario_definition(stream);
	if (bitstream_read_flag(stream))
	{
		event->breakable_index = bitstream_read_number(stream, k_breakable_index_bits);
		if (bitstream_read_flag(stream))
		{
			event->instance_index = bitstream_read_number(stream, k_instance_index_bits);
			event->collision_surface_index = bitstream_read_number(stream, k_collision_surface_bits);
		}
		else
		{
			event->instance_index = NONE;
			event->collision_surface_index = bitstream_read_number(stream, k_collision_surface_bits);
		}
	}
	else
	{
		event->breakable_index = NONE;
		event->instance_index = NONE;
		event->collision_surface_index = NONE;
	}
	bitstream_read_buffer(stream, event->material_index_bytes, k_melee_material_bits);
	event->scale = event_dequantize_real(bitstream_read_number(stream, k_melee_scale_bits), k_melee_scale_maximum, 0.0f, 1.0f);
	event->kind_and_modifier = (byte)bitstream_read_number(stream, k_damage_kind_bits);
	return true;
}

// Reports the relevance of the damage aftermath to the receiving machine.
// @retail 0x9bef0
void c_damage_aftermath_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "damage aftermath: relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

/* Returns the weapon in one of a unit's four slots, or NONE for slot NONE. */
static __forceinline long unit_get_weapon_in_slot(long unit_index, short slot_index)
{
	long weapon_index = NONE;
	if (slot_index != NONE)
	{
		s_unit_record *unit = UNIT_OBJECT(unit_index);
		weapon_index = unit->weapon_object_indices[slot_index];
	}
	return weapon_index;
}

// Copies requested changes from the unit to its replicated state and returns the bits for changed groups.
// @retail 0x9d450
long c_unit_type::collect_object_changes(long object_index, long requested_flags, long state_size, long state)
{
	s_unit_entity_update *record = (s_unit_entity_update *)state;
	// The original computes the byte offset of the unit header separately.
	long header_offset = (object_index & k_object_pool_index_mask) * (long)sizeof(s_unit_header);
	s_unit_record *unit = ((s_unit_header *)(header_offset + (long)g_object_headers->data))->unit;
	dword flags = (dword)requested_flags;
	long changed_flags = simulation_object_collect_changes(object_index, flags & k_object_update_mask, state, this);

	if (flags & k_unit_control_flag)
	{
		// Control stays unchanged when both the player and actor slot are set.
		long controlling_player = unit->controlling_player;
		short actor_slot_index = unit->actor_slot;
		short player_index = NONE;
		if (controlling_player != NONE)
			player_index = unit->controlling_player_index;
		if (player_index == NONE || actor_slot_index == NONE)
		{
			if (record->controlling_player_index != player_index || record->actor_slot_index != actor_slot_index)
			{
				record->controlling_player_index = player_index;
				record->actor_slot_index = actor_slot_index;
				changed_flags |= k_unit_control_flag;
			}
		}
	}

	if (flags & k_unit_vehicle_flag)
	{
		// A seat is sent only if this machine owns the vehicle entity.
		long vehicle_entity_index = NONE;
		short seat_index = NONE;
		long vehicle_index = unit->parent_index;
		if (vehicle_index != NONE)
		{
			short parent_seat_index = unit->parent_seat_index;
			if (parent_seat_index != NONE)
			{
				vehicle_entity_index = simulation_object_get_owned_entity(vehicle_index);
				if (vehicle_entity_index != NONE)
					seat_index = parent_seat_index;
			}
		}
		if (record->vehicle_entity_index != vehicle_entity_index || record->seat_index != seat_index)
		{
			record->vehicle_entity_index = vehicle_entity_index;
			record->seat_index = seat_index;
			changed_flags |= k_unit_vehicle_flag;
		}
	}

	// Ignore changes smaller than the tolerance on every aim component.
	if (flags & k_unit_aim_flag)
	{
		if (!(fabs(record->desired_aim_x - unit->aim_goal.i) < k_aim_component_tolerance &&
			fabs(record->desired_aim_y - unit->aim_goal.j) < k_aim_component_tolerance &&
			fabs(record->desired_aim_z - unit->aim_goal.k) < k_aim_component_tolerance))
		{
			record->desired_aim_x = unit->aim_goal.i;
			record->desired_aim_y = unit->aim_goal.j;
			record->desired_aim_z = unit->aim_goal.k;
			changed_flags |= k_unit_aim_flag;
		}
	}

	// The four bytes of requested_loadout hold the inventory version and one slot per hand.
	if ((flags & k_unit_update_weapon_set) && memcmp(&record->requested_loadout, &unit->desired_weapon_set, sizeof(long)))
	{
		record->requested_loadout = unit->desired_weapon_set;
		changed_flags |= k_unit_update_weapon_set;
	}

	// Compare each weapon definition separately from its ammunition and battery.
	long weapon_slot = 0;
	for (long remaining_slots = k_unit_weapon_slot_count; remaining_slots > 0; remaining_slots--)
	{
		if ((flags & (1 << (weapon_slot + k_unit_first_weapon_type_field))) ||
			(flags & (1 << (weapon_slot + k_unit_first_weapon_state_field))))
		{
			long weapon_index = unit_get_weapon_in_slot(object_index, (short)weapon_slot);
			long definition_index = NONE;
			short objective_index = NONE;
			long loaded_rounds = 0;
			long reserve_rounds = 0;
			real battery_used_fraction = 0.0f;
			if (weapon_index != NONE)
			{
				// A weapon extends the common object data with ammunition and battery state.
				s_weapon_firing_view *weapon = (s_weapon_firing_view *)((s_simulation_object_header *)g_object_headers->data)
					[weapon_index & k_object_pool_index_mask].object;
				definition_index = weapon->definition_index;
				objective_index = weapon->objective_index;
				battery_used_fraction = weapon->battery_used_fraction;
				s_weapon_definition const *weapon_definition = (s_weapon_definition const *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
				if (weapon_definition->magazine_count > 0)
				{
					loaded_rounds = weapon->magazines[0].rounds_loaded;
					reserve_rounds = weapon->magazines[0].rounds_unloaded;
				}
			}
			if ((flags & (1 << (weapon_slot + k_unit_first_weapon_type_field))) &&
				(record->weapons[weapon_slot].definition_index != definition_index ||
				record->weapons[weapon_slot].objective_index != objective_index))
			{
				record->weapons[weapon_slot].definition_index = definition_index;
				record->weapons[weapon_slot].objective_index = objective_index;
				changed_flags |= 1 << (weapon_slot + k_unit_first_weapon_type_field);
			}
			if ((flags & (1 << (weapon_slot + k_unit_first_weapon_state_field))) &&
				(record->weapons[weapon_slot].loaded_round_count != loaded_rounds ||
				record->weapons[weapon_slot].reserve_round_count != reserve_rounds ||
				record->weapons[weapon_slot].battery_used_fraction != battery_used_fraction))
			{
				record->weapons[weapon_slot].loaded_round_count = (short)loaded_rounds;
				record->weapons[weapon_slot].reserve_round_count = (short)reserve_rounds;
				record->weapons[weapon_slot].battery_used_fraction = battery_used_fraction;
				changed_flags |= 1 << (weapon_slot + k_unit_first_weapon_state_field);
			}
		}
		weapon_slot++;
	}

	// Both grenade counts travel together.
	if ((flags & k_unit_update_grenades) && memcmp(&record->both_grenade_counts, &unit->both_grenade_counts, sizeof(short)))
	{
		record->both_grenade_counts = unit->both_grenade_counts;
		changed_flags |= k_unit_update_grenades;
	}
	if (flags & k_unit_update_camouflage)
	{
		// The three camouflage changes share one update flag.
		bool activity_changed = false;
		bool strength_changed = false;
		bool fade_rate_changed = false;
		real camouflage_strength = PIN(unit->camouflage_strength, 0.0f, 1.0f);
		real camouflage_fade_rate = PIN(unit->camouflage_fade_rate, 0.0f, 1.0f);
		byte has_active_camouflage = (byte)((unit->state_flags >> _unit_camouflage_active_bit) & 1);
		if (record->has_active_camouflage != has_active_camouflage)
		{
			record->has_active_camouflage = has_active_camouflage;
			activity_changed = true;
		}
		if (record->camouflage_strength != camouflage_strength)
		{
			record->camouflage_strength = camouflage_strength;
			strength_changed = true;
		}
		if (record->camouflage_fade_rate != camouflage_fade_rate)
		{
			record->camouflage_fade_rate = camouflage_fade_rate;
			fade_rate_changed = true;
		}
		if (activity_changed || strength_changed || fade_rate_changed)
			changed_flags |= k_unit_update_camouflage;
	}
	return changed_flags;
}
