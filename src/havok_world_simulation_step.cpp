// @flags /O2 /GL-
// Havok (third-party physics library): a world flushes its list of entities
// waiting to be removed: each one still in an island is removed, and the list
// drops its reference to each; and the collision and integration parts of a
// world's step.
#include "havok_growable_array.h"
#include "havok_timer_marks.h"

class hkBool
{
public:
	hkBool() {}

	char m_bool;
};

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_queued_entity_disposer
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

class hkEntity
{
public:
	unsigned short unknown0[3];
	unsigned short reference_count;
	char unknown8[0x44 - 8];
	void *island;
};

ELEMENTS_2D91D0(s_havok_pending_entity_removals, hkEntity *);

class c_havok_body_group;

class hkWorld
{
public:
	char unknown0[0xf0];
	s_havok_pending_entity_removals pending_removals;

	hkBool entity_world_remove(hkEntity *entity);
	void havok_world_flush_entity_removals();
	void world_island_discard(c_havok_body_group *island);
	void havok_world_flush_deactivation_requests();
};

// Removes queued entities that still belong to an island and releases every reference held by the queue.
// @retail 0x30fc30
void hkWorld::havok_world_flush_entity_removals()
{
	for (long i = 0; i < pending_removals.size; i++)
	{
		hkEntity *entity = pending_removals.data[i];
		if (entity->island != 0)
		{
			entity_world_remove(entity);
		}
		entity = pending_removals.data[i];
		entity->reference_count--;
		if (entity->reference_count == 0)
		{
			if (havok_object_is_cache_resident((long)entity))
			{
				entity->reference_count = 1;
			}
			else
			{
				// the deleting destructor, first in the vtable, without the
				// null test `delete` adds
				((c_havok_queued_entity_disposer *)entity)->destroy(1);
			}
		}
	}
	pending_removals.size = 0;
}

// the parts of a world's step run by other classes' code
class c_havok_component_removal_view
{
public:
	void havok_world_flush_constraint_removals();
};

class c_havok_island_merger
{
public:
	void havok_world_flush_island_merges();
};

class c_havok_island_narrow_phase
{
public:
	void havok_island_detect_collisions(void const *step, void const *input);
};

struct s_havok_post_collision_world;
struct s_havok_island_event_world;
void __cdecl havok_world_notify_post_collision(s_havok_post_collision_world *world, void *value);
void __cdecl havok_island_notify_post_collision(s_havok_island_event_world *world, void *first, void *second);

// a step's length and a second term, from the caller
struct s_havok_step_timing
{
	float delta;
	float inverse_delta_time;
};

struct s_havok_solver_timing;

// the terms a step's terms give: their two scaled terms and two products
struct s_havok_solver_step_times
{
	float scaled_delta;
	float inverse_substep_time;
	float full_step_time;
	float inverse_full_step_time;

	inline void set_from(s_havok_solver_timing const *terms);
};

// the terms a step works out from its length (at 0x170 in the world)
struct s_havok_solver_timing
{
	float scaled_delta;
	float inverse_substep_time;
	char unknown8[0xc - 8];
	long solver_iteration_count;
	float iteration_time_fraction;
	char unknown14[0x28 - 0x14];
	s_havok_solver_step_times products;

	void scale_by(s_havok_step_timing const *description)
	{
		scaled_delta = description->delta * iteration_time_fraction;
		inverse_substep_time = solver_iteration_count * description->inverse_delta_time;
		products.set_from(this);
	}
};

// the two scaled terms, and each multiplied by the other term's factor (read
// through the terms' pointer, so after each store)
inline void s_havok_solver_step_times::set_from(s_havok_solver_timing const *terms)
{
	scaled_delta = terms->scaled_delta;
	inverse_substep_time = terms->inverse_substep_time;
	full_step_time = terms->solver_iteration_count * terms->scaled_delta;
	inverse_full_step_time = terms->iteration_time_fraction * terms->inverse_substep_time;
}
struct s_havok_step_collision_input
{
	void *field_0;
	void *field_4;
	float field_8;
	void *field_c;
};

