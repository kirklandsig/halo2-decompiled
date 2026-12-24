// port/compat/game_build_blocks_test.cpp: places where a newer compiler would do something else with the game's source than
// the console's did. Two have a part of their own for the port in the source (#if GAME_BUILD: 1 and 5), the others are
// answered by msvc.h. Each is compiled from the game's own file and compared with what the console's code does.
// game_build_blocks_test.py builds it once for each value of PORT_BLOCK_TEST and each build level, and runs it.
//   1  the Live player's name in a line of text (src/user_interface_text_parser.cpp)
//   2  the physics library's clock keeps its block's size (src/unknown_2da2a0.cpp)
//   3  so does its object with an empty array (src/unknown_2dc150.cpp)
//   4  so does the pair filter a new physics world makes (src/unknown_3101c0.cpp)
//   5  a script's behaviour hands the slot to fill in on to the behaviour below it (src/actor_behavior_x87.cpp)
//   6  the network's shutdown puts two tables back and leaves the rest of the object alone (src/unknown_081f80.cpp)
//   7  the damage report keeps the damage data's kind (src/damage.cpp)
//   8  a melee hit's kind reaches the damage data (src/unit_object_type.cpp, include/unit_hit.h)
//   9  and the event other machines are told of the hit with (src/unknown_0b8ca0.cpp)
//  10  a unit's aiming mode decides whether its walking speed is spread out (src/bipeds.cpp)
// Parts 2 to 4 and 6 are one difference: a newer compiler clears an object made with `new T()`, the console's does not. The
// size of a block is written into it before its constructor runs, and the block is given back with that size.
// Parts 7 to 9 are another: a kind of damage in a byte the console's build calls a bool. The
// console copies such a byte whole; this compiler, unoptimised, copies its lowest bit alone. Part 10 is the same for a
// byte that is only tested: a level's recorded animation puts any number there, and the console tests all of it.

#if PORT_BLOCK_TEST == 1
#include "../../src/user_interface_text_parser.cpp"
#elif PORT_BLOCK_TEST == 2
#include "../../src/unknown_2da2a0.cpp"
#elif PORT_BLOCK_TEST == 3
#include "../../src/unknown_2dc150.cpp"
#elif PORT_BLOCK_TEST == 4
#include "../../src/unknown_3101c0.cpp"
#elif PORT_BLOCK_TEST == 5
#include "../../src/actor_behavior_x87.cpp"
#elif PORT_BLOCK_TEST == 6
#include "../../src/unknown_081f80.cpp"
#elif PORT_BLOCK_TEST == 7
#include "../../src/damage.cpp"
#elif PORT_BLOCK_TEST == 8
#include "../../src/unit_object_type.cpp"
#elif PORT_BLOCK_TEST == 10
#include "../../src/bipeds.cpp"
#else
#include "../../src/unknown_0b8ca0.cpp"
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
char port_window_manager[sizeof(c_window_manager)] __asm__("?g_54d598@@3Vc_window_manager@@A");

static void port_test(void)
{
	word buffer[k_parse_buffer_length];
	char const *owner = (char const *)&g_54d598;

	parse_live_ui_driver_gamertag(0xe420, buffer);
	printf("the name is read at %p; the window manager's object starts at %p\n", port_name, owner);
	port_check(port_name == owner + (0x54e438 - 0x54d598), "the name comes from the window manager's own record");
	port_check(port_length == k_parse_buffer_length, "and at most the buffer's length of it");
}

#elif PORT_BLOCK_TEST <= 4
/* the game's allocator, made up: blocks full of 0xcd, each remembered with the size and the tag it was asked for */
c_allocator *g_480118;

struct s_port_block
{
	unsigned char *start;
	long size, tag;
};
static s_port_block port_blocks[64];
static int port_block_count;
static long port_room[0x4000];
static long port_used;

class c_port_memory : public memory_2d88a0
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
	port_check_block(function_2da2a0(), 8, 0x13, "the clock");
}

#elif PORT_BLOCK_TEST == 3
static void port_test(void)
{
	array_owner_2dc150 *object = function_2dc150();

	port_check_block(object, 0x14, 0x13, "the object with an empty array");
	port_check(!object->items.data && !object->items.count && object->items.capacity_and_flags == 0x80000000,
		"its array is empty and owns nothing");
}

