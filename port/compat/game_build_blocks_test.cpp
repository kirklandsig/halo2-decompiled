// port/compat/game_build_blocks_test.cpp: places where a newer compiler would do something else with the game's source than
// the console's did. Some have a part of their own for the port in the source (#if GAME_BUILD: 1, 5 and 11 among them), the
// others are answered by msvc.h. Each is compiled from the game's own file and compared with what the console's code does.
// game_build_blocks_test.py builds it once for each value of PORT_BLOCK_TEST and each build level, and runs it.
//   1  the Live player's name in a line of text (src/user_interface_text_parser.cpp)
//   2  the physics library's clock keeps its block's size (src/havok_clock_create.cpp)
//   3  so does its object with an empty array (src/havok_array_service_create.cpp)
//   4  so does the pair filter a new physics world makes (src/havok_world_construction.cpp)
//   5  a script's behaviour hands the slot to fill in on to the behaviour below it (src/actor_behavior_command_script.cpp)
//   6  the network's shutdown puts two tables back and leaves the rest of the object alone (src/network_memory_dispose.cpp)
//   7  the damage report keeps the damage data's kind (src/damage.cpp)
//   8  a melee hit's kind reaches the damage data (src/unit_object_type.cpp, include/unit_hit.h)
//   9  and the event other machines are told of the hit with (src/object_attachment.cpp)
//  10  a unit's aiming mode decides whether its walking speed is spread out (src/bipeds.cpp)
//  11  a light's kind the source has no case for, as when a level gives way to the next (src/light_shadow_constants.cpp)
//  12  the game's waits for memory last as long as on the console (src/timing_counters_and_fixups.cpp,
//      include/texture_cache_allocation_retry.h)
//  13  a model of the menus is drawn with no fog, whatever the stack held (src/render_single_views.cpp)
//  14  two sounds on the same place of an object have the same marker, whatever the stack held (src/sound_play_requests.cpp)
//  15  the first child of a body with several shapes, for the sound a blow makes (src/physics_model_shapes.cpp)
//  16  a body that lost its component in the step in which it came to rest (src/havok_world.cpp)
//  17 to 19  an actor loses its tracking record or its target
//  20 to 23  names in a browser reply, a missed contact, weather and a teleporter's damage
//  24 and 25  conversion to a whole number and a wheel's direction on ARM
//  26  a tracking weapon and a second gun in the same control packet
//  27  a player shoots at an enemy beyond the crosshair
//  28  the factories for the two rounded shapes
//  29 and 30  inspecting a lost target and stalking one without a tracking record
// Parts 2 to 4 and 6 are one difference: a newer compiler clears an object made with `new T()`, the console's does not. The
// size of a block is written into it before its constructor runs, and the block is given back with that size.
// Parts 7 to 9 are another: a kind of damage in a byte the console's build calls a bool. The
// console copies such a byte whole; this compiler, unoptimised, copies its lowest bit alone. Part 10 is the same for a
// byte that is only tested: a level's recorded animation puts any number there, and the console tests all of it.
// Part 11 is a third: a switch whose default the source says is never reached. The console's code tests for the first case
// alone, so any other value runs the second; this compiler went on with a distance nobody had set.
// Part 12 is a fourth: the game counts seconds by the processor's time stamp counter, with the console's rate as a plain
// number. A PC's counter goes several times as fast; msvc.h gives the game one with the console's rate.
// Parts 13 and 14 are a fifth: a record on the stack with fields that nobody sets and that are read. What lies there is
// another thing with each compiler and each build.
// Part 15 is a sixth: two calls in a row through a class that declares them with other arguments than the real functions
// take. The console's stack made it come out right; an unoptimised build of the port lost its own variables by it.
// Part 16 is a fault of the console's code too: for a body that has no component it reads the record 65,535 places into
// the table. What lies there decides whether the game goes on.

