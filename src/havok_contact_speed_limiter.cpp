// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object that listens to a world
// through two interfaces, and detaches both from the world when the world
// lets it go or when it is destroyed; through one of them it slows bodies
// down on contacts the game asks it to.
#include "havok_referenced_objects.h"
#include "boundary_overlap_listener.h"
#include "havok_components.h"
#include <math.h>
#include <xmmintrin.h>

bool __cdecl havok_object_is_cache_resident(long value);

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
	void havok_world_add_destruction_listener(void *arg_0);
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
	// a contact between two bodies
	virtual void havok_contact_slow_swept_bodies(void *contact) {}
	// retail's slot (0x412278) is callback_ignore_argument, `ret 4`: the world's contact-removed
	// event (havok_world_notify_contact_removed) passes one argument
	virtual void slot_1(void *) {}
	// Trivial folded default; canonical callback_ignore_argument is marked in src/game_engine_defaults.cpp.
	virtual void slot_2(void *) {}
};

typedef c_havok_world_removal_listener c_havok_world_release_listener;

struct s_havok_contact_listener_block;
void __cdecl havok_contact_listener_free_block(s_havok_contact_listener_block *object);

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

// @retail 0x2da9f0
void c_havok_contact_speed_limiter::slot4(void *world_)
{
	((c_havok_world_listener_list *)world)->detach(static_cast<c_havok_world_release_listener *>(this));
	((c_havok_world_contact_unsubscription *)world)->havok_world_remove_contact_listener((c_havok_world_contact_listener *)static_cast<c_havok_contact_event_listener *>(this));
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
			((c_havok_listener_deletion_view *)object)->destroy(1);
		}
	}
}

// attaches itself to the world through both interfaces
// @retail 0x2dacf0
c_havok_contact_speed_limiter::c_havok_contact_speed_limiter(void *world_)
{
	world = world_;
	((c_havok_boundary_world_view *)world_)->havok_world_add_destruction_listener(static_cast<c_havok_world_release_listener *>(this));
	((c_havok_world_contact_subscription *)world_)->havok_world_add_contact_listener(static_cast<c_havok_contact_event_listener *>(this));
}

// Creates the listener that slows swept bodies down on contacts and attaches it to the world.
// @retail 0x2dad80 deleting c_havok_contact_speed_limiter

// makes a new listener on the world
// @retail 0x2dadb0
void __cdecl havok_contact_speed_limiter_create(hkWorld *arg_0)
{
	new c_havok_contact_speed_limiter(arg_0);
}

// Slows bodies with a swept shape down on the contacts that the game picks.
// @retail 0x2dace0 adjustor c_havok_contact_speed_limiter 0xc

// Slows bodies with a swept shape down on the contacts that the game picks.
// @retail 0x2daa60
c_havok_contact_speed_limiter::~c_havok_contact_speed_limiter()
{
	if (world)
	{
		((c_havok_world_listener_list *)world)->detach(static_cast<c_havok_world_release_listener *>(this));
		((c_havok_world_contact_unsubscription *)world)->havok_world_remove_contact_listener((c_havok_world_contact_listener *)static_cast<c_havok_contact_event_listener *>(this));
	}
}

// the world's collision filter (game code): slot 1 says whether two
// collidables may collide
class c_havok_collision_pair_filter
{
public:
	virtual void slot_0() {}
	virtual hkBool slot_1(void const *first, void const *second) { return hkBool(); }
};

// the world as 0x30c190 sees it
class c_havok_body_pair_filter;
class c_havok_collision_world_view
{
public:
	c_havok_body_pair_filter *filter();
};

// a collidable's shape: slot 5 says its kind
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

// a collidable, held by its parent when it is part of another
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

// a contact the world reports: its two collidables
struct s_havok_contact_event
{
	char unknown0[8];
	s_havok_contact_collidable *first;
	s_havok_contact_collidable *second;
	char unknown10[0x18 - 0x10];
	s_havok_new_contact_state *state;
	float closing_speed;
};

struct s_component_contact_pair;
// whether the game slows the moving entity on this contact (game code)
bool __cdecl havok_contact_try_record_impact(s_component_contact_pair const *pair, hkEntity *moving,
	hkEntity *opposing, real limit, real reduction, real approach);

// sets a rigid body's linear velocity (game code)
struct s_havok_body_motion_control : hkRigidBody
{
	void havok_body_set_linear_velocity(hkVector4 const &arg_0);
};

// the squared length of a vector's first three components
static __forceinline float havok_velocity_length_squared(hkVector4 const &vector)
{
	__m128 const squares = _mm_mul_ps(vector.m_quad, vector.m_quad);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
	return result;
}

// on a contact the filter lets through, a body whose shape is of kind 0x17
// gets its speed set to its shape's two values' difference, when the game
// asks for it
// @retail 0x2daae0
void c_havok_contact_speed_limiter::havok_contact_slow_swept_bodies(void *contact_)
{
	s_havok_contact_event *contact = (s_havok_contact_event *)contact_;
	s_havok_contact_collidable *first = contact->first;
	while (first->parent)
	{
		first = first->parent;
	}
	s_havok_contact_collidable *second = contact->second;
	while (second->parent)
	{
		second = second->parent;
	}
	if (((c_havok_collision_world_view *)world)->filter() == 0)
	{
		return;
	}
	if (!((c_havok_collision_pair_filter *)((c_havok_collision_world_view *)world)->filter())->slot_1(first, second).m_bool)
	{
		return;
	}
	if (contact->first->shape->slot_5() == 0x17)
	{
		hkEntity *entity = first->entity;
		c_havok_sweep_distance_shape *shape = contact->first->shape;
		float speed_squared = havok_velocity_length_squared(((hkRigidBody *)entity)->m_motion->m_linear_velocity);
		hkEntity *other = second->entity;
		if (havok_contact_try_record_impact((s_component_contact_pair const *)contact, entity, other,
			shape->speed_limit, shape->speed_limit - shape->speed_margin, contact->closing_speed))
		{
			float const inverse = 1.0f / (float)sqrt(speed_squared);
			float const scale = inverse * (shape->speed_limit - shape->speed_margin);
			__m128 const single = _mm_set_ss(scale);
			hkVector4 velocity;
			velocity.m_quad = _mm_mul_ps(_mm_shuffle_ps(single, single, 0), ((hkRigidBody *)entity)->m_motion->m_linear_velocity.m_quad);
			((s_havok_body_motion_control *)entity)->havok_body_set_linear_velocity(velocity);
			contact->state->restitution = 0;
		}
	}
	if (contact->second->shape->slot_5() == 0x17)
	{
		hkEntity *entity = second->entity;
		c_havok_sweep_distance_shape *shape = contact->second->shape;
		float speed_squared = havok_velocity_length_squared(((hkRigidBody *)entity)->m_motion->m_linear_velocity);
		hkEntity *other = first->entity;
		if (havok_contact_try_record_impact((s_component_contact_pair const *)contact, entity, other,
			shape->speed_limit, shape->speed_limit - shape->speed_margin, contact->closing_speed))
		{
			float const inverse = 1.0f / (float)sqrt(speed_squared);
			float const scale = inverse * (shape->speed_limit - shape->speed_margin);
			__m128 const single = _mm_set_ss(scale);
			hkVector4 velocity;
			velocity.m_quad = _mm_mul_ps(_mm_shuffle_ps(single, single, 0), ((hkRigidBody *)entity)->m_motion->m_linear_velocity.m_quad);
			((s_havok_body_motion_control *)entity)->havok_body_set_linear_velocity(velocity);
			contact->state->restitution = 0;
		}
	}
}