#elif PORT_BLOCK_TEST == 4
/* what the world's constructor calls in other files, none of it part of the test */
static long port_other[0x40];

slot_table_372a40::slot_table_372a40() {}
class_319080::class_319080(void *) {}
s_1c3a40::s_1c3a40(void *entry, referenced_2d88a0 *empty) : dispatcher_base_2e5fd0(entry) { empty->reference_count++; }
owner_317280::owner_317280(long) : dirty(false), flag_29(false), flag_2c(false), flag_30(false) {}
description_312430::description_312430() {}
description_30bd90::description_30bd90() {}
s_311340::s_311340() { pairs.capacity_and_flags = 0x80000000; }
c_311ba0::c_311ba0(s_311340 const *) {}
void class_30c770::function_30c770() {}
hkEntity *hkWorld::entity_world_insert(hkEntity *entity) { return entity; }
class_2e4ff0 *__cdecl function_2e4f70(long, long, int) { return (class_2e4ff0 *)port_other; }

static void port_test(void)
{
	static __m128 room[0x400 / sizeof(__m128)];
	static __m128 description[sizeof(s_3111d0) / sizeof(__m128) + 1];
	c_3101c0 *world = ::new (room) c_3101c0(*(s_3111d0 *)description, 0x4f4c);

	port_check_block(world->field_250, 8, 4, "the world's pair filter");
}

#elif PORT_BLOCK_TEST == 5
/* one actor whose script runs a behaviour of type 0x2b, one of those that write to the slot they are handed */
s_slot_handler *g_46eeb8[k_slot_type_count];
long g_46f348 = 1;
dword g_4ee4ec, g_557c40[5];
short g_46fbe4 = -1, g_46fbe8 = -2;
s_record_pool *g_4f55f0;
static long port_actor[sizeof(s_actor_view) / sizeof(long)];
static long port_argument;

static short __stdcall port_evaluate(long, s_slot *, long argument)
{
	port_argument = argument;
	return g_46fbe8;
}

static void port_test(void)
{
	static s_record_pool pool;
	static s_slot_handler handler;
	s_actor_view *actor = (s_actor_view *)port_actor;
	unsigned long seed = 267;
	int wrong = 0;

	g_4f55f0 = &pool;
	pool.data = (byte *)actor;
	handler.evaluate_argument = port_evaluate;
	g_46eeb8[0x2b] = &handler;
	g_557c40[0x2b >> 5] = 0xffffffff;
	actor->slots[1].type = 0x2b;
	((s_command_script_behavior_state *)&actor->slots[0])->child_active = true;
	for (int i = 0; i < 100000; i++)
	{
		seed = seed * 1664525 + 1013904223;
		long slot = (long)(i == 0 ? 0 : i == 1 ? 0xffffff00 : seed);

		port_argument = ~slot;
		wrong += actor_behavior_command_script_choose(0, 0, slot) != g_46fbe8 || port_argument != slot;
	}
	printf("%d of 100000 slots arrive as another value\n", wrong);
	port_check(!wrong, "the behaviour below gets the slot it is to fill in");
}

#elif PORT_BLOCK_TEST == 6
static unsigned char port_room[0x10000];
char port_network[sizeof(c_lifecycle_network)] __asm__("?g_528000@@3Vc_lifecycle_network@@A");
char port_heap[sizeof(s_network_heap_globals)] __asm__("?g_network_heap@@3Us_network_heap_globals@@A");

void __stdcall function_78880(void *) {}

static void port_test(void)
{
	int changed = 0;

	for (int i = 0; i < (int)sizeof(port_room); i++)
	{
		port_room[i] = 0xcd;
	}
	g_4d87e8 = (s_a0c4_object *)port_room;
	function_81f80();
	for (int i = 0; i < (int)sizeof(port_room); i++)
	{
		changed += port_room[i] != 0xcd && !(i >= 0x2098 && i < 0x209c) && !(i >= 0xa0ac && i < 0xa0b0);
	}
	printf("%d bytes changed beside the two tables\n", changed);
	port_check(*(long *)&port_room[0x2098] != (long)0xcdcdcdcd && *(long *)&port_room[0xa0ac] != (long)0xcdcdcdcd &&
		!g_4d87e8, "both tables are put back and the object is let go");
	port_check(!changed, "and nothing else in it changes");
}

