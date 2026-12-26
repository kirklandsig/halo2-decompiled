// @flags /O2 /Gr
/* How items, projectiles, weapons and devices are described to the other machines of a network game, and the
   events that are sent beside them: projectiles that hit, stick or go off, weapons that are fired, reloaded,
   picked up, dropped or put away, touched devices, and the events of the multiplayer rules. What the numbered
   methods do is explained in unit_player_and_surface_entities.h (entities) and event_definitions.h (events). */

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
#include "string_format_and_virtual_memory.h"
#include "simulation_position_encoding.h"
#include "simulation_player_control_encoding.h"
#include "bitstream_reading_and_writing.h"
#include "bitstream_vectors.h"
#include "map_tags_and_load_progress.h"
#include "projectiles.h"
#include "game_engine_scoreboard.h"
#include "simulation_entity_identifier.h"
#include "simulation_event_senders.h"
#include "devices.h"
#include "unit_object_type.h"
#include "weapons.h"
#if GAME_BUILD // whether an object has the node that a message names
#include "object_nodes_access.h"
#endif

/* The one object of each entity type and event kind. simulation_definitions_register gives them their
   numbers. */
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

// The estimates include presence bits for optional fields.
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

// Pickup and fire events add one to slots that can be NONE. Pickup also adds one to the revision.
// Drop and put-away events send the occupied slot directly.
enum
{
	k_event_player_bits = 4,
	k_event_team_bits = 4,
	k_event_type_bits = 4,
	k_event_subtype_bits = 6,
	k_event_territory_bits = 4,
	k_display_count_bits = 32,
	k_weapon_pickup_mode_bits = 3,
	k_weapon_target_marker_bits = 5,
	k_projectile_effect_flag_bits = 4,
	k_attachment_position_bits = 13,
	k_world_location_bits = sizeof(s_world_location) * CHAR_BIT
};

enum
{
	_projectile_delete_action = 2,
	_game_event_territories = 9,
	_bomb_return_effect = 1,
	k_weapon_pickup_mode_count = 8
};

#define k_boot_request_relevance 0.8f

static void simple_state_clear(s_item_creation_data *state)
{
	memset(state, 0, sizeof(s_item_creation_data));
}

/* The recipient mask has a bit for each player. */
struct s_event_mask
{
	byte unknown00[8];
	dword mask;
};

// The codec reads the signed material of s_projectile_effect_message as a word.
// Only material effects carry the surface normal and material.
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

// Entity definitions give the state and creation sizes, then the fields to send at creation.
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

// The creation estimate is fixed at 101 bits even when the writer omits the placement or emblem.
// @retail 0xa0430
void c_item_type::estimate_creation_bits(long entity, long observers, long *bits)
{
	*bits = k_item_creation_bits;
}

// Fills the creation data of an item from its object.
// @retail 0xa3d60
void c_item_type::fill_creation_data(long object_index, long data_size, s_entity_state *state)
{
	s_item_creation_data *creation = (s_item_creation_data *)state;
	simple_state_clear(creation);
	s_object_view *object = (s_object_view *)OBJECT_DATUM_AT(object_index);
	creation->definition_index = object->definition_index;
	creation->placement_index = object->scenario_placement_index;
	creation->map_item_index = object->map_item_index;
	creation->emblem_settings = object->emblem_settings;
}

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

// Estimate 105 bits plus the optional firing player and target entity. Only a target entity
// has a presence bit for the optional guidance marker.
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

