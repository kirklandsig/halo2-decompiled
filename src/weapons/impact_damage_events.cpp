// @flags /O2 /arch:SSE /Gr
/* Builds damage events for collisions with level surfaces and other objects. There are three kinds of hit.
   A surface hit can shatter a breakable part of the level. Speed damage hurts a moving object for its own hard
   contact. Transferred damage goes from the object that strikes to its target.
   All three use the collision damage definition in the globals tag.
   Start with physlib_component_apply_collision_damage in physlib_component_collision_damage.cpp.
   It scans contacts, then applies transferred damage and speed damage to the moving object.
   It tests surfaces for shattering before transferring damage to fixed objects and objects
   that follow prescribed motion. The object that is hurt sets the damage limits. An impact of the last 0.35 seconds
   (physlib_component_last_impact_is_recent) counts too: it can stand in for speed and add to the damage.
   The damage owner is whoever gets credit for the harm. For a transfer that is the striker's owner. */

#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "physlib_components.h"
#include "impact_damage_events.h"
#include "breakable_surface_groups.h"
#include "damage.h"
#include "vector_magnitudes.h"
#include "collision_damage_eligibility.h"
#include "bipeds.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "structure_geometry.h"
#include "damage_report.h"
#include "collision_damage_entry.h"
#include "physlib_bsp_surface_keys.h"

// Impulses are per unit of mass and speeds in world units per second.
#define k_breakable_surface_minimum_impulse 0.4f
#define k_speed_damage_minimum_speed 4.0f
#define k_collision_damage_epsilon 0.001f
#define k_transferred_damage_impulse_fraction 0.25f
#define k_transferred_damage_minimum_speed 1.5f

CHECK_OFFSET(s_collision_bsp_surface_view, breakable_index, 5);
CHECK_OFFSET(s_collision_damage_entry, instance_index, 0x88);
CHECK_SIZE(s_collision_damage_entry, 0x94);

// Where a contact lies in the level's geometry. The instance is NONE for a surface of the level itself.
struct s_collision_damage_location
{
	long instance;
	long breakable_index; // Bit in the mask of intact surfaces
	long surface;
};

// Returns the component's contact at the index.
PRIVATE __forceinline s_physlib_component_contact *collision_damage_contact_get(s_physlib_component *component,
	long index)
{
	return &component->contacts.data[index];
}

/* Finds the geometry instance, surface index and breakable index for a contact from its shape key.
   The key has a kind, a part and an index (physlib_bsp_surface_keys.h). For _level_key_kind_structure_surface
   the index names a surface of the level itself and the instance is NONE. Otherwise it names an instance and
   the part selects a surface of that. */
PRIVATE __forceinline void collision_damage_location(dword key, long *instance, long *breakable_index, long *surface)
{
	long absolute_index = key & k_level_key_index_mask;
	long part = (key >> k_level_key_part_shift) & k_level_key_part_mask;
	*instance = NONE;
	switch (key >> k_level_key_kind_shift)
	{
	case _level_key_kind_structure_surface:
		*breakable_index = g_structure_collision_bsp->surfaces[absolute_index].breakable_index;
		*surface = absolute_index;
		break;
	default:
		s_structure_bsp_tag *structure = g_loaded_level_section;
		*instance = absolute_index;
		*breakable_index = structure->instance_definitions[structure->instances[absolute_index].definition_index]
			.bsp.surfaces[part].breakable_index;
		*surface = part;
		break;
	}
}

/* A material index on its own. Copying it as a record moves the contact's material_b to the damage entry's
   material_index. Both fields are shorts. */
struct s_collision_damage_material
{
	short index;
};

/* Fills entry for a later shatter test and returns true if the contact's impulse exceeds 0.4.
   Otherwise it leaves entry alone and returns false. The caller supplies only contacts
   with breakable surfaces and tests them after the contact scan. */
