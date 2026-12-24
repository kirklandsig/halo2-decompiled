// port/compat/game_build_blocks_test.cpp: places where a newer compiler would do something else with the game's source than
// the console's did. Some have a part of their own for the port in the source (#if GAME_BUILD: 1, 5 and 11 among them), the
// others are answered by msvc.h. Each is compiled from the game's own file and compared with what the console's code does.
// game_build_blocks_test.py builds it once for each value of PORT_BLOCK_TEST and each build level, and runs it.
//   1  the Live player's name in a line of text (src/user_interface_text_parser.cpp)
//   2  the physics library's clock keeps its block's size (src/havok_clock_create.cpp)
//   3  so does its object with an empty array (src/havok_array_service_create.cpp)
//   4  so does the pair filter a new physics world makes (src/havok_world_construction.cpp)
//   5  a script's behaviour hands the slot to fill in on to the behaviour below it (src/actor_behavior_x87.cpp)
//   6  the network's shutdown puts two tables back and leaves the rest of the object alone (src/network_memory_dispose.cpp)
//   7  the damage report keeps the damage data's kind (src/damage.cpp)
//   8  a melee hit's kind reaches the damage data (src/unit_object_type.cpp, include/unit_hit.h)
//   9  and the event other machines are told of the hit with (src/object_attachment.cpp)
//  10  a unit's aiming mode decides whether its walking speed is spread out (src/bipeds.cpp)
//  11  a light's kind the source has no case for, as when a level gives way to the next (src/light_shadow_constants.cpp)
// Parts 2 to 4 and 6 are one difference: a newer compiler clears an object made with `new T()`, the console's does not. The
// size of a block is written into it before its constructor runs, and the block is given back with that size.
// Parts 7 to 9 are another: a kind of damage in a byte the console's build calls a bool. The
// console copies such a byte whole; this compiler, unoptimised, copies its lowest bit alone. Part 10 is the same for a
// byte that is only tested: a level's recorded animation puts any number there, and the console tests all of it.
// Part 11 is a third: a switch whose default the source says is never reached. The console's code tests for the first case
// alone, so any other value runs the second; this compiler went on with a distance nobody had set.

#if PORT_BLOCK_TEST == 1
#include "../../src/user_interface_text_parser.cpp"
#elif PORT_BLOCK_TEST == 2
#include "../../src/havok_clock_create.cpp"
#elif PORT_BLOCK_TEST == 3
#include "../../src/havok_array_service_create.cpp"
#elif PORT_BLOCK_TEST == 4
#include "../../src/havok_world_construction.cpp"
#elif PORT_BLOCK_TEST == 5
#include "../../src/actor_behavior_x87.cpp"
#elif PORT_BLOCK_TEST == 6
#include "../../src/network_memory_dispose.cpp"
#elif PORT_BLOCK_TEST == 7
#include "../../src/damage.cpp"
#elif PORT_BLOCK_TEST == 8
#include "../../src/unit_object_type.cpp"
#elif PORT_BLOCK_TEST == 10
#include "../../src/bipeds.cpp"
#elif PORT_BLOCK_TEST == 11
#include "../../src/light_shadow_constants.cpp"
#else
#include "../../src/object_attachment.cpp"
#endif

extern "C" int __cdecl printf(char const *, ...);

static int port_failed;

static void port_check(bool right, char const *what)
{
	printf("%s: %s\n", right ? "ok" : "FAIL", what);
	port_failed += !right;
}

#if PORT_BLOCK_TEST == 1
/* the text the parser hands on to be widened, by address alone: the wrong one cannot be read */
static char const *port_name;
static long port_length;

void ascii_string_to_unicode(const char *source, word *, long maximum_count)
{
	port_name = source;
	port_length = maximum_count;
}

/* the window manager as plain memory, so that its constructor need not run */
char port_window_manager[sizeof(c_window_manager)] __asm__("?g_window_manager@@3Vc_window_manager@@A");

static void port_test(void)
{
	word buffer[k_parse_buffer_length];
	char const *owner = (char const *)&g_window_manager;

	parse_live_ui_driver_gamertag(0xe420, buffer);
	printf("the name is read at %p; the window manager's object starts at %p\n", port_name, owner);
	port_check(port_name == owner + (0x54e438 - 0x54d598), "the name comes from the window manager's own record");
	port_check(port_length == k_parse_buffer_length, "and at most the buffer's length of it");
}

