// @flags /O2 /Gr
/* This file handles network events for projectiles, weapons, the Assault bomb, device touches,
   game announcements and requests to remove a betrayer. It also defines short methods for entities
   that represent items, projectiles, weapons and devices across machines. See simulation_object_entities.cpp
   for the longer methods. To follow a pickup, start at simulation_event_request_weapon_pickup in
   simulation_event_senders.cpp. The client calls c_weapon_pickup_event::encode. The host calls decode,
   then apply to check and attempt the pickup.
   The methods are grouped by kind, not by event. The entity methods come first, then the names, sizes and
   estimates of the events, then their describe methods. The update estimates of the entities and the encode,
   decode and apply methods follow in mixed order.
   Some event methods are in other files. weapon_fire_event.cpp applies a shot and weapon_effect_event.cpp
   applies the bomb effect. simulation_object_entities.cpp encodes and decodes both kinds of projectile impact
   and applies impacts on the world. projectile_object_impact_event.cpp applies impacts on objects.
   See event_definitions.h and item_and_device_entities.h. */

#include "items.h"
#include "simulation_types.h"
#include "game_engine_events.h"
#include "simulation_event_dispatch_and_controls.h"
#include "projectile_datum.h"
#include "object_datum.h"
#include "tag_groups.h"
#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "simulation_event_shots.h"
#include "unit_requests.h"
#include "player_datum.h"
#include "unit_record.h"

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "item_and_device_entities.h"
#include <string.h>
#include <limits.h>

#include "simulation_item_events.h"
#include "simulation_entity_object.h"
#include "simulation_relevance.h"
#include "string_format.h"
#include "simulation_position_encoding.h"
#include "simulation_player_control_encoding.h"
#include "bitstream_reading_and_writing.h"
#include "bitstream_vectors.h"
#include "map_tags_and_load_progress.h"
#include "projectiles.h"
#include "player_betrayal_prompt.h"
#include "simulation_entity_identifier.h"
#include "simulation_event_senders.h"
#include "devices.h"
#include "unit_object_type.h"
#include "weapons.h"
#include "message_checks.h"
#include "port_differences.h"

// simulation_definitions_register indexes each entity and event definition by its type number.
c_item_type g_simulation_entity_item;
c_projectile_type g_simulation_entity_projectile;
c_projectile_attached_event g_simulation_event_projectile_attached;
c_projectile_effect_event g_simulation_event_projectile_effect;
c_projectile_impact_effect_event g_simulation_event_projectile_impact_effect;
c_weapon_type g_simulation_entity_weapon;
c_weapon_fire_event g_simulation_event_weapon_fire;
c_weapon_pickup_event g_simulation_event_weapon_pickup;
c_weapon_put_away_event g_simulation_event_weapon_put_away;
c_weapon_drop_event g_simulation_event_weapon_drop;
c_weapon_effect_event g_simulation_event_weapon_effect;
c_projectile_object_impact_effect_event g_simulation_event_projectile_object_impact_effect;
c_weapon_reload_event g_simulation_event_weapon_reload;
c_device_type g_simulation_entity_device;
c_game_engine_event g_simulation_event_game_engine;
c_game_engine_request_boot_player_event g_simulation_event_boot_player_request;

// These estimates count bits for creation data, updates and events. Some omit the bits that say whether optional fields
// follow.
enum
{
	k_item_creation_bits = 0x65,
	k_projectile_creation_base_bits = 0x69,
	k_item_rest_update_bits = 12,
	k_device_position_update_bits = 26,
	k_weapon_multiplayer_update_bits = 18,
	k_weapon_objective_update_bits = 19,
	k_weapon_ammo_update_bits = 40,
	k_world_impact_bits = 0x4d,
	k_object_impact_bits = 0x55,
	k_projectile_effect_bits = 0x3e,
	k_projectile_material_effect_bits = 0x5b,
	k_projectile_attached_bits = 0x6f,
	k_weapon_drop_bits = 0xd,
	k_weapon_fire_bits = 0xf,
	k_weapon_fire_relative_bits = 0x3b,
	k_weapon_lock_bits = 0x13,
	k_weapon_pickup_bits = 0xe,
	k_weapon_effect_bits = 0x25,
	k_boot_request_bits = 8,
	k_game_event_base_bits = 0x10,
	k_explicit_display_count_bits = 0x21
};

// The widths of the event fields in bits. Pickup and fire events send inventory slots plus one.
// The pickup revision and the territory number also travel plus one. Zero means NONE in these fields.
// Drop and put-away events send the occupied slot directly. A separate bit marks each absent player or team
// in a game event.
enum
{
	k_event_player_bits = 4,
	k_event_team_bits = 4,
	k_event_type_bits = 4,
	k_event_subtype_bits = 6,
	k_event_territory_bits = 4,
	k_display_count_bits = 32,
	k_weapon_pickup_mode_bits = 3,
	k_projectile_effect_flag_bits = 4,
	k_attachment_position_bits = 13,
	k_world_location_bits = sizeof(s_world_location) * CHAR_BIT
};

enum
{
	_projectile_delete_action = 2,  /* the strongest pending action, _projectile_remove in projectiles.cpp */
	_bomb_return_effect = 1,  /* the higher of the two kinds in s_bomb_effect_event */
	k_weapon_pickup_mode_count = 8  /* the _give_weapon_ values in unit_object_type.h */
};

#define k_boot_request_relevance 0.8f

// Clears the entire creation record, including the fields that only some items send.
static void item_creation_data_clear(s_item_creation_data *creation)
{
	memset(creation, 0, sizeof(s_item_creation_data));
}

// What the host sends when a projectile goes off: its tag, its position and direction, and what to play there
// (e_projectile_effect_flags). Only a material effect carries the surface normal and the material. The sender fills the
// same bytes as s_projectile_effect_message in simulation_event_senders.cpp, where the material is signed.
struct s_projectile_effect_payload
{
	long definition_index;
	point3f position;
	vector3f direction;
	union
	{
		dword flags;
		byte low_flags;
	};
	vector3f surface_normal;
	word material_index;
};
CHECK_SIZE(s_projectile_effect_payload, 0x30);
CHECK_OFFSET(s_projectile_effect_payload, low_flags, 0x1c);
CHECK_OFFSET(s_projectile_effect_payload, surface_normal, 0x20);

// The item entity, for equipment and garbage. Each entity type gives its name for reports, the sizes in bytes of the state
// and of the creation data that a machine keeps for it, and a mask of the update fields that can be sent with the creation.

// @retail 0xa0260
const char *c_item_type::get_name()
{
	return "item";
}

// @retail 0xa0270
long c_item_type::get_state_size()
{
	return sizeof(s_simulation_item_state);
}

// @retail 0xa0280
long c_item_type::get_creation_data_size()
{
	return sizeof(s_item_creation_data);
}

// @retail 0xa0290
long c_item_type::get_creation_update_mask()
{
	return k_object_creation_update_mask | k_item_rest_flag;
}