// @retail 0x1da550
bool physlib_collision_build_surface_damage(long object_index, long contact_index, s_collision_damage_entry *entry)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_physlib_component *component = physlib_component_get(object->physlib_component_index);
	s_physlib_component_contact *contact = collision_damage_contact_get(component, contact_index);
	bool result = false;
	/* The second lookup through the component matches the original's code. */
	if (component->contacts.data[contact_index].impulse > k_breakable_surface_minimum_impulse)
	{
		s_collision_damage_location location;
		collision_damage_location(contact->shape_key, &location.instance, &location.breakable_index, &location.surface);
		// The surface entry begins with a complete damage event.
		damage_event_initialize((s_damage_event *)entry, g_globals_tag->collision_damage->tag_index);
		entry->origin = contact->position;
		entry->position = contact->position;
		entry->direction = contact->normal;
		vector3f_normalize_or_default(&entry->direction, g_real_math_forward3d);
		entry->damage_kind = _damage_collision;
		// This form stands to match the original's code.
		s_collision_damage_material material = *(s_collision_damage_material const *)&contact->material_b;
		*(s_collision_damage_material *)&entry->material_index = material;
		entry->leaf_index = object->leaf_index;
		entry->cluster_and_bsp = object->cluster_and_bsp;
		entry->flags |= k_damage_collision;
		entry->instance_index = location.instance;
		entry->breakable_index = location.breakable_index;
		entry->surface_index = location.surface;
		result = true;
	}
	return result;
}

/* Returns true if fewer than 0.35 seconds, rounded to ticks, have passed since the recorded impact.
   Even a weaker impact restarts the interval and preserves the higher recent speed.
   Speed damage and transferred damage shorten the interval to end after this tick. */
// @retail 0x1cfdf0
bool physlib_component_last_impact_is_recent(s_physlib_component const *component)
{
	long game_time = g_game_time_globals->game_time;
	real window_ticks = g_game_time_globals->ticks_per_second * k_physlib_recent_impact_seconds;
	long ticks;

	__asm
	{
		fld window_ticks
		fistp ticks
	}
	return game_time - component->last_impact_time < ticks;
}

/* The damage event of a hit that takes effect at once, with the fields of s_damage_event in the same places.
   This view initializes the material as a short and writes the whole damage kind byte.
   Fields that this file leaves as damage_event_initialize set them stand as bytes named for their contents.
   s_collision_damage_entry begins the same way and names each one. */
struct s_collision_damage_event
{
	long definition_index;
	dword flags;
	s_damage_owner owner;
	long owner_object_index;
	byte ignored_object_and_location[0x24 - 0x18];
	point3f position;
	point3f origin;
	byte directions[0x54 - 0x3c];
	real scale;
	byte feedback_scale_through_remaining_vitality[0x7c - 0x58];
	short material_index;
	byte shot_identifier_and_material_response[6];
	byte damage_kind;
	byte unused_after_damage_kind[3];

	s_collision_damage_event() : material_index(NONE) {}
};

CHECK_SIZE(s_collision_damage_event, 0x88);
CHECK_OFFSET(s_collision_damage_event, owner, 8);
CHECK_OFFSET(s_collision_damage_event, ignored_object_and_location,
	offsetof(s_collision_damage_entry, ignored_object_index));
CHECK_OFFSET(s_collision_damage_event, directions, offsetof(s_collision_damage_entry, direction));
CHECK_OFFSET(s_collision_damage_event, scale, 0x54);
CHECK_OFFSET(s_collision_damage_event, feedback_scale_through_remaining_vitality,
	offsetof(s_collision_damage_entry, feedback_scale));
CHECK_OFFSET(s_collision_damage_event, shot_identifier_and_material_response,
	offsetof(s_collision_damage_entry, shot_identifier));
CHECK_OFFSET(s_collision_damage_event, damage_kind, 0x84);

/* True within 0.35 seconds of last_impact_time, rounded to ticks.
   The time test is duplicated to match the original's code. */
PRIVATE inline bool collision_damage_recent_inlined(s_physlib_component const *component)
{
	long game_time = g_game_time_globals->game_time;
	real window_ticks = g_game_time_globals->ticks_per_second * k_physlib_recent_impact_seconds;
	long ticks;
	__asm
	{
		fld window_ticks
		fistp ticks
	}
	return game_time - component->last_impact_time < ticks;
}

