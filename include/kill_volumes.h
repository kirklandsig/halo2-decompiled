/* Tracks which kill volumes on a map are switched on and tests whether an object is inside one.
   Kill volumes start enabled on each map, and scripts can disable individual volumes and turn them back on. */

#ifndef KILL_VOLUMES_H
#define KILL_VOLUMES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "trigger_volumes.h"

/* The switch of kill volume n is bit n & k_kill_volume_bit_mask of word n >> k_kill_volume_word_shift. */
enum
{
	k_kill_volume_word_shift = 5,
	k_kill_volume_bit_mask = 31,
	k_kill_volume_word_count = 8
};

/* The switches of the kill volumes, one bit for each. A set bit switches the volume off. The kill_volume_index of a
   trigger volume selects the bit, or is NONE if the trigger has no kill volume. */
struct s_kill_volume_globals
{
	dword disabled_bits[k_kill_volume_word_count];
	/* Set from kill_volumes_begin_map to kill_volumes_end_map. Nothing reads it.
	   The object test checks only the bits above, so this says nothing about the volumes. */
	bool enabled;
};

extern s_kill_volume_globals *g_kill_volume_globals;

/* Reserves the state in the game state memory. It is inactive until a map starts. */
void kill_volumes_initialize(void);

/* Drops the game state pointer. */
void kill_volumes_dispose(void);

/* Clears all disable bits so every kill volume of a new map starts switched on, and sets the map's enabled flag. */
void kill_volumes_begin_map(void);

/* Clears the map's enabled flag. The containment test ignores this flag and checks the individual disable bits. */
void kill_volumes_end_map(void);

/* Switches the trigger's kill volume on again. Does nothing for NONE or a trigger without a kill volume. */
void __fastcall kill_volume_clear_disable_flag(long trigger_volume_index);

/* Returns true if the object's center is inside the enabled kill volume selected for this tick.
   The tick and the object's pool slot choose one volume. A disabled volume is skipped.
   A false result says nothing about the other volumes. */
bool __fastcall kill_volume_is_object_inside(long object_index);

#endif
