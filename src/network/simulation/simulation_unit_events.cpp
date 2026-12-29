// @flags /O2 /arch:SSE /Gr
/* Network games keep units, players and groups of breakable surfaces in sync. Each of them is an entity. The sender
   can resend lost creation data. Updates carry selected fields with or after creation. An event reports something
   that happens once: a unit action, a vehicle trick, damage, a pickup or a blocked teleporter.
   The short methods of the entities come first, then those of the events with their apply methods. The rest of the
   file mostly writes and reads packets.
   Start with c_unit_type::collect_object_changes at the end, which finds what changed in a unit. For players and
   surface groups, follow collect_state_changes, write_update, read_update and apply_update. For an event, follow
   encode, decode and apply. Most senders are in simulation_event_senders.cpp. simulation_event_queue.cpp queues
   the events.
   The headers unit_player_and_surface_entities.h and event_definitions.h describe these methods.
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

// The fields that can accompany a unit's creation and the weapon fields of all four slots.
enum
{
	k_unit_creation_weapon_slots_mask = 7,  // slots 0 to 2
	k_unit_all_weapon_slots_mask = (1 << k_unit_weapon_slot_count) - 1,
	k_unit_weapon_types_mask = k_unit_all_weapon_slots_mask << k_unit_first_weapon_type_field,
	k_unit_weapon_states_mask = k_unit_all_weapon_slots_mask << k_unit_first_weapon_state_field,
	k_unit_creation_mask = k_object_creation_update_mask | k_unit_control_flag | k_unit_vehicle_flag |
		(k_unit_creation_weapon_slots_mask << k_unit_first_weapon_type_field) |
		(k_unit_creation_weapon_slots_mask << k_unit_first_weapon_state_field) | k_unit_update_grenades
};

// The estimated sizes of a unit's creation and updates in bits. A presence bit tells the reader whether a field follows.
// A unit's update has 24 of them, ten for the fields of every object and fourteen for its own. Each update estimate
// counts them all and one group of fields. The packet can differ: a weapon type takes 13 bits instead of 15 and
// camouflage 13 instead of 7. A unit without a vehicle sends no vehicle identifier or seat.
enum
{
	k_unit_creation_bits = 145,
	k_unit_update_presence_bits = k_object_update_field_count + k_unit_extra_field_count,
	k_control_update_bits = k_unit_update_presence_bits + 10,
	k_vehicle_update_bits = k_unit_update_presence_bits + 20,
	k_aim_update_bits = k_unit_update_presence_bits + 17,
	k_weapon_set_update_bits = k_unit_update_presence_bits + 11,
	k_weapon_type_update_bits = k_unit_update_presence_bits + 15,
	k_weapon_state_update_bits = k_unit_update_presence_bits + 26,
	k_grenade_update_bits = k_unit_update_presence_bits + 16,
	k_camouflage_update_bits = k_unit_update_presence_bits + 7
};

/* The scale of melee damage runs from 0 to 1 in 255 steps. */
#define k_melee_scale_factor 255.0f

/* Aim that differs by less than this on every axis counts as unchanged. */
#define k_aim_component_tolerance 0.0001f

// The widths of the fields in a player update, in bits. The speed multiplier runs from 0 to 2 in 65535 steps.
enum
{
	k_player_slot_bits = 5,
	k_death_marker_duration_bits = 16,
	k_death_position_bits = sizeof(point3f) * CHAR_BIT,
	k_speed_multiplier_bits = 16,
	k_speed_multiplier_maximum = 0xffff,
	k_marker_activity_bits = 3,
	k_connection_sample_bits = 16,
	k_loss_percent_bits = 7,
	k_remaining_lives_bits = 7,
	k_respawn_seconds_bits = 10
};

#define k_speed_multiplier_step 3.0518044e-5f /* 2 / 65535 */
#define k_speed_multiplier_scale 32767.5f /* 65535 / 2 */
#define k_maximum_speed_multiplier 2.0f

// A group has 32 slots in g_breakable_surface_slot_tables, and some of them can be empty. Its update is a mask with
// one bit per slot, set for a broken surface.
enum
{
	k_surface_group_index_bits = sizeof(short) * CHAR_BIT,
	k_surface_group_update_flag = 1,  // the mask is the only field of the update
	k_surface_group_byte_shift = 8  // 32 slots of 8 bytes
};
CHECK_SIZE(s_breakable_surface_slot, 8);

// The estimated sizes of the event payloads in bits. Where encode writes a different number, the comment above
// estimate_bits gives it.
enum
{
	k_pickup_base_bits = 12,
	k_pickup_ammunition_bits = 28,
	k_grenade_release_bits = 66,
	k_vehicle_board_bits = 32,
	k_melee_damage_bits = 42,
	k_surface_damage_bits = 160,
	k_section_response_bits = 9,
	k_damage_aftermath_bits = 73
};