// Damages a moving object for its own hard contact and returns true if it sends a damage event.
// The object needs a speed above 4 world units per second or a recent impact.
// The larger impulse sets the damage scale within the limits in the object's tag.
// @retail 0x1da9e0
bool physlib_collision_apply_speed_damage(long object_index, point3f const *position, real world_impulse, real object_impulse,
	real speed, bool use_striker_owner, long striker_index)
{
	// Taking these addresses matches the original's code.
	(void)&position;
	(void)&speed;
	(void)&use_striker_owner;
	(void)&striker_index;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition = (s_object_definition *)
		g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	bool result = false;
	real maximum_impulse = object_impulse > world_impulse ? object_impulse : world_impulse;
	if (object->physlib_component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(object->physlib_component_index);
		if (speed > k_speed_damage_minimum_speed || collision_damage_recent_inlined(component))
		{
			// The original tests only the low byte of what the eligibility functions return.
			if (maximum_impulse > definition->contact_impulse_bounds.lo &&
				definition->contact_impulse_bounds.hi - definition->contact_impulse_bounds.lo >= k_collision_damage_epsilon &&
				(byte)collision_damage_object_is_eligible(object_index))
			{
				// Map the stronger impulse to the damage scale in the object's tag.
				real lower = definition->contact_damage_scale.lo;
				real upper = definition->contact_damage_scale.hi;
				s_collision_damage_event event;
				damage_event_initialize((s_damage_event *)&event, g_globals_tag->collision_damage->tag_index);
				real damage_scale = (maximum_impulse - definition->contact_impulse_bounds.lo) * (upper - lower) /
					(definition->contact_impulse_bounds.hi - definition->contact_impulse_bounds.lo) + lower;
				event.damage_kind = _damage_collision;
				event.scale = lower > damage_scale ? lower : damage_scale > upper ? upper : damage_scale;
				event.origin = *position;
				event.position = *position;

				// After a successful transfer the striker's owner gets the credit instead of the object's own.
				if (use_striker_owner)
				{
					object_get_damage_owner(striker_index, &event.owner);
					event.owner_object_index = striker_index;
				}
				else
					object_get_damage_owner(component->object_index, &event.owner);
				event.flags |= k_damage_collision;
				damage_apply_to_object((s_damage_event *)&event, component->object_index, NONE, NONE, NONE, NULL);
				// The impact expires after this tick. Its stored speed stays unchanged.
				if (physlib_component_last_impact_is_recent(component))
					physlib_component_expire_last_impact(component);
				result = true;
			}
		}
	}
	return result;
}

// The first damage info record of the striker's model can override the category reported for a collision.
// The byte lies in s_damage_info::unknown0a.
struct s_collision_damage_info
{
	byte unknown00[0x10];
	byte collision_category;
};
CHECK_OFFSET(s_collision_damage_info, collision_category, 0x10);