// Estimates the creation of an item at 101 bits, even when the writer omits the placement or emblem.
// @retail 0xa0430
void c_item_type::estimate_creation_bits(long entity, long observers, long *bits)
{
	*bits = k_item_creation_bits;
}

// Fills the creation data of an item from its object.
// Items, projectiles and weapons copy the map item index as an unsigned byte, so NONE becomes 0xff.
// @retail 0xa3d60
void c_item_type::fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data)
{
	s_item_creation_data *creation = creation_data;
	item_creation_data_clear(creation);
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	creation->definition_index = object->definition_index;
	creation->placement_index = object->scenario_placement_index;
	creation->map_item_index = (byte)object->map_item_index;
	creation->emblem_settings = object->emblem_settings;
}

// A projectile shares the item state. Its creation data adds an optional firing player and target,
// a tracer flag and a speed override flag.

// @retail 0xa0ad0
long c_projectile_type::get_entity_type()
{
	return _simulation_entity_projectile;
}

// @retail 0xa0ae0
const char *c_projectile_type::get_name()
{
	return "projectile";
}

// @retail 0xa0af0
long c_projectile_type::get_creation_data_size()
{
	return sizeof(s_projectile_creation_data);
}

// Estimates the bits that the creation of a projectile takes: 105 plus the optional firing player and target entity.
// Only a target entity has a presence bit for the optional guidance marker.
// @retail 0xa0e90
void c_projectile_type::estimate_creation_bits(long entity, long observers, long *bits)
{
	s_projectile_creation_data *creation = ((s_simulation_entity *)entity)->projectile_creation_data;
	long marker_bits = 0;
	if (creation->projectile.target_entity_index != NONE)
	{
		marker_bits = 1 + (creation->projectile.target_marker_index == NONE ? 0 : k_projectile_target_marker_bits);
	}
	*bits = k_projectile_creation_base_bits + marker_bits
		+ (creation->projectile.firing_player_index == NONE ? 0 : k_firing_player_bits)
		+ (creation->projectile.target_entity_index == NONE ? 0 : k_entity_index_bits + k_entity_salt_bits);
}

// Copies the entity's new identifier to the projectile's object, if the object exists.
// A new host gives every entity the next salt, so any saved target identifier must get the next salt too,
// even if the projectile is gone. The salt distinguishes successive uses of the same slot and wraps from 15 to 0.
// @retail 0xa11f0
void c_projectile_type::on_identifier_changed(s_simulation_entity *entity)
{
	s_projectile_creation_data *creation = entity->projectile_creation_data;
	if (entity->object_index != NONE)
	{
		OBJECT_DATUM_AT(entity->object_index)->replication_entity_index = entity->identifier;
	}
	if (creation->projectile.target_entity_index != NONE)
	{
		long identifier = creation->projectile.target_entity_index;
		byte salt = (byte)(((long)((dword)identifier >> k_entity_salt_shift) + 1) % k_entity_salt_count);
		creation->projectile.target_entity_index = (salt << k_entity_salt_shift) | (identifier & k_entity_index_mask);
	}
}

// Fills the creation data of a projectile from its object.
// @retail 0xa0b00
void c_projectile_type::fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data)
{
	// The projectile record starts with the item fields.
	s_projectile_creation_data *creation = (s_projectile_creation_data *)creation_data;
	s_projectile *projectile = (s_projectile *)OBJECT_DATUM_AT(object_index);
	memset(creation, 0, sizeof(s_projectile_creation_data));
	// The object is looked up again after the clear to match the original's code.
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	creation->common.definition_index = object->definition_index;
	creation->common.placement_index = object->scenario_placement_index;
	creation->common.map_item_index = (byte)object->map_item_index;
	creation->common.emblem_settings = object->emblem_settings;
	if (projectile->object.owner_player_index != NONE)
		creation->projectile.firing_player_index = projectile->object.owner_player_index & k_player_slot_mask;
	else
		creation->projectile.firing_player_index = NONE;
	creation->projectile.target_entity_index = NONE;
	creation->projectile.target_marker_index = NONE;
	if (projectile->projectile.target.object_index != NONE)
	{
		// The target can be any object. Its simulation index is in the common object data.
		creation->projectile.target_entity_index =
			OBJECT_DATUM_AT(projectile->projectile.target.object_index)->replication_entity_index;
		creation->projectile.target_marker_index = projectile->projectile.target.marker_index;
	}
	creation->projectile.is_tracer = (projectile->projectile.flags >> _projectile_tracer_bit) & 1;
	creation->projectile.has_speed_override = (projectile->projectile.flags >> _projectile_speed_override_bit) & 1;
}

// Marks the projectile for removal when its entity goes: raises its pending action to the strongest one. Returning false
// lets the caller request deletion of the object as well.
// @retail 0xa0dd0
bool c_projectile_type::keeps_object(long object_index)
{
	s_projectile *object = (s_projectile *)OBJECT_DATUM_AT(object_index);
	if (object->projectile.action < _projectile_delete_action)
		object->projectile.action = _projectile_delete_action;
	return false;
}

// The weapon entity. It adds objective state, ammunition and battery use to the state of an item.

// @retail 0xa1e80
const char *c_weapon_type::get_name()
{
	return "weapon";
}

// @retail 0xa1e90
long c_weapon_type::get_state_size()
{
	return sizeof(s_simulation_weapon_state);
}

// @retail 0xa1ea0
long c_weapon_type::get_creation_update_mask()
{
	return k_object_creation_update_mask | k_item_rest_flag | k_weapon_extra_fields_mask;
}

// Fills the weapon's creation data from its object, using the same fields as for an item.
// The second clear matches the original's code.
// @retail 0xa1eb0
void c_weapon_type::fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data)
{
	s_item_creation_data *creation = creation_data;
	item_creation_data_clear(creation);
	item_creation_data_clear(creation);
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	creation->definition_index = object->definition_index;
	creation->placement_index = object->scenario_placement_index;
	creation->map_item_index = (byte)object->map_item_index;
	creation->emblem_settings = object->emblem_settings;
}

// The device entity covers machines and controls. It adds the device position and group target
// to the object state, both as fractions from 0 to 1.

// @retail 0xa3d30
const char *c_device_type::get_name()
{
	return "device";
}

// @retail 0xa3d40
long c_device_type::get_state_size()
{
	return sizeof(s_simulation_device_state);
}

// @retail 0xa3d50
long c_device_type::get_creation_update_mask()
{
	return k_object_creation_update_mask | k_device_position_fields_mask;
}

// Returns false because a device has no smoothed motion to keep.
// @retail 0xa4090
bool c_device_type::get_smoothing(long state_size, s_simulation_object_entity_state *source, long *block)
{
	return false;
}

// The names, sizes and estimates of the events. payload_size gives the size of the decoded payload in bytes, and
// estimate_bits what the packet client counts on before encode writes the event. encode can write more or fewer
// bits than the estimate.

// @retail 0xa1860
const char *c_projectile_impact_effect_event::get_event_name()
{
	return "projectile-impact-effect";
}