// The widths of the event fields in bits and the largest numbers that they carry.
enum
{
	k_melee_action_bits = 2,
	k_melee_action_limit = 3,  // 1 is a normal strike and 2 a lunge
	k_pickup_type_bits = 3,
	k_pickup_rounds_bits = 16,
	k_grenade_type_bits = 1,
	k_grenade_position_bits_per_coordinate = 16,
	k_vehicle_trick_bits = 2,
	k_damage_region_bits = 4,
	k_damage_stage_bits = 4,
	k_section_response_kind_bits = 1,
	k_damage_scale_bits = 5,
	k_damage_scale_maximum = 31,
	k_body_damage_bits = 7,
	k_body_damage_maximum = 127,
	k_shield_damage_bits = 6,
	k_shield_damage_maximum = 63,
	k_reaction_animation_bits = 4,
	k_hit_node_bits = 8,
	k_reaction_type_bits = 3,
	k_damage_kind_and_modifier_bits = 8,
	k_melee_scale_bits = 8,
	k_melee_scale_maximum = 255,
	k_melee_material_bits = 16,
	k_breakable_index_bits = 8,
	k_instance_index_bits = 10,
	k_collision_surface_bits = 17,
	k_surface_location_bits = sizeof(s_location) * CHAR_BIT,
	k_surface_damage_origin_bits_per_coordinate = 13
};

// What the apply methods of the vehicle trick and the melee attack use.
enum
{
	_vehicle_trick_loop = 3,  // the highest trick number, see vehicle_start_trick
	k_melee_suppress_hit_damage = 1
};

/* The state of a multiplayer player as write_update and read_update see it. On the host build_player_update fills the
   same bytes as s_replicated_player_state, and on a client apply_player_update reads them as s_player_update. Those two
   handle the connection statistics as one record and respawn_seconds as unsigned.
   In the packet the fields follow the order of player_update_fields.h, each after its own presence bit. The death
   marker's lifetime and position share one, and so do the connection statistics. */
