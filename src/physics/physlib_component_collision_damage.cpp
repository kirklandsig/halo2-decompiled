// @flags /O2 /Ob1 /arch:SSE /Gr
/* Applies collision damage to the object itself, the fixed or keyframed objects it hits and breakable
   surfaces of the level. Start with physlib_component_apply_collision_damage. It also decides when the
   object takes the damage owner of a faster object that hits it. Keyframed objects follow
   prescribed motion. The damage owner identifies who gets credit for the damage. */

#include "object_kinds.h"
#include "object_datum.h"
#include "base_definitions.h"
#include "array_construction.h"
#include "globals.h"
#include "physlib_components.h"
#include "collision_damage_entry.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include <float.h>
#include "physlib_component_collision_damage.h"
#include "damage.h"
#include "damage_report.h"
#include "breakable_surface_destruction.h"
#include "biped_platform_contact.h"
#include "game_physlib_world.h"
#include "impact_damage_events.h"
#include "vector_magnitudes.h"
#include "value_limits.h"

#define MAXIMUM_COLLISIONS 16

/* Bit 5 of s_object_definition prevents the object from dealing collision damage. */
#define OBJECT_NO_COLLISION_DAMAGE_BIT 5
#define k_minimum_collision_impulse 0.001f

/* A fixed or keyframed hit keeps the impulse of this contact and the strongest world impulse seen so far. */
struct s_world_collision
{
	point3f position;
	long target_object_index;
	real target_speed; // Fixed and keyframed targets both count as stationary here.
	vector3f target_velocity;
	long striker_object_index;
	real contact_impulse;
	real world_impulse;
};

struct s_damage_event;