struct s_havok_collision_step_times
{
	char unknown0[0x18];
	float scaled_delta;
	float scaled_field_4;
	char unknown20[4];
	long solver_iteration_count;
	float iteration_time_fraction;
	char unknown2c[0x14];
	s_havok_solver_step_times products;
};

struct s_havok_collision_step_state : s_havok_step_collision_input
{
	s_havok_step_timing description;
	s_havok_collision_step_times terms;
};

typedef char assert_step_size[(sizeof(s_havok_collision_step_state) == 0x68) ? 1 : -1];

// an object the world holds a reference to until the step's end
class c_havok_step_reference
{
public:
	virtual void destroy(unsigned int flags) = 0;

	unsigned short unknown4;
	unsigned short reference_count;
};

// an island as the integration sees it
struct s_havok_island_integration_state
{
	char unknown0[0x30];
	bool has_completed_broadphase;
};

struct s_havok_deactivation_vote
{
	char value;

	s_havok_deactivation_vote() {}
	s_havok_deactivation_vote(bool value_) : value((char)value_) {}
};

class c_havok_island_deactivation_timers
{
public:
	s_havok_deactivation_vote havok_island_can_deactivate(float const *step);
};

struct s_havok_island_step_input;
class c_havok_island_integrator
{
public:
	void havok_island_integrate(s_havok_island_step_input *step);
};

class c_havok_entity_list_compactor
{
public:
	void havok_entity_compact_reference_lists();
};

struct s_havok_saved_motion_slot;
struct s_havok_post_simulation_event;
void __cdecl havok_world_notify_post_simulation(s_havok_saved_motion_slot *source, s_havok_post_simulation_event *event);
void __cdecl havok_island_notify_post_integration(s_havok_island_event_world *world, void *first, void *second);
void callback_empty();

// a world seen as the object that runs a step
class c_havok_world_stepper
{
public:
	char unknown0[8];
	c_havok_island_narrow_phase **islands;
	long island_count;
	char unknown10[0x24 - 0x10];
	long pending_count;
	char unknown28[0xa0 - 0x28];
	void *integrate_listener;
	char unknowna4[0xac - 0xa4];
	void *island_listener;
	char unknownb0[0xc4 - 0xb0];
	void const *step;
	char unknownc8[0xcc - 0xc8];
	s_havok_step_collision_input const *info;
	char unknownd0[0xf4 - 0xd0];
	long pending_removal_count;
	char unknownf8[0x100 - 0xf8];
	long collected_count;
	char unknown104[0x10c - 0x104];
	long integrated_count;
	char unknown110[0x114 - 0x110];
	c_havok_step_reference **released;
	long released_count;
	char unknown11c[0x12c - 0x11c];
	bool stepping;
	bool collision_pass_running;
	char unknown12e[0x140 - 0x12e];
	// Both step methods use this storage through their respective views.
	union
	{
		s_havok_collision_step_state state;
		struct
		{
			s_havok_step_collision_input input;
			s_havok_step_timing description;
			char unknown158[0x170 - 0x158];
			s_havok_solver_timing terms;
		};
	};
	char unknown1a8[0x23c - 0x1a8];
	bool uses_separate_islands;
	// islands may be discarded after integrating
	bool can_deactivate_islands;

	void function_30fcb0(s_havok_step_timing const *description);
	void havok_world_integrate_islands(s_havok_step_timing const *description);
	void havok_world_split_disconnected_islands();
};

