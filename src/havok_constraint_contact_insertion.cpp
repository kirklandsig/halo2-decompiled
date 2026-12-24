// @flags /O2 /GL-
// Havok (third-party physics library): adding a new contact point to the contact constraint of two bodies,
// with the friction and restitution of their materials, and telling the listeners about it.
#include "havok_constraint_manager.h"
#include "havok_motion_accessors.h"
#include <math.h>

struct s_havok_world_constraint_view { void *havok_world_add_constraint(void *); };
void __cdecl havok_world_notify_contact_created(s_havok_contact_event_world *, s_havok_contact_event_header *);
void __cdecl havok_entity_body_report_new_contact(s_havok_event_listener_groups *, s_havok_contact_event_header *);

// what the listeners get about a new contact; one that does not want the contact sets rejected to 1
struct s_havok_constraint_contact_event
{
	unsigned short id;
	c_havok_contact_constraint_manager *manager;
	s_havok_contact_entity_body const *first;
	s_havok_contact_entity_body const *second;
	void *world;
	s_havok_solver_contact_point *point;
	s_havok_contact_property *properties;
	float speed;
	long rejected;
};

struct s_havok_contact_body_node
{
	unsigned char unknown0[0xc];
	s_havok_contact_body_node const *parent;
	unsigned char unknown10[0x10];
	s_havok_contact_entity *entity;
};

static __forceinline s_havok_contact_body_node const *havok_contact_get_root_body(s_havok_contact_entity_body const *start)
{
	s_havok_contact_body_node const *body = (s_havok_contact_body_node const *)start;
	while (body->parent) body = body->parent;
	return body;
}

static __forceinline c_havok_keyframed_motion *havok_constraint_contact_get_motion(s_havok_contact_entity const *entity)
{
	return *(c_havok_keyframed_motion *const *)((unsigned char const *)entity + 0x3c);
}

static __forceinline float &havok_contact_get_property_float(s_havok_contact_property *property, long offset)
{
	// The friction is at 8, the restitution at 12, and at 20 the bias plus the distance between the surfaces.
	return *(float *)((unsigned char *)property + offset);
}

static __forceinline void havok_contact_copy_point_geometry(s_havok_solver_contact_point *to, s_havok_solver_contact_point const *from)
{
	// The separation is stored last, through a reference, to match the original's code.
	float separation = from->position.m128_f32[3];
	to->position = from->position;
	to->normal = from->normal;
	float &slot = to->position.m128_f32[3];
	slot = separation;
}

// Adds a contact point and returns its id, or 0xffff when the constraint has more than 250 points or a
// listener rejects the new one. The first point puts the constraint into the world. Friction and restitution
// are the geometric means of those of the two bodies. The bias and a first impulse follow from the speed at
// which the bodies meet along the normal, the restitution and the masses. The event has a block of its own to
// match the original's code.
// @retail 0x318c10
unsigned short c_havok_contact_constraint_manager::add(s_havok_contact_entity_body const *first,
	s_havok_contact_entity_body const *second, void const *input, s_havok_solver_contact_point const *point)
{
	long count = contacts().property_count;
	if (count > 250) return 0xffff;
	s_havok_contact_entity *entity_a = havok_contact_get_root_body(first)->entity;
	s_havok_contact_entity *entity_b = havok_contact_get_root_body(second)->entity;
	if (count == 0)
		((s_havok_world_constraint_view *)world)->havok_world_add_constraint(&constraint);
	s_havok_solver_contact_point *added_point;
	s_havok_contact_property *property;
	long id = contacts().add(&added_point, &property);
	__m128 velocity_a, velocity_b;
	havok_constraint_contact_get_motion(entity_a)->velocity_at(&point->position, &velocity_a);
	havok_constraint_contact_get_motion(entity_b)->velocity_at(&point->position, &velocity_b);
	__m128 relative = _mm_sub_ps(velocity_b, velocity_a);
	__m128 products = _mm_mul_ps(relative, point->normal);
	float speed;
	_mm_store_ss(&speed, _mm_add_ss(_mm_shuffle_ps(products, products, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(products, products, 0x55), products)));
	float const *material_a = (float const *)((unsigned char const *)havok_contact_get_root_body(first)->entity + 0x48);
	float const *material_b = (float const *)((unsigned char const *)havok_contact_get_root_body(second)->entity + 0x48);
	havok_contact_get_property_float(property, 8) = sqrtf(material_b[1] * material_a[1]);
	havok_contact_get_property_float(property, 12) = sqrtf(material_b[2] * material_a[2]);
	havok_contact_copy_point_geometry(added_point, point);
	{
		s_havok_constraint_contact_event event;
		event.id = (unsigned short)id;
		event.manager = this;
		event.first = first;
		event.second = second;
		event.point = added_point;
		event.properties = property;
		event.speed = speed;
		event.rejected = 0;
		havok_world_notify_contact_created((s_havok_contact_event_world *)world, (s_havok_contact_event_header *)&event);
		if (entity_a->constraint_or_contact_listeners.size) havok_entity_body_report_new_contact(entity_a, (s_havok_contact_event_header *)&event);
		if (entity_b->constraint_or_contact_listeners.size) havok_entity_body_report_new_contact(entity_b, (s_havok_contact_event_header *)&event);
		if (event.rejected == 1)
		{
			remove((unsigned short)id);
			return 0xffff;
		}
	}
	float time_scale = *(float const *)((unsigned char const *)input + 0x30);
	float bias = havok_contact_get_property_float(property, 12) * time_scale * speed * 1.3f;
	property->bias = bias;
	havok_contact_get_property_float(property, 20) = bias + point->position.m128_f32[3];
	float inverse = 1.0f / (havok_constraint_contact_get_motion(entity_a)->local_centre_inverse_mass.m128_f32[3]
		+ havok_constraint_contact_get_motion(entity_b)->local_centre_inverse_mass.m128_f32[3] + 1.0e-10f);
	property->impulse = inverse * (havok_contact_get_property_float(property, 12) + 1.0f) * speed * 0.2f;
	return (unsigned short)id;
}