// Gives the object the entity's new identifier. All identifiers get their next salt at the same time (see
// c_simulation_entity_database::advance_identifiers), so the identifier of the target is moved to its next salt as well.
// @retail 0xa11f0
void c_projectile_type::on_identifier_changed(s_simulation_entity *entity)
{
	s_projectile_creation_data *creation = entity->projectile_creation_data;
	if (entity->object_index != NONE)
	{
		((s_projectile *)OBJECT_DATUM_AT(entity->object_index))->object.simulation_index = entity->identifier;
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
void c_projectile_type::fill_creation_data(long object_index, long data_size, s_entity_state *state)
{
	s_projectile_creation_data *creation = (s_projectile_creation_data *)state;
	s_projectile *projectile = (s_projectile *)OBJECT_DATUM_AT(object_index);
	memset(creation, 0, sizeof(s_projectile_creation_data));
	s_object_view *object = (s_object_view *)OBJECT_DATUM_AT(object_index);
	creation->common.definition_index = object->definition_index;
	creation->common.placement_index = object->scenario_placement_index;
	creation->common.map_item_index = object->map_item_index;
	creation->common.emblem_settings = object->emblem_settings;
	if (projectile->object.owner_player_index != NONE)
		creation->projectile.firing_player_index = projectile->object.owner_player_index & 0xffff;
	else
		creation->projectile.firing_player_index = NONE;
	creation->projectile.target_entity_index = NONE;
	creation->projectile.target_marker_index = NONE;
	if (projectile->projectile.target.object_index != NONE)
	{
		// The target can be any object. Its simulation index is in the common object data.
		creation->projectile.target_entity_index =
			((s_projectile *)OBJECT_DATUM_AT(projectile->projectile.target.object_index))->object.simulation_index;
		creation->projectile.target_marker_index = projectile->projectile.target.marker_index;
	}
	creation->projectile.is_tracer = (projectile->projectile.flags >> _projectile_tracer_bit) & 1;
	creation->projectile.has_speed_override = (projectile->projectile.flags >> _projectile_speed_override_bit) & 1;
}

// Raises the pending end action to at least 2 (delete). Returning false lets the caller request
// deletion of the object as well.
// @retail 0xa0dd0
bool c_projectile_type::keeps_object(long object_index)
{
	s_projectile *object = (s_projectile *)OBJECT_DATUM_AT(object_index);
	if (object->projectile.action < _projectile_delete_action)
		object->projectile.action = _projectile_delete_action;
	return false;
}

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
void c_weapon_type::fill_creation_data(long object_index, long data_size, s_entity_state *state)
{
	s_item_creation_data *creation = (s_item_creation_data *)state;
	simple_state_clear(creation);
	simple_state_clear(creation);
	s_object_view *object = (s_object_view *)OBJECT_DATUM_AT(object_index);
	creation->definition_index = object->definition_index;
	creation->placement_index = object->scenario_placement_index;
	creation->map_item_index = object->map_item_index;
	creation->emblem_settings = object->emblem_settings;
}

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

// A device has no smoothed motion to keep.
// @retail 0xa4090
bool c_device_type::get_smoothing(long state_size, s_entity_data *source, long *block)
{
	return false;
}

// payload_size gives the decoded size in bytes. The estimates for world and object impacts are 77 and
// 85 bits. Their encoders in simulation_object_entities.cpp use 109 and 118 bits respectively.
// @retail 0xa1860
const char *c_projectile_impact_effect_event::get_event_name()
{
	return "projectile-impact-effect";
}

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

// Flag 4 adds the material and the normal. The estimate is 62 or 91 bits, but encode writes 66 or 99.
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

// Does not count what the unit aims at and the direction of the shot, which encode writes as well.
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

// @retail 0xa5760
void c_game_engine_request_boot_player_event::estimate_bits(void *queued_event, long context, long *bits)
{
	*bits = k_boot_request_bits;
}

// A request to remove a player always has the same relevance.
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

real c_game_engine_event::relevance(long queued_event, long context, long maximum_distance_bits)
{
	return g_math_real_zero;
}

// Sends the event only to a recipient that has all the players it names: the one to be told, the cause and
// the one it happens to.
// @retail 0xa50d0
bool c_game_engine_event::applies_to_recipient(s_replication_event_node *queued_event, s_event_mask *recipient)
{
	bool result = true;
	if (((s_event *)queued_event->data)->recipient_player_index != NONE)
		result = (recipient->mask & (1 << ((s_event *)queued_event->data)->recipient_player_index)) != 0;
	if (((s_event *)queued_event->data)->cause_player_index != NONE)
		result = result && (recipient->mask & (1 << ((s_event *)queued_event->data)->cause_player_index));
	if (((s_event *)queued_event->data)->effect_player_index != NONE)
		result = result && (recipient->mask & (1 << ((s_event *)queued_event->data)->effect_player_index));
	return result;
}

// Counts 16 bits, 4 for each player or team that is not NONE and up to 33 for the count. The territory
// number is counted for subtype 9, although encode writes it for type 9.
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
	if (event->subtype == _game_event_territories)
		result += k_event_territory_bits;
	*bits = result;
}

// The projectile and weapon event descriptions include the relevance for the machine receiving the packet.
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

/* A player's unit touches a device. The first entity is the device, the second the unit. The event has no
   data. */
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

// Writes the absolute indices of the player to remove and the player who requested the removal.
// @retail 0xa57a0
void c_game_engine_request_boot_player_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_boot_request const *request = (s_boot_request const *)payload;
	stream_write_checked(stream, request->player_to_remove, k_event_player_bits);
	stream_write_checked(stream, request->requesting_player, k_event_player_bits);
}

