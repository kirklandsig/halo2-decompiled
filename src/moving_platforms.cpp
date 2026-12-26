// @flags /O2 /arch:SSE /Gr
/* Before physics, moving platforms wake nearby objects and mark them as riders.
   After physics, each platform records how far it moved and turned so riders can follow it. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "globals.h"
#include "havok_components.h"
#include "object_carrier_list.h"
#include "matrix_products.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "object_tag_definitions.h"
#include "moving_platforms.h"
#include "havok_component_main_body.h"
#include "object_transforms.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "render_light_setup.h"
#include "matrix4x3.h"

/* Search options and result buffer limit for objects_search_by_radius. */
enum
{
	k_object_search_all_partitions = 0,
	k_platform_search_maximum_objects = 1024
};

/* s_object_header_datum::flags (object_datum.h). */
#define k_object_header_active_flag 1
#define k_object_header_deferred_update_flag 8
#define k_object_header_deferred_or_deleted_mask 0x18

/* Marks the physics model rigid body tracked for carrier motion. */
#define k_physics_body_carrier_motion_flag 0x10

struct s_carried_object
{
	long definition_index;
	byte unknown004[0x14 - 4];
	long parent_index;
	byte unknown018[0x88 - 0x18];
	vector3f velocity;
	byte unknown094[0xb4 - 0x94];
	long component_index;
	long platform_index;
	byte unknown0bc[4];
	word flag0 : 1;
	word flag1 : 1;
	word is_carried_by_platform : 1;
	word : 13;
};

struct s_carried_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_carried_object *object;
};

struct s_carrier_definition
{
	word unknown00;
	word : 7;
	word rotates_riders : 1;
	word : 8;
};

struct s_carrier_motion
{
	point3f previous_center;
	point3f center;
	vector3f previous_velocity;
	vector3f velocity;
	vector3f previous_angular_velocity;
	vector3f angular_velocity;
	transform4x3f previous_transform;
	transform4x3f current_transform;
	transform4x3f transform;
	bool valid;
	bool active;
	byte unknown0e6[2];
};

struct s_small_index;


/* This rate converts motion over one tick to world units per second. */
static inline real game_time_ticks_as_real(void)
{
	s_game_time_globals *globals = g_game_time_globals;
	short ticks = globals->ticks_per_second;
	real rate = (real)ticks;
	return rate;
}

// Only the root of an attachment chain moves directly with the platform.
static __forceinline bool carried_object_motion_apply(long object_index, vector3f *delta, bool rotate, vector3f *velocity)
{
	s_carried_object_header *headers = (s_carried_object_header *)g_object_headers->data;
	s_carried_object *object = headers[object_index & 0xffff].object;
	bool result = false;

	if (TEST_FIELD_BIT(object->is_carried_by_platform))
	{
		long platform_index = object->platform_index;
		for (long i = 0; i < g_object_carrier_list->object_count; i++)
		{
			if (g_object_carrier_list->object_indices[i] == platform_index)
			{
				s_carrier_motion *motion = (s_carrier_motion *)&g_object_carrier_list->entries[i];
				if (motion->valid && motion->active && object->parent_index == NONE)
				{
					s_carried_object *platform = headers[platform_index & 0xffff].object;
					s_carrier_definition *definition = (s_carrier_definition *)g_tag_instances[platform->definition_index & 0xffff].bytes;
					long component_index = platform->component_index;
					if (component_index != NONE &&
						havok_component_main_body_index((s_small_index *)(g_havok_components->data + (component_index & 0xffff) * (long)sizeof(s_havok_component))) != NONE)
					{
						transform4x3f matrix;
						object_compute_world_transform(object_index, &matrix);
						if (rotate && TEST_FIELD_BIT(definition->rotates_riders))
						{
							// Rotate only the rider's relative velocity.
							transform4x3f moved;
							vector3f previous_velocity;
							matrix4x3_concatenate(&motion->transform, &matrix, &moved);
							vector3f previous_offset;
							vector3d_from_points3d(&motion->previous_center, &matrix.position, &previous_offset);
							cross3f_staged(&motion->previous_angular_velocity, &previous_offset, &previous_velocity);
							vector3f_add(&motion->previous_velocity, &previous_velocity, &previous_velocity);
							vector3f *object_velocity = &object->velocity;
							object_velocity->i -= previous_velocity.i;
							object_velocity->j -= previous_velocity.j;
							object_velocity->k -= previous_velocity.k;
							matrix4x3_turn_and_scale_vector(&motion->transform, object_velocity, object_velocity);
							carrier_point_velocity(&motion->center, &motion->velocity,
								&motion->angular_velocity, &moved.position, delta);
							object_set_position_and_axes(object_index, &moved.position, &moved.forward, &moved.up, NULL, false);
							*velocity = *object_velocity;
						}
						else
						{
							// Avoid counting the platform's movement twice.
							point3f moved;
							transform4x3f_apply_point(&motion->transform, &matrix.position, &moved);
							vector3f displacement;
							displacement.i = matrix.position.x - moved.x;
							real scale = game_time_ticks_as_real();
							displacement.j = matrix.position.y - moved.y;
							displacement.k = matrix.position.z - moved.z;
							vector3f change = {
								displacement.i * scale,
								displacement.j * scale,
								displacement.k * scale
							};
							object_set_position_and_axes(object_index, &moved, NULL, NULL, NULL, false);
							*velocity = object->velocity;
							vector3f_add(&object->velocity, &change, &object->velocity);
							delta->i = change.i * -1.0f;
							delta->j = change.j * -1.0f;
							delta->k = change.k * -1.0f;
						}
						result = true;
					}
				}
				break;
			}
		}
	}
	return result;
}