#if PORT_BLOCK_TEST == 1
#include "../../src/user_interface_text_parser.cpp"
#elif PORT_BLOCK_TEST == 2
#include "../../src/havok_clock_create.cpp"
#elif PORT_BLOCK_TEST == 3
#include "../../src/havok_array_service_create.cpp"
#elif PORT_BLOCK_TEST == 4
#include "../../src/havok_world_construction.cpp"
#elif PORT_BLOCK_TEST == 5
#include "../../src/actor_behavior_command_script.cpp"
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
#elif PORT_BLOCK_TEST == 12
#include "../../src/timing_counters_and_fixups.cpp"
#include "../../include/texture_cache_allocation_retry.h"
#elif PORT_BLOCK_TEST == 13
#include "../../src/render_single_views.cpp"
#elif PORT_BLOCK_TEST == 14
#include "../../src/sound_play_requests.cpp"
#elif PORT_BLOCK_TEST == 15
#include "../../src/physics_model_shapes.cpp"
#elif PORT_BLOCK_TEST == 16
#include "../../src/havok_world.cpp"
#elif PORT_BLOCK_TEST == 17
#include "../../src/actor_behavior_cover_regroup.cpp"
#elif PORT_BLOCK_TEST == 18
#include "../../src/actor_behavior_formation.cpp"
#elif PORT_BLOCK_TEST == 19
#include "../../src/actor_behavior.cpp"
#elif PORT_BLOCK_TEST == 20
#include "../../src/network_session_description.cpp"
#include "../../src/utf8_string.cpp"
#include "../../src/unicode_strings.cpp"
#elif PORT_BLOCK_TEST == 21
#include "../../src/havok_weld_entry_append.cpp"
#include "../../src/havok_weld_entry_copy.cpp"
#elif PORT_BLOCK_TEST == 22
#include "../../src/view_projection_and_weather.cpp"
#elif PORT_BLOCK_TEST == 23
#include "../../src/player_lifecycle.cpp"
#elif PORT_BLOCK_TEST == 24
#include "base_definitions.h"
#include "real_math_types.h"
#elif PORT_BLOCK_TEST == 25
#include "../../src/vehicle_ground_forces.cpp"
#elif PORT_BLOCK_TEST == 26
#include "../../src/simulation_control_packets.cpp"
#include "../../src/simulation_player_control_encoding.cpp"
#include "../../src/simulation_entity_identifier.cpp"
#include "../../src/simulation_event_dispatch_and_controls.cpp"
#include "../../src/bitstream_reading_and_writing.cpp"
#elif PORT_BLOCK_TEST == 27
#include "../../src/aim_assist_and_behavior_choice.cpp"
#elif PORT_BLOCK_TEST == 28
#include "physics_part_tables.h"
#include "../../src/havok_capsule_type_create.cpp"
#include "../../src/havok_sphere_type_create.cpp"
#elif PORT_BLOCK_TEST == 29
#include "../../src/actor_behavior_inspect.cpp"
#elif PORT_BLOCK_TEST == 30
#include "../../src/actor_behavior_stalk.cpp"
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
c_havok_block_release_view *g_havok_memory_allocator;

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

