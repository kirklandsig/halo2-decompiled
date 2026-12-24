/* port/checks/faults_test.cpp: for port/checks/test.py, the places of the
   game's source that were mended after the checkers found them, each run
   from the game's own file with the values that showed the fault and no
   game data. PORT_CHECKS_FAULT picks the place; the program's exit status
   is 0 when the game's function gave what the console gives, and the test
   reads what the checker said besides.

   1  src/sound_playback.cpp, sound_definition_can_play: a sound's count of pitch
      ranges, 2 in the first level's data, was read as a bool. */

#if PORT_CHECKS_FAULT == 1
#include "../../src/sound_playback.cpp"

/* what the function reads of the game's other files, and the constant one
   of the file's own globals starts from before main */
s_tag_instance *g_tag_instances;
s_sound_globals *g_sound_globals_definition;
extern const real g_sound_milliseconds_per_unit = 1.0f;

extern "C" int __cdecl main(void)
{
	static s_tag_instance tags[1];
	static s_sound_definition_flags definition;
	static s_sound_globals_entries_view view;
	static __typeof__(*view.pitch_ranges) ranges[1];

	definition.format = 1;
	((byte *)&definition)[0xa] = 2; /* the count, whatever the field's type */
	ranges[0].count = 1;
	view.pitch_ranges = ranges;
	*(byte **)((byte *)&tags[0] + 8) = (byte *)&definition;
	g_tag_instances = tags;
	g_sound_globals_definition = (s_sound_globals *)&view;
	return sound_definition_can_play(0) == 1 ? 0 : 3;
}
#endif
