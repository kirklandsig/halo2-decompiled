/* Finds the background loops and reverbs of a level that a listener hears, and the path that each takes.
   A level is divided into regions called clusters, and portals are the openings between them. A cluster names one
   background sound and one sound environment (reverb) by index, or NONE. Several clusters can share an index.
   Each index keeps one path, the shortest: the travel between the clusters plus the distance from the listener to
   the portal. The indices of the listener's own cluster are local and have distance zero.
   sound_looping_paths.cpp turns the paths into the loops and reverbs that play. */

#ifndef SOUND_PORTAL_PATHS_H
#define SOUND_PORTAL_PATHS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	k_maximum_background_sounds = 64,	/* of a level, and as many sound environments */
	k_background_sound_mask_words = k_maximum_background_sounds / 32	/* one bit per sound */
};

/* How a background sound sets its three gains (s_loop_path_sound). */
enum e_background_sound_flag
{
	_background_sound_has_gains_flag = 0x1,	/* otherwise all three gains start at 1 */
	/* These two take the portal gain or the outside gain from the next path with the same loop. The new value is the
	   inside gain of that path's sound, or 1 if it sets no gains, without the weather's fade. They count only for the
	   first loop chosen, and only while the nearest path is local. The search starts at the second path, so it can find
	   the chosen one itself. With or without these flags, the path it finds also supplies the portal distance.
	   A new outside gain changes nothing, because a local path blends toward the inside gain. */
	_background_sound_portal_like_next_flag = 0x2,
	_background_sound_outside_like_next_flag = 0x4,
	/* The weather's fade scales all three gains. The loop requests alternate tracks while the weather runs. */
	_background_sound_follows_weather_flag = 0x8
};

/* A background sound of the level. tag names its loop. The path search also reports sounds whose tag is NONE, and
   sound_ambience_update_loops skips them.
   detail_tag names a second loop, or NONE. It plays while this is the first sound chosen and the nearest path is local.
   The inside, portal and outside gains are linear.
   range is the longest full path at which the sound is heard. The distance to the portal alone sets the loop's
   target playback scale, which selects gain and pitch between the bounds of the loop's sounds. The target blends
   from the portal gain to the inside gain if the nearest path is local or the outside gain if not.
   The blend ends at range. If the absolute range is below 0.0001, it ends at the portal.
   Each update changes the loop's linear gain and its scale by at most the elapsed time divided by fade_time, in
   seconds.
   A fade_time within 0.0001 of zero stands for two seconds. */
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

/* A sound environment of the level. tag names its reverb.
   radius is the longest full path at which the reverb is heard. Closer to the portal than radius, the driver uses
   an arc around the listener to calculate speaker gains. The portal center's height affects how much the arc matters
   (sound_portal_angles.h).
   transition_time is how many seconds the reverb takes to fade in or out. sound_listener_update_environments takes two
   seconds if it is within 0.0001 of zero, and sound_environments_update raises anything below 0.001 to 0.001. */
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

/* Lists the background sounds within range of a point, nearest first, each index once. Several can name one loop.
   cluster_index is the valid cluster of the point. indices has room for k_maximum_background_sounds entries, and so has
   each other array that is passed.
   A portal that blocks sound is skipped. Among equally long paths to one index the last one counts.
   Each sound has its own range, and a range of zero counts too. fallback_range stands in only for a missing definition.
   The local sound keeps the listener's cluster. Its portal is the nearest exit to a cluster with another sound or none,
   at any distance, or NONE without such an exit.
   gains, portals, clusters and count are optional. A gain holds decibels as real bits and falls smoothly from full at
   distance zero to silence (-64 dB) at the range. It needs a definition and takes the range as at least 0.001 world
   units. clusters receives the cluster in which each sound lies.
   With count, the entries past it are left alone. Without count, they get NONE and silence, up to the number of
   background sounds in the level. */
void __stdcall sound_portal_find_ambient_paths(
	s_structure_bsp_tag *bsp, long cluster_index, point3f const *point, real fallback_range, long *indices,
	long *gains, long *portals, long *clusters, long *count);

/* Lists the one or two nearest sound environments within range of a point, nearest first, or none.
   The parameters and rules are those of sound_portal_find_ambient_paths, with the environment's radius as its range.
   Each array has room for k_sound_environment_count entries (two). With or without count, no entry is written past
   that or past the number of environments in the level. */
void __stdcall sound_portal_find_environment_paths(
	s_structure_bsp_tag *bsp, long cluster_index, point3f const *point, real fallback_range, long *indices,
	long *gains, long *portals, long *clusters, long *count);

#endif
