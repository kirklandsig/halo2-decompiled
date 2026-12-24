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
// Parts 2 to 4 and 6 are one difference: a newer compiler clears an object made with `new T()`, the console's does not. The
// size of a block is written into it before its constructor runs, and the block is given back with that size.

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
#else
#include "../../src/unknown_081f80.cpp"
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
