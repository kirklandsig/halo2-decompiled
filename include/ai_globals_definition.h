/* The globals tag sets how actors judge danger and combat strength, how high they can jump,
   how long an assault lasts and which dialogue to play. */

#ifndef AI_GLOBALS_DEFINITION_H
#define AI_GLOBALS_DEFINITION_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

enum { k_jump_height_count = 6, k_climb_type_count = 3, k_vault_type_count = 2 };

/* g_globals_tag holds these AI settings. Each threat value sets the threat an actor feels in that
   situation and the minimum smoothed threat needed for dialogue at that level. */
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
	long dialogue_tag_index; /* Vocalization rules and fallback lines, or NONE. */
	long default_playback_label; /* Used for a scripted actor line when the line supplies no label. */
	byte unknown6c[0x80 - 0x6c];
	real jump_speeds[k_jump_height_count]; /* Launch speed in world units per second, lowest class first. */
	/* Jump height in world units. A downward jump must drop less than this height. Zero skips the drop
	   test. actor_get_jump_speed uses the height to compute a speed for judging long falls. */
	real jump_heights[k_jump_height_count];
	real_bounds climb_height_bounds[k_climb_type_count];
	byte unknownc8[0xe0 - 0xc8];
	real_bounds vault_height_bounds[k_vault_type_count];
	byte unknownf0[0x120 - 0xf0];
	/* The time_limits entries are in seconds. Entry 0 limits time out of sight when a target comes
	   back into view. Entry 1 limits time out of sight on any tick. Entry 2 limits assault duration. */
	long timing_block_count;
	real *time_limits;
	byte unknown128[0x158 - 0x128];
	real actor_threshold; /* Minimum base strength for a strong character. */
	real object_threshold; /* Minimum combat strength for a powerful weapon. */
	real player_combat_strength; /* Base strength before adding the player's seat and weapons. */
	real aggressive_pursuit_bonus; /* Added to unit strength during an aggressive pursuit. */
};
CHECK_SIZE(s_ai_globals_definition, 0x168);
CHECK_OFFSET(s_ai_globals_definition, facing_enemy_threat, 0x0);
CHECK_OFFSET(s_ai_globals_definition, off_axis_fire_threat, 0x8);
CHECK_OFFSET(s_ai_globals_definition, aimed_fire_threat, 0x10);
CHECK_OFFSET(s_ai_globals_definition, point_blank_threat, 0x18);
CHECK_OFFSET(s_ai_globals_definition, recent_hit_threat, 0x20);
CHECK_OFFSET(s_ai_globals_definition, heavy_shield_damage_threat, 0x24);
CHECK_OFFSET(s_ai_globals_definition, light_body_damage_threat, 0x28);
CHECK_OFFSET(s_ai_globals_definition, heavy_body_damage_threat, 0x2c);
CHECK_OFFSET(s_ai_globals_definition, dialogue_tag_index, 0x64);
CHECK_OFFSET(s_ai_globals_definition, default_playback_label, 0x68);
CHECK_OFFSET(s_ai_globals_definition, jump_speeds, 0x80);
CHECK_OFFSET(s_ai_globals_definition, jump_heights, 0x98);
CHECK_OFFSET(s_ai_globals_definition, climb_height_bounds, 0xb0);
CHECK_OFFSET(s_ai_globals_definition, vault_height_bounds, 0xe0);
CHECK_OFFSET(s_ai_globals_definition, timing_block_count, 0x120);
CHECK_OFFSET(s_ai_globals_definition, time_limits, 0x124);
CHECK_OFFSET(s_ai_globals_definition, actor_threshold, 0x158);
CHECK_OFFSET(s_ai_globals_definition, object_threshold, 0x15c);
CHECK_OFFSET(s_ai_globals_definition, player_combat_strength, 0x160);
CHECK_OFFSET(s_ai_globals_definition, aggressive_pursuit_bonus, 0x164);

#endif