#elif PORT_BLOCK_TEST <= 4
/* the game's allocator, made up: blocks full of 0xcd, each remembered with the size and the tag it was asked for */
c_allocator *g_havok_memory_allocator;

struct s_port_block
{
	unsigned char *start;
	long size, tag;
};
static s_port_block port_blocks[64];
static int port_block_count;
static long port_room[0x4000];
static long port_used;

class c_port_memory : public c_havok_memory_allocator
{
public:
	virtual void *allocate_block(long size, long tag)
	{
		s_port_block &block = port_blocks[port_block_count++];
		block.start = (unsigned char *)port_room + port_used;
		block.size = size;
		block.tag = tag;
		for (long i = 0; i < size; i++)
		{
			block.start[i] = 0xcd;
		}
		port_used += (size + 31) & ~15;
		return block.start;
	}
};

/* what the console's code leaves in the block: its size where the allocation wrote it, and one reference */
static void port_check_block(void *object, long size, long tag, char const *what)
{
	unsigned short *words = (unsigned short *)object;
	int found = 0;

	for (int i = 0; i < port_block_count; i++)
	{
		found += port_blocks[i].start == object && port_blocks[i].size == size && port_blocks[i].tag == tag;
	}
	printf("%s: size %d of %d, %d reference\n", what, words[2], (int)size, words[3]);
	port_check(found == 1, "its block has the console's size and tag");
	port_check(words[2] == size, "the block still knows its size");
	port_check(words[3] == 1, "and is held once");
}
#endif

#if PORT_BLOCK_TEST == 2
static void port_test(void)
{
	port_check_block(havok_processor_clock_create(), 8, 0x13, "the clock");
}

#elif PORT_BLOCK_TEST == 3
static void port_test(void)
{
	c_havok_array_service *object = havok_array_service_make();

	port_check_block(object, 0x14, 0x13, "the object with an empty array");
	port_check(!object->items.data && !object->items.count && object->items.capacity_and_flags == 0x80000000,
		"its array is empty and owns nothing");
}

#elif PORT_BLOCK_TEST == 4
/* what the world's constructor calls in other files, none of it part of the test */
static long port_other[0x40];

c_havok_pair_dispatch_table::c_havok_pair_dispatch_table() {}
c_havok_contact_constraint_factory::c_havok_contact_constraint_factory(void *) {}
s_havok_collision_dispatcher::s_havok_collision_dispatcher(void *entry, c_havok_referenced_object *empty) : c_havok_dispatcher_base(entry) { empty->reference_count++; }
c_havok_simulation_island::c_havok_simulation_island(long) : dirty(false), is_awake(false), successful_check_count(false), can_add_pairs_directly(false) {}
s_havok_world_object_description::s_havok_world_object_description() {}
s_havok_entity_description::s_havok_entity_description() {}
s_havok_body_description::s_havok_body_description() { pairs.capacity_and_flags = 0x80000000; }
c_havok_rigid_body::c_havok_rigid_body(s_havok_body_description const *) {}
void c_havok_pair_factory_setup::havok_world_register_contact_factories() {}
hkEntity *hkWorld::entity_world_insert(hkEntity *entity) { return entity; }
c_havok_world_broadphase *__cdecl havok_axis_sweep_create(long, long, int) { return (c_havok_world_broadphase *)port_other; }

static void port_test(void)
{
	static __m128 room[0x400 / sizeof(__m128)];
	static __m128 description[sizeof(s_havok_world_settings) / sizeof(__m128) + 1];
	c_havok_world *world = ::new (room) c_havok_world(*(s_havok_world_settings *)description, 0x4f4c);

	port_check_block(world->pair_filter, 8, 4, "the world's pair filter");
}

#elif PORT_BLOCK_TEST == 5
/* one actor whose script runs a behaviour of type 0x2b, one of those that write to the slot they are handed */
s_slot_handler *g_actor_behavior_handler_table[k_slot_type_count];
long g_actor_behavior_decision_stamp = 1;
dword g_actor_behavior_state_mask, g_actor_behavior_allowed_types[5];
short g_actor_behavior_result_none = -1, g_actor_behavior_result_continue = -2;
s_record_pool *g_actors;
static long port_actor[sizeof(s_actor_view) / sizeof(long)];
static long port_argument;