struct s_game_engine_player_update
{
	byte marker_activity; /* the activity shown on the marker over the player, such as damage, or 0 */
	byte padding_after_marker_activity[3];
	long death_marker_duration_ticks; /* how long the marker stays at death_position */
	byte death_position[sizeof(point3f)]; /* sent as raw bytes */
	real speed_scale; /* 0 to 2 */
	bool has_teleporter_warning; /* the teleporter warning timer is still above zero */
	byte padding_after_teleporter_warning;
	short remaining_life_count; /* NONE for unlimited lives */
	long betrayer_slot_index; /* player slot of the first recorded betrayer, or NONE */
	short respawn_seconds; /* the countdown on the display, in ten bits */
	bool has_vehicle_entry_ban;
	bool connected;
	bool respawn_held;
	byte padding_after_respawn_held;
	/* The host measures a remote player's own channel. For its local players it averages readings from the other
	   machines. It trims both ends of the sorted readings if the configured fraction gives at least one reading.
	   No readings give zeros. */
	struct
	{
		bool has_optional_samples; /* The host leaves this false, so it sends no optional samples. */
		byte padding_after_has_optional_samples;
		short optional_samples[3];
		short delay_milliseconds; /* round trip */
		short packets_per_second_tenths; /* the channel's limit, not a count of packets */
		short received_kibibits_per_second_tenths; /* what the other machine acknowledges. A kibibit is 1024 bits. */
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

/* Returns the entity identifier of a group of breakable surfaces, or NONE for a group without an entity and for any
   group outside 0 to 7. */
static long surface_group_identifier(long group_index)
{
	long id = NONE;

	if (group_index >= 0 && group_index < s_breakable_surface_slot_tables::k_surface_group_count)
		id = g_breakable_surface_slot_tables.group_identifiers[group_index];
	return id;
}

/* Returns the entity identifier in the slot of a player, 0 to 15, or NONE without a multiplayer engine. */
static long player_entity_identifier(short player_slot)
{
	long id = NONE;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		id = g_multiplayer_match_state->player_entity_indices[player_slot];
	return id;
}

/* Returns the entity identifier in the slot of a player for a caller that has looked up the current engine, or NONE for
   a null engine, which means that there is no multiplayer game. */
static long player_entity_for_engine(c_game_engine_interface *engine, short player_slot)
{
	long id = NONE;

	if (engine)
		id = g_multiplayer_match_state->player_entity_indices[player_slot];
	return id;
}

// The entity of a unit, which here means a biped. Vehicles have a definition of their own.
// Each definition begins with its type number, its name and its sizes in bytes. The estimate methods write a size in
// bits with which the sender plans its packets, and the describe methods write a line of text for reports.
// When declared as longs, request, state, observers, pending_update, output_stream and parameters with address in
// their names hold addresses.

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
	return sizeof(s_simulation_unit_state);
}

// @retail 0x9d230
long c_unit_type::get_creation_data_size()
{
	return sizeof(s_unit_creation_data);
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

// Reports the relevance of this unit, a score from 0 to 1 for how much it matters to the receiving players.
// A positive fixed creation priority skips the distance check and leaves the reported relevance at -1.
// @retail 0x9dd00
void c_unit_type::describe_creation(s_entity_relevance_request *request, long observers, long buffer_size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_settings *entry = &g_network_configuration.creation_settings[request->entity_type];
	if (!(entry->fixed_creation_priority > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->creation_maximum_distance, (s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, buffer_size, "unit creation: relevance=%5.3f", relevance);
}

// Writes the estimated size of the smallest pending update in bits to the long at bits_address.
// Adds 14 presence bits to the estimate for the fields that every object has, then lowers it to that of any pending
// unit group that takes less. With none of those common fields pending the result stays at 14.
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
	// As in the original, these two tests use the field numbers 22 and 23 as masks instead of the fields' flags.
	// Pending grenades or camouflage have no effect. A pending position, orientation or linear velocity passes
	// both tests, and the death flag the second.
	if ((update_flags & k_unit_grenades_field) && result > k_grenade_update_bits)
		result = k_grenade_update_bits;
	if (update_flags & k_unit_camouflage_field)
	{
		if (result > k_camouflage_update_bits)
			result = k_camouflage_update_bits;
	}
	*(long *)bits_address = result;
}

// Stores the entity's new identifier in its object, if it has one, and brings the saved identifier of its vehicle up to
// date. A new host advances the salt of every entity in use, the top four bits that tell successive entities in one slot
// apart (c_simulation_entity_database::advance_identifiers). The vehicle's salt goes up by one here as well. NONE stays.
// @retail 0x9dea0
void c_unit_type::on_identifier_changed(s_simulation_entity *entity)
{
	s_simulation_entity *unit_entity = entity;
	s_simulation_unit_state *update = unit_entity->unit_state;

	if (unit_entity->object_index != NONE)
		OBJECT(unit_entity->object_index)->replication_entity_index = unit_entity->identifier;
	if (update->vehicle_entity_index != NONE)
	{
		long salt = (unsigned long)update->vehicle_entity_index >> k_entity_salt_shift;
		salt = (salt + 1) % k_entity_salt_count;
		update->vehicle_entity_index = ((byte)salt << k_entity_salt_shift) | (update->vehicle_entity_index & k_entity_index_mask);
	}
}

// Fills the unit's creation data from the object and its controlling player. Without a player, the object still
// supplies emblem_settings and the player's appearance stays zero.
// The type of creation_data covers only what other objects send. A unit fills a whole s_unit_creation_data, and
// data_size goes unread.
// @retail 0x9d280
void c_unit_type::fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data)
{
	s_unit_creation_data *unit_creation_data = (s_unit_creation_data *)creation_data;
	s_unit_record *unit = UNIT_OBJECT(object_index);
	s_unit_record *object;

	memset(unit_creation_data, 0, sizeof(*unit_creation_data));

	// The second lookup after clearing the state matches the original's code.
	object = UNIT_OBJECT(object_index);
	unit_creation_data->definition_index = object->definition_index;
	unit_creation_data->scenario_index = object->scenario_placement_index;
	unit_creation_data->map_item_index = object->map_item_index;
	unit_creation_data->emblem_settings = object->emblem_settings;

	memset(&unit_creation_data->appearance, 0, sizeof(unit_creation_data->appearance));
	if (unit->controlling_player != NONE)
	{
		// The player record keeps the appearance as bytes.
		s_player_appearance *appearance = (s_player_appearance *)PLAYER_DATUM_AT(unit->controlling_player)->appearance;

		unit_creation_data->appearance = *appearance;
	}
	unit_creation_data->team_index = unit->team;
}

// Tells whether a joining machine has to wait for the unit. It does not wait for a dead one.
// @retail 0x9d250
bool c_unit_type::object_required_for_join(long object_index)
{
	return !TEST_FIELD_BIT(OBJECT(object_index)->body_depleted);
}

// Clears the player or actor, the vehicle and the seat that the old host assigned to the unit, so that the new host can
// keep it. Always returns true.
// @retail 0x9dc90
bool c_unit_type::accept_object(long object_index)
{
	s_unit_record *unit = UNIT_OBJECT(object_index);

	unit->replicated_parent_index = NONE;
	unit->replicated_seat_index = NONE;
	unit->replicated_player_index = NONE;
	unit->replicated_actor_slot_index = NONE;
	return true;
}

// The entity of a multiplayer player. Each of the 16 slots in g_multiplayer_match_state holds the identifier of a
// player's entity or NONE. The current game engine collects the changes on the host and applies them on a client.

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

// Reports the relevance of creating this player for the receiving machines, or -1 for a positive fixed priority.
// @retail 0x9aca0
void c_game_engine_player_entity_definition::describe_creation(s_entity_relevance_request *request, long observers, long buffer_size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_settings *entry = &g_network_configuration.creation_settings[request->entity_type];
	if (!(entry->fixed_creation_priority > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->creation_maximum_distance, (s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, buffer_size, "player creation: relevance=%5.3f", relevance);
}

// Reports the relevance of a player update and its interval in milliseconds. Both are -1 for positive fixed priority.
// @retail 0x9ad20
void c_game_engine_player_entity_definition::describe_update(long request, dword *update, long buffer_size, char *buffer)
{
	real relevance = 0.0f;
	long period = 0;
	simulation_entity_get_update_priority(&relevance, (s_entity_relevance_request const *)request, (s_pending_update const *)update, &period);
	string_format_bounded(buffer, buffer_size, "player update: relevance=%5.3f: period=%d", relevance, period);
}

// Estimates the smallest player update by counting one presence bit per field, excluding field values.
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
void c_game_engine_player_entity_definition::capture_creation_data(s_entity_slot *entity, long data_size, short *player_slot)
{
	long index;

	for (index = 0; index < k_variant_player_limit; index++)
	{
		if (player_entity_identifier(index) == entity->id)
			break;
	}
	*player_slot = (short)index;
}

// Asks the game engine to initialize this player's state and always returns true.
// @retail 0x9afb0
bool c_game_engine_player_entity_definition::initialize_state(long data_size, short *player_slot, long state_size, long state)
{
	g_game_engine_table[g_multiplayer_match_state->engine_index]->initialize_player_state(*player_slot, state_size, (s_player_update *)state);
	return true;
}

// Collects requested player changes and returns true if a match slot holds this entity.
// The engine replaces the mask with the fields it writes. An empty player slot gives an empty mask.
// A requested death marker is always copied for a player to restart the client's timer.
// @retail 0x9aff0
bool c_game_engine_player_entity_definition::collect_state_changes(s_entity_slot *entity, long flags_address, long state_size, long state)
{
	bool result = false;
	long const &id = entity->id;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long index;

	for (index = 0; index < k_variant_player_limit; index++)
	{
		if (player_entity_for_engine(engine, index) == id)
			break;
	}
	if (index != k_variant_player_limit)
	{
		engine->build_player_update(index, (dword *)flags_address, state_size, (s_replicated_player_state *)state);
		result = true;
	}
	return result;
}

// Stores the entity's new identifier in the first player slot whose identifier is not NONE and has the same
// entity index. The comparison ignores the salt.
// @retail 0x9b0a0
void c_game_engine_player_entity_definition::on_identifier_changed(s_entity_slot *entity)
{
	long index = 0;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];

	for (; index < k_variant_player_limit; index++)
	{
		long id = player_entity_for_engine(engine, index);

		if (id != NONE && ((entity->id ^ id) & k_entity_index_mask) == 0)
			break;
	}
	if (index != k_variant_player_limit && engine)
	{
		long *slot = &g_multiplayer_match_state->player_entity_indices[(short)index];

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
bool c_game_engine_player_entity_definition::create_in_game(s_entity_slot *entity, long data_size, short *player_slot, long flags, long state_size, long state)
{
	short index = *player_slot;

	if (player_entity_identifier(index) != NONE)
		g_multiplayer_match_state->player_entity_indices[index] = NONE;
	g_multiplayer_match_state->player_entity_indices[index] = entity->id;
	return true;
}

// Applies the update and returns true if the matching slot has a player record.
// @retail 0x9b180
bool c_game_engine_player_entity_definition::apply_update(s_entity_slot *entity, long flags, long state_size, long state)
{
	bool result = false;
	long index = 0;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long id = entity->id;

	for (; index < k_variant_player_limit; index++)
	{
		if (player_entity_for_engine(engine, index) == id)
			break;
	}
	if (index >= 0 && index < k_variant_player_limit)
	{
		if (engine->apply_player_update(index, flags, state_size, (s_player_update *)state))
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
	c_game_engine_interface *engine = g_game_engine_table[match_state->engine_index];
	long entity_id = entity->id;

	for (; index < k_variant_player_limit; index++)
	{
		if (player_entity_for_engine(engine, index) == entity_id)
			break;
	}
	if (index != k_variant_player_limit && entity_id == player_entity_for_engine(engine, index))
	{
		g_multiplayer_match_state->player_entity_indices[(short)index] = NONE;
		result = true;
	}
	return result;
}

// The entity of a group of up to 32 breakable surfaces, such as window panes. entity->surface_group_index is the
// group's number, and g_breakable_surface_slot_tables.group_identifiers holds the entity identifier of each group.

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

// Reports how much creating this surface group matters to the receivers, or -1 for a positive fixed priority.
// @retail 0x9cdb0
void c_breakable_surface_group_entity_definition::describe_creation(s_entity_relevance_request *request, long observers, long buffer_size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_settings *entry = &g_network_configuration.creation_settings[request->entity_type];
	if (!(entry->fixed_creation_priority > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->creation_maximum_distance, (s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, buffer_size, "breakable surface group creation: relevance=%5.3f", relevance);
}

// Reports the relevance of a surface group update and its interval in milliseconds. Both are -1 for positive fixed
// priority.
// @retail 0x9ce30
void c_breakable_surface_group_entity_definition::describe_update(long request, dword *update, long buffer_size, char *buffer)
{
	real relevance = 0.0f;
	long period = 0;
	simulation_entity_get_update_priority(&relevance, (s_entity_relevance_request const *)request, (s_pending_update const *)update, &period);
	string_format_bounded(buffer, buffer_size, "breakable surface group update:relevance=%5.3f: period=%d", relevance, period);
}

// Counts one presence bit and all 32 bits of the group's mask, including unused slots.
// @retail 0x9ce20
void c_breakable_surface_group_entity_definition::estimate_update_bits(long entity, long pending_update, long *bits)
{
	*bits = s_breakable_surface_slot_tables::k_surface_group_size + 1;
}

// Copies the group number into the creation data.
// @retail 0x9cfd0
void c_breakable_surface_group_entity_definition::capture_creation_data(s_entity_slot *entity, long data_size, short *group_index)
{
	*group_index = (short)entity->surface_group_index;
}

// Initializes the group's mask with all surfaces intact and always returns true.
// @retail 0x9cff0
bool c_breakable_surface_group_entity_definition::initialize_state(long data_size, long creation, long state_size, long *state)
{
	*state = 0;
	return true;
}

// Stores the entity's new identifier as that of its group if the group's identifier is not NONE and has the same
// entity index. The comparison ignores the salt.
// @retail 0x9d0a0
void c_breakable_surface_group_entity_definition::on_identifier_changed(s_entity_slot *entity)
{
	long group_index = entity->surface_group_index;
	long id = surface_group_identifier(group_index);

	if (id != NONE && ((entity->id ^ id) & k_entity_index_mask) == 0)
		g_breakable_surface_slot_tables.group_identifiers[group_index] = entity->id;
}

// Stores the group number and always returns true. If breaking is enabled, an initial
// update breaks the marked surfaces. Clear bits never repair them.
// @retail 0x9d0e0
bool c_breakable_surface_group_entity_definition::create_in_game(s_entity_slot *entity, long data_size, short *group_index, long flags, long state_size, long state)
{
	entity->surface_group_index = *group_index;
	if (flags)
		apply_update(entity, flags, state_size, state);
	return true;
}

// Clears the entity's group number and always returns true.
// @retail 0x9d1b0
bool c_breakable_surface_group_entity_definition::remove_from_game(s_entity_slot *entity)
{
	entity->surface_group_index = NONE;
	return true;
}

// Registers the entity as the one for its group and always returns true. Group numbers other than 0 through 7
// have no place in the table and are ignored.
// @retail 0x9d1c0
bool c_breakable_surface_group_entity_definition::accept_on_host_change(s_entity_slot *entity)
{
	long group_index = entity->surface_group_index;

	if (group_index >= 0 && group_index < s_breakable_surface_slot_tables::k_surface_group_count)
	{
		if (surface_group_identifier(group_index) != NONE)
			g_breakable_surface_slot_tables.group_identifiers[group_index] = NONE;
		g_breakable_surface_slot_tables.group_identifiers[group_index] = entity->id;
	}
	return true;
}

/* Vehicle tricks and the events for entering, leaving and boarding a vehicle each carry one value. */
struct s_vehicle_event_data
{
	union
	{
		long trick; /* 0 ends the trick, 1 rolls left, 2 rolls right and 3 loops */
		long seat_index; /* in the seats of the vehicle that the event names */
	};
};

// The events. The sender estimates the size of the payload in bits with estimate_bits and counts the event's type and
// the entities that it names separately. An event that does not fit waits for a later packet. Only events with a
// payload need encode and decode. The receiver calls apply to look up named objects in order and carry out the event.
// Surface damage names no entities. Its payload identifies the surface.
// queued_event is the address of the event's entry in the queue. context is the address of the
// s_replication_observer_set with the players on the receiving machine. maximum_distance_bits is not a size in a
// packet. It holds the bits of a real, the distance in world units at which the score for distance falls to zero.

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

// Estimates the pickup payload at 12 bits plus 16 for the round count if the unit takes ammunition.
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

// Estimates zero bits, for the events without an estimate of their own. A flip has no payload. A trick counts as zero
// too, although its encode writes two bits.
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

// Estimates 32 bits, although encode writes only the seat index in five.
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

// Requests a seat exit and returns true once it issues the request, even if the unit refuses.
// Both objects must be bipeds or vehicles. The unit must still occupy the specified seat on the named parent.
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
		// The clamp changes only a number out of range.
		long_clamp_into(clamped_trick, trick, 0, _vehicle_trick_loop);
		if (clamped_trick == trick)
			result = vehicle_start_trick(vehicle_index, trick);
	}
	return result;
}

// The object's entry in the object table, which has its type.
#define TYPED_OBJECT_HEADER(index) ((s_object_header_datum *)(((index) & k_object_pool_index_mask) * sizeof(s_object_header_datum) + g_object_headers->data))
// The tag that defines a unit, with its seats.
#define EVENT_UNIT_DEFINITION(object) ((s_unit_definition *)g_tag_instances[(object)->definition_index & k_tag_index_mask].bytes)

// Selects the grenade that the unit is about to throw.
static inline void unit_set_grenade_type(long unit_index, short grenade_type)
{
	s_unit_record *unit = UNIT_OBJECT(unit_index);

	unit->next_grenade_index = (byte)grenade_type;
	unit->current_grenade_index = (byte)grenade_type;
}

// Requests seat entry and returns true if the handler accepts it. Both objects must be living
// bipeds or vehicles. The unit must have no parent and the seat must accept it.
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

// Requests that a unit board a vehicle from the named seat and returns true once it issues the request, even if
// boarding fails.
// The boarding seat targets another seat whose rider the unit can attack. That seat can be empty.
// First tries to bring the unit into the boarding seat. It requests an immediate exit from any other seat.
// On a working vehicle it asks any other occupant to leave the boarding seat immediately and requests entry.
// Boarding requires the unit to occupy that seat. A wreck accepts only a unit that is already there.
// @retail 0x9efa0
bool c_unit_board_vehicle_event_definition::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long unit_index = simulation_entity_get_object(entities[0]);
	// The console takes whatever object the message names for a unit. The PC checks the type, as the other vehicle
	// events do.
	if (unit_index != NONE PORT_AND((1 << TYPED_OBJECT_HEADER(unit_index)->type) & k_object_unit_mask))
	{
		s_unit_record *unit = UNIT_OBJECT(unit_index);
		long vehicle_index = simulation_entity_get_object(entities[1]);
		if (!TEST_FIELD_BIT(unit->body_depleted) && vehicle_index != NONE)
		{
			s_unit_record *vehicle = UNIT_OBJECT(vehicle_index);
			if ((1 << vehicle->signed_object_type) & k_object_vehicle_flag)
			{
				long const *seat_index = &((s_vehicle_event_data const *)payload)->seat_index;
				if (*seat_index != NONE && !unit_action_active(unit_index, _unit_request_vehicle_board))
				{
					s_unit_definition *definition = EVENT_UNIT_DEFINITION(vehicle);
					if (*seat_index < definition->unit.seats.count)
					{
						s_unit_seat_definition *seat = &((s_unit_seat_definition *)definition->unit.seats.address)[*seat_index];
						// The boarding seat must have a target seat.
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

// Requests the animation of a grenade throw from a living biped and returns true once it issues the request, even if
// the biped refuses. The animation can put a grenade in hand. The release event supplies the throw's origin and
// direction.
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
			// This plays the animation without spending a grenade. The throw comes with the release event.
			request.throw_grenade.is_only_shown = true;
			unit_request_dispatch(unit_index, &request);
			result = true;
		}
	}
	return result;
}

// Requests immediate grenade release from a living biped and returns true once it issues the request.
// The event supplies the grenade's type, origin and direction. The biped can refuse the request.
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
// Targets other than bipeds or vehicles become NONE. The strike can affect the attacker but
// suppresses target damage. Clients report hits in a separate melee damage event.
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

// Estimates 42 bits, which is what encode writes without a breakable surface. A breakable surface adds 26 bits,
// or 36 on a placed copy of geometry.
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

// Estimates 160 bits. encode writes 165, or 148 without a direction.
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

// Estimates 73 bits. encode writes 86, or 69 without a direction.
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

// Reads the kind of attack and returns true only for a normal strike (1) or a lunge (2).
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

// Reads the one-bit grenade type and returns true for either value.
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

// Writes the seat index for entry, exit or boarding.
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

// Writes the damage region, the stage of its destruction and what happens to the stage.
// @retail 0x9c830
void c_damage_section_response_event_definition::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_damage_section_response_event_data const *event = (s_damage_section_response_event_data const *)payload;
	stream_write_checked(stream, event->region_index, k_damage_region_bits);
	stream_write_checked(stream, event->stage_index, k_damage_stage_bits);
	stream_write_checked(stream, event->kind, k_section_response_kind_bits);
}

// Reads the damage region, the stage and what happens to it, and always returns true.
// @retail 0x9c8e0
bool c_damage_section_response_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_damage_section_response_event_data *event = (s_damage_section_response_event_data *)payload;
	event->region_index = bitstream_read_number(stream, k_damage_region_bits);
	event->stage_index = bitstream_read_number(stream, k_damage_stage_bits);
	event->kind = bitstream_read_number(stream, k_section_response_kind_bits);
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
	short *player_slot = (short *)creation;
	*player_slot = (short)bitstream_read_number(stream, k_player_slot_bits);
	if (*player_slot >= 0 && *player_slot < k_variant_player_limit)
		return true;
	return false;
}

// Writes a player update and returns true if the presence bits and the caller's reserved bits
// fit, even if no field fits. Each requested field must leave one extra bit beyond the remaining
// presence and reserved bits, since flags_writer_end still counts the field's own presence bit. A field
// that does not is taken back. Adds the flags of fields written to written_flags.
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
		if (flags_writer_begin(&writer, k_player_marker_activity_field, "waypoint-action-exists"))
			stream_write_checked(stream, (char)update->marker_activity, k_marker_activity_bits);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_player_teleporter_warning_field, "blocking-teleporter-exists"))
			bitstream_write_flag(stream, update->has_teleporter_warning);
		flags_writer_end(&writer);

		// Only the three optional samples depend on has_optional_samples. The casts to word keep the sign of a short
		// out of the upper bits.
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
		update->marker_activity = (byte)bitstream_read_number(stream, k_marker_activity_bits);
		update_flags |= 1 << k_player_marker_activity_field;
	}
	if (bitstream_read_flag(stream))
	{
		update->has_teleporter_warning = bitstream_read_flag(stream);
		update_flags |= 1 << k_player_teleporter_warning_field;
	}
	// A new report clears the old one, so optional samples that it leaves out become zero. Without a report the old
	// one stays.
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
	// The console refuses only NONE. The checks in collect_state_changes and apply_update let a slot index below -1
	// through, so any other negative group would reach memory before the table.
	PORT_RETURN_IF(*group_index < 0 || *group_index >= s_breakable_surface_slot_tables::k_surface_group_count, false);
	if (stream->bit_position <= stream->size_in_bytes * CHAR_BIT && *group_index != NONE)
		return true;
	return false;
}

// Writes the requested mask of broken surfaces and returns true if the presence bit and the caller's reserved bits fit,
// even if the mask does not. The mask needs 33 bits beyond those: its own 32 and one more, since flags_writer_end still
// counts the presence bit.
// @retail 0x9cef0
bool c_breakable_surface_group_entity_definition::write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	s_bitstream *stream = (s_bitstream *)output_stream;
	s_flags_writer writer;
	// The mask is the only field, number 0.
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

// Reads the mask of broken surfaces and sets its flag if the presence bit says that the mask follows.
// Always returns true.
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
		long const &group_index = entity->surface_group_index;
		long i = 0;
		long slot_index = group_index * s_breakable_surface_slot_tables::k_surface_group_size;
		// breakable_index_address points to slot_pairs[slot_index].breakable_index. The preceding long is
		// slot_pairs[slot_index].instance_index. Each step advances to the next pair.
		// The byte stride keeps the two group offsets separate to match the original's code.
		long *breakable_index_address = (long *)((byte *)g_breakable_surface_slot_tables.slot_pairs
			+ (group_index << k_surface_group_byte_shift) + (long)offsetof(s_breakable_surface_slot, breakable_index));
		for (; i < s_breakable_surface_slot_tables::k_surface_group_size;
			i++, breakable_index_address += (long)(sizeof(s_breakable_surface_slot) / sizeof(long)), slot_index++)
		{
			if (slot_index != NONE && slot_index < s_breakable_surface_slot_tables::k_surface_slot_count)
			{
				long instance_index = breakable_index_address[-1];  // the instance_index of the same slot
				long breakable_index = *breakable_index_address;
				if (instance_index != NONE || breakable_index != instance_index)
				{
					// The cast stands as in the original, which tests only the low byte of the answer.
					if (!(byte)breakable_surface_is_intact(instance_index, breakable_index))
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

// Breaks the surfaces whose bits are set, without effects, if breaking is enabled. A clear bit never repairs a surface.
// Always returns true.
// @retail 0x9d110
bool c_breakable_surface_group_entity_definition::apply_update(s_entity_slot *entity, long flags, long state_size, long state)
{
	dword *mask = (dword *)state;
	for (long i = 0; i < s_breakable_surface_slot_tables::k_surface_group_size; i++)
	{
		if (*mask & (1 << i))
		{
			long slot_index = entity->surface_group_index * s_breakable_surface_slot_tables::k_surface_group_size + i;
			if (slot_index != NONE && slot_index < s_breakable_surface_slot_tables::k_surface_slot_count)
			{
				long instance_index = g_breakable_surface_slot_tables.slot_pairs[slot_index].instance_index;
				long breakable_index = g_breakable_surface_slot_tables.slot_pairs[slot_index].breakable_index;
				// An empty slot has NONE in both numbers.
				if (instance_index != NONE || breakable_index != instance_index)
				{
					if ((byte)breakable_surface_is_intact(instance_index, breakable_index) &&
						g_breakable_surface_state->breaking_enabled)
					{
						dword *intact_bits = (dword *)breakable_surface_intact_mask(instance_index);
						intact_bits[breakable_index >> k_bit_vector_dword_shift] &= ~(1 << (breakable_index & k_bit_vector_dword_mask));
					}
				}
			}
		}
	}
	return true;
}

/* Reads a tag index sent as its place in the scenario's list of definitions plus one. Returns NONE for zero, for a place
   outside the list and without a scenario or any definitions. The clamp leaves only a place in the list unchanged. */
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
	stream_write_checked(stream, event->kind_and_modifier, k_damage_kind_and_modifier_bits);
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
	simulation_write_position(stream, *components_reference, k_surface_damage_origin_bits_per_coordinate, false);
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
	simulation_write_position(stream, *components_reference, k_grenade_position_bits_per_coordinate, false);
	bitstream_write_direction(stream, &event->direction);
}

// Reads the grenade's type, position and direction. Returns true for a valid type, and either value of its one bit is
// valid.
// @retail 0x9f410
bool c_unit_grenade_release_event_definition::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_unit_grenade_release_event_data *event = (s_unit_grenade_release_event_data *)payload;
	event->type = (short)bitstream_read_number(stream, k_grenade_type_bits);
	simulation_read_position(stream, &event->position.x, k_grenade_position_bits_per_coordinate);
	dword direction = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(direction, &event->direction);
	if (event->type >= 0 && event->type < k_unit_grenade_type_count)
		return true;
	return false;
}

/* Returns the tag index at this place in the scenario's list of definitions. Returns NONE for a place outside the list
   and without a scenario or any definitions. */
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
	simulation_read_position(stream, &event->origin.i, k_surface_damage_origin_bits_per_coordinate);
	long damage_definition_index = NONE;
	long index = bitstream_read_number(stream, k_scenario_definition_index_bits) - 1;
	if (index != NONE)
		damage_definition_index = event_scenario_definition(index);
	event->damage_definition_index = damage_definition_index;
	return true;
}

/* The steps in which the aftermath sends its values: 31 for a scale from 0 to 2, 127 for body damage from 0 to 9
   and 63 for shield damage from 0 to 3. The two factors are steps per unit. */
#define k_damage_scale_factor 15.5f
#define k_quantized_body_damage_limit 127.0f
#define k_shield_damage_factor 21.0f

/* Bit numbers in s_damage_aftermath_event_data::flags for which damage_report.h has only the masks. It names the other
   three bits that travel. */
enum
{
	_aftermath_was_shield_depleted_bit = 1,
	_aftermath_is_area_damage_bit = 2,
	_aftermath_suppresses_reactions_bit = 5,
	_aftermath_hit_lethal_region_bit = 7,
	_aftermath_is_outside_blast_bit = 9
};

/* Sets or clears a flag by its bit number. */
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= (1 << (bit))) : ((flags) &= ~(1 << (bit))))

