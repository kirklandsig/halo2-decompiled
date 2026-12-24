// @flags /O2 /Gr
// The main loop restores the last checkpoint with the sound settings requested for this revert.
// The checkpoint supplies its own BSP, so a pending switch no longer applies.

#include "base_definitions.h"
#include "main_globals.h"

void game_state_restore_last_save(dword restore_flags);

// Bit 0 preserves revert sounds and bit 1 preserves cinematic music.
// If the checkpoint cannot be restored, game_state_restore_last_save requests a map restart.
// @retail 0x12ba30
void main_perform_revert(void)
{
	dword restore_flags = main_globals.preserves_revert_sounds != 0;
	if (main_globals.preserves_cinematic_music) restore_flags |= 2;
	else restore_flags &= ~2;
	if (main_globals.switch_structure_bsp)
	{
		main_globals.switch_structure_bsp = false;
		main_globals.requested_bsp_index = NONE;
	}
	game_state_restore_last_save(restore_flags);
	main_globals.preserves_revert_sounds = false;
	main_globals.preserves_cinematic_music = false;
	main_globals.revert_pending = false;
}