static short __stdcall port_evaluate(long, s_slot *, long argument)
{
	port_argument = argument;
	return g_actor_behavior_result_continue;
}

static void port_test(void)
{
	static s_record_pool pool;
	static s_slot_handler handler;
	s_actor_view *actor = (s_actor_view *)port_actor;
	unsigned long seed = 267;
	int wrong = 0;

	g_actors = &pool;
	pool.data = (byte *)actor;
	handler.evaluate_argument = port_evaluate;
	g_actor_behavior_handler_table[0x2b] = &handler;
	g_actor_behavior_allowed_types[0x2b >> 5] = 0xffffffff;
	actor->slots[1].type = 0x2b;
	((s_command_script_behavior_state *)&actor->slots[0])->child_active = true;
	for (int i = 0; i < 100000; i++)
	{
		seed = seed * 1664525 + 1013904223;
		long slot = (long)(i == 0 ? 0 : i == 1 ? 0xffffff00 : seed);

		port_argument = ~slot;
		wrong += actor_behavior_command_script_choose(0, 0, slot) != g_actor_behavior_result_continue || port_argument != slot;
	}
	printf("%d of 100000 slots arrive as another value\n", wrong);
	port_check(!wrong, "the behaviour below gets the slot it is to fill in");
}

#elif PORT_BLOCK_TEST == 6
static unsigned char port_room[0x10000];
char port_network[sizeof(c_lifecycle_network)] __asm__("?g_network_runtime_objects@@3Vc_lifecycle_network@@A");
char port_heap[sizeof(s_network_heap_globals)] __asm__("?g_network_heap@@3Us_network_heap_globals@@A");

void __stdcall network_observer_dispose_connections(void *) {}

static void port_test(void)
{
	int changed = 0;

	for (int i = 0; i < (int)sizeof(port_room); i++)
	{
		port_room[i] = 0xcd;
	}
	g_simulation_distribution = (s_simulation_distribution_dispatchers *)port_room;
	network_memory_dispose();
	for (int i = 0; i < (int)sizeof(port_room); i++)
	{
		changed += port_room[i] != 0xcd && !(i >= 0x2098 && i < 0x209c) && !(i >= 0xa0ac && i < 0xa0b0);
	}
	printf("%d bytes changed beside the two tables\n", changed);
	port_check(*(long *)&port_room[0x2098] != (long)0xcdcdcdcd && *(long *)&port_room[0xa0ac] != (long)0xcdcdcdcd &&
		!g_simulation_distribution, "both tables are put back and the object is let go");
	port_check(!changed, "and nothing else in it changes");
}

#elif PORT_BLOCK_TEST >= 7
/* one object of the pool, of zeros but for what a part sets, and every value a byte can have as the kind */
s_record_pool *g_object_headers;
static long port_object[0x400], port_header[3], port_pool[0x60 / sizeof(long)];
static int port_wrong, port_kind_8, port_kind_3;

static void port_arrived(int kind, int arrived)
{
	port_wrong += arrived != kind;
	if (kind == 8)
	{
		port_kind_8 = arrived;
	}
	if (kind == 3)
	{
		port_kind_3 = arrived;
	}
}

static void port_make_object(void)
{
	port_header[2] = (long)port_object;
	g_object_headers = (s_record_pool *)port_pool;
	g_object_headers->data = (byte *)port_header;
}

static void port_check_kinds(char const *what)
{
	printf("a kind of 8 arrives as %d, a kind of 3 as %d; %d of 256 wrong\n", port_kind_8, port_kind_3, port_wrong);
	port_check(!port_wrong && port_kind_8 == 8 && port_kind_3 == 3, what);
}
#endif

#if PORT_BLOCK_TEST == 7
static void port_test(void)
{
	static s_damage_event data;
	static s_damage_region_accumulator accumulator;
	static s_damage_report report;

	port_make_object();
	((s_damage_object *)port_object)->type = 5; /* neither a unit nor a creature: nobody else is told */
	for (int kind = 0; kind < 256; kind++)
	{
		*((byte *)&data + 0x84) = (byte)kind;
		damage_build_object_report(&data, &accumulator, &report, 0);
		port_arrived(kind, *(byte *)&report);
	}
	port_check_kinds("the report has the damage's kind and its two flags");
}

