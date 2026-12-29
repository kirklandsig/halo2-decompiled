/* A hit or blast passed to the damage system. */

#ifndef DAMAGE_EVENT_H
#define DAMAGE_EVENT_H

#include "damage_report.h"
#include "impacts.h"
#include "object_queries.h"

/* One hit or one blast: which damage, who is behind it, where it comes from and how strong it is.
   damage_event_initialize sets the defaults. damage_apply_to_object takes a hit and updates the event.
   damage_apply_in_radius takes a blast and gives each object a copy.
   A blast searches around position and measures distance from origin. The scale interpolates from the
   tag's minimum damage at 0 to a random amount between the tag's two bounds at 1.
   damage_multiplier scales that result. The product of scale and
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
   s_collision_damage_entry and s_collision_damage_event store the material as a short and the damage
   kind as a byte. Physics copies the contact material for a surface hit and sets the damage kind separately. */
struct s_damage_event
{
	long definition_index; /* damage tag (s_damage_definition) */
	union
	{
		byte flag_bytes[4];
		dword flags; /* k_damage_blast and the others in damage.h */
	};
	s_damage_owner owner;
	long owner_object_index;
	long ignored_object_index; /* object to skip in cover tests and when passing damage to riders, or NONE */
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
	point3f position; /* blast search center or shot impact point. A direct melee hit uses the head marker
	                     or the first node if missing. An obstacle smash uses the attacker's world position. */
	point3f origin; /* For a shot, the impact point. For a melee strike, the center of the attacker's bounds.
	                   An obstacle smash uses the attacker's world position. */
	vector3f direction; /* for a blast, from origin to the surface point or, if unavailable, the bounds center */
	vector3f node_direction; /* For a blast without a physics component, a copy of direction. Otherwise the
	                            direction to the first body's center of mass or the bounds center, combined with
	                            direction or, within 0.05 world units of the surface point, the opposite normal. */
	real scale;
	real feedback_scale;
	real damage_multiplier;
	real distance; /* for a blast, from origin to the surface point or, if unavailable, the bounds center */
	real distance_scale; /* falloff of a blast with distance, 0 outside its radius or cone */
	bool in_shield_bypass_radius;
	byte unused_after_shield_bypass[3];
	vector3f cone_direction; /* axis of a blast's cone. Falloff by angle needs a normalized vector here. */
	real remaining_vitality;
	c_surface_material_index material_index; /* This type starts at NONE to match the original. */
	short shot_identifier; /* For the player's shot log. The first player-controlled unit reached with this
	                          event clears a player's shot ID to NONE, even if the hit earns no credit. */
	void const *material_response; /* an s_projectile_material_response if a shot hits a breakable surface */
	byte damage_kind; /* The low six bits hold the kind of damage (e_damage_reporting_kind in damage.h), the
	                     top two its modifier. s_damage_report::damage_kind is a copy. */
	byte unused_after_damage_kind[3];
};
CHECK_SIZE(s_damage_event, 0x88);
CHECK_OFFSET(s_damage_event, ignored_object_index, 0x18);
CHECK_OFFSET(s_damage_event, location, 0x1c);
CHECK_OFFSET(s_damage_event, leaf_index, 0x1c);
CHECK_OFFSET(s_damage_event, in_shield_bypass_radius, 0x68);
CHECK_OFFSET(s_damage_event, material_index, 0x7c);
CHECK_OFFSET(s_damage_event, shot_identifier, 0x7e);
CHECK_OFFSET(s_damage_event, material_response, 0x80);
CHECK_OFFSET(s_damage_event, damage_kind, 0x84);

#endif
