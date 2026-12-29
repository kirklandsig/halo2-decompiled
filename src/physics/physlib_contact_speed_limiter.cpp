// @flags /O2 /GL- /GX
// The contact speed limiter slows a body whose swept shape hits something hard enough to count as an impact.
// A swept shape can extend along its body's motion over one time step. The limiter tests each new contact of such
// a shape, also while the shape is not extended, but only if the world's filter for first contacts selects the pair.
// physlib_contact_slow_swept_bodies at the end of the file does this. On an impact it sets the body's speed to the
// shape's threshold minus its speed reduction and the contact's restitution, the amount of bounce, to zero.
// The limiter also listens for the destruction of the world, to leave both of the world's listener lists in time.

#include "physlib_referenced_objects.h"
#include "physlib_shuffle_orders.h"
#include "physlib_shape_type_names.h"
#include "physlib_swept_shape.h"
#include "physlib_body_motion_control.h"
#include "boundary_overlap_listener.h"
#include "physlib_components.h"
#include <math.h>
#include <xmmintrin.h>
#include "physlib_contact_speed_limiter.h"
#include "physlib_world_body_access.h"
#include "physlib_collision_listeners.h"
#include "physlib_reference.h"
#include "physlib_contact_listener_free.h"
#include "physlib_contact_impact.h"
#include "physlib_constraint_manager.h"
#include "physlib_world_contact_events.h"
#include "physics_allocator.h"

class c_physlib_game_world;

// The deleting destructor is the first virtual function of every referenced object.
// Calling it directly skips the null check in delete to match the original's code.
class c_physlib_listener_deletion_view
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// The world calls its contact listeners through these functions, as in c_physlib_contact_listener in
// physlib_component_listener.h. The first one reports a new contact. It has the name of the limiter's own version.
class c_physlib_contact_event_listener
{
public:
	virtual void physlib_contact_slow_swept_bodies(void *contact) = 0;
	// Receives notice that a contact has ended.
	// physlib_world_notify_contact_removed passes one event argument.
	virtual void on_contact_removed(void *) = 0;
	// Ignores the notification from physlib_world_notify_contacts_processed after contact processing.
	virtual void on_contacts_updated(void *) {}
};

// The world holds the limiter through two listener lists, one for contacts and one for its own destruction.
class c_physlib_contact_speed_limiter : public c_physlib_referenced_object, public c_physlib_contact_event_listener, public c_physlib_world_removal_listener
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_contact_listener_allocation_tag)

	void *world; // Each use casts it to the view of the world that declares the function called.

	c_physlib_contact_speed_limiter(void *world_);
	~c_physlib_contact_speed_limiter();
	void physlib_on_world_destroyed(void *world_);
	void physlib_contact_slow_swept_bodies(void *contact);
	// Ignores contact removal.
	void on_contact_removed(void *) {}
};

// Takes the limiter out of both listener lists of the dying world and gives back one reference to the limiter.
// Without references it is freed, unless it lies in the map's tag memory. Then it keeps one reference.
// The world comes from the limiter's own pointer. The argument is unused.
// @retail 0x2da9f0
void c_physlib_contact_speed_limiter::physlib_on_world_destroyed(void *world_)
{
	((c_physlib_world_destruction_listener_list *)world)->detach(static_cast<c_physlib_world_removal_listener *>(this));
	((c_physlib_world_contact_unsubscription *)world)->physlib_world_remove_contact_listener(
		(c_physlib_world_contact_listener *)static_cast<c_physlib_contact_event_listener *>(this));
	world = 0;
	c_physlib_referenced_object *object = this;
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			((c_physlib_listener_deletion_view *)object)->destroy(k_physlib_destroy_free_storage_flag);
		}
	}
}

// Remembers the world and subscribes to its destruction and to its contacts.
// @retail 0x2dacf0
c_physlib_contact_speed_limiter::c_physlib_contact_speed_limiter(void *world_)
{
	world = world_;
	((c_physlib_world_destruction_subscription *)world_)->physlib_world_add_destruction_listener(
		static_cast<c_physlib_world_removal_listener *>(this));
	((c_physlib_world_contact_subscription *)world_)->physlib_world_add_contact_listener(
		static_cast<c_physlib_contact_event_listener *>(this));
}

// @retail 0x2dad80 deleting c_physlib_contact_speed_limiter

// Creates the speed limiter of a world. Nothing keeps the pointer here: the constructor puts the limiter into
// the world's listener lists, and it frees itself when the world is destroyed.
// @retail 0x2dadb0
void __cdecl physlib_contact_speed_limiter_create(c_physlib_game_world *world)
{
	new c_physlib_contact_speed_limiter(world);
}

// @retail 0x2dace0 adjustor c_physlib_contact_speed_limiter 0xc

// Takes the limiter out of both listener lists, unless the destruction of the world has already done so.
// @retail 0x2daa60
c_physlib_contact_speed_limiter::~c_physlib_contact_speed_limiter()
{
	if (world)
	{
		((c_physlib_world_destruction_listener_list *)world)->detach(static_cast<c_physlib_world_removal_listener *>(this));
		((c_physlib_world_contact_unsubscription *)world)->physlib_world_remove_contact_listener(
			(c_physlib_world_contact_listener *)static_cast<c_physlib_contact_event_listener *>(this));
	}
}

