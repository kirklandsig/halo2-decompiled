// @flags /O2 /arch:SSE /Gr
/* Builds damage events for collisions with level surfaces and other objects.
   Start with havok_component_apply_collision_damage in havok_component_collision_damage.cpp.
   It scans the contacts, then applies transferred damage and speed damage to the moving
   object. It tests the saved surface hits for shattering before it applies transferred
   damage to fixed objects and objects that follow prescribed motion. The object that
   takes the hit sets the damage limits. A moving object can transfer force and give
   its owner credit. */

#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "havok_components.h"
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

enum
{
	_surface_key_structure_surface = 1
};

#define k_surface_key_index_mask 0xffff
#define k_surface_key_part_shift 16
#define k_surface_key_part_mask 0x1fff
#define k_surface_key_kind_shift 29
#define k_breakable_surface_minimum_impulse 0.4f
#define k_speed_damage_minimum_speed 4.0f
#define k_collision_damage_epsilon 0.001f
#define k_transferred_damage_impulse_fraction 0.25f
#define k_transferred_damage_minimum_speed 1.5f

CHECK_OFFSET(s_collision_bsp_surface_view, breakable_index, 5);
CHECK_OFFSET(s_collision_damage_entry, instance_index, 0x88);
CHECK_SIZE(s_collision_damage_entry, 0x94);

// The globals tag points to the damage definition shared by all three kinds of hit.
struct s_collision_damage_globals
{
	byte unknown00[0xbc];
	s_tag_reference *collision_damage;
};

struct s_collision_damage_location
{
	long instance;
	long breakable_index;
	long surface;
};

PRIVATE __forceinline s_havok_component_contact *collision_damage_contact_get(s_havok_component *component, long index)
{
	return &component->contacts.data[index];
}

/* Finds the geometry instance, breakable index and surface index hit by a contact.
   Its shape key packs the kind of geometry and its indices into 32 bits.
   When the top three bits read 001, the low 16 bits name a level surface and the instance is NONE.
   Otherwise they name a geometry instance and bits 16 through 28 select its surface. */
