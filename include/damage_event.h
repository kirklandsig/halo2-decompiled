/* A hit or blast passed to the damage system. */

#ifndef DAMAGE_EVENT_H
#define DAMAGE_EVENT_H

#include "damage_report.h"
#include "impacts.h"
#include "object_queries.h"

/* A blast searches around position and measures distance from origin. The scale interpolates from the
   minimum at 0 to the rolled amount at 1. damage_multiplier scales that result. The product of scale and
   damage_multiplier also sets the strength of the screen flash. feedback_scale sets that of the controller's
   rumble and of the kick and shake of the view. Inside the bypass radius the body can take the full hit
   through a shield.
   remaining_vitality normally records the shield or body fraction left on the first object that
   takes damage. A direct hit can damage a parent object carrying the target before it reaches
   the target. If no damage reaches the target, its active shield can replace the value for a
   shielded region. Otherwise a hit that damages nothing leaves the value unchanged.
   owner identifies who gets credit. In a collision, owner_object_index can identify the
   striking vehicle while owner.object_index identifies its driver.
   Effects supply this event in a larger s_effect_damage_data buffer and set the location as one s_location.
   s_surface_shatter_event stops at scale. s_collision_damage_entry appends the surface to shatter.
   s_collision_damage_entry and s_collision_damage_event store the material as a short and the category
   as a byte so physics can copy the contact values directly. */
struct s_damage_event
{
	long definition_index;
	union
	{
		byte flag_bytes[4];
		dword flags;
	};
	s_damage_owner owner;
	long owner_object_index;
	long ignored_object_index;
	union
	{
		s_location location;
		struct
		{
			long leaf_index;
			short cluster_index;
			short bsp_index;
		};
	};
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	real feedback_scale;
	real damage_multiplier;
	real distance;
	real distance_scale;
	bool in_shield_bypass_radius;
	byte unused_after_shield_bypass[3];
	vector3f cone_direction;
	real remaining_vitality;
	c_surface_material_index material_index; /* This type starts at NONE to match the original. */
	short shot_identifier;
	void const *material_response;
	byte attack_category; /* Six bits for the damage kind and two for its modifier. */
	byte unused_after_attack_category[3];
};
CHECK_SIZE(s_damage_event, 0x88);
CHECK_OFFSET(s_damage_event, ignored_object_index, 0x18);
CHECK_OFFSET(s_damage_event, location, 0x1c);
CHECK_OFFSET(s_damage_event, leaf_index, 0x1c);
CHECK_OFFSET(s_damage_event, in_shield_bypass_radius, 0x68);
CHECK_OFFSET(s_damage_event, material_index, 0x7c);
CHECK_OFFSET(s_damage_event, shot_identifier, 0x7e);
CHECK_OFFSET(s_damage_event, material_response, 0x80);
CHECK_OFFSET(s_damage_event, attack_category, 0x84);

#endif