// The world's filter for first contacts, c_physlib_pair_filter_callback in physlib_component_listener.h as the limiter
// calls it. It selects the pairs that need a search for the time of first contact within a step.
class c_physlib_first_contact_filter
{
public:
	virtual void destructor_slot() {}
	virtual c_physlib_boolean allows_contact_time_search(void const *first, void const *second) { return c_physlib_boolean(); }
};

// The start of any shape's virtual table. The limiter asks only for the kind (e_physlib_shape_type), which tells
// whether the shape is a swept one. The other functions hold their places in the table.
class c_physlib_shape_kind_view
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
static __forceinline float physlib_velocity_length_squared(s_physlib_vector4 const &vector)
{
	__m128 const squares = _mm_mul_ps(vector.m_quad, vector.m_quad);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_y), squares)));
	return result;
}

// Slows each body whose swept shape takes part in the new contact and hits hard enough to record an impact.
// The body keeps its direction. Its speed becomes the shape's threshold minus its speed reduction, and the
// contact's restitution becomes zero. Nothing happens unless the world's filter selects the pair for the search
// for the time of first contact.
// The contact must have properties if either body records an impact. The simple contact manager reports its
// contacts without them, and nothing here tests for that.
// @retail 0x2daae0
void c_physlib_contact_speed_limiter::physlib_contact_slow_swept_bodies(void *contact_)
{
	s_physlib_constraint_contact_event *contact = (s_physlib_constraint_contact_event *)contact_;
	// A side of the contact can be a shape nested inside others. Its parent links lead to the root, and only the root
	// names the entity. The casts read the event's links as the record whose entity is a c_physlib_entity_view.
	s_physlib_contact_body_link const *first_root = (s_physlib_contact_body_link const *)contact->first;
	while (first_root->parent)
	{
		first_root = first_root->parent;
	}
	s_physlib_contact_body_link const *second_root = (s_physlib_contact_body_link const *)contact->second;
	while (second_root->parent)
	{
		second_root = second_root->parent;
	}
	if (((c_physlib_collision_world_view *)world)->first_contact_filter() == 0)
	{
		return;
	}
	if (!((c_physlib_first_contact_filter *)((c_physlib_collision_world_view *)world)->first_contact_filter())->allows_contact_time_search(first_root, second_root).m_bool)
	{
		return;
	}

	// The root entity supplies the rigid body velocity. The swept shape at the contact supplies the limit.
	// It can be the root shape or a child.
	if (((c_physlib_shape_kind_view *)contact->first->shape)->shape_kind() == _physlib_shape_type_convex_sweep)
	{
		c_physlib_entity_view *entity = first_root->entity;
		c_physlib_swept_shape *shape = (c_physlib_swept_shape *)contact->first->shape;
		float speed_squared =
			physlib_velocity_length_squared(((c_physlib_rigid_body_view *)entity)->m_motion->m_linear_velocity);
		c_physlib_entity_view *other = second_root->entity;
		if (physlib_contact_try_record_impact((s_component_contact_pair const *)contact, entity, other,
			shape->speed_threshold, shape->speed_threshold - shape->speed_reduction, contact->relative_normal_speed))
		{
			float const inverse_speed = 1.0f / (float)sqrt(speed_squared);
			float const scale = inverse_speed * (shape->speed_threshold - shape->speed_reduction);
			__m128 const scale_scalar = _mm_set_ss(scale);
			s_physlib_vector4 velocity;
			velocity.m_quad = _mm_mul_ps(_mm_shuffle_ps(scale_scalar, scale_scalar, k_shuffle_splat_x),
				((c_physlib_rigid_body_view *)entity)->m_motion->m_linear_velocity.m_quad);
			((s_physlib_body_motion_control *)entity)->physlib_body_set_linear_velocity(velocity);
			// The zero is stored as a word to match the original's code.
			*(long *)&contact->properties->restitution = 0;
		}
	}

	// The second test sees any change to the first body's velocity but gets the original closing speed.
	if (((c_physlib_shape_kind_view *)contact->second->shape)->shape_kind() == _physlib_shape_type_convex_sweep)
	{
		c_physlib_entity_view *entity = second_root->entity;
		c_physlib_swept_shape *shape = (c_physlib_swept_shape *)contact->second->shape;
		float speed_squared =
			physlib_velocity_length_squared(((c_physlib_rigid_body_view *)entity)->m_motion->m_linear_velocity);
		c_physlib_entity_view *other = first_root->entity;
		if (physlib_contact_try_record_impact((s_component_contact_pair const *)contact, entity, other,
			shape->speed_threshold, shape->speed_threshold - shape->speed_reduction, contact->relative_normal_speed))
		{
			float const inverse_speed = 1.0f / (float)sqrt(speed_squared);
			float const scale = inverse_speed * (shape->speed_threshold - shape->speed_reduction);
			__m128 const scale_scalar = _mm_set_ss(scale);
			s_physlib_vector4 velocity;
			velocity.m_quad = _mm_mul_ps(_mm_shuffle_ps(scale_scalar, scale_scalar, k_shuffle_splat_x),
				((c_physlib_rigid_body_view *)entity)->m_motion->m_linear_velocity.m_quad);
			((s_physlib_body_motion_control *)entity)->physlib_body_set_linear_velocity(velocity);
			// The zero is stored as a word to match the original's code.
			*(long *)&contact->properties->restitution = 0;
		}
	}
}
