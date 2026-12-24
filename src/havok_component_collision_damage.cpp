// @flags /O2 /Ob1 /arch:SSE /Gr
/* The damage that the collisions of an object do: to the object itself, to the objects it hits and to
   breakable surfaces of the level. */

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "collision_damage_entry.h"
#include "object_tag_definitions.h"
#include <float.h>

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MAXIMUM_COLLISIONS 16

/* a flag of s_object_definition: the object does no collision damage */
#define OBJECT_NO_COLLISION_DAMAGE_BIT 5

struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
	short unknown0a;
};

struct s_collision_object
{
	long definition_index;
	byte unknown04[0xc2 - 0x4];
	short owner_team;
	long owner_player_index;
	long owner_object_index;
	byte unknowncc[0x10a - 0xcc];
	word unknown0 : 1;
	word unknown1 : 1;
	word body_depleted : 1;
	word : 13;
};

struct s_collision_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_collision_object *object;
};

struct s_model_materials_view
{
	byte unknown00[0x60];
	long material_count;
};

/* A hit on a fixed or keyframed object, kept until all contacts of the component have been seen.
   other_object_index is the object that was hit and object_index the one that hit it. speed_a and speed_b are
   impulses: the strongest one with the world so far, and that of this contact. */
struct s_world_collision
{
	point3f position;
	long other_object_index;
	real impulse;
	vector3f velocity;
	long object_index;
	real speed_b;
	real speed_a;
};

struct s_damage_event;
typedef void *(__fastcall *constructor_proc)(void *);
void __stdcall vector_constructor_iterator(void *array, unsigned size, int count, constructor_proc constructor);
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);
void breakable_surface_try_shatter(long instance_index, long material_index, s_damage_event *data, long surface_index);
bool biped_has_stable_support(long unit_index);
bool havok_is_rebuild_recent(void);
bool havok_component_any_rigid_body_active(s_havok_component *component);
bool havok_component_unknown10_recent(s_havok_component const *component);
bool havok_collision_build_surface_damage(long object_index, long contact_index, s_collision_damage_entry *entry);
bool havok_collision_apply_transferred_damage(point3f const *position, long object_index, real impulse, long other_object_index, real speed_b,
	real speed_a);
bool havok_collision_apply_speed_damage(long object_index, point3f const *position, real speed_b, real speed_a, real impulse,
	bool use_owner, long owner_index);
real magnitude3d(vector3f const *vector);