// Estimates 77 bits for a world impact, including a hit on an object without an entity. encode in
// simulation_object_entities.cpp writes 109.
// @retail 0xa1870
void c_projectile_impact_effect_event::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_world_impact_bits;
}

// @retail 0xa15c0
const char *c_projectile_effect_event::get_event_name()
{
	return "projectile-effect";
}

// @retail 0xa15d0
long c_projectile_effect_event::payload_size()
{
	return sizeof(s_projectile_effect_payload);
}

// Estimates 62 bits for a detonation, or 91 if k_material_effect_flag adds the material and the normal. encode writes 66
// or 99.
// @retail 0xa15e0
void c_projectile_effect_event::estimate_bits(void *queued_event, long context, long *bits)
{
	s_projectile_effect_payload *effect = (s_projectile_effect_payload *)((s_replication_event_node *)queued_event)->data;
	*bits = k_projectile_effect_bits;
	if (effect->low_flags & k_material_effect_flag)
		*bits = k_projectile_material_effect_bits;
}

// @retail 0xa1b00
const char *c_projectile_object_impact_effect_event::get_event_name()
{
	return "projectile-object-impact-effect";
}

// @retail 0xa1b10
long c_projectile_object_impact_effect_event::payload_size()
{
	return sizeof(s_projectile_impact_payload);
}

// Estimates 85 bits for a hit on an object with an entity. encode in simulation_object_entities.cpp writes 118.
// @retail 0xa1b20
void c_projectile_object_impact_effect_event::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_object_impact_bits;
}

// @retail 0xa13b0
const char *c_projectile_attached_event::get_event_name()
{
	return "projectile-attached";
}

// Estimates 111 bits for a projectile that sticks. encode writes 112 with a node and 104 without one.
// @retail 0xa13c0
void c_projectile_attached_event::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_projectile_attached_bits;
}

// @retail 0xa3170
const char *c_weapon_put_away_event::get_event_name()
{
	return "weapon-put-away";
}

// Estimates how many bits it takes to send the hand, slot and definition of a weapon to drop or put away.
// @retail 0xa2f30
void c_weapon_object_event::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_weapon_drop_bits;
}

// @retail 0xa2850
const char *c_weapon_fire_event::get_event_name()
{
	return "weapon-fire";
}

// @retail 0xa2860
long c_weapon_fire_event::payload_size()
{
	return sizeof(s_weapon_fire_event_data);
}

// Estimates 15 bits for the slot, definition, barrel and two presence bits, plus 44 for a relative
// point and node and 19 for a lock. Omits direction and the unit's aim target, including its presence bit.
// @retail 0xa2870
void c_weapon_fire_event::estimate_bits(void *queued_event, long context, long *bits)
{
	s_weapon_fire_event_data *shot = (s_weapon_fire_event_data *)((s_replication_event_node *)queued_event)->data;
	*bits = k_weapon_fire_bits;
	if (shot->has_relative_aim_point)
		*bits = k_weapon_fire_relative_bits;
	if (shot->has_lock_target)
		*bits += k_weapon_lock_bits;
}

// @retail 0xa3270
const char *c_weapon_pickup_event::get_event_name()
{
	return "weapon-pickup";
}

// Estimates 14 bits for the weapon set revision, both hand slots and the pickup mode, as many as encode writes.
// @retail 0xa3280
void c_weapon_pickup_event::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_weapon_pickup_bits;
}

// @retail 0xa35a0
const char *c_weapon_effect_event::get_event_name()
{
	return "weapon-effect";
}

// Estimates 37 bits for the kind of bomb effect and its position, as many as encode writes.
// @retail 0xa35b0
void c_weapon_effect_event::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_weapon_effect_bits;
}

// @retail 0xa2f10
long c_weapon_drop_event::event_type()
{
	return _simulation_event_weapon_drop;
}

// @retail 0xa2f20
const char *c_weapon_drop_event::get_event_name()
{
	return "weapon-drop";
}

// @retail 0xa2e40
const char *c_weapon_reload_event::get_event_name()
{
	return "weapon-reload";
}

// @retail 0xa5730
long c_game_engine_request_boot_player_event::event_type()
{
	return _simulation_event_player_boot;
}

// @retail 0xa5740
const char *c_game_engine_request_boot_player_event::get_event_name()
{
	return "game-engine-request-boot-player-event";
}

// Estimates 8 bits for the two player slots, as many as encode writes.
// @retail 0xa5760
void c_game_engine_request_boot_player_event::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_boot_request_bits;
}

// Returns the same relevance for every request to remove a player. Relevance rates from 0 to 1 how much an event matters
// to the players on the receiving machine. c_event_definition::relevance below explains the arguments.
// @retail 0xa5770
real c_game_engine_request_boot_player_event::relevance(long queued_event, long context, long maximum_distance_bits)
{
	return k_boot_request_relevance;
}

// @retail 0x9b910
long c_game_engine_event::event_type()
{
	return _simulation_event_game_engine;
}

// @retail 0xa50c0
const char *c_game_engine_event::get_event_name()
{
	return "game-engine-event";
}

// Returns zero for every announcement. For each eligible machine, the dispatcher assigns the minimum priority
// of the event type unless the network configuration sets a positive fixed priority for the type.
real c_game_engine_event::relevance(long queued_event, long context, long maximum_distance_bits)
{
	return g_math_real_zero;
}

// Returns true if the recipient's machine has confirmed all the players that the event names: the one to be told, the
// one who causes it and the one it happens to. player_mask has one bit for each player slot of the game that the
// machine has confirmed. These players need not play on that machine.
// For any other recipient the dispatcher rates the event at zero.
// @retail 0xa50d0
bool c_game_engine_event::applies_to_recipient(s_replication_event_node *queued_event, s_replication_observer_set *recipient)
{
	bool result = true;
	if (((s_event *)queued_event->data)->recipient_player_index != NONE)
		result = (recipient->player_mask & (1 << ((s_event *)queued_event->data)->recipient_player_index)) != 0;
	if (((s_event *)queued_event->data)->cause_player_index != NONE)
		result = result && (recipient->player_mask & (1 << ((s_event *)queued_event->data)->cause_player_index));
	if (((s_event *)queued_event->data)->effect_player_index != NONE)
		result = result && (recipient->player_mask & (1 << ((s_event *)queued_event->data)->effect_player_index));
	return result;
}

