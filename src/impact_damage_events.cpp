// @flags /O2 /arch:SSE /Gr
/* Collisions can break level surfaces and damage objects. The object that takes the hit
   sets the damage limits. A moving object can transfer force and give its owner credit. */

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"

/* havok_component_apply_collision_damage sets up 16 entries on the stack for surface hits.
   Each 0x94-byte entry starts with a damage event. */
#include "collision_damage_entry.h"

struct s_collision_damage_object
{
	byte unknown00[0x28];
	long leaf_index;
	long cluster_and_bsp;
	byte unknown30[0xb4 - 0x30];
	long component_index;
};

struct s_collision_damage_surface
{
	byte unknown00[5];
	byte material_index;
	byte unknown06[2];
};

struct s_collision_damage_mesh
{
	byte unknown00[0x2c];
	s_collision_damage_surface *surfaces;
};

struct s_collision_damage_geometry
{
	byte unknown00[0x9c];
	s_collision_damage_surface *surfaces;
	byte unknowna0[0xc8 - 0xa0];
};

struct s_collision_damage_instance
{
	byte unknown00[0x34];
	short geometry_index;
	byte unknown36[0x58 - 0x36];
};

struct s_collision_damage_structure
{
	byte unknown00[0x13c];
	s_collision_damage_geometry *geometry;
	long unknown140;
	s_collision_damage_instance *instances;
};

struct s_collision_damage_definition
{
	long unknown00;
	long damage_index;
};

struct s_collision_damage_globals
{
	byte unknown00[0xbc];
	s_collision_damage_definition *definition;
};

struct s_slot_entry_list;
extern s_slot_entry_list *g_structure_collision_bsp;
struct s_damage_event;
void damage_event_initialize(s_damage_event *data, long definition_index);
real vector3f_normalize_or_default(vector3f *vector, vector3f const *fallback);

struct s_collision_damage_location
{
	long instance;
	long material;
	long surface;
};

PRIVATE __forceinline s_havok_component_element48 *collision_damage_contact_get(s_havok_component *component, long index)
{
	return &component->contacts.data[index];
}

/* When the top three bits read 001, the low 16 bits name a level surface.
   Otherwise they name a geometry instance and bits 16 through 28 select its surface. */
PRIVATE __forceinline void collision_damage_location(dword key, long *instance, long *material, long *surface)
{
	long absolute_index = key & 0xffff;
	long part = (key >> 16) & 0x1fff;
	*instance = NONE;
	switch (key >> 29)
	{
	case 1:
		*material = ((s_collision_damage_mesh *)g_structure_collision_bsp)->surfaces[absolute_index].material_index;
		*surface = absolute_index;
		break;
	default:
		s_collision_damage_structure *structure = (s_collision_damage_structure *)g_loaded_level_section;
		*instance = absolute_index;
		*material = structure->geometry[structure->instances[absolute_index].geometry_index].surfaces[part].material_index;
		*surface = part;
		break;
	}
}

struct s_collision_damage_material
{
	short index;
};

/* A breakable surface needs a contact impulse above 0.4. The caller collects these hits
   and tries to shatter the surfaces after it finishes scanning the contacts. */
// @retail 0x1da550
bool havok_collision_build_surface_damage(long object_index, long contact_index, s_collision_damage_entry *entry)
{
	s_collision_damage_object *object = (s_collision_damage_object *)havok_object_get(object_index);
	s_havok_component *component = havok_component_get(object->component_index);
	s_havok_component_element48 *contact = collision_damage_contact_get(component, contact_index);
	bool result = false;
	/* The second lookup through the component matches the original's code. */
	if (component->contacts.data[contact_index].impulse > 0.4f)
	{
		s_collision_damage_location location;
		collision_damage_location(*(dword *)&contact->id_and_shape_key[4], &location.instance, &location.material, &location.surface);
		damage_event_initialize((s_damage_event *)entry, ((s_collision_damage_globals *)g_globals_tag)->definition->damage_index);
		entry->origin = contact->position;
		entry->position = contact->position;
		entry->direction = contact->normal;
		vector3f_normalize_or_default(&entry->direction, g_real_math_forward3d);
		entry->kind = 2;
		s_collision_damage_material material = *(s_collision_damage_material const *)&contact->material_b;
		*(s_collision_damage_material *)&entry->material = material;
		entry->object_value28 = object->leaf_index;
		entry->object_value2c = object->cluster_and_bsp;
		entry->flags |= 0x100;
		entry->instance_index = location.instance;
		entry->material_index = location.material;
		entry->surface_index = location.surface;
		result = true;
	}
	return result;
}