inline s_object_common_datum *collision_object_get(long object_index)
{
	return ((s_object_header_datum *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
}

// Returns the mass used for collision damage, with a minimum of one.
PRIVATE inline real physlib_rigid_body_clamped_mass(c_physlib_rigid_body_view *body)
{
	return MAX(1.0f, body->m_motion->getMass());
}

/* Returns the contact impulse per unit mass of the whole component.
   First undoes the division by the individual body's mass in physlib_component_update_contact.
   Both calculations count each body's mass as at least 1. */
PRIVATE inline real contact_effective_impulse(s_physlib_component const *component,
	s_physlib_component_contact const *contact, real total_mass)
{
	real impulse = contact->impulse;

	return physlib_rigid_body_clamped_mass(physlib_component_rigid_body_get(contact->rigid_body_index_a, component)) *
		(1.0f / total_mass) * impulse;
}

// Damages the component's object for its collisions, then breaks the surfaces and damages the fixed or
// keyframed objects that it hit. The damage follows from the strongest impulse of the world and of a
// movable object. Recent impacts add their highest recorded speed to the speed and impulse values.
// Each impact restarts the timer, even if it is slower. Skips inactive components, recent physics
// rebuilds and bipeds with stable support.
// @retail 0x1d96d0
void physlib_component_apply_collision_damage(long component_index)
{
	s_physlib_component *component = physlib_component_get(component_index);
	long contact_count = component->contacts.size;

	if (contact_count == 0)
	{
		return;
	}

	bool active = physlib_component_any_rigid_body_active(component);

	if (!active)
	{
		return;
	}

	bool rebuild_recent = physlib_is_rebuild_recent();

	if (rebuild_recent)
	{
		return;
	}

	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;

	// A biped settled on a platform skips collision damage here.
	if (component->object_index == NONE ||
		!((1 << headers[component->object_index & k_record_pool_index_mask].type) & k_object_biped_flag) ||
		!biped_has_stable_support(component->object_index))
	{
		long object_index = component->object_index;
		s_collision_damage_entry surface_damage_entries[MAXIMUM_COLLISIONS];
		s_world_collision world_collisions[MAXIMUM_COLLISIONS];

		vector_constructor_iterator(surface_damage_entries, sizeof(s_collision_damage_entry),
			MAXIMUM_COLLISIONS, collision_damage_entry_initialize);

		s_object_header_datum *object_entry =
			&((s_object_header_datum *)g_object_headers->data)[object_index & k_record_pool_index_mask];
		s_object_common_datum *object = object_entry->object;
		long surface_damage_count = 0;
		long world_collision_count = 0;
		long definition_index = collision_object_get(object_index)->definition_index;
		s_object_definition const *definition =
			(s_object_definition const *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		// The first body supplies the object's speed.
		s_physlib_component_rigid_body const *first_body = &component->rigid_bodies[0];
		vector3f const *velocity = &first_body->linear_velocity;
		real speed = magnitude3d(velocity);
		bool can_deal_collision_damage = !TEST_FIELD_BIT(definition->flags & (1 << OBJECT_NO_COLLISION_DAMAGE_BIT));
		real total_mass = 0.0f;
		bool has_recent_impact = physlib_component_last_impact_is_recent(component);
		long i;

		if (has_recent_impact)
		{
			real speed_bonus = component->recent_impact_speed;

			speed += speed_bonus;
		}
		// Every body contributes mass, even those away from the impact.
		for (long body_index = 0; body_index < component->rigid_bodies.size; body_index++)
		{
			s_physlib_component_rigid_body const *body = &component->rigid_bodies[body_index];
			c_physlib_rigid_body_view *rigid_body = body->rigid_body;
			real mass = physlib_rigid_body_clamped_mass(rigid_body);

			total_mass += mass;
		}

		/* World contacts include the level and fixed or keyframed bodies. Only movable objects
		   that can deal collision damage compete for the other impulse. */
		real world_impulse = 0.0f;
		real object_impulse = 0.0f;
		long strongest_other_object_index = NONE;

		for (i = 0; i < component->contacts.size; i++)
		{
			s_physlib_component_contact *contacts = component->contacts.data;
			s_physlib_component_contact *contact = &contacts[i];
			long other_object_index = contact->object_index_b;
			s_physlib_component *other_component =
				contact->component_b != NONE ? physlib_component_get(contact->component_b) : NULL;
			real impulse = contact_effective_impulse(component, contact, total_mass);
			bool is_world_contact = other_component == NULL;
			bool other_can_deal_collision_damage = true;

			if (other_component != NULL)
			{
				if (physlib_component_rigid_body_get(contact->rigid_body_index_b, other_component)->m_fixed ||
					other_component->rigid_body_keyframed(contact->rigid_body_index_b))
				{
					is_world_contact = true;
				}
			}
			if (is_world_contact)
			{
				world_impulse = MAX(world_impulse, impulse);
			}
			if (other_object_index != NONE)
			{
				other_can_deal_collision_damage = !TEST_FIELD_BIT(((s_object_definition const *)g_tag_instances[
					collision_object_get(other_object_index)->definition_index & k_tag_index_mask].bytes)->flags &
					(1 << OBJECT_NO_COLLISION_DAMAGE_BIT));
			}

			bool is_strongest_object_contact = !is_world_contact && other_can_deal_collision_damage &&
				(strongest_other_object_index == NONE || impulse > object_impulse);

			if (is_strongest_object_contact)
			{
				object_impulse = impulse;
				strongest_other_object_index = other_object_index;
			}

			/* Save breakable surface hits for the shatter tests after the contact scan. */
			bool can_record_surface_damage = (contact->surface_flags & k_physlib_contact_breakable_surface_flag) &&
				surface_damage_count < sizeof(surface_damage_entries) / sizeof(surface_damage_entries[0]);

			if (can_record_surface_damage &&
				physlib_collision_build_surface_damage(physlib_component_object_index_get(component), i,
					&surface_damage_entries[surface_damage_count]))
			{
				surface_damage_count++;
			}

			/* Save each qualifying hit on a fixed or keyframed object separately. */
			if (is_world_contact && can_deal_collision_damage && other_object_index != NONE &&
				impulse >= k_minimum_collision_impulse &&
				world_collision_count < sizeof(world_collisions) / sizeof(world_collisions[0]))
			{
				real adjusted_world_impulse = world_impulse;
				real best_impulse = -FLT_MAX;
				real adjusted_contact_impulse = impulse;
				long best_contact_index = NONE;
				long other_contact_index;

				if (physlib_component_last_impact_is_recent(component))
				{
					adjusted_world_impulse += component->recent_impact_speed;
					adjusted_contact_impulse += component->recent_impact_speed;
				}

				/* Take the position from the strongest contact with this object, keeping
				   the current contact's impulse and the world maximum so far. */
				for (other_contact_index = 0, contact_count = component->contacts.size;
					other_contact_index < contact_count; other_contact_index++)
				{
					s_physlib_component_contact *other_contact = &component->contacts.data[other_contact_index];
					real contact_impulse = contact_effective_impulse(component, other_contact, total_mass);

					if (other_contact->object_index_b == other_object_index && contact_impulse > best_impulse)
					{
						best_contact_index = other_contact_index;
						best_impulse = contact_impulse;
					}
				}

				world_collisions[world_collision_count].position = component->contacts.data[best_contact_index].position;
				world_collisions[world_collision_count].target_object_index = other_object_index;
				world_collisions[world_collision_count].target_speed = 0.0f;
				world_collisions[world_collision_count].target_velocity = *g_real_math_zero_vector3d;
				world_collisions[world_collision_count].striker_object_index = object_index;
				world_collisions[world_collision_count].contact_impulse = adjusted_contact_impulse;
				world_collisions[world_collision_count].world_impulse = adjusted_world_impulse;
				world_collision_count++;
			}
		}
		/* Copy the damage owner of the movable object with the strongest qualifying impulse
		   if that object moves faster. Both speeds include the bonus from a recent impact.
		   When assigning credit for a unit, object_get_damage_owner checks its driver first,
		   then whether an actor or player controls the unit. Otherwise it uses the stored owner. */
		if (strongest_other_object_index != NONE)
		{
			if (physlib_object_get(strongest_other_object_index)->physlib_component_index != NONE)
			{
				s_physlib_component *other_component =
					physlib_component_get(physlib_object_get(strongest_other_object_index)->physlib_component_index);
				real other_speed = magnitude3d(&other_component->rigid_bodies[0].linear_velocity);

				if (physlib_component_last_impact_is_recent(other_component))
				{
					other_speed += other_component->recent_impact_speed;
				}
				if (other_speed > speed)
				{
					s_damage_owner owner;

					object_get_damage_owner(other_component->object_index, &owner);
					object->credited_player_index = owner.player_index;
					object->owner_object_index = owner.object_index;
					object->owner_team = owner.team;
				}
			}
		}

		/* Damage to this object requires model damage info.
		   As in the original, even the initial zero object_impulse passes the impulse test. */
		if ((world_impulse >= k_minimum_collision_impulse || object_impulse >= 0.0f) && !TEST_FIELD_BIT(object->body_depleted) &&
			definition->model_tag_index != NONE &&
			((s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes)->damage_info_count > 0)
		{
			long object_contact_index = NONE;
			long contact_index = NONE;
			real best_object_impulse = -FLT_MAX;
			real best_impulse = -FLT_MAX;

			if (physlib_component_last_impact_is_recent(component))
			{
				world_impulse += component->recent_impact_speed;
				object_impulse += component->recent_impact_speed;
			}

			/* This object can take two kinds of damage. Transferred damage comes from the selected
			   movable object and depends on the speed of that striker. Speed damage follows from the
			   larger of the two impulses and needs a high speed of this object or a recent impact.
			   Speed damage uses the strongest contact overall. The transfer call gets the strongest
			   contact with the selected movable object. */
			for (i = 0; i < component->contacts.size; i++)
			{
				s_physlib_component_contact *contact = &component->contacts.data[i];
				real impulse = contact_effective_impulse(component, contact, total_mass);

				if (impulse > best_impulse)
				{
					contact_index = i;
					best_impulse = impulse;
				}
				if (contact->object_index_b == strongest_other_object_index && impulse > best_object_impulse)
				{
					object_contact_index = i;
					best_object_impulse = impulse;
				}
			}
			if ((strongest_other_object_index == NONE || object_contact_index != NONE) && contact_index != NONE)
			{
				point3f position = component->contacts.data[contact_index].position;
				// A successful transfer credits the striker for speed damage.
				bool use_striker_owner = strongest_other_object_index != NONE &&
					physlib_collision_apply_transferred_damage(&component->contacts.data[object_contact_index].position,
						physlib_component_object_index_get(component), speed, strongest_other_object_index, object_impulse, world_impulse);

				physlib_collision_apply_speed_damage(physlib_component_object_index_get(component), &position,
					world_impulse, object_impulse, speed, use_striker_owner, strongest_other_object_index);
			}
		}
		// Each saved hit starts with the damage event that can shatter its surface.
		for (i = 0; i < surface_damage_count; i++)
		{
			breakable_surface_try_shatter(surface_damage_entries[i].instance_index,
				surface_damage_entries[i].breakable_index, (s_damage_event *)&surface_damage_entries[i],
				surface_damage_entries[i].surface_index);
		}

		/* Now this object is the striker. The fixed or keyframed object takes the damage. */
		for (i = 0; i < world_collision_count; i++)
		{
			physlib_collision_apply_transferred_damage(&world_collisions[i].position, world_collisions[i].target_object_index,
				world_collisions[i].target_speed, world_collisions[i].striker_object_index, world_collisions[i].contact_impulse,
				world_collisions[i].world_impulse);
		}
	}
}
