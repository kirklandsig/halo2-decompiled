/* port/compat/late_inline.h: the game's functions that its source declares
   inline only after it has defined them, declared inline first. msvc.h
   includes it, so every game file reads it before its own text.

   Microsoft's compiler accepts

       dword f(long a) { ... }
       inline dword f(long a);

   and may expand f in place of a call from the second line on; one game
   file does this for three functions, so that a later function expands
   them where retail's code does. The C++ standard wants the inline
   declaration before the definition, and clang stops at the late one with
   an error that no option turns off. Declared inline here, before the game
   file's first line, each function is inline from its definition on, the
   late declaration only repeats it, and the game file is read unchanged.

   What this changes: the three become inline functions for the whole file
   (Microsoft's compiler treats them so from the late declaration on). No
   other game file names them, so an object that leaves out a copy nobody
   calls lacks nothing. In every other game file these lines declare three
   functions that the file never uses and three structure names that it
   never completes, which adds nothing to its object code.

   Each declaration must repeat the game's own, type for type (the names
   of the parameters do not matter). If the game's declaration changes, the
   one here declares another function, the game file fails as before with
   "inline declaration ... follows non-inline definition", and the line here
   needs the same change. If the game's late inline lines go, the lines here
   go with them: PORT_NO_LATE_INLINE turns this header off (the probe's
   --without late-inline), which shows whether a game file still needs it. */

#ifndef PORT_LATE_INLINE_H
#define PORT_LATE_INLINE_H

#if defined(__cplusplus) && !defined(PORT_NO_LATE_INLINE)

/* src/unknown_12a1b0.cpp: defined about line 1456 to 1485, declared inline
   about line 2473 to 2475. The three structures are defined in that file;
   dword is unsigned long (include/unknown_11c920.h). */
struct s_looping_playback_definition;
struct s_type_5ef569;
struct looping_sound_definition;

inline unsigned long looping_sound_get_permutations(s_looping_playback_definition *playback,
	s_type_5ef569 *sound, looping_sound_definition *definition, long track_index,
	short pitch_range_index, bool clear);
inline void looping_sound_set_permutations(s_type_5ef569 *sound,
	looping_sound_definition *definition, s_looping_playback_definition *playback,
	long track_index, short pitch_range_index, unsigned long permutations, short permutation);
inline long looping_sound_get_previous_permutation(looping_sound_definition *definition,
	s_looping_playback_definition *playback, long pitch_range_index);

#endif /* C++, and not turned off */

#endif /* PORT_LATE_INLINE_H */