inline s_collision_object *collision_object_get(long object_index)
{
	return ((s_collision_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

PRIVATE inline real havok_rigid_body_clamped_mass(hkRigidBody *body)
{
	return MAX(1.0f, body->m_motion->getMass());
}

/* A contact's impulse times the share that its rigid body has in the mass of the component. A body counts as
   at least 1. */
PRIVATE inline real contact_effective_impulse(s_havok_component const *component,
	s_havok_component_element48 const *contact, real total_mass)
{
	real impulse = contact->impulse;

	return havok_rigid_body_clamped_mass(havok_component_rigid_body_get(contact->rigid_body_index_a, component)) *
		(1.0f / total_mass) * impulse;
}

// Finds the strongest contacts of an object with the world (the level, or a fixed or keyframed body) and with
// an object that can do collision damage, and does the damage that follows. Nothing happens while the bodies
// are at rest, shortly after all physics was rebuilt (havok_is_rebuild_recent), or to a biped that stands
// firmly. A recent impact adds its speed to the speeds and impulses here. At most 16 breakable surfaces and
// 16 fixed or keyframed objects are hit, and their damage comes last.
// @retail 0x1d96d0
void havok_component_apply_collision_damage(long component_index)
{
	s_havok_component *component = havok_component_get(component_index);
	long contact_count = component->contacts.size;

	if (contact_count == 0)
	{
		return;
	}

	bool active = havok_component_any_rigid_body_active(component);

	if (!active)
	{
		return;
	}

	bool stopped = havok_is_rebuild_recent();

	if (stopped)
	{
		return;
	}

	s_collision_object_header *headers = (s_collision_object_header *)g_object_headers->data;

	if (component->object_index == NONE ||
		!((1 << headers[component->object_index & 0xffff].type) & 1) ||
		!biped_has_stable_support(component->object_index))
	{
		long object_index = component->object_index;
		s_collision_damage_entry entries[MAXIMUM_COLLISIONS];
		s_world_collision world_collisions[MAXIMUM_COLLISIONS];

		vector_constructor_iterator(entries, sizeof(s_collision_damage_entry), MAXIMUM_COLLISIONS, collision_damage_entry_initialize);

		s_collision_object_header *object_entry =
			&((s_collision_object_header *)g_object_headers->data)[object_index & 0xffff];
		s_collision_object *object = object_entry->object;
		long entry_count = 0;
		long world_collision_count = 0;
		long definition_index = collision_object_get(object_index)->definition_index;
		s_object_definition const *definition =
			(s_object_definition const *)g_tag_instances[definition_index & 0xffff].bytes;
		s_havok_component_rigid_body const *main_body = &component->rigid_bodies[0];
		vector3f const *velocity = &main_body->linear_velocity;
		real speed = magnitude3d(velocity);
		bool collision_damage = !TEST_FIELD_BIT(definition->flags & (1 << OBJECT_NO_COLLISION_DAMAGE_BIT));
		real total_mass = 0.0f;
		bool recent = havok_component_unknown10_recent(component);
		long i;

		if (recent)
		{
			real speed_bonus = component->recent_impact_speed;

			speed += speed_bonus;
		}
		for (long body_index = 0; body_index < component->rigid_bodies.size; body_index++)
		{
			s_havok_component_rigid_body const *body = &component->rigid_bodies[body_index];
			hkRigidBody *rigid_body = body->rigid_body;
			real mass = havok_rigid_body_clamped_mass(rigid_body);

			total_mass += mass;
		}

		/* the strongest contact with the world, and with an object that can do collision damage */
		real world_impulse = 0.0f;
		real object_impulse = 0.0f;
		long other_index = NONE;

		for (i = 0; i < component->contacts.size; i++)
		{
			s_havok_component_element48 *contacts = component->contacts.data;
			s_havok_component_element48 *contact = &contacts[i];
			long other_object_index = contact->object_index_b;
			s_havok_component *other_component =
				contact->component_b != NONE ? havok_component_get(contact->component_b) : NULL;
			real impulse = contact_effective_impulse(component, contact, total_mass);
			bool world = other_component == NULL;
			bool other_collision_damage = true;

			if (other_component != NULL)
			{
				if (havok_component_rigid_body_get(contact->rigid_body_index_b, other_component)->m_fixed ||
					other_component->rigid_body_keyframed(contact->rigid_body_index_b))
				{
					world = true;
				}
			}
			if (world)
			{
				world_impulse = MAX(world_impulse, impulse);
			}
			if (other_object_index != NONE)
			{
				other_collision_damage = !TEST_FIELD_BIT(((s_object_definition const *)g_tag_instances[
					collision_object_get(other_object_index)->definition_index & 0xffff].bytes)->flags &
					(1 << OBJECT_NO_COLLISION_DAMAGE_BIT));
			}

			bool strongest = !world && other_collision_damage && (other_index == NONE || impulse > object_impulse);

			if (strongest)
			{
				object_impulse = impulse;
				other_index = other_object_index;
			}

			bool damage = (contact->surface_flags & 8) && entry_count < sizeof(entries) / sizeof(entries[0]);

			if (damage && havok_collision_build_surface_damage(havok_component_object_index_get(component), i, &entries[entry_count]))
			{
				entry_count++;
			}
			if (world && collision_damage && other_object_index != NONE && impulse >= 0.001f &&
				world_collision_count < sizeof(world_collisions) / sizeof(world_collisions[0]))
			{
				real speed_a = world_impulse;
				real best_impulse = -FLT_MAX;
				real speed_b = impulse;
				long best_index = NONE;
				long j;

				if (havok_component_unknown10_recent(component))
				{
					speed_a += component->recent_impact_speed;
					speed_b += component->recent_impact_speed;
				}
				for (j = 0, contact_count = component->contacts.size; j < contact_count; j++)
				{
					s_havok_component_element48 *other_contact = &component->contacts.data[j];
					real contact_impulse = contact_effective_impulse(component, other_contact, total_mass);

					if (other_contact->object_index_b == other_object_index && contact_impulse > best_impulse)
					{
						best_index = j;
						best_impulse = contact_impulse;
					}
				}

				world_collisions[world_collision_count].position = component->contacts.data[best_index].position;
				world_collisions[world_collision_count].other_object_index = other_object_index;
				world_collisions[world_collision_count].impulse = 0.0f;
				world_collisions[world_collision_count].velocity = *g_real_math_zero_vector3d;
				world_collisions[world_collision_count].object_index = object_index;
				world_collisions[world_collision_count].speed_b = speed_b;
				world_collisions[world_collision_count].speed_a = speed_a;
				world_collision_count++;
			}
		}
		/* hit by a faster object: that object's owner gets the credit for what happens to this one */
		if (other_index != NONE)
		{
			if (havok_object_get(other_index)->havok_component_index != NONE)
			{
				s_havok_component *other_component =
					havok_component_get(havok_object_get(other_index)->havok_component_index);
				real other_speed = magnitude3d(&other_component->rigid_bodies[0].linear_velocity);

				if (havok_component_unknown10_recent(other_component))
				{
					other_speed += other_component->recent_impact_speed;
				}
				if (other_speed > speed)
				{
					s_damage_owner owner;

					object_get_damage_owner(other_component->object_index, &owner);
					object->owner_player_index = owner.player_index;
					object->owner_object_index = owner.object_index;
					object->owner_team = owner.team;
				}
			}
		}
		/* object_impulse starts at 0, so the first test always passes, as in the original */
		if ((world_impulse >= 0.001f || object_impulse >= 0.0f) && !TEST_FIELD_BIT(object->body_depleted) &&
			definition->model_tag_index != NONE &&
			((s_model_materials_view *)g_tag_instances[definition->model_tag_index & 0xffff].bytes)->material_count > 0)
		{
			long object_contact_index = NONE;
			long contact_index = NONE;
			real best_object_impulse = -FLT_MAX;
			real best_impulse = -FLT_MAX;

			if (havok_component_unknown10_recent(component))
			{
				world_impulse += component->recent_impact_speed;
				object_impulse += component->recent_impact_speed;
			}
			for (i = 0; i < component->contacts.size; i++)
			{
				s_havok_component_element48 *contact = &component->contacts.data[i];
				real impulse = contact_effective_impulse(component, contact, total_mass);

				if (impulse > best_impulse)
				{
					contact_index = i;
					best_impulse = impulse;
				}
				if (contact->object_index_b == other_index && impulse > best_object_impulse)
				{
					object_contact_index = i;
					best_object_impulse = impulse;
				}
			}
			if ((other_index == NONE || object_contact_index != NONE) && contact_index != NONE)
			{
				point3f position = component->contacts.data[contact_index].position;
				bool use_owner = other_index != NONE &&
					havok_collision_apply_transferred_damage(&component->contacts.data[object_contact_index].position,
						havok_component_object_index_get(component), speed, other_index, object_impulse, world_impulse);

				havok_collision_apply_speed_damage(havok_component_object_index_get(component), &position, world_impulse, object_impulse, speed,
					use_owner, other_index);
			}
		}
		for (i = 0; i < entry_count; i++)
		{
			breakable_surface_try_shatter(entries[i].instance_index, entries[i].material_index, (s_damage_event *)&entries[i],
				entries[i].surface_index);
		}
		for (i = 0; i < world_collision_count; i++)
		{
			havok_collision_apply_transferred_damage(&world_collisions[i].position, world_collisions[i].other_object_index,
				world_collisions[i].impulse, world_collisions[i].object_index, world_collisions[i].speed_b,
				world_collisions[i].speed_a);
		}
	}
}