#elif PORT_BLOCK_TEST == 8
/* the damage a hit on a surface makes, as it is handed on */
static int port_given;

void damage_event_initialize(s_damage_event *data, long)
{
	memset(data, 0, sizeof(*data));
}
void __stdcall object_get_damage_owner(long, s_damage_owner *) {}
short object_find_markers(long, long, s_object_marker *, short, bool)
{
	return 0;
}
void breakable_surface_try_shatter(long, long, s_damage_event *data, long)
{
	port_given = *((byte *)data + 0x84);
}

static void port_test(void)
{
	static s_unit_melee_hit hit;

	port_make_object();
	((s_unit *)port_object)->player_index = NONE; /* no player: nothing to end */
	hit.object_index = NONE;
	for (int kind = 0; kind < 256; kind++)
	{
		*((byte *)&hit + 0x18) = (byte)kind;
		port_given = -1;
		unit_apply_melee_damage(0, 0, &hit);
		port_arrived(kind, port_given);
	}
	port_check_kinds("the damage data has the hit's kind");
}

#elif PORT_BLOCK_TEST == 9
s_network_configuration g_network_configuration; /* an event's time to live is read from it */
static int port_given;

bool simulation_unit_is_local_on_client(long, long)
{
	return true;
}
void __stdcall simulation_event_send_excluding_player(long, long, long, long, long, void const *data, long)
{
	port_given = *((byte const *)data + 0x18);
}

static void port_test(void)
{
	static s_unit_melee_hit hit;

	hit.object_index = NONE;
	for (int kind = 0; kind < 256; kind++)
	{
		*((byte *)&hit + 0x18) = (byte)kind;
		port_given = -1;
		simulation_event_request_melee_damage(0, &hit, 0);
		port_arrived(kind, port_given);
	}
	port_check_kinds("the event has the hit's kind");
}

#elif PORT_BLOCK_TEST == 10
/* one biped of one definition in one physics world, of zeros but for what the way to the speed reads */
s_tag_instance *g_tag_instances;
vector3f *g_real_math_zero_vector3d;
s_record_pool *g_havok_components;
s_physics_globals *g_physics_globals;
static real port_speed;

point3f *object_get_world_position(long, point3f *result)
{
	return result;
}
void unit_get_aim_direction(long, vector3f *) {}
bool biped_is_airborne(long)
{
	return false;
}
real game_get_campaign_modifier(short)
{
	return 0.5f;
}
void character_physics_initialize_movement_input(s_biped_physics_output *, void *, void *, real speed_scale, long, long, void const *, long, bool, bool, bool,
	bool, bool, bool, bool, bool, real, real, vector3f const *, point3f const *, vector3f const *, vector3f const *,
	vector3f const *, vector3f const *, vector3f const *, long)
{
	port_speed = speed_scale;
}
void character_physics_set_ragdoll_input(s_character_physics_component *, s_character_physics_motion_input *, byte, byte) {}

static void port_test(void)
{
	static long definition[0x400], component[0x40], body[0x200], world[0x40], components[0x60 / sizeof(long)];
	static s_havok_component_rigid_body rigid_body;
	static s_tag_instance tag;
	static vector3f zero;
	s_biped *biped = (s_biped *)port_object;
	int const index = 100; /* the spread grows with the unit's own number */
	static s_biped_header headers[index + 1];
	int spread = 0, wrong = 0, wrong_example = 0;

	port_make_object();
	headers[index].biped = biped;
	g_object_headers->data = (byte *)headers;
	tag.bytes = (byte *)definition;
	g_tag_instances = &tag;
	g_real_math_zero_vector3d = &zero;
	g_physics_globals = (s_physics_globals *)world;
	g_havok_components = (s_record_pool *)components;
	g_havok_components->data = (byte *)component;
	((s_havok_component *)component)->rigid_bodies.data = &rigid_body;
	rigid_body.rigid_body = (hkRigidBody *)body;
	rigid_body.rigid_body->m_fixed = true;
	BIPED_DEFINITION(biped)->biped.flags = 1 << 6; /* the kind of biped whose speed is spread */
	biped->control_flags = 1;
	biped->physics_mode = 3; /* the mode with the least to it */
	for (int mode = 0; mode < 256; mode++)
	{
		*((byte *)biped + 0x1bc) = (byte)mode;
		port_speed = 0.0f;
		biped_build_movement_input(index, (s_biped_physics_output *)world);
		spread += port_speed != 1.0f;
		if ((port_speed != 1.0f) != (mode == 0))
		{
			wrong++;
			wrong_example = mode;
		}
	}
	printf("the speed is spread for %d of 256 modes; wrong for %d of them (%d is one)\n", spread, wrong, wrong_example);
	port_check(spread == 1 && !wrong, "the speed is spread for mode 0 alone");
}
#elif PORT_BLOCK_TEST == 11
s_reset_storage g_reset_storage;
s_render_view_storage g_render_view_storage;
s_render_source_storage g_render_source_storage;
s_texture_stage_storage g_texture_stage_storage;
real g_shadow_map_vertex_constants[36];
static int port_unreached;