// runs the collision part of a world's step: the step's terms set from the
// description, each island's contacts worked out and the island listeners
// told, the pending removals and other work flushed, and the post-collide
// listeners told; marked in the timing stream throughout
// @retail 0x30fcb0
void c_havok_world_stepper::function_30fcb0(s_havok_step_timing const *description_)
{
	havok_timer_try_append("LtSimulate");
	{
		state.description = *description_;
		s_havok_step_collision_input &base = state;
		base = *info;
		s_havok_collision_step_times &terms = state.terms;
		terms.scaled_delta = description_->delta * terms.iteration_time_fraction;
		terms.scaled_field_4 = description_->inverse_delta_time * terms.solver_iteration_count;
		s_havok_solver_step_times &products = terms.products;
		products.scaled_delta = terms.scaled_delta;
		products.inverse_substep_time = terms.scaled_field_4;
		products.full_step_time = terms.scaled_delta * terms.solver_iteration_count;
		products.inverse_full_step_time = terms.scaled_field_4 * terms.iteration_time_fraction;
	}
	stepping = true;
	if (pending_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	collision_pass_running = true;
	for (int i = 0; i < island_count; i++)
	{
		islands[i]->havok_island_detect_collisions(step, &input);
		if (island_listener != 0)
		{
			havok_timer_try_append("TtIslandPostCollideCb");
			collision_pass_running = false;
			havok_island_notify_post_collision((s_havok_island_event_world *)this, islands[i], (void *)description_);
			collision_pass_running = true;
			havok_timer_try_append("Et");
		}
	}
	collision_pass_running = false;
	stepping = false;
	if (pending_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	if (pending_removal_count != 0)
	{
		((hkWorld *)this)->havok_world_flush_entity_removals();
	}
	if (collected_count != 0)
	{
		((c_havok_component_removal_view *)this)->havok_world_flush_constraint_removals();
	}
	if (pending_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	havok_timer_try_append("StPostCollideCB");
	havok_world_notify_post_collision((s_havok_post_collision_world *)this, (void *)description_);
	havok_timer_try_append("lt");
}

// runs the integration part of a world's step: the step's terms set from the
// description, each island integrated (or discarded when it asks to be) and
// the post-integrate listeners told, pending work flushed, the references
// held until the step's end dropped, and the post-simulate listeners told;
// marked in the timing stream throughout
// @retail 0x30fef0
void c_havok_world_stepper::havok_world_integrate_islands(s_havok_step_timing const *description_)
{
	havok_timer_try_append("LtSimulate");
	description = *description_;
	terms.scale_by(description_);
	callback_empty();
	if (pending_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	if (integrated_count != 0)
	{
		((hkWorld *)this)->havok_world_flush_deactivation_requests();
	}
	integrated_count = 0;
	stepping = true;
	for (int i = island_count - 1; i >= 0; i--)
	{
		c_havok_island_narrow_phase *island = islands[i];
		if (!(can_deactivate_islands && ((c_havok_island_deactivation_timers *)island)->havok_island_can_deactivate(&description_->delta).value))
		{
			((c_havok_island_integrator *)island)->havok_island_integrate((s_havok_island_step_input *)&input);
			((s_havok_island_integration_state *)island)->has_completed_broadphase = false;
		}
		else
		{
			((hkWorld *)this)->world_island_discard((c_havok_body_group *)island);
		}
		if (integrate_listener != 0)
		{
			havok_timer_try_append("TtPostIntegrateCb");
			havok_island_notify_post_integration((s_havok_island_event_world *)this, island, (void *)description_);
			havok_timer_try_append("Et");
		}
	}
	if (uses_separate_islands)
	{
		havok_world_split_disconnected_islands();
	}
	stepping = false;
	if (pending_removal_count != 0)
	{
		((hkWorld *)this)->havok_world_flush_entity_removals();
	}
	if (collected_count != 0)
	{
		((c_havok_component_removal_view *)this)->havok_world_flush_constraint_removals();
	}
	for (long k = 0; k < released_count; k++)
	{
		((c_havok_entity_list_compactor *)released[k])->havok_entity_compact_reference_lists();
		c_havok_step_reference *object = released[k];
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (havok_object_is_cache_resident((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				object->destroy(1);
			}
		}
	}
	released_count = 0;
	havok_timer_try_append("lt");
	havok_timer_try_append("TtPostSimulateCb");
	havok_world_notify_post_simulation((s_havok_saved_motion_slot *)this, (s_havok_post_simulation_event *)description_);
	havok_timer_try_append("Et");
}
