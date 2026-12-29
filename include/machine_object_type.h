/* The machine object type: the doors, platforms and gears of a level. This header has their flags, moves
   their physics bodies and reports phantom activity. Other animated objects also use
   object_play_animation_event to play sounds, trigger effects and take footsteps. */

#ifndef MACHINE_OBJECT_TYPE_H
#define MACHINE_OBJECT_TYPE_H

#include "base_definitions.h"

/* The flags of a machine in the level. machine_place takes them from the machine's placement in the map.
   The first keeps a door from opening by itself when a unit comes near, the second from closing by itself after
   a time. Each works without the other. */
#define k_machine_not_automatic_flag 1
#define k_machine_disable_automatic_closing_flag 2
/* While a one-sided door is closed, units in front of it do not trigger automatic opening. Its front is the side
   that its one-sided marker faces, or without that marker the side that the door itself faces.
   The second flag applies this only to units that a player controls. */
#define k_machine_one_sided_flag 4
#define k_machine_one_sided_for_player_flag 8
// Keeps the machine from showing as locked to effects and sounds.
// For a machine with a position group, device_export_function reports _device_function_locked as zero,
// just as it does for a fully open door.
#define k_machine_lock_override_flag 0x10

struct s_animation_frame_event;
struct s_machine_type_definition;

extern s_machine_type_definition g_object_type_machine;

/* Moves the machine's keyframed bodies, those that its animation drives instead of forces. Each follows the
   node of its first model body, or the root transform if that node is NONE.
   Snapping clears velocity and sets the pose immediately. Otherwise the body moves into place in one tick.
   Does nothing without a physics component or bound transforms. */
void __fastcall machine_keyframe_rigid_bodies(long machine_index, bool snap_immediately);

/* Returns true if the machine has a physics component and the key names a phantom function.
   A phantom is a volume that tracks overlapping objects and can push them.
   Writes the active flag, speed ratio or activity level as a real from 0 to 1 at value_address
   and a bool for whether it exceeds zero at positive_address.
   An unknown key or absent physics component returns false and leaves both outputs untouched. */
bool __stdcall machine_query_function_value(long object_index, long key, long value_address, long positive_address);

/* Plays a sound at a marker or starts an effect on the object. A missing marker uses the origin of node zero.
   Sound events on player-controlled units play only if the event permits it. Only bipeds pass other events
   to the footstep handler. The frame argument is unused. */
void __stdcall object_play_animation_event(long object_index, real frame, s_animation_frame_event const *event);

#endif
