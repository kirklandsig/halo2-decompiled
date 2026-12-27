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
	/* When the nearest path is local, these flags let the first chosen sound take its portal
	   or outside gain from the inside gain of the next path with the same loop, in distance order. */
	_background_sound_portal_like_next_flag = 0x2,
	_background_sound_outside_like_next_flag = 0x4,
	_background_sound_follows_weather_flag = 0x8
};

/* A background sound of the level. tag names its loop. When the nearest path is local, the first
   chosen sound supplies an extra loop through detail_tag. The path search includes sounds whose
   tag is NONE. The caller skips them when choosing loops in sound_looping_paths.cpp.
   range limits incoming paths and sets the distance over which gain changes from portal to inside or outside.
   These three gains are linear. A full fade takes fade_time seconds, or two if |fade_time| < 0.0001. */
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
CHECK_OFFSET(s_loop_path_sound, tag, 0x24);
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

struct s_structure_bsp_tag;
union point3f;

/* Find the background sounds within range and write their indices, nearest first.
   Write at most k_maximum_background_sounds indices. Several can name the same loop.
   The local sound has distance zero and keeps the listener's cluster. Its portal is the nearest
   exit to a different sound index, even one with no sound. Its portal is NONE if there is no such exit.
   Each sound's range takes precedence over fallback_range. Optional outputs give gains (real dB bits),
   portals, the cluster of each sound and the number found. Without count, fill unused entries up to
   the level's background sound count with NONE and silence. */
void __stdcall sound_portal_find_ambient_paths(
	s_structure_bsp_tag *bsp, long cluster_index, point3f const *point, real fallback_range, long *indices,
	long *gains, long *portals, long *clusters, long *count);

/* Write the indices of the two nearest sound environments within range, nearest first.
   Each environment's radius takes precedence over fallback_range.
   The optional gains, portals, clusters and count work as in sound_portal_find_ambient_paths.
   Write at most two entries, including unused entries when count is NULL, and never more than
   the level's environment count. */
void __stdcall sound_portal_find_environment_paths(
	s_structure_bsp_tag *bsp, long cluster_index, point3f const *point, real fallback_range, long *indices,
	long *gains, long *portals, long *clusters, long *count);

#endif