// Estimates the bits of a game event: 16, then 4 for each player or team that is not NONE and up to 33 for the count.
// The territory number is counted for subtype 9, although encode writes it for type 9 (Territories).
// @retail 0xa5140
void c_game_engine_event::estimate_bits(void *queued_event, long context, long *bits)
{
	s_event *event = (s_event *)((s_replication_event_node *)queued_event)->data;
	long count_bits;
	if (event->display_count)
		count_bits = (event->display_count != 1) ? k_explicit_display_count_bits : 1;
	else
		count_bits = 0;
	long effect_team_bits = event->effect_team == NONE ? 0 : k_event_team_bits;
	long effect_player_bits = event->effect_player_index == NONE ? 0 : k_event_player_bits;
	long cause_team_bits = event->cause_team == NONE ? 0 : k_event_team_bits;
	long cause_player_bits = event->cause_player_index == NONE ? 0 : k_event_player_bits;
	long recipient_bits = event->recipient_player_index == NONE ? 0 : k_event_player_bits;
	long result = recipient_bits + ((cause_player_bits + count_bits) + (effect_team_bits + effect_player_bits + cause_team_bits))
		+ k_game_event_base_bits;
	if (event->subtype == _game_event_group_territories)
		result += k_event_territory_bits;
	*bits = result;
}

// Each describe writes a line for reports into the buffer. Those of the projectile, weapon and device events include the
// relevance for the machine receiving the packet.

// @retail 0xa13d0
void c_projectile_attached_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "projectile attached: relevance=%5.3f",
		relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0xa1630
void c_projectile_effect_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "projectile effect: relevance=%5.3f",
		relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0xa1880
void c_projectile_impact_effect_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "projectile impact effect: relevance=%5.3f",
		relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0xa1b60
void c_projectile_object_impact_effect_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "projectile object impact effect: relevance=%5.3f",
		relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0xa28a0
void c_weapon_fire_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "weapon fire : relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0xa2e50
void c_weapon_reload_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "weapon-reload: relevance=%5.3f",
		relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0xa2f40
void c_weapon_drop_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "weapon-drop : relevance=%5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0xa3180
void c_weapon_put_away_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "weapon-put-away : relevance=%5.3f",
		relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0xa3290
void c_weapon_pickup_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "weapon-pickup : relevance=%5.3f",
		relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0xa35c0
void c_weapon_effect_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "weapon-effect : relevance=%5.3f",
		relevance(queued_event, context, maximum_distance_bits));
}

// @retail 0xa5780
void c_game_engine_request_boot_player_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "game engine request boot player");
}

// @retail 0xa51f0
void c_game_engine_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "game engine");
}

/* A client requests a device touch. The entities are the device and the unit, in that order.
   There is no payload. The host requires a living unit. Only controls respond.
   apply always returns false, even when it passes on the touch. */
class c_device_touch_event : public c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_device_touch; }
	virtual long entity_count() { return 2; }
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *get_event_name();
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

c_device_touch_event g_simulation_event_device_touch;

// @retail 0xa44a0
const char *c_device_touch_event::get_event_name()
{
	return "device-touch";
}

// @retail 0xa4500
void c_device_touch_event::describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer)
{
	string_format_bounded(buffer, buffer_size, "device-touch: relevance %5.3f", relevance(queued_event, context, maximum_distance_bits));
}

// Writes the slots of the player to remove and of the player who requested the removal, each without its salt.
// @retail 0xa57a0
void c_game_engine_request_boot_player_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_boot_request const *request = (s_boot_request const *)payload;
	stream_write_checked(stream, request->player_to_remove, k_event_player_bits);
	stream_write_checked(stream, request->requesting_player, k_event_player_bits);
}

// Reads both player slots and always returns true. apply checks that the slots are occupied.
// @retail 0xa5820
bool c_game_engine_request_boot_player_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_boot_request *request = (s_boot_request *)payload;
	request->player_to_remove = bitstream_read_number(stream, k_event_player_bits);
	request->requesting_player = bitstream_read_number(stream, k_event_player_bits);
	return true;
}

// Estimates the bits for an item update by adding one presence bit to the smallest pending common field.
// A pending rest state caps the estimate at 12 bits. With no common field pending, the result is one bit.
// All three estimators take the flags and result addresses as longs. This one reads the flags address
// through volatile and reuses pending_update for the common estimate to match the original's code.
// @retail 0xa04b0
void c_item_type::estimate_update_bits(long entity, long pending_update, long bits_address)
{
	long const volatile *flags_parameter = &pending_update;
	long flags_address = *flags_parameter;
	((s_object_update_flags const *)flags_address)->object_minimum_update_bits(&pending_update, this);
	long result = pending_update + k_item_extra_field_count;
	if (((s_object_update_flags const *)flags_address)->flags & k_item_rest_flag)
		result = k_item_rest_update_bits < result ? k_item_rest_update_bits : result;
	*(long *)bits_address = result;
}

// Estimates the bits for a device update by adding two presence bits to the smallest pending common field.
// Either pending device field caps the estimate at 26 bits. If no common field is pending, the result
// is two bits even if a device field is pending.
// The common estimate replaces the flags address in pending_update to match the original's code.
// @retail 0xa4110
void c_device_type::estimate_update_bits(long entity, long pending_update, long bits_address)
{
	dword flags = ((s_object_update_flags const *)pending_update)->flags;
	((s_object_update_flags const *)pending_update)->object_minimum_update_bits(&pending_update, this);
	long result = pending_update + k_device_extra_field_count;
	if ((flags & k_device_position_flag) && result > k_device_position_update_bits)
		result = k_device_position_update_bits;
	if (flags & k_device_group_flag)
		result = k_device_position_update_bits < result ? k_device_position_update_bits : result;
	*(long *)bits_address = result;
}

// Estimates the bits for a weapon update by adding three presence bits to the item estimate.
// Pending changes cap the result at 18 bits for the multiplayer flags, 19 for the objective slot
// and 40 for ammunition and battery use. If no common object field is pending, the item estimate
// is one bit. The result is then four bits even if weapon fields are pending.
// @retail 0xa23f0
void c_weapon_type::estimate_update_bits(long entity, long pending_update, long bits_address)
{
	dword flags = ((s_object_update_flags const *)pending_update)->flags;
	((s_object_update_flags const *)pending_update)->object_minimum_update_bits(&pending_update, this);
	long result = pending_update + k_item_extra_field_count;
	if ((flags & k_item_rest_flag) && result > k_item_rest_update_bits)
		result = k_item_rest_update_bits;
	result += k_weapon_extra_field_count;
	if ((flags & k_weapon_multiplayer_state_flag) && result > k_weapon_multiplayer_update_bits)
		result = k_weapon_multiplayer_update_bits;
	if ((flags & k_weapon_objective_slot_flag) && result > k_weapon_objective_update_bits)
		result = k_weapon_objective_update_bits;
	if (flags & k_weapon_ammo_flag)
		result = k_weapon_ammo_update_bits < result ? k_weapon_ammo_update_bits : result;
	*(long *)bits_address = result;
}

/* The effect of an Assault bomb: 0 for a detonation or 1 for a return, and where it happens. The same bytes as
   s_bomb_effect_event, with the kind unsigned and the coordinates as an array for the bit stream. */
struct s_weapon_effect_payload
{
	dword kind;
	real position[3];
};
CHECK_SIZE(s_weapon_effect_payload, sizeof(s_bomb_effect_event));

