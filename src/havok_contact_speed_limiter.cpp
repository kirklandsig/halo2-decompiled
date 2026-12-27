// @flags /O2 /GL- /GX
// A swept shape extends a body's shape along its motion over one time step. When a contact with a swept shape
// records an impact, the speed limiter slows the body to the shape's speed limit minus its margin and clears the
// contact's restitution, the amount of bounce. havok_contact_slow_swept_bodies checks each new contact.
// The limiter also listens for world destruction so it can remove both subscriptions before the world disappears.

#include "havok_referenced_objects.h"
#include "havok_shuffle_orders.h"
#include "havok_shape_type_names.h"
#include "havok_swept_shape.h"
#include "havok_body_motion_control.h"
#include "boundary_overlap_listener.h"
#include "havok_components.h"
#include <math.h>
#include <xmmintrin.h>
#include "havok_contact_speed_limiter.h"
#include "havok_world_body_access.h"
#include "havok_collision_listeners.h"
#include "havok_reference.h"
#include "havok_contact_listener_free.h"
#include "havok_contact_impact.h"
#include "havok_constraint_manager.h"
#include "havok_world_contact_events.h"
#include "physics_allocator.h"

class hkWorld;

class c_havok_listener_deletion_view
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

class c_havok_contact_event_listener
{
public:
	virtual void havok_contact_slow_swept_bodies(void *contact) = 0;
	// Receives notice that a contact has ended.
	// havok_world_notify_contact_removed passes one event argument.
	virtual void on_contact_removed(void *) = 0;
	// Ignores the notification from havok_world_notify_contacts_processed after contact processing.
	virtual void on_contacts_updated(void *) {}
};

typedef c_havok_world_removal_listener c_havok_world_release_listener;

class c_havok_contact_speed_limiter : public c_havok_referenced_object, public c_havok_contact_event_listener, public c_havok_world_release_listener
{
public:
	HAVOK_REFERENCED_NEW(k_havok_contact_listener_allocation_tag)

	void *world;

	c_havok_contact_speed_limiter(void *world_);
	~c_havok_contact_speed_limiter();
	void havok_on_world_destroyed(void *world_);
	void havok_contact_slow_swept_bodies(void *contact);
	// Ignores contact removal.
	void on_contact_removed(void *) {}
};

// Detaches both listeners and releases the world's reference to the speed limiter when the world is destroyed.
// A cached limiter keeps one reference.
// @retail 0x2da9f0
void c_havok_contact_speed_limiter::havok_on_world_destroyed(void *world_)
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
			((c_havok_listener_deletion_view *)object)->destroy(k_havok_destroy_free_storage_flag);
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

// Registers a speed limiter for this world.
// @retail 0x2dadb0
void __cdecl havok_contact_speed_limiter_create(hkWorld *world)
{
	new c_havok_contact_speed_limiter(world);
}

// @retail 0x2dace0 adjustor c_havok_contact_speed_limiter 0xc

// Detaches the limiter's contact and world destruction listeners if it still has a world.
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

// The world's c_havok_pair_filter_callback tests the pair after the destructor slot.
class c_havok_collision_pair_filter
{
public:
	virtual void destructor_slot() {}
	virtual hkBool allows_contact_time_search(void const *first, void const *second) { return hkBool(); }
};

// Slot 5 identifies the shape kind before the limiter can treat it as a swept shape.
class c_havok_sweep_distance_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual int shape_kind() { return 0; }
};

// Returns squared speed using only the three spatial components.
static __forceinline float havok_velocity_length_squared(hkVector4 const &vector)
{
	__m128 const squares = _mm_mul_ps(vector.m_quad, vector.m_quad);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_y), squares)));
	return result;
}