// Transfers collision damage from the striker to the target and returns true if it sends a damage event,
// which credits the striker's damage owner.
// The force grows with the larger impulse, the scale in the striker's tag and the striker's share of the speed.
// The contact impulse must exceed a quarter of the world impulse supplied by the caller.
// The position argument goes unused, so the event position and origin stay at zero.
// A vehicle can stun a biped. The stun timer can be zero.
// @retail 0x1da6d0
bool physlib_collision_apply_transferred_damage(point3f const *position, long target_index, real target_speed,
	long striker_index, real contact_impulse, real world_impulse)
{
	s_object_common_datum *target = OBJECT_DATUM_AT(target_index);
	s_object_common_datum *striker = OBJECT_DATUM_AT(striker_index);
	s_object_definition *target_definition = (s_object_definition *)
		g_tag_instances[target->definition_index & k_tag_index_mask].bytes;
	real maximum_impulse = world_impulse > contact_impulse ? world_impulse : contact_impulse;
	bool result = false;
	if (contact_impulse > world_impulse * k_transferred_damage_impulse_fraction &&
		striker->physlib_component_index != NONE &&
		(byte)collision_damage_object_is_eligible(target_index))
	{
		s_physlib_component *component = physlib_component_get(striker->physlib_component_index);
		if ((byte)collision_damage_pair_is_eligible(target_index, component->object_index) && component->rigid_bodies.size > 0)
		{
			s_object_definition *striker_definition = (s_object_definition *)
				g_tag_instances[striker->definition_index & k_tag_index_mask].bytes;

			// A recent impact adds its recorded speed to the striker's speed.
			// At 0.001 or more, the larger impulse also gains that speed in the force calculation.
			s_physlib_component_rigid_body const *rigid_body = &component->rigid_bodies[0];
			vector3f velocity = rigid_body->linear_velocity;
			real striker_speed = magnitude3d(&velocity);
			real impulse_scale = 1.0f;
			if (physlib_component_last_impact_is_recent(component))
			{
				striker_speed += component->recent_impact_speed;
				if (maximum_impulse >= k_collision_damage_epsilon)
					impulse_scale = (component->recent_impact_speed + maximum_impulse) / maximum_impulse;
			}

			// Fixed targets and those that follow prescribed motion count as stationary, so only the striker's speed
			// matters.
			real maximum_speed = target_speed > striker_speed ? target_speed : striker_speed;
			if (!(k_transferred_damage_minimum_speed > target_speed && k_transferred_damage_minimum_speed > striker_speed))
			{
				real speed_ratio = striker_speed / maximum_speed;
				real force = speed_ratio * striker_definition->apply_collision_damage_scale * impulse_scale * maximum_impulse;
				if (maximum_speed >= k_collision_damage_epsilon &&
					force > target_definition->transferred_force_bounds.lo &&
					target_definition->transferred_force_bounds.hi - target_definition->transferred_force_bounds.lo >=
						k_collision_damage_epsilon)
				{
					// The target supplies the damage range and the striker can override the reported category.
					real lower = target_definition->transferred_damage_scale.lo;
					real upper = target_definition->transferred_damage_scale.hi;
					real scale_span = upper - lower;
					long damage_index = g_globals_tag->collision_damage->tag_index;
					{
						s_collision_damage_event event;
						damage_event_initialize((s_damage_event *)&event, damage_index);
						event.damage_kind = _damage_collision;
						if (striker_definition->model_tag_index != NONE)
						{
							s_model_tag_view *model = (s_model_tag_view *)
								g_tag_instances[striker_definition->model_tag_index & k_tag_index_mask].bytes;
							if (model->damage_info_count)
							{
								s_collision_damage_info *info = (s_collision_damage_info *)model->damage_info;
								if (info->collision_category)
									event.damage_kind = info->collision_category |
										k_damage_collision_modifier_bits;
							}
						}

						// Credit the striker's damage owner and set both collision and blast flags.
						real damage_scale = (force - target_definition->transferred_force_bounds.lo) * scale_span /
							(target_definition->transferred_force_bounds.hi - target_definition->transferred_force_bounds.lo) +
							lower;
						event.scale = lower > damage_scale ? lower : damage_scale > upper ? upper : damage_scale;
						object_get_damage_owner(component->object_index, &event.owner);
						event.owner_object_index = component->object_index;
						event.flags |= k_damage_collision | k_damage_blast;
						damage_apply_to_object((s_damage_event *)&event, target_index, NONE, NONE, NONE, NULL);
					}

					// Recent impacts expire after this tick without clearing their stored speeds.
					if (physlib_component_last_impact_is_recent(component))
						physlib_component_expire_last_impact(component);
					if (target->physlib_component_index != NONE)
					{
						// From here on component is the target's.
						component = physlib_component_get(target->physlib_component_index);
						if (physlib_component_last_impact_is_recent(component))
							physlib_component_expire_last_impact(component);
					}
					if (target_definition->object_type == _object_kind_biped &&
						striker_definition->object_type == _object_kind_vehicle)
						biped_start_stun(target_index);
					result = true;
				}
			}
		}
	}
	return result;
}
