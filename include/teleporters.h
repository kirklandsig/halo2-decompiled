/* The data that the multiplayer teleporters (src/teleporters.cpp) read. A teleporter is a pair of scenario
   markers with the same key: an entrance (marker type 7) and an exit (marker type 8). The pairs are kept in
   the state of the match (the teleporters of s_mp_globals, globals.h). */

#ifndef TELEPORTERS_H
#define TELEPORTERS_H

#include "base_definitions.h"
#include "globals.h"
#include <stddef.h>

/* the bits of a player's flags that the teleporters use; the host sends the first one to the clients */
enum e_teleporter_player_flags
{
	_teleporter_player_blocking_teleporter_bit = 2, /* stands on an exit someone tried to use */
	_teleporter_player_near_entrance_bit = 7,       /* The unit is on foot near a ready entrance this tick. */
	_teleporter_player_teleported_bit = 8,          /* A tick without near_entrance clears this bit. */
};

/* a player (an element of g_player_records) as the teleporters see it */
struct s_teleporter_player
{
	short identifier;
	union
	{
		word flags; /* e_teleporter_player_flags */
		struct
		{
			word : 2;
			word blocking_teleporter : 1;
			word : 4;
			word near_entrance : 1;
			word has_teleported : 1;
			word : 7;
		};
	};
	byte unknown04[0x28 - 0x4];
	short local_index; /* the local player's index, NONE when remote */
	byte unknown2a[0x2c - 0x2a];
	long unit_index;
	byte unknown30[0x21c - 0x30];
};
typedef char assert_teleporter_player_local_index[(offsetof(s_teleporter_player, local_index) == 0x28) ? 1 : -1];
typedef char assert_teleporter_player_unit_index[(offsetof(s_teleporter_player, unit_index) == 0x2c) ? 1 : -1];
typedef char assert_teleporter_player_size[(sizeof(s_teleporter_player) == 0x21c) ? 1 : -1];

/* the iterator of player_iterator_next_with_unit, which steps through the players who have a unit */
struct s_teleporter_player_iterator
{
	s_teleporter_player *player;
	s_record_pool *data;
	long datum_index;
	long index;
};
typedef char assert_teleporter_player_iterator_size[(sizeof(s_teleporter_player_iterator) == 0x10) ? 1 : -1];

/* an object as the teleporters read it */
struct s_teleporter_object
{
	byte unknown00[0x14];
	long parent_index; /* NONE unless the object rides in or on another */
	byte unknown18[0x70 - 0x18];
	vector3f forward;
	byte unknown7c[0xaa - 0x7c];
	byte type; /* 0 and 1 are units */
	byte unknownab[0x13c - 0xab];
	union
	{
		long player_index; /* the player controlling the unit */
		short player_index_short;
	};
};
typedef char assert_teleporter_object_parent[(offsetof(s_teleporter_object, parent_index) == 0x14) ? 1 : -1];
typedef char assert_teleporter_object_forward[(offsetof(s_teleporter_object, forward) == 0x70) ? 1 : -1];
typedef char assert_teleporter_object_type[(offsetof(s_teleporter_object, type) == 0xaa) ? 1 : -1];
typedef char assert_teleporter_object_player[(offsetof(s_teleporter_object, player_index) == 0x13c) ? 1 : -1];

/* an element of g_object_headers */
struct s_teleporter_object_header
{
	byte unknown00[8];
	s_teleporter_object *object;
};
typedef char assert_teleporter_object_header_size[(sizeof(s_teleporter_object_header) == 0xc) ? 1 : -1];

/* the shape in which a point lies deepest (s_shape_result, collision_shape_tests.cpp), and the object it
   belongs to, or NONE */
struct s_teleporter_exit_shape
{
	long object_index;
	byte unknown04[0x30 - 0x4];
};
typedef char assert_teleporter_exit_shape_size[(sizeof(s_teleporter_exit_shape) == 0x30) ? 1 : -1];

/* the constants of the multiplayer globals that the teleporters read */
struct s_teleporter_constants
{
	byte unknown00[4];
	real recharge_seconds; /* how long a teleporter rests after use */
	byte unknown08[0xf8 - 0x8];
	long blocked_message; /* string handle shown when the exit is blocked */
};
typedef char assert_teleporter_constants_recharge[(offsetof(s_teleporter_constants, recharge_seconds) == 0x4) ? 1 : -1];
typedef char assert_teleporter_constants_message[(offsetof(s_teleporter_constants, blocked_message) == 0xf8) ? 1 : -1];

/* the part of the multiplayer globals tag that points to the constants */
struct s_teleporter_runtime
{
	byte unknown00[0x534];
	s_teleporter_constants *constants;
};
typedef char assert_teleporter_runtime_constants[(offsetof(s_teleporter_runtime, constants) == 0x534) ? 1 : -1];

/* the multiplayer globals tag, whose index is in g_globals_tag, as the teleporters read it */
struct s_teleporter_globals_definition
{
	byte unknown00[8];
	long runtime_count;
	s_teleporter_runtime *runtime;
};
typedef char assert_teleporter_globals_definition_size[(sizeof(s_teleporter_globals_definition) == 0x10) ? 1 : -1];

/* Shows a local player the message that the exit of the teleporter is blocked. */
void __fastcall teleporter_display_blocked_message(long player_index);

/* Builds the teleporters of the map from the markers of the scenario. */
void __fastcall teleporters_initialize();

/* A player can teleport again after a tick without a mark from any ready entrance. Check all entrances
   before moving anyone so a player cannot travel twice in the same tick. */
void __fastcall teleporters_update(void);

#endif
