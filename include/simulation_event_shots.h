/* Weapon fire can carry both a point on the object hit and a separate lock target. The host reports
   projectile impacts on the world and on objects. */

#ifndef SIMULATION_EVENT_SHOTS_H
#define SIMULATION_EVENT_SHOTS_H

#include "simulation_aim_target.h"

/* Projectile creation uses the first two widths for the firing player and guidance marker.
   Weapon fire and projectile impacts use k_impact_node_bits for the node struck. */
enum
{
	k_firing_player_bits = 4,
	k_projectile_target_marker_bits = 5,
	k_impact_node_bits = 8,
	k_impact_material_bits = 16,
	k_impact_position_bits = 12
};

/* A world impact ends after the material. An object impact adds the choice of effect and the hit node.
   The codec reads an unsigned node and a vector. s_collision_target_event_data builds the two
   parts separately. Playback uses a point and a signed node in s_projectile_object_hit. */
struct s_projectile_impact_payload
{
	long definition_index;
	real first_scale; /* Effect scale from impact angle or damage, 0 to 1. Defaults to 1. */
	real second_scale; /* Remaining target vitality, 0 to 1. Defaults to 0. */
	vector3f direction;
	vector3f position; /* world point of impact */
	vector3f normal;
	word material_index;
	byte unknown32[2];
	bool use_attached_effect;
	dword node_index;
};
CHECK_OFFSET(s_projectile_impact_payload, use_attached_effect, 0x34);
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
	short node; /* on the target, only with a relative point */
	union
	{
		point3f point;
		real position[sizeof(point3f) / sizeof(real)];
	};
	vector3f direction;
	s_aim_target_result aim_target; /* With the strengths, from the gunner or weapon carrier. */
	bool has_lock_target;
	byte unknown39[3];
	long target_entity_index;
	long target_marker_index; /* With a lock, the receiver reads 0 to 31. A sender's NONE decodes as 31. */
};
CHECK_SIZE(s_weapon_fire_event_data, 0x44);
CHECK_OFFSET(s_weapon_fire_event_data, has_relative_aim_point, 0xc);
CHECK_OFFSET(s_weapon_fire_event_data, point, 0x10);
CHECK_OFFSET(s_weapon_fire_event_data, aim_target, 0x28);
CHECK_OFFSET(s_weapon_fire_event_data, has_lock_target, 0x38);
CHECK_OFFSET(s_weapon_fire_event_data, target_entity_index, 0x3c);
CHECK_OFFSET(s_weapon_fire_event_data, target_marker_index, 0x40);

struct s_collision_test_result;

/* Skips barrels fired solely from the controls. A client sends only locally controlled shots.
   The host excludes the firing player's machine. For an immediate attachment, target_index names
   the object and point is relative to node_index. With target_index NONE, both are ignored. */
void __fastcall simulation_event_send_weapon_fire(
	long weapon_index, long barrel_index, long target_index, long node_index, point3f const *point);

/* The host reports only replicated projectiles. Hits on objects without an entity use the world
   impact format, which omits the node and the choice of effect. */
void __fastcall simulation_event_send_projectile_impact(
	long projectile_index, vector3f const *direction, s_collision_test_result const *collision, bool use_attached_effect,
	real first_effect_scale, real second_effect_scale);

#endif