// When the rider turns with the platform, delta gets the platform velocity at the new position
// and velocity gets the rider's rotated relative velocity. With facing fixed, delta gets the
// displacement per second and velocity gets the rider's velocity before that amount is subtracted.
// @retail 0x109a00
bool object_move_with_platform(long object_index, vector3f *delta, bool rotate, vector3f *velocity)
{
	return carried_object_motion_apply(object_index, delta, rotate, velocity);
}

struct s_carrier_search_view
{
	byte unknown00[0x28];
	byte location[8];
	point3f center;
	real radius;
};

// The first platform to find a rider keeps it for this tick. Weapons, equipment, garbage and
// projectiles wait for the late update so they can use the platform's new motion.
// @retail 0x109580
void platform_mark_carried_objects(long object_index)
{
	// Taking the address here matches the original's code.
	(void)&object_index;
	long objects[k_platform_search_maximum_objects];
	s_record_pool *pool = g_object_headers;
	s_carrier_search_view *object = (s_carrier_search_view *)((s_carried_object_header *)pool->data)[object_index & 0xffff].object;
	long count = objects_search_by_radius(k_object_search_all_partitions, (k_object_unit_mask | k_object_item_mask | k_object_projectile_flag), object->location, &object->center, object->radius, objects, k_platform_search_maximum_objects);
	for (long i = 0; i < count; i++)
	{
		long index = objects[i];
		s_carried_object_header *header = &((s_carried_object_header *)pool->data)[index & 0xffff];
		if ((header->flags & k_object_header_active_flag) && !(header->flags & k_object_header_deferred_or_deleted_mask))
		{
			s_carried_object *child = header->object;
			if (!TEST_FIELD_BIT(child->is_carried_by_platform))
			{
				s_carried_object *attached = ((s_carried_object_header *)pool->data)[index & 0xffff].object;
				attached->is_carried_by_platform = true;
				attached->platform_index = object_index;
				object_wake_with_parents(index);
				if ((1 << header->type) & (k_object_item_mask | k_object_projectile_flag))
				{
					object_request_late_update(index);
					header->flags |= k_object_header_deferred_update_flag;
				}
			}
		}
	}
}

struct s_carrier_vector4
{
	real n[4];

	real const &operator()(long i) const { return n[i]; }
};

struct s_carrier_body_motion
{
	byte unknown00[0x40];
	s_carrier_vector4 velocity;
	s_carrier_vector4 angular_velocity;
	byte unknown60[0x70 - 0x60];
	s_carrier_vector4 center;
};

struct s_carrier_body
{
	byte unknown00[0x3c];
	s_carrier_body_motion *motion;
	byte inactive;
};

struct s_carrier_body_entry
{
	byte unknown00[0x40];
	s_carrier_body *body;
	byte unknown44[4];
	char *indices;
	long count;
	byte unknown50[0x60 - 0x50];
};

struct s_carrier_component
{
	byte unknown00[0x18];
	char default_body;
	byte unknown19[0x70 - 0x19];
	s_carrier_body_entry *bodies;
	long count;
};

struct s_carrier_physics_body
{
	byte unknown00[0x18];
	byte flags;
	byte unknown19[0x90 - 0x19];
};

struct s_carrier_physics_definition
{
	byte unknown00[0x3c];
	s_carrier_physics_body *bodies;
};

struct s_havok_component;

PRIVATE inline short carrier_component_default_body(s_carrier_component const *component)
{
	short body_index;
	if (component->default_body >= 0 && component->default_body < component->count)
		body_index = component->default_body;
	else
		body_index = NONE;
	return body_index;
}

