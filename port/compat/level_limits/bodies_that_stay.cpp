// Tests that the game stops looking for bodies to remove when too few may go. With 850 bodies in the physics world it
// lets some go before it takes another, until 846 are left. A level can have more that nobody may take away. Here crates
// may go, and objects of the machine kind must stay. The console repeats a search that found nothing, without end.
// In a network game the host controls the crates. The game only rebuilds its copy of one, which makes no room. The port
// stops after 32 of those.

#include "../../../src/havok_world.cpp"
#include "../network_limits/limits.h"

enum { LIMIT = 850, LEFT = k_havok_world_entity_eviction_target, OBJECTS = LIMIT + 50, REBUILDS_WITHOUT_PROGRESS = 32 };

struct s_test_body
{
	hkEntity entity;
	byte more[sizeof(c_havok_entity_list_compactor) - sizeof(hkEntity)];
	s_havok_entity_property component;
};

/* Each object has one body, whose component has the object's number. */
s_record_pool *g_object_headers, *g_havok_components;
s_tag_header_globals *g_globals_tag;
static s_physics_object_header headers[OBJECTS];
static s_havok_component *components;
static s_test_body bodies[OBJECTS];
static hkEntity *entities[OBJECTS];
static c_havok_body_group island, fixed;
static long notes, rebuilt;
static bool copies;

void port_game_note(char const *) { notes++; }
bool __fastcall simulation_object_is_client_copy(long) { return copies; }
void __fastcall havok_component_remove_from_world(s_havok_component *component)
{
	component->is_in_world = false;
	for (long i = 0; i < island.m_entity_count; i++)
	{
		if (entities[i] == &bodies[component - components].entity)
			entities[i] = entities[--island.m_entity_count];
	}
	g_havok_world_entity_count--;
}
void __fastcall havok_component_add_to_world(s_havok_component *component)
{
	component->is_in_world = true;
	/* what havok_world_add_entity does */
	if (g_havok_world_entity_count >= LIMIT)
		havok_enforce_entity_limit(component - components);
	g_havok_world_entity_count++;
	entities[island.m_entity_count++] = &bodies[component - components].entity;
	rebuilt++;
}
void __stdcall havok_component_release_bodies(s_havok_component *) {}
void __fastcall havok_component_build_for_object(long) {}
void __fastcall havok_component_delete(long) {}
void __stdcall object_request_deletion(long) {}
void __fastcall havok_recover_pending_islands() {}
void __fastcall havok_memory_relieve_pressure(void) {}

/* Fill the world with count bodies and try to make room for another body.
   The first crates bodies belong to crates. The rest belong to machines.
   Return the number of bodies left, even if none can go. */
static long left_of(long count, long crates)
{
	for (long i = 0; i < count; i++)
	{
		headers[i].flags = k_object_header_active;
		headers[i].type = i < crates ? _object_kind_crate : _object_kind_machine;
		headers[i].object->havok_component_index = i;
		components[i].object_index = i;
		components[i].is_in_world = true;
		bodies[i].component.key = HAVOK_PROPERTY_COMPONENT_INDEX;
		bodies[i].component.value.m_data = i;
		bodies[i].entity.m_properties = &bodies[i].component;
		bodies[i].entity.m_property_count = 1;
		entities[i] = &bodies[i].entity;
	}
	island.m_entities = entities;
	g_havok_world_entity_count = island.m_entity_count = count;
	notes = rebuilt = 0;
	havok_enforce_entity_limit(NONE);
	return g_havok_world_entity_count;
}

static void port_test(void)
{
	static s_record_pool object_pool, component_pool;
	static c_havok_body_group *active[1] = { &island };
	// The test supplies just the lists without constructing the world's collision system.
	static __m128 storage[sizeof(c_havok_world) / sizeof(__m128)];
	c_havok_world &world = *(c_havok_world *)storage;
	static s_tag_header_globals globals;
	static s_physics_effect_globals effect;

	limit_seconds(20);
	components = (s_havok_component *)memory_before_a_wall(OBJECTS * sizeof(s_havok_component));
	object_pool.data = (byte *)headers;
	component_pool.data = (byte *)components;
	g_object_headers = &object_pool;
	g_havok_components = &component_pool;
	for (long i = 0; i < OBJECTS; i++)
		headers[i].object = (s_physics_object *)memory_before_a_wall(sizeof(s_object_common_datum));
	world.active_islands.data = active;
	world.active_islands.size = 1;
	world.fixed_island_bodies = &fixed;
	g_physics_simulation_world = (hkWorld *)&world;
	effect.effect_index = NONE;
	globals.physics_effect = &effect;
	g_globals_tag = &globals;

	limit_check(left_of(LIMIT, 10) == LEFT && notes == 0, "with ten crates among 850 bodies the game lets four go");
	limit_check(left_of(LIMIT, 4) == LEFT && notes == 0, "with four it lets all of them go");
	limit_check(left_of(LIMIT, 2) == LIMIT - 2 && notes == 1, "with two it goes on without them, and says so");
	limit_check(left_of(LIMIT, 0) == LIMIT && notes == 1, "with none all bodies stay");
	limit_check(left_of(LIMIT + 40, 10) == LIMIT + 30 && notes == 1, "with 40 bodies more the ten go");
	limit_check(left_of(LIMIT, 10) == LEFT && notes == 0, "a level after that is as the first");

	copies = true;
	limit_check(left_of(LIMIT, 10) == LIMIT && notes == 1, "crates of another machine stay");
	limit_check(rebuilt == REBUILDS_WITHOUT_PROGRESS, "they are rebuilt, but not for ever");
	limit_check(left_of(LIMIT + 40, 10) == LIMIT + 40 && rebuilt == REBUILDS_WITHOUT_PROGRESS,
		"so it is with 40 bodies more");
}