// @retail 0xa5820
bool c_game_engine_request_boot_player_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_boot_request *request = (s_boot_request *)payload;
	request->player_to_remove = bitstream_read_number(stream, k_event_player_bits);
	request->requesting_player = bitstream_read_number(stream, k_event_player_bits);
	return true;
}

// Add one presence bit to the smallest pending common update. A pending rest state caps the estimate at 12 bits. The
// volatile read and the use of pending_update for the result match the original's code.
// @retail 0xa04b0
void c_item_type::estimate_update_bits(long entity, long pending_update, long bits)
{
	long const volatile *flags_parameter = &pending_update;
	long flags_address = *flags_parameter;
	((s_object_update_flags const *)flags_address)->object_minimum_update_bits(&pending_update, this);
	long result = pending_update + k_item_extra_field_count;
	if (((s_object_update_flags const *)flags_address)->flags & k_item_rest_flag)
		result = k_item_rest_update_bits < result ? k_item_rest_update_bits : result;
	*(long *)bits = result;
}

// Add two presence bits to the smallest pending common update. Either device field caps the estimate
// at 26 bits. pending_update is used for the result to match the original's code.
// @retail 0xa4110
void c_device_type::estimate_update_bits(long entity, long pending_update, long bits)
{
	dword flags = ((s_object_update_flags const *)pending_update)->flags;
	((s_object_update_flags const *)pending_update)->object_minimum_update_bits(&pending_update, this);
	long result = pending_update + k_device_extra_field_count;
	if ((flags & k_device_position_flag) && result > k_device_position_update_bits)
		result = k_device_position_update_bits;
	if (flags & k_device_group_flag)
		result = k_device_position_update_bits < result ? k_device_position_update_bits : result;
	*(long *)bits = result;
}

// Adds 3 bits to the item estimate. Pending changes cap the result at 18 bits for the multiplayer
// flags (0x800), 19 for the objective slot (0x1000) and 40 for ammunition and battery use (0x2000).
// @retail 0xa23f0
void c_weapon_type::estimate_update_bits(long entity, long pending_update, long bits)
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
	*(long *)bits = result;
}

/* The bitstream view of s_bomb_effect_event uses an unsigned bit for detonation (0) or return (1)
   and passes the three coordinates as an array. This codec view of s_bomb_effect_event reads an unsigned kind and three components. */
struct s_weapon_effect_payload
{
	dword kind;
	real position[3];
};
CHECK_SIZE(s_weapon_effect_payload, sizeof(s_bomb_effect_event));

// @retail 0xa3600
void c_weapon_effect_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_weapon_effect_payload const *event = (s_weapon_effect_payload const *)payload;
	stream_write_checked(stream, event->kind, 1);
	simulation_write_position(stream, event->position, k_impact_position_bits, true);
}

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

// The pickup is valid only for the same weapon set the sender saw.
// @retail 0xa32d0
void c_weapon_pickup_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_weapon_pickup_payload const *event = (s_weapon_pickup_payload const *)payload;
	stream_write_checked(stream, event->weapon_set_revision + 1, k_unit_weapon_set_bits);
	stream_write_checked(stream, event->primary_weapon_slot + 1, k_unit_weapon_slot_bits);
	stream_write_checked(stream, event->secondary_weapon_slot + 1, k_unit_weapon_slot_bits);
	stream_write_checked(stream, event->pickup_mode, k_weapon_pickup_mode_bits);
}

// Reads a weapon pickup event and rejects invalid hand slots. All pickup modes decode, but apply
// accepts only those that add or replace a primary or offhand weapon.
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

// Reads the nine bits written by scenario_definition_index_encode. Zero or a position
// outside the scenario's list gives NONE.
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

