/* port/checks/faults_test.cpp: for port/checks/test.py, the places of the
   game's source that were mended after the checkers found them, each run
   from the game's own file with the values that showed the fault and no
   game data. PORT_CHECKS_FAULT picks the place; the program's exit status
   is 0 when the game's function gave what the console gives, and the test
   reads what the checker said besides.

   1  src/sound/sound_playback.cpp, sound_definition_can_play: a sound's count of pitch
      ranges, 2 in the first level's data, was read as a bool. */

#if PORT_CHECKS_FAULT == 1
#include "../../src/sound/sound_playback.cpp"

/* What sound_playback.cpp needs of the game's other files. The function reads
   the first two. The constant is here because one of that file's own globals
   takes its first value from it, before main */
s_tag_instance *g_tag_instances;
s_sound_globals *g_sound_globals_definition;
extern const real g_sound_milliseconds_per_unit = 1.0f;

extern "C" int __cdecl main(void)
{
	static s_tag_instance tags[1];
	static s_sound_definition definition;
	static s_sound_globals globals;
	static s_sound_pitch_range ranges[1];

	definition.format = _sound_format_packed; /* (the function refuses a sound of another format that is not WMA) */
	((byte *)&definition)[0xa] = 2; /* the count, whatever the field's type */
	ranges[0].permutation_count = 1;
	globals.pitch_ranges = ranges;
	tags[0].bytes = (byte *)&definition;
	g_tag_instances = tags;
	g_sound_globals_definition = &globals;
	return sound_definition_can_play(0) == 1 ? 0 : 3;
}
#endif