// Slows each swept body that records an impact and clears the contact's restitution.
// The world's pair filter must allow the search for the time of first contact.
// For each swept shape, a true result from havok_contact_try_record_impact sets the body's
// speed to the shape's limit minus its margin. Either speed change requires contact properties
// to clear restitution. The simple manager supplies none.
// @retail 0x2daae0
void c_havok_contact_speed_limiter::havok_contact_slow_swept_bodies(void *contact_)
{
	s_havok_constraint_contact_event *contact = (s_havok_constraint_contact_event *)contact_;
	// The listener sees the same parent links as the manager, with the owner typed as hkEntity.
	// The root of a nested shape's parent chain supplies the entity.
	s_havok_contact_body_link const *first_root = (s_havok_contact_body_link const *)contact->first;
	while (first_root->parent)
	{
		first_root = first_root->parent;
	}
	s_havok_contact_body_link const *second_root = (s_havok_contact_body_link const *)contact->second;
	while (second_root->parent)
	{
		second_root = second_root->parent;
	}
	if (((c_havok_collision_world_view *)world)->first_contact_filter() == 0)
	{
		return;
	}
	if (!((c_havok_collision_pair_filter *)((c_havok_collision_world_view *)world)->first_contact_filter())->allows_contact_time_search(first_root, second_root).m_bool)
	{
		return;
	}

	// The root entity supplies the rigid body velocity. The swept shape at the contact supplies the limit.
	// It can be the root shape or a child.
	if (((c_havok_sweep_distance_shape *)contact->first->shape)->shape_kind() == _havok_shape_type_convex_sweep)
	{
		hkEntity *entity = first_root->entity;
		c_havok_swept_shape *shape = (c_havok_swept_shape *)contact->first->shape;
		float speed_squared = havok_velocity_length_squared(((hkRigidBody *)entity)->m_motion->m_linear_velocity);
		hkEntity *other = second_root->entity;
		if (havok_contact_try_record_impact((s_component_contact_pair const *)contact, entity, other,
			shape->speed_threshold, shape->speed_threshold - shape->speed_reduction, contact->relative_normal_speed))
		{
			float const inverse_speed = 1.0f / (float)sqrt(speed_squared);
			float const scale = inverse_speed * (shape->speed_threshold - shape->speed_reduction);
			__m128 const scale_scalar = _mm_set_ss(scale);
			hkVector4 velocity;
			velocity.m_quad = _mm_mul_ps(_mm_shuffle_ps(scale_scalar, scale_scalar, k_shuffle_splat_x),
				((hkRigidBody *)entity)->m_motion->m_linear_velocity.m_quad);
			((s_havok_body_motion_control *)entity)->havok_body_set_linear_velocity(velocity);
			// The zero is stored as a word to match the original's code.
			*(long *)&contact->properties->restitution = 0;
		}
	}

	// The second test sees any change to the first body's velocity. Both use the event's closing speed.
	if (((c_havok_sweep_distance_shape *)contact->second->shape)->shape_kind() == _havok_shape_type_convex_sweep)
	{
		hkEntity *entity = second_root->entity;
		c_havok_swept_shape *shape = (c_havok_swept_shape *)contact->second->shape;
		float speed_squared = havok_velocity_length_squared(((hkRigidBody *)entity)->m_motion->m_linear_velocity);
		hkEntity *other = first_root->entity;
		if (havok_contact_try_record_impact((s_component_contact_pair const *)contact, entity, other,
			shape->speed_threshold, shape->speed_threshold - shape->speed_reduction, contact->relative_normal_speed))
		{
			float const inverse_speed = 1.0f / (float)sqrt(speed_squared);
			float const scale = inverse_speed * (shape->speed_threshold - shape->speed_reduction);
			__m128 const scale_scalar = _mm_set_ss(scale);
			hkVector4 velocity;
			velocity.m_quad = _mm_mul_ps(_mm_shuffle_ps(scale_scalar, scale_scalar, k_shuffle_splat_x),
				((hkRigidBody *)entity)->m_motion->m_linear_velocity.m_quad);
			((s_havok_body_motion_control *)entity)->havok_body_set_linear_velocity(velocity);
			// The zero is stored as a word to match the original's code.
			*(long *)&contact->properties->restitution = 0;
		}
	}
}
