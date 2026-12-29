/* The teleporters of a multiplayer map, which take a player on foot from an entrance to its exit. An entrance and an
   exit belong together if their scenario markers have the same number, here called the key.
   The match keeps the pairs (s_teleporter in globals.h) and their recharge and blocked-message timers in
   s_multiplayer_match_state. */

#ifndef TELEPORTERS_H
#define TELEPORTERS_H

#include "base_definitions.h"
#include "globals.h"
#include "layout_checks.h"
#include "collision_shape_tests.h"

/* Flags of a player that the teleporters set and read. The entrance and trip flags govern when the player can
   teleport again. */
enum e_teleporter_player_flags
{
	/* The player stands on an exit that someone tried to use. The host sets this when it finds the player in the
	   way. If the player still has a unit, the host advances the warning timer (death_warning_ticks) and clears
	   the flag. At three seconds or more it requests fatal damage unless death is pending. A synchronous client runs
	   the same checks. A distributed client sets the flag while the host reports that timer as running
	   and skips the damage. */
	_teleporter_player_blocking_teleporter_bit = 2,
	_teleporter_player_near_entrance_bit = 7,       /* The unit is on foot near a ready entrance this tick. */
	_teleporter_player_teleported_bit = 8,          /* A tick with a unit but no entrance mark clears this bit. */
};

/* A view of the player record s_player_datum (player_datum.h) with the fields that a teleporter uses.
   Only this view names the entrance and trip bits of the flags. */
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
	short user_index; /* the local user whose HUD and camera are the player's, NONE when unassigned */
	byte unknown2a[0x2c - 0x2a];
	long unit_index; /* NONE until the player has a unit */
	byte unknown30[0x21c - 0x30];
};
CHECK_OFFSET(s_teleporter_player, user_index, 0x28);
CHECK_OFFSET(s_teleporter_player, unit_index, 0x2c);
CHECK_SIZE(s_teleporter_player, 0x21c);

/* A walk over the players who have a unit, with player_iterator_next_with_unit. It visits even one who has left
   the game. */
struct s_teleporter_player_iterator
{
	s_teleporter_player *player;
	s_record_pool *data;
	long datum_index; /* player index including the identifier */
	long index; /* slot in the player pool */
};
CHECK_SIZE(s_teleporter_player_iterator, 0x10);

/* The fields of an object that a teleporter uses, for the unit that travels and for one that blocks the exit. */
struct s_teleporter_object
{
	byte unknown00[0x14];
	long parent_index; /* NONE unless the object rides in or on another */
	byte unknown18[0x70 - 0x18];
	vector3f forward;
	byte unknown7c[0xaa - 0x7c];
	byte type; /* e_object_kind. Bipeds and vehicles are units. */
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

/* An entry of g_object_headers, which points to the object. */
struct s_teleporter_object_header
{
	byte unknown00[8];
	s_teleporter_object *object;
};
CHECK_SIZE(s_teleporter_object_header, 0xc);

/* What the arriving player would run into at the exit. The test takes the center of the lower end of the unit's
   capsule, one radius above the exit marker. A hit gives the object index of the deepest obstruction, or NONE
   if it has no object. A miss leaves this record untouched. The test's full s_shape_result is private
   to collision_shape_tests.cpp. Only its shared shape header matters here. */
struct s_teleporter_exit_shape
{
	s_shape_header header;
	byte remaining_result[0x30 - sizeof(s_shape_header)];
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

/* Sets up the teleporters of the map from its markers. Searches keys 0 through 15, keeps complete pairs in key order
   and resets both timers. */
void __fastcall teleporters_initialize();

/* Runs one tick of all teleporters. Marks the players at all ready entrances before it moves anyone.
   A player can travel again after a tick with a unit but no entrance mark.
   Each entrance then tries only the nearest player on foot less than half a world unit away,
   even if that player cannot travel again yet. A successful trip starts the recharge timer.
   A blocked exit warns the waiting player, then skips four seconds of blocked ticks before
   warning again, even if a different player is waiting. */
void __fastcall teleporters_update(void);

#endif