// @retail 0xa2f80
void c_weapon_object_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_weapon_drop_payload const *event = (s_weapon_drop_payload const *)payload;
	stream_write_checked(stream, event->hand, 1);
	stream_write_checked(stream, event->inventory_slot_index, k_unit_weapon_slot_bits);
	scenario_definition_index_encode(event->definition_index, stream);
}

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

/* Where a projectile sticks. has_target_node is set when it sticks to an object, and node_index is the node
   of that object. The location identifies the leaf, cluster and structure. This view of
   s_projectile_attachment_message lets the codec read position by component and test the flag byte. */
struct s_projectile_attached_payload
{
	union
	{
		bool has_target_node;
		byte target_node_flag;
	};
	short node_index;
	real position[3];
	s_world_location location;
};
CHECK_OFFSET(s_projectile_attached_payload, location, 0x10);
CHECK_SIZE(s_projectile_attached_payload, 0x18);

// @retail 0xa1410
void c_projectile_attached_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_projectile_attached_payload const *event = (s_projectile_attached_payload const *)payload;
	stream_write_bit(stream, event->has_target_node);
	if (event->has_target_node)
		stream_write_checked(stream, event->node_index, k_impact_node_bits);
	simulation_write_position(stream, event->position, k_attachment_position_bits, false);
	bitstream_write_buffer(stream, event->location.bytes, k_world_location_bits);
}

// @retail 0xa14d0
bool c_projectile_attached_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_projectile_attached_payload *event = (s_projectile_attached_payload *)payload;
	event->has_target_node = bitstream_read_flag(stream);
	if (event->has_target_node)
		event->node_index = (short)bitstream_read_number(stream, k_impact_node_bits);
	else
		event->node_index = NONE;
	simulation_read_position(stream, event->position, k_attachment_position_bits);
	bitstream_read_buffer(stream, event->location.bytes, k_world_location_bits);
	return true;
}

// Use the referenced entities to rate the event for this recipient.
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

// @retail 0xa1670
void c_projectile_effect_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_projectile_effect_payload const *event = (s_projectile_effect_payload const *)payload;
	stream_write_checked(stream, event->flags, k_projectile_effect_flag_bits);
	scenario_definition_index_encode(event->definition_index, stream);
	simulation_write_position(stream, event->position.n, k_impact_position_bits, true);
	bitstream_write_direction(stream, &event->direction);
	if (event->flags & k_material_effect_flag)
	{
		bitstream_write_buffer(stream, &event->material_index, k_impact_material_bits);
		bitstream_write_direction(stream, &event->surface_normal);
	}
}

#if GAME_BUILD
/* Tells whether the game has texts and sounds for a group of events. The four bits of a message reach 15, and
   game_engine_event_find_response knows no table for 5, 7 and the numbers after the last group. */
static bool event_group_has_responses(long group)
{
	switch (group)
	{
	case _game_event_group_general:
	case _game_event_group_kill_bonus:
	case _game_event_group_slayer:
	case _game_event_group_ctf:
	case _game_event_group_oddball:
	case _game_event_group_king_of_the_hill:
	case _game_event_group_juggernaut:
	case _game_event_group_territories:
	case _game_event_group_assault:
		return true;
	}
	return false;
}
#endif

// Reads the fields of s_event in their order. A bit of 1 stands for a player or team that is NONE. For the
// count one such bit stands for 0 and a second one for 1. The territory number, sent plus one, comes only
// with type 9 (Territories).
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
	if (event->type == _game_event_territories)
		event->territory_index = (short)(bitstream_read_number(stream, k_event_territory_bits) - 1);
	else
		event->territory_index = 0;
#if GAME_BUILD
	return event_group_has_responses(event->type);
#else
	return true;
#endif
}

extern short g_surface_material_none;

// Reads a projectile detonation event. Without a material effect the material is none and the normal points up.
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