/* The last impact contributes extra speed for 0.35 seconds, rounded to whole ticks. */
// @retail 0x1cfdf0
bool havok_component_unknown10_recent(s_havok_component const *component)
{
	long game_time = g_game_time_globals->game_time;
	real seconds = g_game_time_globals->ticks_per_second * 0.35f;
	long ticks;

	__asm
	{
		fld seconds
		fistp ticks
	}
	return game_time - component->last_impact_time < ticks;
}

struct s_damage_owner;
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);
void __stdcall damage_apply_to_object(s_damage_event *data, long object_index, short node_index, short hit_region_index, short region_index, vector3f const *direction);
long collision_damage_object_is_eligible(long object_index);
void havok_component_unknown10_expire(s_havok_component *component);

struct s_collision_damage_limits
{
	byte unknown00[0x80];
	real minimum_speed;
	real maximum_speed;
	real minimum_damage;
	real maximum_damage;
};

struct s_collision_damage_event
{
	long definition_index;
	dword flags;
	byte owner[12];
	long owner_object_index;
	byte unknown18[0x24 - 0x18];
	point3f position;
	point3f origin;
	byte unknown3c[0x54 - 0x3c];
	real damage;
	byte unknown58[0x7c - 0x58];
	short material;
	byte unknown7e[6];
	byte kind;
	byte unknown85[3];

	s_collision_damage_event() : material(NONE) {}
};

/* This copy of the time test matches the original's code. */
PRIVATE inline bool collision_damage_recent_inlined(s_havok_component const *component)
{
 long game_time = g_game_time_globals->game_time;
 real seconds = g_game_time_globals->ticks_per_second * 0.35f;
 long ticks;
 __asm
 {
  fld seconds
  fistp ticks
 }
 return game_time - component->last_impact_time < ticks;
}

// The caller passes the object's speed in impulse and the strongest world and object impulses
// in speed_b and speed_a. A recent impact adds speed to all three values and allows speeds
// of 4 or less. The larger adjusted impulse sets the damage multiplier.
// @retail 0x1da9e0
bool havok_collision_apply_speed_damage(long object_index, point3f const *position, real speed_b, real speed_a,
	real impulse, bool use_owner, long owner_index)
{
	// Taking these addresses matches the original's code.
	(void)&position;
	(void)&impulse;
	(void)&use_owner;
	(void)&owner_index;
	s_havok_object *object = havok_object_get(object_index);
	s_collision_damage_limits *limits = (s_collision_damage_limits *)g_tag_instances[*(long *)object & 0xffff].bytes;
	bool result = false;
	real speed = speed_a > speed_b ? speed_a : speed_b;
	if (object->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(object->havok_component_index);
		if (impulse > 4.0f || collision_damage_recent_inlined(component))
		{
			if (speed > limits->minimum_speed && limits->maximum_speed - limits->minimum_speed >= 0.001f && (byte)collision_damage_object_is_eligible(object_index))
			{
				real lower = limits->minimum_damage;
				real upper = limits->maximum_damage;
				s_collision_damage_event event;
				damage_event_initialize((s_damage_event *)&event, ((s_collision_damage_globals *)g_globals_tag)->definition->damage_index);
				real amount = (speed - limits->minimum_speed) * (upper - lower) / (limits->maximum_speed - limits->minimum_speed) + lower;
				event.kind = 2;
				event.damage = lower > amount ? lower : amount > upper ? upper : amount;
				event.origin = *position;
				event.position = *position;
				if (use_owner)
				{
					object_get_damage_owner(owner_index, (s_damage_owner *)event.owner);
					event.owner_object_index = owner_index;
				}
				else
					object_get_damage_owner(component->object_index, (s_damage_owner *)event.owner);
				event.flags |= 0x100;
				damage_apply_to_object((s_damage_event *)&event, component->object_index, NONE, NONE, NONE, NULL);
				// After damage the extra speed lasts only through the current tick.
				if (havok_component_unknown10_recent(component))
					havok_component_unknown10_expire(component);
				result = true;
			}
		}
	}
	return result;
}

struct s_collision_force_definition
{
    short type;
    byte unknown02[0x38 - 2];
    long model_index;
    byte unknown3c[0x6c - 0x3c];
    real transfer_scale;
    real minimum_force, maximum_force;
    real minimum_damage, maximum_damage;
};