PRIVATE __forceinline void collision_damage_location(dword key, long *instance, long *breakable_index, long *surface)
{
	long absolute_index = key & k_surface_key_index_mask;
	long part = (key >> k_surface_key_part_shift) & k_surface_key_part_mask;
	*instance = NONE;
	switch (key >> k_surface_key_kind_shift)
	{
	case _surface_key_structure_surface:
		*breakable_index = ((s_bsp3d *)g_structure_collision_bsp)->surfaces[absolute_index].breakable_index;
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

/* The record copy below transfers the contact's material_b to the damage entry's material_index.
   Both fields are shorts. */
struct s_collision_damage_material
{
	short index;
};

/* Fills entry for a later shatter test and returns true if the contact's impulse exceeds 0.4.
   Otherwise it leaves entry alone and returns false. The caller passes only contacts with a breakable
   surface and tries to shatter those surfaces after it finishes scanning the contacts. */
// @retail 0x1da550
bool havok_collision_build_surface_damage(long object_index, long contact_index, s_collision_damage_entry *entry)
{
	// havok_object_get returns the object through its physics fields. The common record
	// also gives the tag and the object's location in the level.
	s_object_common_datum *object = (s_object_common_datum *)havok_object_get(object_index);
	s_havok_component *component = havok_component_get(object->havok_component_index);
	s_havok_component_contact *contact = collision_damage_contact_get(component, contact_index);
	bool result = false;
	/* The second lookup through the component matches the original's code. */
	if (component->contacts.data[contact_index].impulse > k_breakable_surface_minimum_impulse)
	{
		s_collision_damage_location location;
		collision_damage_location(contact->shape_key, &location.instance, &location.breakable_index, &location.surface);
		// The surface entry begins with a complete damage event.
		damage_event_initialize((s_damage_event *)entry,
			((s_collision_damage_globals *)g_globals_tag)->collision_damage->tag_index);
		entry->origin = contact->position;
		entry->position = contact->position;
		entry->direction = contact->normal;
		vector3f_normalize_or_default(&entry->direction, g_real_math_forward3d);
		entry->attack_category = _damage_collision;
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

/* Returns true if the time since the component's recorded impact is less than 0.35 seconds,
   rounded to whole ticks. Each new impact keeps the higher speed if the previous impact
   is still recent. Even a weaker impact restarts the interval. Speed damage and transferred
   damage shorten the interval so it ends after the current tick. */
// @retail 0x1cfdf0
bool havok_component_last_impact_is_recent(s_havok_component const *component)
{
	long game_time = g_game_time_globals->game_time;
	real window_ticks = g_game_time_globals->ticks_per_second * k_havok_recent_impact_seconds;
	long ticks;

	__asm
	{
		fld window_ticks
		fistp ticks
	}
	return game_time - component->last_impact_time < ticks;
}

/* Immediate hits use the first 0x88 bytes of s_collision_damage_entry. This view of
   s_damage_event initializes the material as a short and writes the whole category byte. */
struct s_collision_damage_event
{
	long definition_index;
	dword flags;
	s_damage_owner owner;
	long owner_object_index;
	byte unknown18[0x24 - 0x18];
	point3f position;
	point3f origin;
	byte unknown3c[0x54 - 0x3c];
	real scale;
	byte unknown58[0x7c - 0x58];
	short material_index;
	byte unknown7e[6];
	byte attack_category;
	byte unknown85[3];

	s_collision_damage_event() : material_index(NONE) {}
};

CHECK_SIZE(s_collision_damage_event, 0x88);
CHECK_OFFSET(s_collision_damage_event, owner, 8);
CHECK_OFFSET(s_collision_damage_event, scale, 0x54);
CHECK_OFFSET(s_collision_damage_event, attack_category, 0x84);

/* Returns true while the component's last impact is less than 0.35 seconds old,
   with the limit rounded to whole ticks. This copy of the time test matches the original's code. */
PRIVATE inline bool collision_damage_recent_inlined(s_havok_component const *component)
{
	long game_time = g_game_time_globals->game_time;
	real window_ticks = g_game_time_globals->ticks_per_second * k_havok_recent_impact_seconds;
	long ticks;
	__asm
	{
		fld window_ticks
		fistp ticks
	}
	return game_time - component->last_impact_time < ticks;
}

// Damages object_index, the object whose contacts were scanned, for a hard contact and returns true if it
// sends a damage event. The object needs a speed above 4 world units per second or a recent impact. The larger of the two
// impulses sets the damage scale within the limits of the object's tag.
// @retail 0x1da9e0
bool havok_collision_apply_speed_damage(long object_index, point3f const *position, real world_impulse, real object_impulse,
	real speed, bool use_owner, long owner_index)
{
	// Taking these addresses matches the original's code.
	(void)&position;
	(void)&speed;
	(void)&use_owner;
	(void)&owner_index;
	s_object_common_datum *object = (s_object_common_datum *)havok_object_get(object_index);
	s_object_definition *limits = (s_object_definition *)
		g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	bool result = false;
	real maximum_impulse = object_impulse > world_impulse ? object_impulse : world_impulse;
	if (object->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(object->havok_component_index);
		if (speed > k_speed_damage_minimum_speed || collision_damage_recent_inlined(component))
		{
			if (maximum_impulse > limits->contact_impulse_bounds.lo &&
				limits->contact_impulse_bounds.hi - limits->contact_impulse_bounds.lo >= k_collision_damage_epsilon &&
				(byte)collision_damage_object_is_eligible(object_index))
			{
				// Map the stronger impulse to the damage scale in the hit object's tag.
				real lower = limits->contact_damage_scale.lo;
				real upper = limits->contact_damage_scale.hi;
				s_collision_damage_event event;
				damage_event_initialize((s_damage_event *)&event,
					((s_collision_damage_globals *)g_globals_tag)->collision_damage->tag_index);
				real amount = (maximum_impulse - limits->contact_impulse_bounds.lo) * (upper - lower) /
					(limits->contact_impulse_bounds.hi - limits->contact_impulse_bounds.lo) + lower;
				event.attack_category = _damage_collision;
				event.scale = lower > amount ? lower : amount > upper ? upper : amount;
				event.origin = *position;
				event.position = *position;

				// A successful transfer credits the striker instead of the hit object.
				if (use_owner)
				{
					object_get_damage_owner(owner_index, &event.owner);
					event.owner_object_index = owner_index;
				}
				else
					object_get_damage_owner(component->object_index, &event.owner);
				event.flags |= k_damage_collision;
				damage_apply_to_object((s_damage_event *)&event, component->object_index, NONE, NONE, NONE, NULL);
				// After damage the extra speed lasts only through the current tick.
				if (havok_component_last_impact_is_recent(component))
					havok_component_expire_last_impact(component);
				result = true;
			}
		}
	}
	return result;
}

// The first damage info record can override the category reported for a collision.
struct s_collision_damage_info
{
	byte unknown00[0x10];
	byte collision_category;
};
CHECK_OFFSET(s_collision_damage_info, collision_category, 0x10);

// Returns true if it sends the hit object a damage event credited to the striker's owner.
// The contact impulse must exceed a quarter of the world impulse supplied by the caller.
// The position argument goes unused, so the event position and origin stay at zero.
// A vehicle that transfers damage to a biped stuns it.
// @retail 0x1da6d0
bool havok_collision_apply_transferred_damage(point3f const *position, long object_index, real target_speed, long striker_index,
	real contact_impulse, real world_impulse)
{
	s_object_common_datum *object = (s_object_common_datum *)havok_object_get(object_index);
	s_object_common_datum *other = (s_object_common_datum *)havok_object_get(striker_index);
	s_object_definition *definition = (s_object_definition *)
		g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	real maximum_impulse = world_impulse > contact_impulse ? world_impulse : contact_impulse;
	bool result = false;
	if (contact_impulse > world_impulse * k_transferred_damage_impulse_fraction &&
		other->havok_component_index != NONE &&
		(byte)collision_damage_object_is_eligible(object_index))
	{
		s_havok_component *component = havok_component_get(other->havok_component_index);
		if ((byte)collision_damage_pair_is_eligible(object_index, component->object_index) && component->rigid_bodies.size > 0)
		{
			s_object_definition *striker_definition = (s_object_definition *)
				g_tag_instances[other->definition_index & k_tag_index_mask].bytes;

			// A recent impact adds speed to the striker and amplifies the impulse.
			s_havok_component_rigid_body const *rigid_body = &component->rigid_bodies[0];
			vector3f velocity = rigid_body->linear_velocity;
			real striker_speed = magnitude3d(&velocity);
			real scale = 1.0f;
			if (havok_component_last_impact_is_recent(component))
			{
				striker_speed += component->recent_impact_speed;
				if (maximum_impulse >= k_collision_damage_epsilon)
					scale = (component->recent_impact_speed + maximum_impulse) / maximum_impulse;
			}

			// The caller passes zero for target_speed when the target is fixed or follows prescribed
// motion (keyframed). In that case only the striker's speed contributes to maximum_speed.
			real maximum_speed = target_speed > striker_speed ? target_speed : striker_speed;
			if (!(k_transferred_damage_minimum_speed > target_speed && k_transferred_damage_minimum_speed > striker_speed))
			{
				real speed_ratio = striker_speed / maximum_speed;
				real force = speed_ratio * striker_definition->apply_collision_damage_scale * scale * maximum_impulse;
				if (maximum_speed >= k_collision_damage_epsilon &&
					force > definition->transferred_force_bounds.lo &&
					definition->transferred_force_bounds.hi - definition->transferred_force_bounds.lo >= k_collision_damage_epsilon)
				{
					// The target supplies the damage range and the striker can override the reported category.
					real lower = definition->transferred_damage_scale.lo;
					real upper = definition->transferred_damage_scale.hi;
					real scale_span = upper - lower;
					long damage_index = ((s_collision_damage_globals *)g_globals_tag)->collision_damage->tag_index;
					{
						s_collision_damage_event event;
						damage_event_initialize((s_damage_event *)&event, damage_index);
						event.attack_category = _damage_collision;
						if (striker_definition->model_tag_index != NONE)
						{
							s_model_tag_view *model = (s_model_tag_view *)
								g_tag_instances[striker_definition->model_tag_index & k_tag_index_mask].bytes;
							if (model->damage_info_count)
							{
								s_collision_damage_info *info = (s_collision_damage_info *)model->damage_info;
								if (info->collision_category)
									event.attack_category = info->collision_category |
										k_damage_collision_modifier_bits;
							}
						}

						// Credit the striker and apply both the collision and blast flags.
						real damage_scale = (force - definition->transferred_force_bounds.lo) * scale_span /
							(definition->transferred_force_bounds.hi - definition->transferred_force_bounds.lo) + lower;
						event.scale = lower > damage_scale ? lower : damage_scale > upper ? upper : damage_scale;
						object_get_damage_owner(component->object_index, &event.owner);
						event.owner_object_index = component->object_index;
						event.flags |= k_damage_collision | k_damage_blast;
						damage_apply_to_object((s_damage_event *)&event, object_index, NONE, NONE, NONE, NULL);
					}

					// Both bodies keep their recent impact speed through this tick only.
					if (havok_component_last_impact_is_recent(component))
						havok_component_expire_last_impact(component);
					if (object->havok_component_index != NONE)
					{
						component = havok_component_get(object->havok_component_index);
						if (havok_component_last_impact_is_recent(component))
							havok_component_expire_last_impact(component);
					}
					if (definition->object_type == _object_kind_biped && striker_definition->object_type == _object_kind_vehicle)
						biped_start_stun(object_index);
					result = true;
				}
			}
		}
	}
	return result;
}
