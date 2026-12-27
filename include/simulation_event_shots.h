/* Reports weapon fire and projectile impacts to the other machines of a distributed game. A shot can carry
   both a point on the object it struck and a separate lock target. Only the host reports impacts. */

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
	real effect_scale; /* Effect scale from impact angle or damage, 0 to 1. Defaults to 1. */
	real remaining_target_vitality; /* Remaining target vitality, 0 to 1. Defaults to 0. */
	vector3f direction;
	vector3f position; /* world point of impact */
	vector3f normal;
	word material_index;
	byte padding_after_material[2];
	bool use_attached_effect;
	dword node_index;
};
CHECK_OFFSET(s_projectile_impact_payload, use_attached_effect, 0x34);
CHECK_OFFSET(s_projectile_impact_payload, node_index, 0x38);
CHECK_SIZE(s_projectile_impact_payload, 0x3c);

/* One shot. The event names up to two entities beside this record. The first is the source of the shot: the unit
   that carries the weapon, with slot as one of its four inventory slots, or a loose weapon itself, with a slot of
   NONE. The second is NONE unless the shot records an immediate hit on a replicated object. In that case
   it identifies the object and the aim point is relative to the struck node. barrel is 0 or 1. The unit's
   aim target and the weapon's lock on a target entity and marker are sent independently. */
struct s_weapon_fire_event_data
{
	long slot;
	long definition_index;
	long barrel;
	bool has_relative_aim_point;
	byte padding_before_node;
	short node; /* on the target, only with a relative point */
	union
	{
		point3f point;
		real position[sizeof(point3f) / sizeof(real)];
	};
	vector3f direction;
	s_aim_target_result aim_target; /* With the strengths, from the gunner or weapon carrier. */
	bool has_lock_target;
	byte padding_before_target_entity[3];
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

/* Reports a shot from the host or from the client of the player who fired it. A carried weapon must occupy an
   inventory slot. Barrels that the receivers fire from the controls alone send nothing. A client sends only
   shots of its own players. The host leaves out the firing player's machine if it can find it.
   If the caller records an immediate hit on a replicated object, target_index names that object and point
   is relative to the struck node. Otherwise target_index is NONE and node_index and point are ignored. */
void __fastcall simulation_event_send_weapon_fire(
	long weapon_index, long barrel_index, long target_index, long node_index, point3f const *point);

/* Reports from the host where a projectile hit, if the projectile has an entity. Hits on objects without
   an entity use the world impact format, which omits the node and the choice of effect. */
void __fastcall simulation_event_send_projectile_impact(
	long projectile_index, vector3f const *direction, s_collision_test_result const *collision, bool use_attached_effect,
	real effect_scale, real remaining_target_vitality);

#endif