#elif PORT_BLOCK_TEST >= 7 && PORT_BLOCK_TEST <= 16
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
	((s_unit_record *)port_object)->controlling_player = NONE; /* no player: nothing to end */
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
void character_physics_initialize_movement_input(s_biped_movement_input *, void *, void *, real speed_scale, long, long, void const *, long, bool, bool, bool,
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
		biped_build_movement_input(index, (s_biped_movement_input *)world);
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
#elif PORT_BLOCK_TEST == 12
/* the texture cache's memory, all of it in use by a picture that is late */
static s_page_cache_allocator port_cache;
s_page_cache_allocator *g_texture_cache_physical_memory = &port_cache;
static int port_asked, port_updates;

long __stdcall texture_cache_borrow_memory(long, long, long, long) { port_asked++; return 0; }
void texture_cache_update_frame(void) { port_updates++; }
extern "C" int __stdcall QueryPerformanceCounter(__int64 *count); /* the runtime's: 1,000,000,000 a second */

static double port_seconds(void)
{
	__int64 count;

	QueryPerformanceCounter(&count);
	return (double)count * 1.0e-9;
}

static void port_test(void)
{
	/* the two waits the game has: so many looks at once, then others until the time is over */
	static struct { long looks; real seconds; } const waits[] = { { 30, 0.1f }, { 90, 1.0f } };

	port_cache.page_count = 1;
	for (int i = 0; i < 2; i++)
	{
		port_asked = port_updates = 0;
		double const start = port_seconds();
		long const memory = texture_cache_borrow_with_timeout(0x10000, 0, 0, 0, waits[i].looks, waits[i].seconds);
		double const length = port_seconds() - start;
		printf("a wait of up to %g seconds is given up after %.3f, having asked %s than %ld times\n", waits[i].seconds, length,
			port_asked > waits[i].looks ? "more" : "no more", waits[i].looks);
		port_check(!memory && port_updates == waits[i].looks, "the cache is asked to let go of old pictures first");
		port_check(length >= waits[i].seconds - 0.001, "the wait is not given up too soon");
	}

	timing_counter counter;
	double const start = port_seconds();
	timing_counter_start(&counter);
	double const inside = port_seconds();
	while (port_seconds() < inside + 0.05)
		;
	double const least = port_seconds() - inside, counted = timing_ticks_to_seconds(timing_counter_stop(&counter));
	double const most = port_seconds() - start;
	printf("%.4f to %.4f seconds are %.4f to the game\n", least, most, counted);
	port_check(counted >= least - 1.0e-6 && counted <= most + 1.0e-6, "a counter's seconds are seconds");
}

#elif PORT_BLOCK_TEST == 13
long g_render_world_view_count;
dword g_render_default_near_clip, g_render_default_far_clip;
static s_saved_frame_view port_frame;
static int port_frames;

void location_find_for_position(s_location *, point3f const *) {}
void view_compute_projection_matrices(s_view_camera_fields const *, box2f const *, byte *) {}
bool render_camera_get_clip_bounds(s_render_camera_viewport const *, real *) { return true; }
void first_person_render_models_update(void) {}
void sky_model_build_nodes(void) {}
void lights_update_distance_fades(void) {}
void __stdcall render_view_passes(long, bool, bool, bool, long, long, real) {}
void view_stack_pop(void) { g_render_view_stack_top--; }
void __stdcall view_stack_activate_frame(s_saved_frame_view const *frame)
{
	port_frame = *frame;
	port_frames++;
}

/* what an earlier call leaves on the stack (under 4 KB: a larger frame would call the console's stack check) */
static __declspec(noinline) dword port_fill_stack(dword value)
{
	dword volatile words[0x3e0];
	for (int i = 0; i < 0x3e0; i++)
		words[i] = value;
	return words[0x3df];
}

static void port_test(void)
{
	static dword const left[] = { 0, 0xffffffff, 0x3f3f3f3f, 0x42000995 };
	static vector3f const up = { 0.0f, 1.0f, 0.0f }, forward = { 0.0f, 0.0f, 1.0f };
	static point3f const position = { 0.0f, 0.0f, 0.0f };

	for (int i = 0; i < (int)(sizeof(left) / sizeof(left[0])); i++)
	{
		int fog = 0;

		port_fill_stack(left[i]);
		render_scene_in_rectangle(0, 0, 640, 240, &up, 1.0f, &forward, &position);
		for (int j = 0; j < (int)sizeof(port_frame.records); j++)
			fog += port_frame.records[j] != 0;
		printf("over %08x: fog of its own %d, bytes of it that are not 0: %d; the whole picture cleared %d\n", left[i],
			port_frame.view_effects[0], fog, port_frame.scaled);
		port_check(port_frame.view_effects[0] != 0 && !fog, "the view has fog of its own, and that is none");
		port_check(!port_frame.scaled, "and only its own part of a picture is cleared");
	}
	port_check(port_frames == 4 && g_render_view_stack_top == NONE, "each view was drawn once");
}

#elif PORT_BLOCK_TEST == 14
static void port_test(void)
{
	static byte const left[] = { 0, 0xff, 0x3f, 0xcd };
	static point3f const position = { 1.0f, 2.0f, 3.0f };
	static vector3f const direction = { 0.0f, 0.0f, 1.0f };
	s_sound_source_description markers[4];

	for (int i = 0; i < 4; i++)
	{
		memset(&markers[i], left[i], sizeof(markers[i]));
		markers[i].flags = 0; /* the callers set this one */
		sound_marker_initialize(3, &position, &direction, NONE, NONE, &markers[i]);
	}
	port_check(sizeof(markers[0]) == 0x28, "a marker is as long as the game's comparison of two");
	for (int i = 1; i < 4; i++)
	{
		int differ = 0;

		for (int j = 0; j < (int)sizeof(markers[0]); j++)
			differ += ((byte *)&markers[i])[j] != ((byte *)&markers[0])[j];
		printf("over %02x: %d of the marker's 40 bytes differ\n", left[i], differ);
		port_check(!memcmp(&markers[i], &markers[0], sizeof(markers[0])), "the same place gives the same marker");
	}
}
#elif PORT_BLOCK_TEST == 15
s_tag_instance *g_tag_instances;
static void *port_given;
static long port_asked_key;

s_globals_element *global_material_get_by_key(long key) { return (s_globals_element *)key; }

/* a shape as the physics library's are: the slots of a list of shapes, with what they really take */
struct s_port_shape
{
	virtual void v0() {}
	virtual void v1() {}
	virtual void v2() {}
	virtual void v3() {}
	virtual void v4() {}
	virtual long kind() const { return shape_kind; }
	virtual void v6() {}
	virtual void v7() {}
	virtual void v8() {}
	virtual void v9() {}
	virtual long child_count() { return 2; }
	virtual long first_key() const { return 0x1234; }
	virtual unsigned long next_key(unsigned long key) const { return NONE; }
	virtual void const *make_shape(unsigned long key, void *buffer) const { port_asked_key = key; port_given = buffer; return child; }
	long field_4;
	byte *user;
	s_port_shape *child;
	long shape_kind;
};

/* a block that no constructor of the test has to set up: the table of functions is written by placement */
static s_port_shape *port_shape(void *place, long kind, byte *user, s_port_shape *child)
{
	s_port_shape *shape = ::new (place) s_port_shape;

	shape->shape_kind = kind;
	shape->user = user;
	shape->child = child;
	return shape;
}

static void port_test(void)
{
	static long places[2][16], definition[32], body[36], material[2], entries[6] = { 11, 22, 33, 44, 55, 66 };
	static s_tag_instance tags[1];
	short index = -7;

	((short *)material)[2] = 1; /* the second of the body's materials */
	((short *)material)[3] = 9;
	s_port_shape *one = port_shape(places[0], 7, (byte *)material, NULL);
	body[0x38 / 4] = (long)port_shape(places[1], 2, NULL, one);
	definition[0x3c / 4] = (long)body;
	definition[0x44 / 4] = (long)entries;
	tags[0].bytes = (byte *)definition;
	g_tag_instances = tags;
	long const key = physics_model_get_body_material(0, 0, &index);
	printf("the material is %ld with the index %d; the child asked for is %#lx, its room %s\n", key, index, port_asked_key,
		port_given ? "given" : "not given");
	port_check(port_asked_key == 0x1234 && port_given, "the first child is made in the room meant for it");
	port_check(key == 55 && index == 9, "and its material is the one found");
}
#elif PORT_BLOCK_TEST == 16
s_record_pool *g_havok_components;
static long port_updated = NONE, port_updates;

void object_request_late_update(long object_index)
{
	port_updated = object_index;
	port_updates++;
}

static void port_test(void)
{
	/* room for the record that the index NONE stands for, as other data of the game lies there in play */
	static byte records[0x10000 * sizeof(s_havok_component)], place[sizeof(hkEntity)];
	static s_havok_entity_property index;
	static s_record_pool pool;
	s_havok_component *component = (s_havok_component *)records, *beyond = component + 0xffff;
	hkEntity *body = (hkEntity *)place;

	pool.data = records;
	g_havok_components = &pool;
	component->object_index = 0x12340005;
	component->is_in_world = 1;
	beyond->object_index = 0x541;
	beyond->is_in_world = 1;
	index.m_key = HAVOK_PROPERTY_COMPONENT_INDEX;
	body->m_properties = &index;
	body->m_property_count = 1;
	index.m_value.m_data = 0;
	havok_entity_request_late_update(body);
	printf("a body with a component: %ld updates, of object %#lx\n", port_updates, port_updated);
	port_check(port_updates == 1 && port_updated == 0x12340005, "its object is updated");
	index.m_value.m_data = NONE;
	havok_entity_request_late_update(body);
	printf("a body without one: %ld updates more, of object %#lx\n", port_updates - 1, port_updated);
	port_check(port_updates == 1, "no object is updated for it");
}
#elif (PORT_BLOCK_TEST >= 17 && PORT_BLOCK_TEST <= 19) || PORT_BLOCK_TEST == 29 || PORT_BLOCK_TEST == 30
#if PORT_BLOCK_TEST == 30
bool actor_has_joint_invitation(long, short) { return false; }
void object_root_read_velocities(long, vector3f *linear, vector3f *) { *linear = {}; }
s_actor_object_observation *prop_state_get_from_ref(s_prop_datum *)
{
	static s_actor_object_observation observed;
	return &observed;
}
#endif
s_record_pool *g_actors, *g_prop_references;
short g_actor_behavior_result_none = NONE, g_actor_behavior_result_continue;
s_prop_tracking_view *prop_view_get_from_node(s_prop_node *) { return NULL; }

static void port_test()
{
	static s_record_pool actors, props;
	static s_actor_view actor;
	static s_prop_node_view node;
	actors.data = (byte *)&actor;
	props.data = (byte *)&node;
	g_actors = &actors;
	g_prop_references = &props;
	actor.prop_ref_index = NONE;
#if PORT_BLOCK_TEST == 29
	s_slot slot = {};
	actor.prop_ref_index = 0;
	node.view_index = NONE;
	actor_behavior_inspect_tick(0, &slot);
	actor_behavior_inspect_check_position_look(0, &slot);
	port_check(actor_behavior_inspect_evaluate(0, &slot, true) == NONE && !actor.wants_weapon_raised,
		"inspection ends without aiming");
#elif PORT_BLOCK_TEST == 30
	actor.prop_ref_index = 0;
	actor.clump_index = 0;
	node.visibility = 2;
	node.view_index = NONE;
	node.distance = 4.0f;
	port_check(!actor_behavior_stalk_priority(0), "no stalking without an attention rating");
#elif PORT_BLOCK_TEST == 17
	actor.prop_ref_index = 0;
	node.view_index = NONE;
	actor_behavior_cover_regroup_control(0, NULL, NULL);
	port_check(actor.wants_weapon_lowered && actor.aiming_mode == 3, "no sight record to aim by");
#elif PORT_BLOCK_TEST == 18
	port_check(!actor_formation_can_fire(0, 1, 5, NULL, NULL), "a follower waits for a target");
	port_check(actor_formation_can_fire(0, 0, 5, NULL, NULL), "the leader can still fire");
#else
	s_slot slot = {};
	actor.is_close_approach_enabled = true;
	actor.can_update_path = true;
	port_check(!actor_behavior_keep_distance_priority(0), "no approach to start");
	port_check(actor_behavior_keep_distance_evaluate(0, &slot, true) == g_actor_behavior_result_none, "the approach ends");
	actor_behavior_keep_distance_move(0, &slot);
	actor_behavior_keep_distance_control(0, &slot);
	port_check(!actor.aiming_mode, "the old target no longer directs the actor");
#endif
}
#elif PORT_BLOCK_TEST == 20
static char sent[32];
void bitstream_write_number(s_bitstream *, dword, long) {}
void player_appearance_encode(s_bitstream *, const s_player_appearance *) {}
void bitstream_write_buffer(s_bitstream *, const void *data, long bits)
{
	if (bits == 256)
		memcpy(sent, data, sizeof(sent));
}
static void port_test()
{
	static s_session_description description;
	s_bitstream stream = {};
	description.player_count = 1;
	memset(description.player_names[0], 0x55, sizeof(description.player_names[0]));
	memcpy(description.player_names[0], L"abcd", 10);
	session_description_encode(&stream, &description);
	char expected[32] = "abcd";
	port_check(!memcmp(sent, expected, sizeof(sent)), "only the UTF-8 name and zeros");
}
#elif PORT_BLOCK_TEST == 21
static void port_test()
{
	s_havok_inline_weld_array entries;
	s_havok_weld_entry_block *entry = entries.havok_weld_entry_append();
	port_check(!entry->has_contact && !entry->is_weldable && !entry->separation && !entry->fraction &&
		!entry->agent && !entry->child_geometry && !entry->shape_key, "a miss has empty contact data");
}
#elif PORT_BLOCK_TEST == 22
extern real const g_view_fallback_horizontal_fov = 1.0f;
/* Give the replacement a distinct answer even on a processor that agrees with the table. */
extern "C" __declspec(naked) void __cdecl port_rsqrtss_xmm0_from()
{
	__asm {
		movss xmm0, [esp + 4]
		ret 4
	}
}
static void port_test()
{
	port_check(particle_inverse_sqrt(4.0f) == 4.0f, "the weather uses the selected inverse root");
}
#elif PORT_BLOCK_TEST == 23
static void port_test()
{
	s_damage_event damage = {};
	*(byte *)&damage.attack_category = 0x29;
	port_check(damage.attack_category == 0x29, "the category takes more than one bit");
}
#elif PORT_BLOCK_TEST == 24
static void port_test()
{
	const dword values[] = { 0x7fc00000, 0x7f800000, 0xff800000, 0x4f000000, 0xcf000001, 0xcf000000 };
	for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
		port_check(real_truncate(*(real *)&values[i]) == (long)0x80000000, "the signed lower limit");
	port_check(real_truncate(2147483520.0f) == 2147483520 && real_truncate(-1.875f) == -1, "drop only the fraction");
}
#elif PORT_BLOCK_TEST == 25
static void port_test()
{
	// The root is halfway between two floats when the first component is added last.
	vector3f v = { 1.0f, 1.074e-6f, 0.00034526531817391515f };
	port_check(contact_normalize(&v) == 1.0f, "add the first square last");
}
#elif PORT_BLOCK_TEST == 26
s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
s_simulation_world *g_simulation_shared_game;
bool port_mouse_aims(long player_index) { return player_index == 0; }
s_object *object_try_get(long index, dword) { return (s_object *)control_unit_get(index); }
long simulation_object_get_owned_entity(long index) { return index + 5; }
long simulation_object_get_received_entity(long index) { return index + 5; }
long simulation_entity_get_object(long index) { return index - 5; }
void bitstream_write_flag(s_bitstream *stream, bool value) { stream_write_bit(stream, value); }

static s_object_relevance_source port_send_aim(s_aim_target_result const *aim)
{
	dword bits[4] = {};
	s_bitstream stream = {};
	stream_set_buffer(&stream, bits, sizeof(bits));
	simulation_write_aim_target(aim, &stream);
	stream.bit_position = 0;
	s_aim_target_result received;
	port_check(simulation_read_aim_target(&stream, &received), "read the shot target");
	s_object_relevance_source target = {};
	target.object_index = NONE;
	simulation_aim_target_to_object(&received, &target);
	return target;
}

static void port_test()
{
	static s_record_pool objects;
	static s_control_unit_header_view headers[3];
	static s_control_unit_view units[3];
	static s_tag_instance tags[2];
	static s_weapon_definition_view definitions[2];
	static s_weapon_trigger_view trigger;
	static byte barrels[2][0xec];
	static long world[3];
	g_simulation_shared_game = (s_simulation_world *)world;
	g_tag_instances = tags;
	g_object_headers = &objects;
	objects.data = (byte *)headers;
	headers[0].object = units;
	trigger.mode = 1;
	for (long hand = 0; hand < 2; ++hand)
	{
		units[0].weapon_slots[hand] = hand;
		units[0].weapons[hand] = hand + 1;
		headers[hand + 1].object = &units[hand + 1];
		*(long *)&units[hand + 1] = hand;
		((byte *)&units[hand + 1])[0x210] = 0x20;
		tags[hand].bytes = (byte *)&definitions[hand];
		definitions[hand].trigger_count = definitions[hand].barrel_count = 1;
		definitions[hand].triggers = &trigger;
		definitions[hand].barrels = barrels[hand];
		*(short *)&barrels[hand][0x34] = 1;
	}
	s_object_relevance_source aim = {};
	aim.object_index = 2;
	aim.identifier = 3;
	aim.first = aim.second = 1.0f;
	s_weapon_activity_result packet;
	simulation_control_read_weapon_triggers(0, &aim, &packet);
	port_check(!packet.update_relevance, "two straight shots carry no target");
	for (long hand = 0; hand < 2; ++hand)
	{
		barrels[hand][0] = 1;
		simulation_control_read_weapon_triggers(0, &aim, &packet);
		s_object_relevance_source target = port_send_aim(&packet.relevance);
		port_check(target.object_index == 2 && target.identifier == 3 && target.first > 0.0f,
			"either hand can track the same marker");
		port_check(target.flags & 4, "the other hand gets no help");
		barrels[hand][0] = 0;
	}
	units[0].controller = 1;
	simulation_control_read_weapon_triggers(0, &aim, &packet);
	s_object_relevance_source target = port_send_aim(&packet.relevance);
	port_check(!target.flags && target.first == 1.0f && target.second == 1.0f, "a gamepad keeps both scores");
	aim.first = aim.second = 0.01f;
	simulation_control_read_weapon_triggers(0, &aim, &packet);
	port_check(port_send_aim(&packet.relevance).object_index == NONE, "a score that rounds to zero gives no lock");
}
#elif PORT_BLOCK_TEST == 27
s_record_pool *g_object_headers, *g_player_records;
s_tag_instance *g_tag_instances;
s_game_globals *g_game_globals;
s_game_time_globals *g_game_time_globals;
static bool mouse;
bool port_mouse_aims(long) { return mouse; }
long unit_get_aiming_object(long unit) { return unit; }
real weapon_zoom_level_to_scale(long, short) { return 1.0f; }
bool weapon_is_ready_to_track(long) { return false; }
bool weapon_is_tracking_target(long) { return false; }
long object_get_root(long unit) { return unit; }
bool game_is_team_hostile(short, short) { return true; }
s_object *object_try_get_bounded(long index, dword) { return (s_object *)OBJECT_HEADER(index)->object; }
point3f *object_get_world_position(long, point3f *p) { *p = {}; return p; }
real arccosine_clamped(real) { return 0.0f; }
real vector3f_normalize_get_length(vector3f *v)
{
	real length = (real)sqrt(length_sq3f(v));
	if (length)
		scale_vector_by_double(v, 1.0 / length, v);
	return length;
}
short camera_compute_pose(long, point3f *p, vector3f *forward)
{
	*p = {};
	*forward = { 1, 0, 0 };
	return 0;
}
void __stdcall biped_get_autoaim_capsule(point3f *bottom, vector3f *axis, long, real *radius)
{
	*bottom = { 10, 2, 0 };
	*axis = { 0, 0, 1 };
	*radius = 0.5f;
}
bool __stdcall collision_trace_line(long, point3f const *, vector3f const *, long, long, s_collision_test_result *hit)
{
	((s_view_ray_collision *)hit)->point = { 128, 0, 0 };
	return false;
}

static void port_test()
{
	static s_player_view player;
	static s_record_pool players, objects;
	static s_object_header headers[3];
	static s_object_view units[3];
	static s_tag_instance tag;
	static byte definition[0x500];
	static s_game_globals game;
	static s_game_time_globals time;
	g_game_globals = &game;
	g_game_time_globals = &time;
	time.game_time = 17;
	g_player_records = &players;
	players.data = (byte *)&player;
	g_object_headers = &objects;
	objects.data = (byte *)headers;
	for (int i = 0; i < 3; i++)
	{
		headers[i].object = &units[i];
		((s_unit_view *)&units[i])->parent_index = NONE;
	}
	g_tag_instances = &tag;
	tag.bytes = definition;
	s_aim_assist_unit_weapons *unit = (s_aim_assist_unit_weapons *)units;
	unit->weapons[0] = 1;
	unit->secondary_weapon_index = NONE;
	s_object_marker_target aim = {};
	aim.object_index = 2;
	aim.marker_index = NONE;
	aim.primary_score = 1.0f;
	for (int i = 0; i < 3; ++i)
	{
		mouse = i == 0;
		aim.flags = i == 2 ? 4 : 0;
		player.last_shot_target_index = NONE;
		player.last_shot_target_time = 0;
		point3f origin = {};
		vector3f direction = { 1, 0, 0 };
		bool hit = player_adjust_shot_direction(0, (s_weapon_target_reference *)&aim, true, &origin, &direction);
		port_check(hit && player.last_shot_target_index == 2 && player.last_shot_target_time == 17,
			"a full score records the target and time");
		port_check(i == 1 ? direction.j > 0 : direction.j == 0, "only the gamepad shot bends");
	}
}
#elif PORT_BLOCK_TEST == 28
// Construct each shape with the class declaration visible in its factory.
c_havok_allocated_capsule::c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info)
	: c_havok_rounded_shape_base(info) {}
c_havok_allocated_sphere::c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info)
	: c_havok_rounded_shape_base(info) {}
static int removed;
void c_havok_allocated_capsule::set_name(char const *name) { removed += !name; }
void c_part_registry::set_name(char const *name) { removed += !name; }

static void port_test()
{
	s_havok_rounded_primitive_settings info = {};
	{
		c_havok_allocated_capsule capsule(info);
		capsule.memory_size = 0x8000 | sizeof(capsule);
	}
	port_check(removed == 1, "the capsule gives up its name");
	removed = 0;
	{
		c_havok_allocated_sphere sphere(info);
		sphere.memory_size = 0x8000 | sizeof(sphere);
	}
	port_check(removed == 1, "the sphere gives up its name");
}
#endif

extern "C" int __cdecl main(void)
{
#if PORT_BLOCK_TEST >= 2 && PORT_BLOCK_TEST <= 4
	c_port_memory memory; /* a global's constructor would not run in this build */

	g_havok_memory_allocator = (c_havok_block_release_view *)&memory;
#endif
	port_test();
	return port_failed != 0;
}