struct s_collision_force_material
{
    byte unknown00[0x10];
    byte material;
};

struct s_collision_force_model
{
    byte unknown00[0x60];
    long material_count;
    s_collision_force_material *materials;
};

real magnitude3d(vector3f const *vector);
long collision_damage_pair_is_eligible(long object_index, long other_object_index);
void biped_start_stun(long object_index);

// The contact impulse in speed_b must exceed a quarter of the reference impulse in speed_a.
// The striker's transfer factor scales the larger impulse. A slower striker transfers less force.
// Its owner gets credit. The event position stays at the world origin.
// @retail 0x1da6d0
bool havok_collision_apply_transferred_damage(point3f const *position, long object_index, real impulse, long other_object_index, real speed_b,
    real speed_a)
{
    s_havok_object *object = havok_object_get(object_index);
    s_havok_object *other = havok_object_get(other_object_index);
    s_collision_force_definition *definition = (s_collision_force_definition *)g_tag_instances[*(long *)object & 0xffff].bytes;
    real speed = speed_a > speed_b ? speed_a : speed_b;
    bool result = false;
    if (speed_b > speed_a * 0.25f && other->havok_component_index != NONE && (byte)collision_damage_object_is_eligible(object_index))
    {
        s_havok_component *component = havok_component_get(other->havok_component_index);
        if ((byte)collision_damage_pair_is_eligible(object_index, component->object_index) && component->rigid_bodies.size > 0)
        {
            s_collision_force_definition *other_definition = (s_collision_force_definition *)g_tag_instances[*(long *)other & 0xffff].bytes;
            s_havok_component_rigid_body const *rigid_body = &component->rigid_bodies[0];
            vector3f velocity = rigid_body->linear_velocity;
            real body_speed = magnitude3d(&velocity);
            real scale = 1.0f;
            if (havok_component_unknown10_recent(component))
            {
                body_speed += component->recent_impact_speed;
                if (speed >= 0.001f)
                    scale = (component->recent_impact_speed + speed) / speed;
            }
            // For a hit between moving objects, impulse holds the target's speed.
            // The caller passes zero here for a hit against a fixed or keyframed object.
            real maximum_speed = impulse > body_speed ? impulse : body_speed;
            if (!(1.5f > impulse && 1.5f > body_speed))
            {
                real speed_ratio = body_speed / maximum_speed;
                real force = speed_ratio * other_definition->transfer_scale * scale * speed;
                if (maximum_speed >= 0.001f && force > definition->minimum_force && definition->maximum_force - definition->minimum_force >= 0.001f)
                {
                    real lower = definition->minimum_damage;
                    real upper = definition->maximum_damage;
                    real damage_span = upper - lower;
                    long damage_index = ((s_collision_damage_globals *)g_globals_tag)->definition->damage_index;
                    {
                        s_collision_damage_event event;
                        damage_event_initialize((s_damage_event *)&event, damage_index);
                        event.kind = 2;
                        if (other_definition->model_index != NONE)
                        {
                            s_collision_force_model *model = (s_collision_force_model *)g_tag_instances[other_definition->model_index & 0xffff].bytes;
                            if (model->material_count)
                            {
                                s_collision_force_material *materials = model->materials;
                                if (materials->material)
                                    event.kind = materials->material | 0xc0;
                            }
                        }
                        real damage = (force - definition->minimum_force) * damage_span / (definition->maximum_force - definition->minimum_force) + lower;
                        event.damage = lower > damage ? lower : damage > upper ? upper : damage;
                        object_get_damage_owner(component->object_index, (s_damage_owner *)event.owner);
                        event.owner_object_index = component->object_index;
                        // The damage has both the collision flag (0x100) and the blast flag (1).
                        event.flags |= 0x101;
                        damage_apply_to_object((s_damage_event *)&event, object_index, NONE, NONE, NONE, NULL);
                    }
                    if (havok_component_unknown10_recent(component))
                        havok_component_unknown10_expire(component);
                    if (object->havok_component_index != NONE)
                    {
                        component = havok_component_get(object->havok_component_index);
                        if (havok_component_unknown10_recent(component))
                            havok_component_unknown10_expire(component);
                    }
                    // A vehicle hit also stuns a biped.
                    if (definition->type == 0 && other_definition->type == 1)
                        biped_start_stun(object_index);
                    result = true;
                }
            }
        }
    }
    return result;
}
