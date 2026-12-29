/* A command script gives an actor one order at a time. This behavior turns each order into a behavior.
   This file also declares a search of the actor's behavior stack and the fire controls for path recovery
   when the actor repeatedly fails to find a firing position within reach. */

#ifndef ACTOR_BEHAVIOR_COMMAND_SCRIPT_H
#define ACTOR_BEHAVIOR_COMMAND_SCRIPT_H

#include "base_definitions.h"

struct s_slot;
struct s_slot_group_handler;

extern s_slot_group_handler g_actor_behavior_command_script;

/* Returns the first matching level starting at the root, or NONE. */
short __fastcall actor_behavior_find_level(long actor_index, short type);

/* Requests fire at a perceived or just lost target. Leaves the controls alone otherwise. */
void __stdcall actor_behavior_path_recovery_update_controls(long actor_index, s_slot *unused);

#endif
