/* The behavior that carries out a command script (4), the aim of the path recovery (0x81), and the lookup of a
   running behavior on the actor's stack. */

#ifndef ACTOR_BEHAVIOR_COMMAND_SCRIPT_H
#define ACTOR_BEHAVIOR_COMMAND_SCRIPT_H

#include "base_definitions.h"

struct s_slot_handler_1;

/* The level of the actor's behavior stack that runs the given type, or NONE. */
short __fastcall actor_behavior_find_level(long actor_index, short type);

void __stdcall actor_behavior_path_recovery_update_controls(long actor_index, long unused);

extern s_slot_handler_1 g_actor_behavior_command_script;

#endif