#elif PORT_BLOCK_TEST >= 7
/* one object of the pool, of zeros but for what a part sets, and every value a byte can have as the kind */
s_record_pool *g_4e0300;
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
	g_4e0300 = (s_record_pool *)port_pool;
	g_4e0300->data = (byte *)port_header;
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
	static s_type_1e6529 data;
	static s_damage_region_accumulator accumulator;
	static s_damage_report report;

	port_make_object();
	((s_damage_object *)port_object)->type = 5; /* neither a unit nor a creature: nobody else is told */
	for (int kind = 0; kind < 256; kind++)
	{
		*((byte *)&data + 0x84) = (byte)kind;
		function_d9490(&data, &accumulator, &report, 0);
		port_arrived(kind, *(byte *)&report);
	}
	port_check_kinds("the report has the damage's kind and its two flags");
}

#elif PORT_BLOCK_TEST == 8
/* the damage a hit on a surface makes, as it is handed on */
static int port_given;

void function_d6660(s_type_1e6529 *data, long)
{
	memset(data, 0, sizeof(*data));
}
void __stdcall object_get_damage_owner(long, s_damage_owner *) {}
short function_b8d30(long, long, s_object_marker *, short, bool)
{
	return 0;
}
void function_184060(long, long, s_type_1e6529 *data, long)
{
	port_given = *((byte *)data + 0x84);
}

static void port_test(void)
{
	static s_unit_melee_hit hit;

	port_make_object();
	((s_unit *)port_object)->unknown13c = NONE; /* no player: nothing to end */
	hit.object_index = NONE;
	for (int kind = 0; kind < 256; kind++)
	{
		*((byte *)&hit + 0x18) = (byte)kind;
		port_given = -1;
		function_cfc90(0, 0, &hit);
		port_arrived(kind, port_given);
	}
	port_check_kinds("the damage data has the hit's kind");
}

#elif PORT_BLOCK_TEST == 9
s_network_configuration g_network_configuration; /* an event's time to live is read from it */
static int port_given;

bool function_a76b0(long, long)
{
	return true;
}
void __stdcall function_b5a70(long, long, long, long, long, void const *data, long)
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
		function_a9260(0, &hit, 0);
		port_arrived(kind, port_given);
	}
	port_check_kinds("the event has the hit's kind");
}

#elif PORT_BLOCK_TEST == 10
/* one biped of one definition in one physics world, of zeros but for what the way to the speed reads */
s_tag_instance *g_4e3b44;
vector3f *g_4687a4;
s_record_pool *g_51e9b8;
s_unknown_1eb550 *g_51e9c4;
static real port_speed;

point3f *function_b9dd0(long, point3f *result)
{
	return result;
}
void function_cb7e0(long, vector3f *) {}
bool function_e4050(long)
{
	return false;
}
real function_1e9700(short)
{
	return 0.5f;
}
void function_1e5bb0(s_biped_physics_output *, void *, void *, real speed_scale, long, long, void const *, long, bool, bool, bool,
	bool, bool, bool, bool, bool, real, real, vector3f const *, point3f const *, vector3f const *, vector3f const *,
	vector3f const *, vector3f const *, vector3f const *, long)
{
	port_speed = speed_scale;
}
void function_1e67a0(s_character_physics_component *, s_type_94656b *, byte, byte) {}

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
	g_4e0300->data = (byte *)headers;
	tag.bytes = (byte *)definition;
	g_4e3b44 = &tag;
	g_4687a4 = &zero;
	g_51e9c4 = (s_unknown_1eb550 *)world;
	g_51e9b8 = (s_record_pool *)components;
	g_51e9b8->data = (byte *)component;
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
		function_dc5c0(index, (s_biped_physics_output *)world);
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
#endif

extern "C" int __cdecl main(void)
{
#if PORT_BLOCK_TEST >= 2 && PORT_BLOCK_TEST <= 4
	c_port_memory memory; /* a global's constructor would not run in this build */

	g_480118 = (c_allocator *)&memory;
#endif
	port_test();
	return port_failed != 0;
}
