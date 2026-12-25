// port/compat/console_results/two_weapons_one_target.cpp: a tracking weapon in one hand and another gun in the other,
// fired at once: the other PCs are told of the target for the first alone (src/simulation_control_packets.cpp).

#include "../../../src/simulation_control_packets.cpp"
#include "../../../src/simulation_player_control_encoding.cpp"
#include "../../../src/simulation_entity_identifier.cpp"
#include "../../../src/simulation_event_dispatch_and_controls.cpp"
#include "../../../src/bitstream_reading_and_writing.cpp"
#include "check.h"

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
s_simulation_world *g_simulation_shared_game;
bool port_mouse_aims(long player_index) { return player_index == 0; }
s_object *object_try_get(long index, dword) { return (s_object *)control_unit_get(index); }
long simulation_object_get_owned_entity(long index) { return index + 5; }
long simulation_object_get_received_entity(long index) { return index + 5; }
long simulation_entity_get_object(long index) { return index - 5; }
void bitstream_write_flag(s_bitstream *stream, bool value) { stream_write_bit(stream, value); }

static s_object_relevance_source port_send_aim(s_aim_target_result const *aim)
{
	dword bits[4] = {};
	s_bitstream stream = {};
	stream_set_buffer(&stream, bits, sizeof(bits));
	simulation_write_aim_target(aim, &stream);
	stream.bit_position = 0;
	s_aim_target_result received;
	port_check(simulation_read_aim_target(&stream, &received), "read the shot target");
	s_object_relevance_source target = {};
	target.object_index = NONE;
	simulation_aim_target_to_object(&received, &target);
	return target;
}

static void port_test(void)
{
	static s_record_pool objects;
	static s_control_unit_header_view headers[3];
	static s_control_unit_view units[3];
	static s_tag_instance tags[2];
	static s_weapon_definition_view definitions[2];
	static s_weapon_trigger_view trigger;
	static byte barrels[2][0xec];
	static long world[3];
	g_simulation_shared_game = (s_simulation_world *)world;
	g_tag_instances = tags;
	g_object_headers = &objects;
	objects.data = (byte *)headers;
	headers[0].object = units;
	trigger.mode = 1;
	for (long hand = 0; hand < 2; ++hand)
	{
		units[0].weapon_slots[hand] = hand;
		units[0].weapons[hand] = hand + 1;
		headers[hand + 1].object = &units[hand + 1];
		*(long *)&units[hand + 1] = hand;
		((byte *)&units[hand + 1])[0x210] = 0x20;
		tags[hand].bytes = (byte *)&definitions[hand];
		definitions[hand].trigger_count = definitions[hand].barrel_count = 1;
		definitions[hand].triggers = &trigger;
		definitions[hand].barrels = barrels[hand];
		*(short *)&barrels[hand][0x34] = 1;
	}
	s_object_relevance_source aim = {};
	aim.object_index = 2;
	aim.identifier = 3;
	aim.first = aim.second = 1.0f;
	s_weapon_activity_result packet;
	simulation_control_read_weapon_triggers(0, &aim, &packet);
	port_check(!packet.update_relevance, "two straight shots carry no target");
	for (long hand = 0; hand < 2; ++hand)
	{
		barrels[hand][0] = 1;
		simulation_control_read_weapon_triggers(0, &aim, &packet);
		s_object_relevance_source target = port_send_aim(&packet.relevance);
		port_check(target.object_index == 2 && target.identifier == 3 && target.first > 0.0f,
			"either hand can track the same marker");
		port_check(target.flags & 4, "the other hand gets no help");
		barrels[hand][0] = 0;
	}
	units[0].controller = 1;
	simulation_control_read_weapon_triggers(0, &aim, &packet);
	s_object_relevance_source target = port_send_aim(&packet.relevance);
	port_check(!target.flags && target.first == 1.0f && target.second == 1.0f, "a gamepad keeps both scores");
	aim.first = aim.second = 0.01f;
	simulation_control_read_weapon_triggers(0, &aim, &packet);
	port_check(port_send_aim(&packet.relevance).object_index == NONE, "a score that rounds to zero gives no lock");
}
