// @flags /O2 /GL-
// A physics step finds contacts and advances the bodies in active islands. The world defers
// removals while it visits the islands and records timing marks for both passes and their callbacks.
#include "havok_growable_array.h"
#include "havok_timer_marks.h"
#include "havok_reference.h"
#include "havok_world_post_collision.h"
#include "havok_island_step_events.h"
#include "havok_world_post_simulation.h"
#include "game_subsystem_callbacks.h"
#include "layout_checks.h"

class hkBool
{
public:
	hkBool() {}

	char m_bool;
};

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

HAVOK_GROWABLE_ARRAY(s_havok_pending_entity_removals, hkEntity *);

class c_havok_body_group;

class hkWorld
{
public:
	char unknown0[0xf0];
	s_havok_pending_entity_removals pending_removals;

	hkBool entity_world_remove(hkEntity *entity);
	void havok_world_flush_entity_removals();
	void havok_world_deactivate_island(c_havok_body_group *island);
	void havok_world_flush_deactivation_requests();
};

// An entity may already have left its island by the time the world processes its removal.
// Each queued request still owns a reference that the world must release.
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
				// Slot 0 runs the deleting destructor without a null check to match the original's code.
				((c_havok_queued_entity_disposer *)entity)->destroy(1);
			}
		}
	}
	pending_removals.size = 0;
}

class c_havok_world_constraint_removal_view
{
public:
	void havok_world_flush_constraint_removals();
};

class c_havok_island_merger
{
public:
	void havok_world_flush_island_merges();
};

class c_havok_island_collision_detection
{
public:
	void havok_island_detect_collisions(void const *broadphase, void const *input);
};

struct s_havok_post_collision_world;

// The caller supplies the step duration in seconds and its reciprocal.
struct s_havok_step_timing
{
	float delta;
	float inverse_delta_time;
};

struct s_havok_solver_timing;

// The solver uses the duration of one iteration and of the whole step, along with their reciprocals.
struct s_havok_solver_step_times
{
	float scaled_delta;
	float inverse_substep_time;
	float full_step_time;
	float inverse_full_step_time;

	inline void set_from(s_havok_solver_timing const *terms);
};

// Each iteration advances an equal fraction of the step. The world keeps these times at offset 0x170.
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

// Recover the full step times from the substep times. Reading each term through the pointer after the preceding store
// matches the original's code.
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
	float inverse_substep_time;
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

CHECK_SIZE(s_havok_collision_step_state, 0x68);

// The world retains each entity whose lists need compaction until the end of the step.
class c_havok_step_reference
{
public:
	virtual void destroy(unsigned int flags) = 0;

	unsigned short unknown4;
	unsigned short reference_count;
};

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

class c_havok_world_stepper
{
public:
	char unknown0[8];
	c_havok_island_collision_detection **islands;
	long island_count;
	char unknown10[0x24 - 0x10];
	long pending_merge_count;
	char unknown28[0xa0 - 0x28];
	// These two fields hold the sizes of the post-integration and post-collision island listener lists.
	void *integrate_listener;
	char unknowna4[0xac - 0xa4];
	void *island_listener;
	char unknownb0[0xc4 - 0xb0];
	void const *broadphase;
	char unknownc8[0xcc - 0xc8];
	s_havok_step_collision_input const *info;
	char unknownd0[0xf4 - 0xd0];
	long pending_removal_count;
	char unknownf8[0x100 - 0xf8];
	long pending_constraint_removal_count;
	char unknown104[0x10c - 0x104];
	long pending_deactivation_count;
	char unknown110[0x114 - 0x110];
	c_havok_step_reference **pending_compactions;
	long pending_compaction_count;
	char unknown11c[0x12c - 0x11c];
	bool stepping;
	bool collision_pass_running;
	char unknown12e[0x140 - 0x12e];
	// Collision detection fills state. Integration reuses its collision input and updates the
	// timing at the same addresses. Both views put the solver's substep time at 0x170.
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
	bool can_deactivate_islands;

	void havok_world_detect_collisions(s_havok_step_timing const *description);
	void havok_world_integrate_islands(s_havok_step_timing const *description);
	void havok_world_split_disconnected_islands();
};

