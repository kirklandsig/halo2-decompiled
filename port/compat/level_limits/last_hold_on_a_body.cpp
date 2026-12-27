// Tests that the game checks whether a body still sleeps before it releases the reference it holds for the physics
// step. The console releases the reference first. If it is the last reference, the body is already gone when the
// console asks.

#include "../../../src/havok_world_step.cpp"
#include "../network_limits/limits.h"

/* Each step queues one body. Its record must outlive it so we can check the order of calls after destruction. */
static struct
{
	void const *body;
	bool awake, gone, invalid_call, updated;
} step_result;

class c_test_body : public c_havok_reference_counted
{
public:
	virtual ~c_test_body() { step_result.gone = true; }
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

/* Record a call on the wrong body or after the last hold was released. */
static void check_body(void const *body)
{
	step_result.invalid_call |= body != step_result.body || step_result.gone;
}

hkBool hkRigidBody::body_is_simulating(void) const
{
	hkBool result;

	check_body(this);
	result.m_bool = step_result.awake;
	return result;
}
void __fastcall havok_entity_request_late_update(hkEntity const *entity)
{
	check_body(entity);
	step_result.updated = true;
}

/* Ends a step in which the body falls asleep. Returns true if the game makes no call on the body after
   destruction, requests an update exactly when the body still sleeps, and destroys it exactly when
   the step holds the last reference. */
static bool step_handles_body_correctly(c_test_body *body, short holds, bool awake)
{
	static c_havok_reference_counted *bodies[1];

	bodies[0] = body;
	body->reference_count = holds;
	step_result = { body, awake, false, false, false };
	queue.retained_entities = bodies;
	queue.retained_entity_count = 1;
	queue.last_released_index = NONE;
	havok_world_step();
	return !step_result.invalid_call && step_result.updated == !awake && step_result.gone == (holds == 1);
}

static void port_test(void)
{
	static s_game_time_globals time;
	static s_havok_world_islands world;
	alignas(c_test_body) static byte room[4][sizeof(c_test_body)];

	time.seconds_per_tick = 1.0f / 30.0f;
	g_game_time_globals = &time;
	g_physics_simulation_world = (hkWorld *)&world;
	g_havok_component_listener = (byte *)&queue;

	limit_check(step_handles_body_correctly(::new (room[0]) c_test_body(), 2, false),
		"a sleeping body that something else holds is updated");
	limit_check(step_handles_body_correctly(::new (room[1]) c_test_body(), 2, true), "one that woke again is not");
	limit_check(step_handles_body_correctly(::new (room[2]) c_test_body(), 1, false),
		"one that nothing else holds is asked before it goes");
	limit_check(step_handles_body_correctly(::new (room[3]) c_test_body(), 1, true), "also if it woke again");
}
