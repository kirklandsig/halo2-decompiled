// Check the target sent when the player fires both weapons together.
// With mouse aim, a tracking shot may keep its marker while the other
// shot gets no aim assistance. With a gamepad, the aim strengths of both
// hands travel unless both round to zero. The messages below call an aim strength a score.

#include "../../../src/network/simulation/simulation_control_packets.cpp"
#include "../../../src/network/simulation/simulation_player_control_encoding.cpp"
#include "../../../src/network/simulation/simulation_entity_identifier.cpp"
#include "../../../src/network/simulation/simulation_event_dispatch_and_controls.cpp"
#include "../../../src/base/bitstream_reading_and_writing.cpp"
#include "check.h"

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
s_simulation_world *g_simulation_shared_game;
enum { mouse_player = 0, gamepad_player = 1 };
bool port_mouse_aims(long player_index) { return player_index == mouse_player; }
s_object *object_try_get(long index, dword) { return (s_object *)control_object_as_unit(index); }

/* Keep the simulated entity indices distinct from the object indices. */
static long const entity_index_offset = 5;
long simulation_object_get_owned_entity(long index) { return index + entity_index_offset; }
long simulation_object_get_received_entity(long index) { return index + entity_index_offset; }
long simulation_entity_get_object(long index) { return index - entity_index_offset; }
void bitstream_write_flag(s_bitstream *stream, bool value) { stream_write_bit(stream, value); }

/* Send the aim through a bitstream and resolve the received entity back to an object. */
static s_object_aim_target port_send_aim(s_entity_aim_target const *aim)
{
	dword bits[4] = {};
	s_bitstream stream = {};
	stream_set_buffer(&stream, bits, sizeof(bits));
	simulation_write_aim_target(aim, &stream);
	stream.bit_position = 0;
	s_entity_aim_target received;
	port_check(simulation_read_aim_target(&stream, &received), "read the shot target");
	s_object_aim_target target = {};
	target.target_object_index = NONE;
	simulation_aim_target_to_object(&received, &target);
	return target;
}

static void port_test(void)
{
	static s_record_pool objects;
	static s_object_header_datum headers[1 + k_unit_hand_count];
	static s_unit_record units[NUMBEROF(headers)];
	static s_tag_instance tags[k_unit_hand_count];
	static s_weapon_definition definitions[k_unit_hand_count];
	static s_weapon_trigger_definition trigger;
	static s_weapon_barrel_definition barrels[k_unit_hand_count];
	/* The role follows two pointers. Only clients look up a received entity, so _world_unused
	   makes simulation_aim_target_to_entity look up the entity the object owns. */
	static long world[] = { 0, 0, _world_unused };
	g_simulation_shared_game = (s_simulation_world *)world;
	g_tag_instances = tags;
	g_object_headers = &objects;
	objects.data = (byte *)headers;
	headers[0].object = units;
	units[0].controlling_player = mouse_player;
	trigger.replication_mode = _replicate_fire_request;
	for (long hand = 0; hand < k_unit_hand_count; ++hand)
	{
		units[0].weapon_slots[hand] = hand;
		units[0].weapon_object_indices[hand] = hand + 1;
		headers[hand + 1].object = &units[hand + 1];
		units[hand + 1].definition_index = hand;
		((s_weapon_firing_view *)&units[hand + 1])->triggers[0].flags_low = k_trigger_requesting_fire;
		tags[hand].bytes = (byte *)&definitions[hand];
		definitions[hand].trigger_count = definitions[hand].barrel_count = 1;
		definitions[hand].triggers = &trigger;
		definitions[hand].barrels = &barrels[hand];
		barrels[hand].projectile_mode = _weapon_projectile_local;
	}
	s_object_aim_target aim = {};
	aim.target_object_index = 2;
	aim.target_marker_index = 3;
	aim.primary_aim_strength = aim.secondary_aim_strength = 1.0f;
	s_simulation_control_packet packet;
	simulation_control_read_weapon_triggers(0, &aim, &packet);
	port_check(!packet.send_aim_target, "two straight shots carry no target");
	for (long hand = 0; hand < k_unit_hand_count; ++hand)
	{
		barrels[hand].flags_low = k_barrel_track_aim;
		simulation_control_read_weapon_triggers(0, &aim, &packet);
		s_object_aim_target target = port_send_aim(&packet.aim_target);
		port_check(target.target_object_index == aim.target_object_index &&
			target.target_marker_index == aim.target_marker_index && target.primary_aim_strength > 0.0f,
			"either hand can track the same marker");
		port_check(target.aim_flags & k_aim_tracking_only, "the other hand gets no help");
		barrels[hand].flags_low = 0;
	}
	units[0].controlling_player = gamepad_player;
	simulation_control_read_weapon_triggers(0, &aim, &packet);
	s_object_aim_target target = port_send_aim(&packet.aim_target);
	port_check(!target.aim_flags && target.primary_aim_strength == 1.0f && target.secondary_aim_strength == 1.0f,
		"a gamepad keeps both scores");
	/* At k_aim_strength_scale, 0.01 becomes 0.15, below the half step in aim_target_is_sent. */
	real const strength_below_half_step = 0.01f;
	aim.primary_aim_strength = aim.secondary_aim_strength = strength_below_half_step;
	simulation_control_read_weapon_triggers(0, &aim, &packet);
	port_check(port_send_aim(&packet.aim_target).target_object_index == NONE, "a score that rounds to zero gives no lock");
}