PRIVATE inline void carrier_make_vector3f(vector3f *vector, real i, real j, real k)
{
	vector->i = i;
	vector->j = j;
	vector->k = k;
}

PRIVATE inline void carrier_vector_from_havok(vector3f *vector, s_carrier_vector4 const *havok)
{
	carrier_make_vector3f(vector, (*havok)(0), (*havok)(1), (*havok)(2));
}

PRIVATE inline void carrier_body_velocity_get(s_carrier_body const *body, vector3f *velocity)
{
	if (!body->inactive)
	{
		carrier_vector_from_havok(velocity, &body->motion->velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

PRIVATE inline void carrier_body_angular_velocity_get(s_carrier_body const *body, vector3f *velocity)
{
	if (!body->inactive)
	{
		carrier_vector_from_havok(velocity, &body->motion->angular_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

/* Either input can also hold the difference. */
static __forceinline void vector3f_subtract(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->i - b->i;
	result->j = a->j - b->j;
	result->k = a->k - b->k;
}

/* The current transform times the inverse of the previous one maps a rider's old pose to its
   new pose. Rebuilding the perpendicular unit axes keeps the rotation from distorting the rider. */
static __forceinline void carrier_motion_delta_update(s_carrier_motion *entry)
{
	transform4x3f inverse;
	matrix4x3_invert(&entry->previous_transform, &inverse);
	matrix4x3_concatenate(&entry->current_transform, &inverse, &entry->transform);
	vector3f_normalize_get_length(&entry->transform.forward);
	vector3f_normalize_get_length(&entry->transform.left);
	vector3f_normalize_get_length(&entry->transform.up);
	vector3f scaled;
	vector3f_scale(&entry->transform.forward, dot3f(&entry->transform.up, &entry->transform.forward), &scaled);
	vector3f_subtract(&entry->transform.up, &scaled, &entry->transform.up);
	vector3f_normalize_get_length(&entry->transform.up);
	cross3f_staged(&entry->transform.up, &entry->transform.forward, &entry->transform.left);
	vector3f_normalize_get_length(&entry->transform.left);
}

PRIVATE inline s_carrier_body *carrier_component_body(s_carrier_component const *component, long body_index)
{
	return (s_carrier_body *)havok_component_rigid_body_get(body_index, (s_havok_component const *)component);
}

// The first body with the carrier motion flag takes precedence over the component's default body.
// One sample makes the entry active. Two consecutive samples give a valid change in pose.
// @retail 0x109660
void platform_update_motion(long object_index, long entry_index)
{
	s_carried_object_header *headers = (s_carried_object_header *)g_object_headers->data;
	s_carried_object *object = headers[object_index & 0xffff].object;
	s_carrier_motion *entry = (s_carrier_motion *)&g_object_carrier_list->entries[entry_index];
	long component_index = object->component_index;
	long body_index = NONE;
	s_carrier_component *component;
	if (component_index != NONE)
	{
		component = (s_carrier_component *)(g_havok_components->data + (component_index & 0xffff) * (long)sizeof(s_havok_component));
		long model_index = ((s_object_definition const *)g_tag_instances[object->definition_index & 0xffff].bytes)->model_tag_index;
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;
		if (model->physics_model_index != NONE)
		{
			s_carrier_physics_definition *definition = (s_carrier_physics_definition *)g_tag_instances[model->physics_model_index & 0xffff].bytes;
			body_index = carrier_component_default_body(component);
			bool found = false;
			for (long i = 0; i < component->count && !found; i++)
			{
				for (long j = 0; j < component->bodies[i].count; j++)
				{
					char physics_body_index = component->bodies[i].indices[j];
					if (definition->bodies[physics_body_index].flags & k_physics_body_carrier_motion_flag)
					{
						body_index = i;
						found = true;
						break;
					}
				}
			}
		}
	}
	bool valid;
	if (body_index != NONE)
	{
		if (entry->active)
		{
			entry->previous_transform = entry->current_transform;
			entry->previous_velocity = entry->velocity;
			entry->previous_angular_velocity = entry->angular_velocity;
			entry->previous_center = entry->center;
			entry->valid = true;
		}
		((s_havok_component *)component)->rigid_body_matrix_get(body_index, &entry->current_transform);
		carrier_body_velocity_get(carrier_component_body(component, body_index), &entry->velocity);
		carrier_body_angular_velocity_get(carrier_component_body(component, body_index), &entry->angular_velocity);
		carrier_vector_from_havok((vector3f *)&entry->center, &carrier_component_body(component, body_index)->motion->center);
		entry->active = true;
		valid = entry->valid;
	}
	else
	{
		entry->active = false;
		entry->valid = false;
		valid = false;
	}
	if (valid)
	{
		carrier_motion_delta_update(entry);
	}
}
