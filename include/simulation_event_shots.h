/* Sends the shots of weapons and the hits of projectiles to the other machines of a distributed network
   game. */

#ifndef SIMULATION_EVENT_SHOTS_H
#define SIMULATION_EVENT_SHOTS_H

#include "simulation_aim_target.h"

enum
{
	k_firing_player_bits = 4,
	k_projectile_target_node_bits = 5,
	k_impact_node_bits = 8,
	k_impact_material_bits = 16,
	k_impact_position_bits = 12
};

// A world impact ends after the material. An object impact adds the stop flag and hit node.
struct s_projectile_impact_payload
{
	long definition_index;
	real first_scale;
	real second_scale;
	vector3f direction;
	vector3f position;
	vector3f normal;
	word material_index;
	byte unknown32[2];
	bool has_stopped;
	dword node_index;
};
CHECK_OFFSET(s_projectile_impact_payload, has_stopped, 0x34);
CHECK_OFFSET(s_projectile_impact_payload, node_index, 0x38);
CHECK_SIZE(s_projectile_impact_payload, 0x3c);

/* slot is one of four inventory slots or NONE for the weapon itself. barrel selects 0 or 1.
   A relative aim point is measured from a node of the second entity. The unit's aim target
   and the weapon's lock on a target entity and marker are sent independently. */
struct s_weapon_fire_event_data
{
    long slot;
    long definition_index;
    long barrel;
    bool has_relative_aim_point;
    byte unknown0d;
    short node;
    union { point3f point; real position[3]; };
    vector3f direction;
    s_aim_target_result relevance;
    bool has_lock_target;
    byte unknown39[3];
    long target_entity_index;
    long target_marker_index;
};
CHECK_SIZE(s_weapon_fire_event_data, 0x44);
CHECK_OFFSET(s_weapon_fire_event_data, has_relative_aim_point, 0xc);
CHECK_OFFSET(s_weapon_fire_event_data, point, 0x10);
CHECK_OFFSET(s_weapon_fire_event_data, relevance, 0x28);
CHECK_OFFSET(s_weapon_fire_event_data, has_lock_target, 0x38);
CHECK_OFFSET(s_weapon_fire_event_data, target_entity_index, 0x3c);
CHECK_OFFSET(s_weapon_fire_event_data, target_marker_index, 0x40);

struct s_collision_test_result;

/* The host or the firing player's client reports a shot. index identifies the weapon and group the barrel. */
void __fastcall simulation_event_send_weapon_fire(
	long index, long group, long target, long node, point3f const *point);

/* The host reports impacts only for projectiles with an entity. A hit on an object with an entity includes
   the hit node and flag, which indicates whether the projectile stopped. Other hits use the world
   impact event. */
void __fastcall simulation_event_send_projectile_impact(
	long index, vector3f const *direction, s_collision_test_result const *collision, bool flag,
	real first_scale, real second_scale);

#endif