// Writes the kind of bomb effect in one bit, then the position. With keep_inside, simulation_write_position
// looks for a nearby grid point if rounding moves the position out of the world.
// @retail 0xa3600
void c_weapon_effect_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_weapon_effect_payload const *event = (s_weapon_effect_payload const *)payload;
	stream_write_checked(stream, event->kind, 1);
	simulation_write_position(stream, event->position, k_impact_position_bits, true /* keep_inside */);
}

// Reads the bomb effect and always returns true. The kind takes one bit, so both possible values pass the test.
// @retail 0xa3660
bool c_weapon_effect_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_weapon_effect_payload *event = (s_weapon_effect_payload *)payload;
	event->kind = bitstream_read_number(stream, 1);
	simulation_read_position(stream, event->position, k_impact_position_bits);
	if ((event->kind > _bomb_return_effect ? _bomb_return_effect : event->kind) == event->kind)
		return true;
	return false;
}

// Writes a weapon pickup: the revision of the unit's weapon set, the inventory slots of both hands and the pickup mode.
// The receiver requires the same revision and both hand slots. The revision wraps after 16 changes.
// @retail 0xa32d0
void c_weapon_pickup_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_weapon_pickup_payload const *event = (s_weapon_pickup_payload const *)payload;
	stream_write_checked(stream, event->weapon_set_revision + 1, k_unit_weapon_set_bits);
	stream_write_checked(stream, event->primary_weapon_slot + 1, k_unit_weapon_slot_bits);
	stream_write_checked(stream, event->secondary_weapon_slot + 1, k_unit_weapon_slot_bits);
	stream_write_checked(stream, event->pickup_mode, k_weapon_pickup_mode_bits);
}

// Reads a weapon pickup and returns true if each hand names a slot from 0 to 3 or NONE.
// All eight pickup modes decode. apply accepts only those that add or replace a primary or offhand weapon.
// @retail 0xa33b0
bool c_weapon_pickup_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_weapon_pickup_payload *event = (s_weapon_pickup_payload *)payload;
	event->weapon_set_revision = (short)(bitstream_read_number(stream, k_unit_weapon_set_bits) - 1);
	event->primary_weapon_slot = (char)(bitstream_read_number(stream, k_unit_weapon_slot_bits) - 1);
	event->secondary_weapon_slot = (char)(bitstream_read_number(stream, k_unit_weapon_slot_bits) - 1);
	event->pickup_mode = bitstream_read_number(stream, k_weapon_pickup_mode_bits);
	if ((event->primary_weapon_slot == NONE ||
			(event->primary_weapon_slot >= 0 && event->primary_weapon_slot < k_unit_weapon_slot_count)) &&
		(event->secondary_weapon_slot == NONE ||
			(event->secondary_weapon_slot >= 0 && event->secondary_weapon_slot < k_unit_weapon_slot_count)) &&
		event->pickup_mode >= 0 && event->pickup_mode < k_weapon_pickup_mode_count)
		return true;
	return false;
}

// Returns the definition index at the position sent in the scenario's list.
// scenario_definition_index_encode writes the position plus one in nine bits.
// Returns NONE for zero, a missing list or a position outside the list.
PRIVATE __forceinline long read_event_definition_index(s_bitstream *stream)
{
	long result = NONE;
	long index = bitstream_read_number(stream, k_scenario_definition_index_bits) - 1;
	if (index != NONE)
	{
		s_scenario_definition_list *scenario = (s_scenario_definition_list *)g_scenario;
		long definition_index = NONE;
		if (scenario && scenario->definition_count > 0)
			if ((index < 0 ? 0 : (index > scenario->definition_count - 1 ? scenario->definition_count - 1 : index)) == index)
				definition_index = scenario->definition_indices[index];
		result = definition_index;
	}
	return result;
}

// Writes which weapon to drop or put away: the hand, its inventory slot and the weapon's definition.
// @retail 0xa2f80
void c_weapon_object_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_weapon_drop_payload const *event = (s_weapon_drop_payload const *)payload;
	stream_write_checked(stream, event->hand, 1);
	stream_write_checked(stream, event->inventory_slot_index, k_unit_weapon_slot_bits);
	scenario_definition_index_encode(event->definition_index, stream);
}

// Reads which weapon to drop or put away and returns true if the hand is 0 or 1 and the slot is 0 to 3.
// A missing weapon definition gives NONE without failing this test.
// @retail 0xa3010
bool c_weapon_object_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_weapon_drop_payload *event = (s_weapon_drop_payload *)payload;
	event->hand = (short)bitstream_read_number(stream, 1);
	event->inventory_slot_index = (short)bitstream_read_number(stream, k_unit_weapon_slot_bits);
	event->definition_index = read_event_definition_index(stream);
	if (event->hand >= 0 && event->hand < k_unit_hand_count &&
		event->inventory_slot_index >= 0 && event->inventory_slot_index < k_unit_weapon_slot_count)
		return true;
	return false;
}

/* This records where a projectile sticks. The sender sets has_target_node when the projectile sticks
   to an object. node_index identifies the node on that object. The location gives the leaf, cluster
   and structure. This view lets the codec access position components and apply test the flag byte. */
struct s_projectile_attached_payload
{
	union
	{
		bool has_target_node;
		byte target_node_flag;
	};
	short node_index;
	point3f position;
	s_world_location location;
};
CHECK_OFFSET(s_projectile_attached_payload, location, 0x10);
CHECK_SIZE(s_projectile_attached_payload, 0x18);

// Writes where a projectile sticks: the node of the object that it hit, if any, the position and the place in the level.
// The position is sent as rounded, even if rounding moves it out of the world.
// @retail 0xa1410
void c_projectile_attached_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_projectile_attached_payload const *event = (s_projectile_attached_payload const *)payload;
	stream_write_bit(stream, event->has_target_node);
	if (event->has_target_node)
		stream_write_checked(stream, event->node_index, k_impact_node_bits);
	simulation_write_position(stream, event->position.n, k_attachment_position_bits, false /* keep_inside */);
	bitstream_write_buffer(stream, event->location.bytes, k_world_location_bits);
}

// Reads where a projectile sticks and always returns true. The node is NONE if none was sent.
// @retail 0xa14d0
bool c_projectile_attached_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_projectile_attached_payload *event = (s_projectile_attached_payload *)payload;
	event->has_target_node = bitstream_read_flag(stream);
	if (event->has_target_node)
		event->node_index = (short)bitstream_read_number(stream, k_impact_node_bits);
	else
		event->node_index = NONE;
	simulation_read_position(stream, event->position.n, k_attachment_position_bits);
	bitstream_read_buffer(stream, event->location.bytes, k_world_location_bits);
	return true;
}

// Rates from 0 to 1 how much an event matters to the players on the receiving machine, by the entities that it refers to.
// context is the address of the s_replication_observer_set with the viewpoints of those players.
// The event methods receive the bits of the maximum distance in a long and read them as a real.
// @retail 0xa44b0
real c_event_definition::relevance(long queued_event, long context, long maximum_distance_bits)
{
	long indices[k_event_entity_limit];
	long count = entity_count();
	if (count > 0)
		memcpy(indices, ((s_simulation_event_header *)queued_event)->handles, count * sizeof(long));
	return simulation_entities_get_relevance(count, indices, *(real *)&maximum_distance_bits,
		(s_relevance_observers const *)context, 0);
}