// Plays the projectile effects and sounds requested by the event. Ignores missing definitions
// and tags outside the projectile group. Always returns true.
// @retail 0xa17d0
bool c_projectile_effect_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	s_projectile_effect_payload const *event = (s_projectile_effect_payload const *)payload;
	if (event->flags && event->definition_index != NONE && cache_tag_get_in_group(_tag_code_projectile, event->definition_index))
	{
		// As in the original, an airburst plays the ordinary detonation effect here. Both use the same flag.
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

/* Gives the full index, with the salt, of the player at an absolute index. The result is false when the
			index is out of range or no player is there. */
static inline bool event_absolute_player_to_datum_index(long index, long *player_index)
{
	if (index == NONE || index < 0 || index >= g_player_records->high_water_index)
		return false;
	s_player_datum *player = (s_player_datum *)(g_player_records->data + g_player_records->size * index);
	if (!player->identifier)
		return false;
	*player_index = (player->identifier << 16) | index;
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

// If both player slots are occupied, pass player_to_remove to game_engine_boot_player.
// Success here means the call was made; only the session host can boot the machine.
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
	if (event->type == _game_event_territories)
		stream_write_checked(stream, event->territory_index + 1, k_event_territory_bits);
}

// Turns the absolute player indices of the event into full ones and passes it on to
// game_engine_event_dispatch. The result is false when a named player slot is empty or out of range.
// @retail 0xa5650
bool c_game_engine_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	struct s_player_restore
	{
		__forceinline bool restore(long *identifier, long index)
		{
			if (index != NONE)
			{
				if (index < 0 || index >= g_player_records->high_water_index)
					return false;
				s_player_datum *player = (s_player_datum *)(g_player_records->data + g_player_records->size * index);
				if (!player->identifier)
					return false;
				*identifier = (player->identifier << 16) | index;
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

// A slot of NONE identifies a shot from the weapon itself. The node and relative position describe
// an immediate target. The weapon can also have a lock target separate from the unit's aim.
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
		stream_write_checked(stream, event->target_marker_index, k_weapon_target_marker_bits);
		simulation_write_entity_identifier(event->target_entity_index, stream);
	}
}

// Accepts slots 0 to 3 or NONE and checks the barrel and aim target. For a lock target, the
// target_entity_index stores the index in bits 0 to 9 and the salt in bits 28 to 31.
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
		event->target_marker_index = bitstream_read_number(stream, k_weapon_target_marker_bits);
		long index = bitstream_read_number(stream, k_entity_index_bits);
		byte salt = (byte)bitstream_read_number(stream, k_entity_salt_bits);
		event->target_entity_index = index | ((dword)salt << k_entity_salt_shift);
	}
	return result;
}

// Requests a reload for both hands of a living unit (requests 0 and 10). It calls the sender even
// if a request fails. The host or the controlling client can forward the event.
// @retail 0xa2e90
bool c_weapon_reload_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long index = simulation_entity_get_object(entities[0]);
	if (index != NONE)
	{
		s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (index & 0xffff);
		if (((1 << header->type) & k_object_unit_mask) && !((bool)((s_object_view *)header->object)->body_depleted))
		{
			unit_request_by_type(index, _unit_request_reload_0);
			unit_request_by_type(index, _unit_request_offhand_reload_0);
			simulation_event_send_weapon_reload(index);
			result = true;
		}
	}
	return result;
}

// Lets a living unit touch a device. Only controls respond to touch. Always returns false.
// @retail 0xa4540
bool c_device_touch_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	long device = simulation_entity_get_object(entities[0]);
	long unit = simulation_entity_get_object(entities[1]);
	if (device != NONE && unit != NONE)
	{
		s_record_pool *pool = g_object_headers;
		s_object_header_datum *headers = (s_object_header_datum *)pool->data;
		if ((1 << headers[device & 0xffff].type) & k_object_device_mask)
		{
			if ((1 << ((s_object_header_datum *)pool->data)[unit & 0xffff].type) & k_object_unit_mask)
			{
				s_object_common_datum *unit_object = ((s_object_header_datum *)g_object_headers->data)[unit & 0xffff].object;
				if (!((bool)((s_object_view *)unit_object)->body_depleted))
					device_touched_by_unit(device, unit);
			}
		}
	}
	return false;
}

// Attaches an unparented projectile (type 5) to the second entity or to the world if it has no object.
// The node flag must agree with the presence of a node index. This test does not check the target.
// @retail 0xa1520
bool c_projectile_attached_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long projectile = simulation_entity_get_object(entities[0]);
	long target = simulation_entity_get_object(entities[1]);
	if (projectile != NONE)
	{
		s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (projectile & 0xffff);
		if (header->type == _object_kind_projectile && header->object->parent_index == NONE)
		{
			s_projectile_attached_payload const *event = (s_projectile_attached_payload const *)payload;
			s_world_location const *location = &event->location;
			if (event->location.cluster_index == NONE && event->location.leaf_index == NONE)
				location = 0;
#if GAME_BUILD /* The projectile takes its place from this node's matrix. */
			if (target != NONE && !object_has_node(target, event->node_index))
				return false;
#endif
			if ((event->target_node_flag && event->node_index != NONE) || (!event->target_node_flag && event->node_index == NONE))
			{
				projectile_attach_at_impact(projectile, target, event->node_index, (point3f const *)event->position, location);
				result = true;
			}
		}
	}
	return result;
}