// The world's island listeners receive each active island and its step timing after collision detection.
// The world processes pending merges and removals before it sends the final post-collision event.
// @retail 0x30fcb0
void c_havok_world_stepper::havok_world_detect_collisions(s_havok_step_timing const *description_)
{
	havok_timer_try_append("LtSimulate");
	{
		// Copy the current query settings and calculate the times for one solver iteration and the full step.
		state.description = *description_;
		s_havok_step_collision_input &base = state;
		base = *info;
		s_havok_collision_step_times &terms = state.terms;
		terms.scaled_delta = description_->delta * terms.iteration_time_fraction;
		terms.inverse_substep_time = description_->inverse_delta_time * terms.solver_iteration_count;
		s_havok_solver_step_times &products = terms.products;
		products.scaled_delta = terms.scaled_delta;
		products.inverse_substep_time = terms.inverse_substep_time;
		products.full_step_time = terms.scaled_delta * terms.solver_iteration_count;
		products.inverse_full_step_time = terms.inverse_substep_time * terms.iteration_time_fraction;
	}
	stepping = true;
	if (pending_merge_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	collision_pass_running = true;
	for (int i = 0; i < island_count; i++)
	{
		islands[i]->havok_island_detect_collisions(broadphase, &input);
		if (island_listener != 0)
		{
			havok_timer_try_append("TtIslandPostCollideCb");
			// The callback runs with collision detection paused, but the world stays locked.
			collision_pass_running = false;
			havok_island_notify_post_collision((s_havok_island_event_world *)this, islands[i], (void *)description_);
			collision_pass_running = true;
			havok_timer_try_append("Et");
		}
	}
	collision_pass_running = false;
	stepping = false;
	if (pending_merge_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	if (pending_removal_count != 0)
	{
		((hkWorld *)this)->havok_world_flush_entity_removals();
	}
	if (pending_constraint_removal_count != 0)
	{
		((c_havok_world_constraint_removal_view *)this)->havok_world_flush_constraint_removals();
	}
	// This last check includes merge requests made during removal.
	if (pending_merge_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	havok_timer_try_append("StPostCollideCB");
	havok_world_notify_post_collision((s_havok_post_collision_world *)this, (void *)description_);
	havok_timer_try_append("lt");
}

// Queued deactivations take effect before the walk. Each remaining active island advances
// or goes to sleep, and the island listeners run in either case.
// World listeners run after the world processes removals and releases the queued references.
// @retail 0x30fef0
void c_havok_world_stepper::havok_world_integrate_islands(s_havok_step_timing const *description_)
{
	havok_timer_try_append("LtSimulate");
	description = *description_;
	terms.scale_by(description_);
	callback_empty();
	if (pending_merge_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	if (pending_deactivation_count != 0)
	{
		((hkWorld *)this)->havok_world_flush_deactivation_requests();
	}
	pending_deactivation_count = 0;
	stepping = true;
	// When an island sleeps, the last active island takes its slot. In reverse order it has already run.
	for (int i = island_count - 1; i >= 0; i--)
	{
		c_havok_island_collision_detection *island = islands[i];
		if (!(can_deactivate_islands &&
			((c_havok_island_deactivation_timers *)island)->havok_island_can_deactivate(&description_->delta).value))
		{
			((c_havok_island_integrator *)island)->havok_island_integrate((s_havok_island_step_input *)&input);
			// Until this island's next sweep, other islands queue new pairs for it.
			((s_havok_island_integration_state *)island)->has_completed_broadphase = false;
		}
		else
		{
			((hkWorld *)this)->havok_world_deactivate_island((c_havok_body_group *)island);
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
		// Changes to the links between bodies can leave several independent groups in one island.
		havok_world_split_disconnected_islands();
	}
	stepping = false;
	if (pending_removal_count != 0)
	{
		((hkWorld *)this)->havok_world_flush_entity_removals();
	}
	if (pending_constraint_removal_count != 0)
	{
		((c_havok_world_constraint_removal_view *)this)->havok_world_flush_constraint_removals();
	}

	// Close gaps in each entity's listener, constraint and action lists before releasing its queued reference.
	for (long k = 0; k < pending_compaction_count; k++)
	{
		((c_havok_entity_list_compactor *)pending_compactions[k])->havok_entity_compact_reference_lists();
		c_havok_step_reference *object = pending_compactions[k];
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
	pending_compaction_count = 0;
	havok_timer_try_append("lt");
	havok_timer_try_append("TtPostSimulateCb");
	havok_world_notify_post_simulation((s_havok_saved_motion_slot *)this, (s_havok_post_simulation_event *)description_);
	havok_timer_try_append("Et");
}