// Writes the detonation of a projectile, with the material and the surface normal only for a material effect.
// If rounding moves the position out of the world, simulation_write_position tries nearby grid points.
// @retail 0xa1670
void c_projectile_effect_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_projectile_effect_payload const *event = (s_projectile_effect_payload const *)payload;
	stream_write_checked(stream, event->flags, k_projectile_effect_flag_bits);
	scenario_definition_index_encode(event->definition_index, stream);
	simulation_write_position(stream, event->position.n, k_impact_position_bits, true /* keep_inside */);
	bitstream_write_direction(stream, &event->direction);
	if (event->flags & k_material_effect_flag)
	{
		bitstream_write_buffer(stream, &event->material_index, k_impact_material_bits);
		bitstream_write_direction(stream, &event->surface_normal);
	}
}

// Reads a game event. The console always returns true. The PC requires a response table for the group.
// A 1 bit means NONE for a player or team. For the count, a leading 1 means zero and 01 means one.
// Only type 9 (Territories) carries the territory number plus one.
// @retail 0xa5570
bool c_game_engine_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_event *event = (s_event *)payload;
	event->type = bitstream_read_number(stream, k_event_type_bits);
	event->subtype = bitstream_read_number(stream, k_event_subtype_bits);
	event->recipient_player_index = NONE;
	if (!bitstream_read_flag(stream))
		event->recipient_player_index = bitstream_read_number(stream, k_event_player_bits);
	event->cause_player_index = NONE;
	if (!bitstream_read_flag(stream))
		event->cause_player_index = bitstream_read_number(stream, k_event_player_bits);
	event->cause_team = NONE;
	if (!bitstream_read_flag(stream))
		event->cause_team = bitstream_read_number(stream, k_event_team_bits);
	event->effect_player_index = NONE;
	if (!bitstream_read_flag(stream))
		event->effect_player_index = bitstream_read_number(stream, k_event_player_bits);
	event->effect_team = NONE;
	if (!bitstream_read_flag(stream))
		event->effect_team = bitstream_read_number(stream, k_event_team_bits);
	event->display_count = 0;
	if (!bitstream_read_flag(stream))
	{
		event->display_count = 1;
		if (!bitstream_read_flag(stream))
			event->display_count = bitstream_read_number(stream, k_display_count_bits);
	}
	if (event->type == _game_event_group_territories)
		event->territory_index = (short)(bitstream_read_number(stream, k_event_territory_bits) - 1);
	else
		event->territory_index = 0;
	return PORT_OR_CONSOLE(event_group_has_responses(event->type), true);
}

/* the material index that means no surface */
extern short g_surface_material_none;

// Reads a projectile detonation event and always returns true.
// If any effect or sound is requested, apply checks the projectile definition.
// Without a material effect the material is none and the normal points up.
// @retail 0xa1700
bool c_projectile_effect_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_projectile_effect_payload *event = (s_projectile_effect_payload *)payload;
	event->flags = bitstream_read_number(stream, k_projectile_effect_flag_bits);
	event->definition_index = read_event_definition_index(stream);
	simulation_read_position(stream, event->position.n, k_impact_position_bits);
	long packed_direction = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(packed_direction, &event->direction);
	if (event->flags & k_material_effect_flag)
	{
		bitstream_read_buffer(stream, &event->material_index, k_impact_material_bits);
		long packed_normal = bitstream_read_number(stream, k_direction_bits);
		direction_unpack_unit_vector(packed_normal, &event->surface_normal);
	}
	else
	{
		event->material_index = g_surface_material_none;
		event->surface_normal = *g_real_math_up3d;
	}
	return true;
}

// Plays the requested projectile effects and sounds and always returns true.
// It ignores missing definitions and tags outside the projectile group.
// @retail 0xa17d0
bool c_projectile_effect_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	s_projectile_effect_payload const *event = (s_projectile_effect_payload const *)payload;
	if (event->flags && event->definition_index != NONE && cache_tag_get_in_group(_tag_code_projectile, event->definition_index))
	{
		// Airbursts play the ordinary detonation effect unless the combined effect is requested.
		// The sender uses the same flag for airbursts and ordinary detonations.
		if (event->flags & (k_detonation_effect_flag | k_combined_detonation_effect_flag))
			projectile_spawn_detonation_effect(event->definition_index, &event->position,
				&event->direction, 0, (event->flags & k_combined_detonation_effect_flag) != 0, false);
		if (event->flags & k_detonation_sound_flag)
			projectile_play_detonation_sound(event->definition_index, &event->position, &event->direction);
		if (event->flags & k_material_effect_flag)
			projectile_play_material_effects(event->definition_index, &event->position,
				&event->direction, 0, event->material_index, &event->surface_normal);
	}
	return true;
}

/* Returns true if the slot is occupied and writes the player's full index, including its salt, to player_index.
   The input is an absolute index, a slot without its salt. Returns false for an empty or out-of-range slot. */
static inline bool event_absolute_player_to_datum_index(long index, long *player_index)
{
	if (index == NONE || index < 0 || index >= g_player_records->high_water_index)
		return false;
	s_player_datum *player = (s_player_datum *)(g_player_records->data + g_player_records->size * index);
	if (!player->identifier)
		return false;
	*player_index = (player->identifier << k_record_pool_salt_shift) | index;
	return true;
}

// Returns the player at this slot, or null for a free or out-of-range slot.
static inline s_player_datum *event_used_datum_at(s_record_pool *pool, long index)
{
	s_player_datum *result = 0;
	if (index != NONE && index >= 0 && index < pool->high_water_index)
	{
		s_player_datum *datum = (s_player_datum *)(pool->data + pool->size * index);
		if (datum->identifier != 0)
			result = datum;
	}
	return result;
}

// Asks the game to remove the machine of the player now in the specified slot and returns true.
// Returns false unless both slots are occupied. The request carries no salts to identify their original occupants.
// Only the session host can boot the machine.
// @retail 0xa5850
bool c_game_engine_request_boot_player_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	s_boot_request const *request = (s_boot_request const *)payload;
	bool result = false;
	long player_index;
	if (event_absolute_player_to_datum_index(request->player_to_remove, &player_index) &&
		event_used_datum_at(g_player_records, request->requesting_player))
	{
		game_engine_boot_player(player_index);
		result = true;
	}
	return result;
}

