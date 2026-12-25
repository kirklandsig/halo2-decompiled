#ifndef AI_GLOBALS_DEFINITION_H
#define AI_GLOBALS_DEFINITION_H

#include "base_definitions.h"
#include <stddef.h>

/* the ai's settings in the globals tag; the threats are the thresholds for lines of dialogue */
struct s_ai_globals_definition
{
	real facing_enemy_threat;
	byte unknown04[4];
	real off_axis_fire_threat;
	byte unknown0c[4];
	real aimed_fire_threat;
	byte unknown14[4];
	real point_blank_threat;
	byte unknown1c[4];
	real recent_hit_threat;
	real heavy_shield_damage_threat;
	real light_body_damage_threat;
	real heavy_body_damage_threat;
	byte unknown30[0x64 - 0x30];
	long dialogue_tag_index;
	byte unknown68[0x80 - 0x68];
	real jump_speeds[6];
	byte unknown98[0x120 - 0x98];
	/* The time_limits entries are in seconds. Entry 0 limits time out of sight when a target comes
	   back into view. Entry 1 limits time out of sight on any tick. Entry 2 limits assault duration. */
	long timing_block_count;
	real *time_limits;
};
typedef char assert_ai_globals_definition_size[(sizeof(s_ai_globals_definition) == 0x128) ? 1 : -1];
typedef char assert_ai_globals_definition_facing_enemy_threat[(offsetof(s_ai_globals_definition, facing_enemy_threat) == 0x0) ? 1 : -1];
typedef char assert_ai_globals_definition_off_axis_fire_threat[(offsetof(s_ai_globals_definition, off_axis_fire_threat) == 0x8) ? 1 : -1];
typedef char assert_ai_globals_definition_aimed_fire_threat[(offsetof(s_ai_globals_definition, aimed_fire_threat) == 0x10) ? 1 : -1];
typedef char assert_ai_globals_definition_point_blank_threat[(offsetof(s_ai_globals_definition, point_blank_threat) == 0x18) ? 1 : -1];
typedef char assert_ai_globals_definition_recent_hit_threat[(offsetof(s_ai_globals_definition, recent_hit_threat) == 0x20) ? 1 : -1];
typedef char assert_ai_globals_definition_heavy_shield_damage_threat[(offsetof(s_ai_globals_definition, heavy_shield_damage_threat) == 0x24) ? 1 : -1];
typedef char assert_ai_globals_definition_light_body_damage_threat[(offsetof(s_ai_globals_definition, light_body_damage_threat) == 0x28) ? 1 : -1];
typedef char assert_ai_globals_definition_heavy_body_damage_threat[(offsetof(s_ai_globals_definition, heavy_body_damage_threat) == 0x2c) ? 1 : -1];
typedef char assert_ai_globals_definition_dialogue_tag_index[(offsetof(s_ai_globals_definition, dialogue_tag_index) == 0x64) ? 1 : -1];
typedef char assert_ai_globals_definition_jump_speeds[(offsetof(s_ai_globals_definition, jump_speeds) == 0x80) ? 1 : -1];
typedef char assert_ai_globals_definition_timing_block_count[(offsetof(s_ai_globals_definition, timing_block_count) == 0x120) ? 1 : -1];
typedef char assert_ai_globals_definition_time_limits[(offsetof(s_ai_globals_definition, time_limits) == 0x124) ? 1 : -1];

#endif