// Writes the damage and any reaction the host selects for other machines to show. The scales run
// from 0 to 2 in 5 bits, body damage from 0 to 9 in 7 bits and shield damage from 0 to 3 in 6 bits.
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
	stream_write_checked(stream, event->damage_kind_and_modifier, k_damage_kind_and_modifier_bits);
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
	event->damage_kind_and_modifier = (byte)bitstream_read_number(stream, k_damage_kind_and_modifier_bits);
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
// For a breakable surface of the structure itself only the instance index is NONE. Both branches spell out the
// collision surface read to match the original's code. Only one runs.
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
	event->kind_and_modifier = (byte)bitstream_read_number(stream, k_damage_kind_and_modifier_bits);
	return true;
}

// Reports the relevance of the damage aftermath to the receiving machine.
// @retail 0x9bef0
void c_damage_aftermath_event_definition::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "damage aftermath: relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

/* Returns the weapon object index in one of four slots, or NONE for an empty slot or slot NONE. */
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

// Copies the requested fields that changed from the unit to its saved update and returns their flags, so that they are
// sent. simulation_object_collect_changes does this for the fields that every object has. It can report broken or loose
// joints again although the saved masks already hold them.
// @retail 0x9d450
long c_unit_type::collect_object_changes(long object_index, long requested_flags, long state_size, long state)
{
	s_simulation_unit_state *update = (s_simulation_unit_state *)state;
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
			if (update->controlling_player_index != player_index || update->actor_slot_index != actor_slot_index)
			{
				update->controlling_player_index = player_index;
				update->actor_slot_index = actor_slot_index;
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
		if (update->vehicle_entity_index != vehicle_entity_index || update->seat_index != seat_index)
		{
			update->vehicle_entity_index = vehicle_entity_index;
			update->seat_index = seat_index;
			changed_flags |= k_unit_vehicle_flag;
		}
	}

	// Ignore changes smaller than the tolerance on every aim component.
	if (flags & k_unit_aim_flag)
	{
		if (!(fabs(update->desired_aim_x - unit->aim_goal.i) < k_aim_component_tolerance &&
			fabs(update->desired_aim_y - unit->aim_goal.j) < k_aim_component_tolerance &&
			fabs(update->desired_aim_z - unit->aim_goal.k) < k_aim_component_tolerance))
		{
			update->desired_aim_x = unit->aim_goal.i;
			update->desired_aim_y = unit->aim_goal.j;
			update->desired_aim_z = unit->aim_goal.k;
			changed_flags |= k_unit_aim_flag;
		}
	}

	// The four bytes of desired_weapon_set hold the inventory version and one slot per hand.
	if ((flags & k_unit_update_weapon_set) && memcmp(&update->desired_weapon_set, &unit->desired_weapon_set, sizeof(long)))
	{
		update->desired_weapon_set = unit->desired_weapon_set;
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
				s_weapon_definition const *weapon_tag_record = (s_weapon_definition const *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
				if (weapon_tag_record->magazine_count > 0)
				{
					loaded_rounds = weapon->magazines[0].rounds_loaded;
					reserve_rounds = weapon->magazines[0].rounds_unloaded;
				}
			}
			if ((flags & (1 << (weapon_slot + k_unit_first_weapon_type_field))) &&
				(update->weapons[weapon_slot].definition_index != definition_index ||
				update->weapons[weapon_slot].objective_index != objective_index))
			{
				update->weapons[weapon_slot].definition_index = definition_index;
				update->weapons[weapon_slot].objective_index = objective_index;
				changed_flags |= 1 << (weapon_slot + k_unit_first_weapon_type_field);
			}
			if ((flags & (1 << (weapon_slot + k_unit_first_weapon_state_field))) &&
				(update->weapons[weapon_slot].loaded_round_count != loaded_rounds ||
				update->weapons[weapon_slot].reserve_round_count != reserve_rounds ||
				update->weapons[weapon_slot].battery_used_fraction != battery_used_fraction))
			{
				update->weapons[weapon_slot].loaded_round_count = (short)loaded_rounds;
				update->weapons[weapon_slot].reserve_round_count = (short)reserve_rounds;
				update->weapons[weapon_slot].battery_used_fraction = battery_used_fraction;
				changed_flags |= 1 << (weapon_slot + k_unit_first_weapon_state_field);
			}
		}
		weapon_slot++;
	}

	// Both grenade counts travel together.
	if ((flags & k_unit_update_grenades) && memcmp(&update->both_grenade_counts, &unit->both_grenade_counts, sizeof(short)))
	{
		update->both_grenade_counts = unit->both_grenade_counts;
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
		if (update->has_active_camouflage != has_active_camouflage)
		{
			update->has_active_camouflage = has_active_camouflage;
			activity_changed = true;
		}
		if (update->camouflage_strength != camouflage_strength)
		{
			update->camouflage_strength = camouflage_strength;
			strength_changed = true;
		}
		if (update->camouflage_fade_rate != camouflage_fade_rate)
		{
			update->camouflage_fade_rate = camouflage_fade_rate;
			fade_rate_changed = true;
		}
		if (activity_changed || strength_changed || fade_rate_changed)
			changed_flags |= k_unit_update_camouflage;
	}
	return changed_flags;
}