// Writes the fields of s_event in their order, as decode reads them.
// @retail 0xa5210
void c_game_engine_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_event const *event = (s_event const *)payload;
	stream_write_checked(stream, event->type, k_event_type_bits);
	stream_write_checked(stream, event->subtype, k_event_subtype_bits);
	stream_write_bit(stream, event->recipient_player_index == NONE);
	if (event->recipient_player_index != NONE)
		stream_write_checked(stream, event->recipient_player_index, k_event_player_bits);
	stream_write_bit(stream, event->cause_player_index == NONE);
	if (event->cause_player_index != NONE)
		stream_write_checked(stream, event->cause_player_index, k_event_player_bits);
	stream_write_bit(stream, event->cause_team == NONE);
	if (event->cause_team != NONE)
		stream_write_checked(stream, event->cause_team, k_event_team_bits);
	stream_write_bit(stream, event->effect_player_index == NONE);
	if (event->effect_player_index != NONE)
		stream_write_checked(stream, event->effect_player_index, k_event_player_bits);
	stream_write_bit(stream, event->effect_team == NONE);
	if (event->effect_team != NONE)
		stream_write_checked(stream, event->effect_team, k_event_team_bits);
	stream_write_bit(stream, event->display_count == 0);
	if (event->display_count != 0)
	{
		stream_write_bit(stream, event->display_count == 1);
		if (event->display_count != 1)
			bitstream_write_number(stream, event->display_count, k_display_count_bits);
	}
	if (event->type == _game_event_group_territories)
		stream_write_checked(stream, event->territory_index + 1, k_event_territory_bits);
}

// Passes the event to game_engine_event_dispatch and returns true.
// First it restores the full player indices from the recipient, cause and effect slots that the event names.
// An empty or out-of-range slot stops dispatch and returns false.
// @retail 0xa5650
bool c_game_engine_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	struct s_player_restore
	{
		// Writes the full index, with its salt, of the player in the slot and returns true. NONE leaves
		// player_index alone. Returns false for an empty or out-of-range slot.
		__forceinline bool restore(long *player_index, long index)
		{
			if (index != NONE)
			{
				if (index < 0 || index >= g_player_records->high_water_index)
					return false;
				s_player_datum *player = (s_player_datum *)(g_player_records->data + g_player_records->size * index);
				if (!player->identifier)
					return false;
				*player_index = (player->identifier << k_record_pool_salt_shift) | index;
			}
			return true;
		}
	} restore;
	bool result = true;
	s_event const *source = (s_event const *)payload;
	s_event event = *source;
	if (restore.restore(&event.recipient_player_index, source->recipient_player_index) &&
		restore.restore(&event.cause_player_index, source->cause_player_index) &&
		restore.restore(&event.effect_player_index, source->effect_player_index))
		game_engine_event_dispatch(&event);
	else
		result = false;
	return result;
}

// Rates the event by the position of the detonation, as it has no entities.
// @retail 0xa1600
real c_projectile_effect_event::relevance(long queued_event, long context, long maximum_distance_bits)
{
	s_projectile_effect_payload const *payload =
		(s_projectile_effect_payload const *)((s_replication_event_node *)queued_event)->data;
	return simulation_position_get_relevance((s_relevance_observers const *)context,
		&payload->position, *(real *)&maximum_distance_bits);
}

// Rates the event by the position of the impact.
// @retail 0xa1b30
real c_projectile_impact_event::relevance(long queued_event, long context, long maximum_distance_bits)
{
	s_projectile_impact_payload const *payload =
		(s_projectile_impact_payload const *)((s_replication_event_node *)queued_event)->data;
	return simulation_position_get_relevance((s_relevance_observers const *)context,
		&payload->position.xyz, *(real *)&maximum_distance_bits);
}

// Writes the weapon, barrel, aim and direction of a shot. The event names two entities outside this payload.
// The first is the unit that carries the weapon, and slot selects the weapon from its inventory. If slot is NONE,
// the first entity is the weapon itself. Only _weapon_projectile_local_with_event supplies a second entity.
// It uses the last projectile whose first hit at launch is on a replicated object with a valid node.
// The projectile's position after its first move is relative to the struck node.
// @retail 0xa28e0
void c_weapon_fire_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_weapon_fire_event_data const *event = (s_weapon_fire_event_data const *)payload;
	stream_write_checked(stream, event->slot + 1, k_unit_weapon_slot_bits);
	scenario_definition_index_encode(event->definition_index, stream);
	stream_write_checked(stream, event->barrel, 1);
	stream_write_bit(stream, event->has_relative_aim_point);
	if (event->has_relative_aim_point)
	{
		stream_write_checked(stream, event->node, k_impact_node_bits);
		simulation_write_relative_position(stream, k_impact_position_bits, event->position);
	}
	simulation_write_aim_target(&event->aim_target, stream);
	bitstream_write_direction(stream, &event->direction);
	stream_write_bit(stream, event->has_lock_target);
	if (event->has_lock_target)
	{
		stream_write_checked(stream, event->target_marker_index, k_projectile_target_marker_bits);
		simulation_write_entity_identifier(event->target_entity_index, stream);
	}
}

// Reads a shot and returns true if the slot is 0 to 3 or NONE, even with a missing definition.
// The barrel and aim target always pass their tests. For a lock target, target_entity_index
// holds the index in bits 0 to 9 and the salt in bits 28 to 31.
// @retail 0xa2a80
bool c_weapon_fire_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	bool result = true;
	s_weapon_fire_event_data *event = (s_weapon_fire_event_data *)payload;
	event->slot = bitstream_read_number(stream, k_unit_weapon_slot_bits) - 1;
	if (event->slot != NONE)
		result = event->slot >= 0 && event->slot < k_unit_weapon_slot_count;
	event->definition_index = read_event_definition_index(stream);
	event->barrel = bitstream_read_number(stream, 1);
	result = result && event->barrel >= 0 && event->barrel < k_weapon_barrel_slots;
	event->has_relative_aim_point = bitstream_read_flag(stream);
	if (event->has_relative_aim_point)
	{
		event->node = (short)bitstream_read_number(stream, k_impact_node_bits);
		simulation_read_relative_position(stream, k_impact_position_bits, event->position);
	}
	bool aim_valid = simulation_read_aim_target(stream, &event->aim_target);
	result = result && aim_valid;
	long direction = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(direction, &event->direction);
	event->has_lock_target = bitstream_read_flag(stream);
	if (event->has_lock_target)
	{
		event->target_marker_index = bitstream_read_number(stream, k_projectile_target_marker_bits);
		long index = bitstream_read_number(stream, k_entity_index_bits);
		byte salt = (byte)bitstream_read_number(stream, k_entity_salt_bits);
		event->target_entity_index = index | ((dword)salt << k_entity_salt_shift);
	}
	return result;
}

// Asks a living unit to reload the weapons in both hands and returns true. Returns false without such a unit.
// It ignores the results of both requests and calls the sender even if a request fails.
// The host or the controlling client can forward the event.
// @retail 0xa2e90
bool c_weapon_reload_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long index = simulation_entity_get_object(entities[0]);
	if (index != NONE)
	{
		s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (index & k_object_pool_index_mask);
		if (((1 << header->type) & k_object_unit_mask) && !((bool)header->object->body_depleted))
		{
			unit_request_by_type(index, _unit_request_reload_0);
			unit_request_by_type(index, _unit_request_offhand_reload_0);
			simulation_event_send_weapon_reload(index);
			result = true;
		}
	}
	return result;
}

