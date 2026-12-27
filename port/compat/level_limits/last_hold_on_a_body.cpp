// The bodies that fall asleep during a step of the physics world. The game holds on to each until the step is over, gives
// the hold back, and asks the body whether it still sleeps. When nobody else holds it by then, it has to be asked before.

#include "../../../src/havok_world_step.cpp"
#include "../network_limits/limits.h"

/* A body that counts what happens to it. */
class c_test_body : public c_havok_reference_counted
{
public:
	bool gone, awake, asked_when_gone, updated;
	virtual ~c_test_body() { gone = true; }
	void operator delete(void *) {}
};

hkWorld *g_physics_simulation_world;
long g_havok_world_entity_count;
short g_havok_entity_iteration_depth;
byte *g_havok_component_listener;
s_game_time_globals *g_game_time_globals;
static s_havok_step_body_queue queue;

bool __cdecl havok_object_is_cache_resident(long) { return false; }
void __cdecl havok_set_tree_agent_reuse(s_havok_tree_reuse_flag) {}
void c_havok_world_stepper::havok_world_simulate_step(s_havok_step_timing const *) {}
void __fastcall havok_memory_relieve_pressure(void) {}
void __fastcall havok_recover_pending_islands() {}
void __fastcall havok_trim_crowded_islands() {}
void __fastcall havok_release_queued_entities(s_havok_entity_release_queue *) {}
bool __fastcall havok_island_entity_iterator_next(s_havok_island_entity_iterator *) { return false; }
hkBool hkRigidBody::body_is_simulating(void) const
{
	c_test_body *body = (c_test_body *)this;
	hkBool result;

	body->asked_when_gone |= body->gone;
	result.m_bool = body->awake;
	return result;
}
void __fastcall havok_entity_request_late_update(hkEntity const *entity)
{
	c_test_body *body = (c_test_body *)entity;

	body->asked_when_gone |= body->gone;
	body->updated = true;
}

/* Ends a step in which the body falls asleep. Returns true if the game makes no call on the body after
   destruction, requests an update exactly when the body still sleeps, and destroys it exactly when
   the step holds the last reference. */
static bool step_asks(c_test_body *body, short holds, bool awake)
{
	static c_havok_reference_counted *bodies[1];

	bodies[0] = body;
	body->reference_count = holds;
	body->awake = awake;
	queue.retained_entities = bodies;
	queue.retained_entity_count = 1;
	queue.last_released_index = NONE;
	havok_world_step();
	return !body->asked_when_gone && body->updated == !awake && body->gone == (holds == 1);
}

static void port_test(void)
{
	static s_game_time_globals time;
	static s_havok_world_islands world;
	static long room[4][8];

	time.seconds_per_tick = 1.0f / 30.0f;
	g_game_time_globals = &time;
	g_physics_simulation_world = (hkWorld *)&world;
	g_havok_component_listener = (byte *)&queue;

	limit_check(step_asks(::new (room[0]) c_test_body(), 2, false), "a sleeping body that something else holds is updated");
	limit_check(step_asks(::new (room[1]) c_test_body(), 2, true), "one that woke again is not");
	limit_check(step_asks(::new (room[2]) c_test_body(), 1, false), "one that nothing else holds is asked before it goes");
	limit_check(step_asks(::new (room[3]) c_test_body(), 1, true), "also if it woke again");
}
