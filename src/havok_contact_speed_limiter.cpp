// @flags /O2 /GL- /GX
// The speed limiter listens for contacts involving swept shapes. It also listens for
// world destruction so it can remove both subscriptions before the world disappears.

#include "havok_referenced_objects.h"
#include "havok_shape_type_names.h"
#include "havok_body_motion_control.h"
#include "boundary_overlap_listener.h"
#include "havok_components.h"
#include <math.h>
#include <xmmintrin.h>
#include "havok_contact_speed_limiter.h"
#include "havok_reference.h"
#include "havok_contact_listener_free.h"
#include "havok_contact_impact.h"

enum
{
	k_destroy_free_memory_flag = 1
};

class c_havok_world_contact_listener;
class hkWorld;

class c_havok_world_contact_subscription
{
public:
	void havok_world_add_contact_listener(void *pointer);
};

class c_havok_boundary_world_view
{
public:
	void havok_world_add_destruction_listener(void *listener);
};

class c_havok_world_listener_list
{
public:
	void detach(void *callback);
};

class c_havok_world_contact_unsubscription
{
public:
	void havok_world_remove_contact_listener(c_havok_world_contact_listener *listener);
};

class c_havok_listener_deletion_view
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

class c_havok_contact_event_listener
{
public:
	virtual void havok_contact_slow_swept_bodies(void *contact) {}
	// havok_world_notify_contact_removed passes one event argument to this empty callback.
	virtual void slot_1(void *) {}
	// The listener also ignores the event from havok_world_notify_contacts_processed.
	virtual void slot_2(void *) {}
};

typedef c_havok_world_removal_listener c_havok_world_release_listener;

class c_havok_contact_speed_limiter : public c_havok_referenced_object, public c_havok_contact_event_listener, public c_havok_world_release_listener
{
public:
	REFERENCED_NEW_WITH_RELEASE(0xb, s_havok_contact_listener_block, havok_contact_listener_free_block)

	void *world;

	c_havok_contact_speed_limiter(void *world_);
	~c_havok_contact_speed_limiter();
	void slot4(void *world_);
	void havok_contact_slow_swept_bodies(void *contact);
};

// Called when the world is destroyed. Detaches both listeners and releases the world's reference, keeping one reference if cached.
// @retail 0x2da9f0
void c_havok_contact_speed_limiter::slot4(void *world_)
{
	((c_havok_world_listener_list *)world)->detach(static_cast<c_havok_world_release_listener *>(this));
	((c_havok_world_contact_unsubscription *)world)->havok_world_remove_contact_listener(
		(c_havok_world_contact_listener *)static_cast<c_havok_contact_event_listener *>(this));
	world = 0;
	c_havok_referenced_object *object = this;
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			((c_havok_listener_deletion_view *)object)->destroy(k_destroy_free_memory_flag);
		}
	}
}

// Subscribes to world destruction and contact events.
// @retail 0x2dacf0
c_havok_contact_speed_limiter::c_havok_contact_speed_limiter(void *world_)
{
	world = world_;
	((c_havok_boundary_world_view *)world_)->havok_world_add_destruction_listener(
		static_cast<c_havok_world_release_listener *>(this));
	((c_havok_world_contact_subscription *)world_)->havok_world_add_contact_listener(
		static_cast<c_havok_contact_event_listener *>(this));
}

// @retail 0x2dad80 deleting c_havok_contact_speed_limiter

// @retail 0x2dadb0
void __cdecl havok_contact_speed_limiter_create(hkWorld *world)
{
	new c_havok_contact_speed_limiter(world);
}

// @retail 0x2dace0 adjustor c_havok_contact_speed_limiter 0xc

// Destruction also removes both subscriptions if the world still holds them.
// @retail 0x2daa60
c_havok_contact_speed_limiter::~c_havok_contact_speed_limiter()
{
	if (world)
	{
		((c_havok_world_listener_list *)world)->detach(static_cast<c_havok_world_release_listener *>(this));
		((c_havok_world_contact_unsubscription *)world)->havok_world_remove_contact_listener(
			(c_havok_world_contact_listener *)static_cast<c_havok_contact_event_listener *>(this));
	}
}

// Slot 1 tests whether the world's pair filter allows a search for the time of first contact.
class c_havok_collision_pair_filter
{
public:
	virtual void slot_0() {}
	virtual hkBool slot_1(void const *first, void const *second) { return hkBool(); }
};

class c_havok_body_pair_filter;
class c_havok_collision_world_view
{
public:
	c_havok_body_pair_filter *filter();
};