// Lets a living unit touch a device and always returns false. Only controls respond to touch.
// @retail 0xa4540
bool c_device_touch_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	long device = simulation_entity_get_object(entities[0]);
	long unit = simulation_entity_get_object(entities[1]);
	if (device != NONE && unit != NONE)
	{
		s_record_pool *pool = g_object_headers;
		s_object_header_datum *headers = (s_object_header_datum *)pool->data;
		if ((1 << headers[device & k_object_pool_index_mask].type) & k_object_device_mask)
		{
			if ((1 << ((s_object_header_datum *)pool->data)[unit & k_object_pool_index_mask].type) & k_object_unit_mask)
			{
				s_object_common_datum *unit_object = ((s_object_header_datum *)g_object_headers->data)[unit & k_object_pool_index_mask].object;
				if (!((bool)unit_object->body_depleted))
					device_touched_by_unit(device, unit);
			}
		}
	}
	return false;
}

// Makes a projectile stick where it hit and returns true if the event is valid and the projectile has no parent yet.
// The projectile attaches to the second entity's object or to the world if there is no such object.
// The node flag must agree with the presence of a node index. This test does not check the target.
// The PC version also checks that a target object has the specified node.
// @retail 0xa1520
bool c_projectile_attached_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long projectile = simulation_entity_get_object(entities[0]);
	long target = simulation_entity_get_object(entities[1]);
	if (projectile != NONE)
	{
		s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (projectile & k_object_pool_index_mask);
		if (header->type == _object_kind_projectile && header->object->parent_index == NONE)
		{
			s_projectile_attached_payload const *event = (s_projectile_attached_payload const *)payload;
			s_world_location const *location = &event->location;
			if (event->location.cluster_index == NONE && event->location.leaf_index == NONE)
				location = 0;
			// The PC checks that the target has the node before linking the projectile to it.
			PORT_RETURN_IF(target != NONE && !object_node_exists(target, event->node_index), false);
			if ((event->target_node_flag && event->node_index != NONE) || (!event->target_node_flag && event->node_index == NONE))
			{
				projectile_attach_at_impact(projectile, target, event->node_index, &event->position, location);
				result = true;
			}
		}
	}
	return result;
}

// Handles a request to put away a weapon and always returns false.
// A living unit puts the weapon away only if the hand still selects the specified slot
// and the weapon in that slot has the specified definition.
// @retail 0xa31c0
bool c_weapon_put_away_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	long unit = simulation_entity_get_object(entities[0]);
	if (unit != NONE)
	{
		s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
		s_object_header_datum *header = headers + (unit & k_object_pool_index_mask);
		if (((1 << header->type) & k_object_unit_mask) && !((bool)header->object->body_depleted))
		{
			s_weapon_drop_payload const *event = (s_weapon_drop_payload const *)payload;
			short hand = event->hand, slot = event->inventory_slot_index;
			if (slot == ((s_unit_record *)header->object)->weapon_slots[hand])
			{
				long weapon = ((s_unit_record *)header->object)->weapon_object_indices[slot];
				if (weapon != NONE && event->definition_index == headers[weapon & k_object_pool_index_mask].object->definition_index)
					unit_put_away_hand_weapon(unit, hand, false);
			}
		}
	}
	return false;
}

// Requests that a living unit drop a weapon and always returns false, ignoring the result of the request.
// As when putting a weapon away, the hand must still select the specified slot and the weapon's definition must match.
// @retail 0xa30b0
bool c_weapon_drop_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	long unit = simulation_entity_get_object(entities[0]);
	if (unit != NONE)
	{
		s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
		s_object_header_datum *header = headers + (unit & k_object_pool_index_mask);
		if (((1 << header->type) & k_object_unit_mask) && !((bool)header->object->body_depleted))
		{
			s_weapon_drop_payload const *event = (s_weapon_drop_payload const *)payload;
			short hand = event->hand, slot = event->inventory_slot_index;
			if (slot == ((s_unit_record *)header->object)->weapon_slots[hand])
			{
				long weapon = ((s_unit_record *)header->object)->weapon_object_indices[slot];
				if (weapon != NONE && event->definition_index == headers[weapon & k_object_pool_index_mask].object->definition_index)
					unit_request_by_type(unit, hand ? _unit_request_offhand_drop_weapon : _unit_request_drop_weapon);
			}
		}
	}
	return false;
}

// Asks the unit to pick up the weapon and returns true if unit_request_dispatch accepts the request.
// The unit must be alive. The weapon must be uncarried and must not ignore the unit.
// The weapon set revision and both hand slots must match the event, and
// unit_get_weapon_pickup_options must still allow the requested mode.
// @retail 0xa3420
bool c_weapon_pickup_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long unit = simulation_entity_get_object(entities[0]);
	long weapon = simulation_entity_get_object(entities[1]);
	if (unit != NONE && weapon != NONE)
	{
		s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
		if (((1 << headers[unit & k_object_pool_index_mask].type) & k_object_unit_mask) &&
			((1 << headers[weapon & k_object_pool_index_mask].type) & k_object_weapon_flag))
		{
			s_unit_record *unit_object = (s_unit_record *)((s_object_header_datum *)g_object_headers->data)[unit & k_object_pool_index_mask].object;
			s_weapon_firing_view *weapon_object =
				(s_weapon_firing_view *)((s_object_header_datum *)g_object_headers->data)[weapon & k_object_pool_index_mask].object;
			if (!((bool)unit_object->body_depleted) && weapon_object->ignore_object_index != unit &&
				!(weapon_object->item_flags & k_item_carried_flag))
			{
				// Read through a volatile pointer to match the original's code. The packed weapon_set compares the
				// revision and both hand slots at once.
				s_weapon_pickup_payload const *event = (s_weapon_pickup_payload const *)*(void const *const volatile *)&payload;
				if (unit_object->weapon_set == event->weapon_set)
				{
					bool options[k_weapon_pickup_option_count];
					if (unit_get_weapon_pickup_options(unit, weapon, options))
					{
						bool allowed = false;
						switch (event->pickup_mode)
						{
						case _give_weapon_primary:
							allowed = options[_pickup_add_primary];
							break;
						case _give_weapon_replace_primary:
							allowed = options[_pickup_replace_primary];
							break;
						case _give_weapon_offhand:
							allowed = options[_pickup_add_offhand];
							break;
						case _give_weapon_replace_offhand:
							allowed = options[_pickup_replace_offhand];
							break;
						}
						if (allowed)
						{
							s_unit_request request;
							memset(&request, 0, sizeof(request));
							request.type = _unit_request_pickup_weapon;
							request.weapon_pickup.weapon_index = weapon;
							request.weapon_pickup.mode = (short)event->pickup_mode;
							if (unit_request_dispatch(unit, &request))
								result = true;
						}
					}
				}
			}
		}
	}
	return result;
}
