// @flags /O2 /Gr
#include "base_definitions.h"
#include "main_globals.h"
void game_state_restore_last_save(dword arg_0);

// Returns the game to its last checkpoint and drops a waiting change of structure bsp.
// @retail 0x12ba30
void main_perform_revert(void)
{
	dword local_0 = main_globals.preserves_revert_sounds != 0;
	if (main_globals.preserves_cinematic_music) local_0 |= 2;
	else local_0 &= ~2;
	if (main_globals.switch_structure_bsp)
	{
		main_globals.switch_structure_bsp = false;
		main_globals.requested_bsp_index = NONE;
	}
	game_state_restore_last_save(local_0);
	main_globals.preserves_revert_sounds = false;
	main_globals.preserves_cinematic_music = false;
	main_globals.revert_pending = false;
}
