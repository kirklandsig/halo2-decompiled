/* Background loops and reverbs reach the listener through cluster portals. Each sound takes its
   shortest path, counting both distance to the portal and travel between clusters. */

#ifndef SOUND_PORTAL_PATHS_H
#define SOUND_PORTAL_PATHS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	k_maximum_background_sounds = 64,	/* of a level, and as many sound environments */
	k_background_sound_mask_words = k_maximum_background_sounds / 32
};

enum e_background_sound_flag
{
	_background_sound_has_gains_flag = 0x1,	/* else inside, portal and outside are all 1 */
	/* these take the inside gain of the next background sound with the same loop */
	_background_sound_portal_like_next_flag = 0x2,
	_background_sound_outside_like_next_flag = 0x4,
	_background_sound_follows_weather_flag = 0x8
};

/* A background sound of the level. tag is its loop, detail_tag a second loop for a listener who is inside
   its clusters. range is the distance from the portal over which the gain changes, fade_time the seconds a
   fade takes. */
struct s_loop_path_sound
{
	byte unknown00[0x24];
	long tag;
	long unknown28;
	long detail_tag;
	byte unknown30[0x44 - 0x30];
	real range;
	dword flags;	/* e_background_sound_flag */
	real inside;
	real portal;
	real outside;
	real fade_time;
	byte unknown5c[8];
};
CHECK_SIZE(s_loop_path_sound, 0x64);
CHECK_OFFSET(s_loop_path_sound, range, 0x44);

/* The radius limits the path distance from another cluster. The fade defaults to two seconds when
   the absolute value of transition_time is below 0.0001 seconds. */
struct s_listener_environment_definition
{
	byte unknown00[0x24];
	long tag;
	real radius;
	real transition_time;
	byte unknown30[0x18];
};
CHECK_SIZE(s_listener_environment_definition, 0x48);
CHECK_OFFSET(s_listener_environment_definition, radius, 0x28);

struct s_portal_path_bsp;
union point3f;

/* Write up to 64 loop indices, nearest first. The local loop has distance zero and uses the nearest
   exit to a different loop, or NONE. A sound's own range takes precedence over maximum_range.
   Optional outputs give gains (real dB bits), portals, destination clusters and the number found.
   Without count, fill unused entries up to the level's loop count with NONE and silence. */
void __stdcall sound_portal_find_ambient_paths(
	s_portal_path_bsp *bsp, long cluster_index, point3f const *point, real maximum_range, long *indices,
	long *gains, long *portals, long *clusters, long *count);

/* Use the same ordering and optional outputs for environments. Write at most two entries,
   including any unused entries when count is NULL. */
void __stdcall sound_portal_find_environment_paths(
	s_portal_path_bsp *bsp, long cluster_index, point3f const *point, real maximum_range, long *indices,
	long *gains, long *portals, long *clusters, long *count);

#endif