// Makes a living unit put away the weapon in one hand, if that hand still holds the weapon that the sender
// meant: the slot and the weapon's definition must agree. Always returns false.
// @retail 0xa31c0
bool c_weapon_put_away_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	long unit = simulation_entity_get_object(entities[0]);
	if (unit != NONE)
	{
		s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
		s_object_header_datum *header = headers + (unit & 0xffff);
		if (((1 << header->type) & k_object_unit_mask) && !((bool)((s_object_view *)header->object)->body_depleted))
		{
			s_weapon_drop_payload const *event = (s_weapon_drop_payload const *)payload;
			short hand = event->hand, slot = event->inventory_slot_index;
			if (slot == ((s_unit_record *)header->object)->weapon_slots[hand])
			{
				long weapon = ((s_unit_record *)header->object)->weapon_object_indices[slot];
				if (weapon != NONE && event->definition_index == headers[weapon & 0xffff].object->definition_index)
					unit_put_away_hand_weapon(unit, hand, false);
			}
		}
	}
	return false;
}

// Makes a living unit drop the weapon in one hand (request 9 for the first hand, 19 for the second), with
// the same test as for putting it away. Always returns false.
// @retail 0xa30b0
bool c_weapon_drop_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	long unit = simulation_entity_get_object(entities[0]);
	if (unit != NONE)
	{
		s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
		s_object_header_datum *header = headers + (unit & 0xffff);
		if (((1 << header->type) & k_object_unit_mask) && !((bool)((s_object_view *)header->object)->body_depleted))
		{
			s_weapon_drop_payload const *event = (s_weapon_drop_payload const *)payload;
			short hand = event->hand, slot = event->inventory_slot_index;
			if (slot == ((s_unit_record *)header->object)->weapon_slots[hand])
			{
				long weapon = ((s_unit_record *)header->object)->weapon_object_indices[slot];
				if (weapon != NONE && event->definition_index == headers[weapon & 0xffff].object->definition_index)
					unit_request_by_type(unit, hand ? _unit_request_offhand_drop_weapon : _unit_request_drop_weapon);
			}
		}
	}
	return false;
}

// Requests a pickup for a living unit if the weapon is uncarried and does not ignore the unit.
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
		if (((1 << headers[unit & 0xffff].type) & k_object_unit_mask) &&
			((1 << headers[weapon & 0xffff].type) & k_object_weapon_flag))
		{
			s_unit_record *unit_object = (s_unit_record *)((s_object_header_datum *)g_object_headers->data)[unit & 0xffff].object;
			s_weapon_firing_view *weapon_object =
				(s_weapon_firing_view *)((s_object_header_datum *)g_object_headers->data)[weapon & 0xffff].object;
			if (!((bool)((s_object_view *)unit_object)->body_depleted) && weapon_object->ignore_object_index != unit &&
				!(weapon_object->item_flags & k_item_carried_flag))
			{
				// Read through a volatile pointer to match the original's code. The packed weapon_set compares the
				// revision and both hand slots at once.
				s_weapon_pickup_payload const *event = (s_weapon_pickup_payload const *)*(void const *const volatile *)&payload;
				if (unit_object->weapon_set == event->weapon_set)
				{
					bool modes[k_weapon_pickup_option_count];
					if (unit_get_weapon_pickup_options(unit, weapon, modes))
					{
						bool allowed = false;
						switch (event->pickup_mode)
						{
						case _give_weapon_primary:
							allowed = modes[_pickup_add_primary];
							break;
						case _give_weapon_replace_primary:
							allowed = modes[_pickup_replace_primary];
							break;
						case _give_weapon_offhand:
							allowed = modes[_pickup_add_offhand];
							break;
						case _give_weapon_replace_offhand:
							allowed = modes[_pickup_replace_offhand];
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