void texture_stages_apply(void) {}
void render_target_set_size(long, dword, dword) {}
long real_ceiled_to_long(real value) { return (long)value; }
extern "C" void __cdecl port_assume_reached(const char *, int, const char *) { port_unreached++; }

/* what an earlier call leaves on the stack, where a value that is never set would come from */
static __declspec(noinline) real port_fill_stack(real value)
{
	real volatile words[512];
	for (int i = 0; i < 512; i++)
		words[i] = value;
	return words[511];
}

static void port_test(void)
{
	/* a light that looks along (0.25, 0.5, -0.75), 8 far, with an offset of 3 */
	static real source[0x20], shape[0x20], definition[0x40];
	static short const kinds[] = { 1, 2, 0, 3, -1, 256 };
	real of_kind_2[36];

	source[0x28 / 4] = 0.25f; source[0x2c / 4] = 0.5f; source[0x30 / 4] = -0.75f;
	shape[0x04 / 4] = 2.0f; shape[0x08 / 4] = 1.0f; shape[0x0c / 4] = 1.0f; shape[0x28 / 4] = 3.0f; shape[0x64 / 4] = 8.0f;
	definition[0x10 / 4] = 1.0f;
	g_reset_storage.shadow_resolution_scale = 1.0f;
	for (int i = 0; i < (int)(sizeof(kinds) / sizeof(kinds[0])); i++)
	{
		int differ = 0;

		*(short *)((byte *)definition + 0x8e) = kinds[i];
		memset(g_shadow_map_vertex_constants, 0, sizeof(g_shadow_map_vertex_constants));
		port_fill_stack(1.0e10f);
		light_shadow_set_constants((byte const *)source, (byte const *)shape, (byte const *)definition);
		if (kinds[i] == 2)
			memcpy(of_kind_2, g_shadow_map_vertex_constants, sizeof(of_kind_2));
		for (int j = 0; j < 36 && i > 1; j++)
			differ += g_shadow_map_vertex_constants[j] != of_kind_2[j];
		printf("kind %d: the depth row is %g %g %g %g; %d of the 36 numbers are not kind 2's\n", kinds[i], g_shadow_map_vertex_constants[0],
			g_shadow_map_vertex_constants[1], g_shadow_map_vertex_constants[2], g_shadow_map_vertex_constants[3], differ);
		port_check(g_shadow_map_vertex_constants[0] == 0.25f / 8.0f && g_shadow_map_vertex_constants[1] == 0.5f / 8.0f && g_shadow_map_vertex_constants[2] == -0.75f / 8.0f &&
			g_shadow_map_vertex_constants[3] == (kinds[i] == 1 ? -3.0f / 8.0f : 0.0f) && !differ,
			kinds[i] == 1 ? "kind 1 has the offset" : "any other has none");
	}
	port_check(!port_unreached, "no place is reached that the source says is not");
}
#endif

extern "C" int __cdecl main(void)
{
#if PORT_BLOCK_TEST >= 2 && PORT_BLOCK_TEST <= 4
	c_port_memory memory; /* a global's constructor would not run in this build */

	g_havok_memory_allocator = (c_allocator *)&memory;
#endif
	port_test();
	return port_failed != 0;
}