// Slot 5 identifies the shape kind.
class c_havok_sweep_distance_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual int slot_5() { return 0; }

	char unknown4[0x24 - 4];
	float speed_limit;
	float speed_margin;
};

// The root of a nested shape's parent chain supplies the entity.
struct s_havok_contact_collidable
{
	c_havok_sweep_distance_shape *shape;
	char unknown4[0xc - 4];
	s_havok_contact_collidable *parent;
	char unknown10[0x20 - 0x10];
	hkEntity *entity;
};

struct s_havok_new_contact_state
{
	char unknown0[0xc];
	long restitution;
};

struct s_havok_contact_event
{
	char unknown0[8];
	s_havok_contact_collidable *first;
	s_havok_contact_collidable *second;
	char unknown10[0x18 - 0x10];
	s_havok_new_contact_state *properties;
	float closing_speed;
};

static __forceinline float havok_velocity_length_squared(hkVector4 const &vector)
{
	__m128 const squares = _mm_mul_ps(vector.m_quad, vector.m_quad);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
	return result;
}

// For each swept shape in an allowed pair, havok_contact_try_record_impact decides
// whether to set the body's speed to the shape's limit minus its margin.
// Both speed changes require contact properties to clear restitution. The simple manager supplies none.
// @retail 0x2daae0
void c_havok_contact_speed_limiter::havok_contact_slow_swept_bodies(void *contact_)
{
	s_havok_contact_event *contact = (s_havok_contact_event *)contact_;
	s_havok_contact_collidable *first_root = contact->first;
	while (first_root->parent)
	{
		first_root = first_root->parent;
	}
	s_havok_contact_collidable *second_root = contact->second;
	while (second_root->parent)
	{
		second_root = second_root->parent;
	}
	if (((c_havok_collision_world_view *)world)->filter() == 0)
	{
		return;
	}
	if (!((c_havok_collision_pair_filter *)((c_havok_collision_world_view *)world)->filter())->slot_1(first_root, second_root).m_bool)
	{
		return;
	}
	if (contact->first->shape->slot_5() == _havok_shape_type_convex_sweep)
	{
		hkEntity *entity = first_root->entity;
		c_havok_sweep_distance_shape *shape = contact->first->shape;
		float speed_squared = havok_velocity_length_squared(((hkRigidBody *)entity)->m_motion->m_linear_velocity);
		hkEntity *other = second_root->entity;
		if (havok_contact_try_record_impact((s_component_contact_pair const *)contact, entity, other,
			shape->speed_limit, shape->speed_limit - shape->speed_margin, contact->closing_speed))
		{
			float const inverse_speed = 1.0f / (float)sqrt(speed_squared);
			float const scale = inverse_speed * (shape->speed_limit - shape->speed_margin);
			__m128 const scale_scalar = _mm_set_ss(scale);
			hkVector4 velocity;
			velocity.m_quad = _mm_mul_ps(_mm_shuffle_ps(scale_scalar, scale_scalar, 0),
				((hkRigidBody *)entity)->m_motion->m_linear_velocity.m_quad);
			((s_havok_body_motion_control *)entity)->havok_body_set_linear_velocity(velocity);
			contact->properties->restitution = 0;
		}
	}

	// The second test sees any change to the first body's velocity. Both use the event's closing speed.
	if (contact->second->shape->slot_5() == _havok_shape_type_convex_sweep)
	{
		hkEntity *entity = second_root->entity;
		c_havok_sweep_distance_shape *shape = contact->second->shape;
		float speed_squared = havok_velocity_length_squared(((hkRigidBody *)entity)->m_motion->m_linear_velocity);
		hkEntity *other = first_root->entity;
		if (havok_contact_try_record_impact((s_component_contact_pair const *)contact, entity, other,
			shape->speed_limit, shape->speed_limit - shape->speed_margin, contact->closing_speed))
		{
			float const inverse_speed = 1.0f / (float)sqrt(speed_squared);
			float const scale = inverse_speed * (shape->speed_limit - shape->speed_margin);
			__m128 const scale_scalar = _mm_set_ss(scale);
			hkVector4 velocity;
			velocity.m_quad = _mm_mul_ps(_mm_shuffle_ps(scale_scalar, scale_scalar, 0),
				((hkRigidBody *)entity)->m_motion->m_linear_velocity.m_quad);
			((s_havok_body_motion_control *)entity)->havok_body_set_linear_velocity(velocity);
			contact->properties->restitution = 0;
		}
	}
}
