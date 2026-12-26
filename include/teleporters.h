/* Multiplayer teleporters pair the first entrance and exit with the same scenario key.
   The match keeps the pairs and their recharge and blocked-message timers in s_multiplayer_match_state. */

#ifndef TELEPORTERS_H
#define TELEPORTERS_H

#include "base_definitions.h"
#include "globals.h"
#include "layout_checks.h"

/* The host reports a player as blocking an exit while the player's damage warning timer is positive.
   The entrance and trip flags govern when the player can teleport again. */
enum e_teleporter_player_flags
{
	_teleporter_player_blocking_teleporter_bit = 2, /* stands on an exit someone tried to use */
	_teleporter_player_near_entrance_bit = 7,       /* The unit is on foot near a ready entrance this tick. */
	_teleporter_player_teleported_bit = 8,          /* A tick without near_entrance clears this bit. */
};

/* The teleporter reads these fields of each player in g_player_records. */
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
	short local_index; /* local user index for the HUD and camera, NONE when unassigned */
	byte unknown2a[0x2c - 0x2a];
	long unit_index; /* NONE until the player has a unit */
	byte unknown30[0x21c - 0x30];
};
CHECK_OFFSET(s_teleporter_player, local_index, 0x28);
CHECK_OFFSET(s_teleporter_player, unit_index, 0x2c);
CHECK_SIZE(s_teleporter_player, 0x21c);

/* player_iterator_next_with_unit visits every player with a unit, even one who has left the game. */
struct s_teleporter_player_iterator
{
	s_teleporter_player *player;
	s_record_pool *data;
	long datum_index; /* player index including the identifier */
	long index; /* slot in the player pool */
};
CHECK_SIZE(s_teleporter_player_iterator, 0x10);

/* The exit test reads the blocking unit from the object pool. */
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
		long player_index; /* controlling player, or NONE */
		short player_index_short; /* slot sent to game_engine_player_mark_changed */
	};
};
CHECK_OFFSET(s_teleporter_object, parent_index, 0x14);
CHECK_OFFSET(s_teleporter_object, forward, 0x70);
CHECK_OFFSET(s_teleporter_object, type, 0xaa);
CHECK_OFFSET(s_teleporter_object, player_index, 0x13c);

/* Each entry in g_object_headers points to the object that owns the shape. */
struct s_teleporter_object_header
{
	byte unknown00[8];
	s_teleporter_object *object;
};
CHECK_SIZE(s_teleporter_object_header, 0xc);

/* Test the center of the arriving unit's lower capsule end, one radius above the exit marker.
   A hit gives the object index of the deepest obstruction, or NONE if it has no object.
   A miss leaves this record untouched. */
struct s_teleporter_exit_shape
{
	long object_index;
	byte unknown04[0x30 - 0x4];
};
CHECK_SIZE(s_teleporter_exit_shape, 0x30);

/* The multiplayer globals set the recharge time and supply the warning shown at a blocked exit. */
struct s_teleporter_constants
{
	byte unknown00[4];
	real recharge_seconds; /* how long a teleporter rests after use */
	byte unknown08[0xf8 - 0x8];
	long blocked_message; /* string handle shown when the exit is blocked */
};
CHECK_OFFSET(s_teleporter_constants, recharge_seconds, 0x4);
CHECK_OFFSET(s_teleporter_constants, blocked_message, 0xf8);

/* The first runtime block points to the multiplayer constants. */
struct s_teleporter_runtime
{
	byte unknown00[0x534];
	s_teleporter_constants *constants;
};
CHECK_OFFSET(s_teleporter_runtime, constants, 0x534);

/* g_globals_tag names the multiplayer globals tag. */
struct s_teleporter_globals_definition
{
	byte unknown00[8];
	long runtime_count;
	s_teleporter_runtime *runtime;
};
CHECK_SIZE(s_teleporter_globals_definition, 0x10);

/* Shows a local player the message that the exit of the teleporter is blocked. */
void __fastcall teleporter_display_blocked_message(long player_index);

/* Search keys 0 through 15, keep complete pairs in key order and reset both timers. */
void __fastcall teleporters_initialize();

/* Mark players at all ready entrances before moving anyone. A tick without a mark allows another trip.
   Each entrance then tries only the nearest player on foot less than half a world unit away,
   even if that player cannot travel again yet. A successful trip starts the recharge timer.
   A blocked exit warns the waiting player, then skips four seconds of blocked ticks before
   warning again, even if a different player is waiting. */
void __fastcall teleporters_update(void);

#endif
