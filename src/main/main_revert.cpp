// @flags /O2 /Gr
// Goes back to the last checkpoint, for the main loop. The request says which sounds keep playing.
// After repeated quick reverts, game_state_count_quick_reverts can select the older checkpoint.
// The checkpoint supplies its own section of the map (BSP), so a pending switch no longer applies.

#include "base_definitions.h"
#include "main_globals.h"
#include "main_revert.h"
#include "game_state_memory.h"

// Cancels any pending BSP switch and tries to restore the selected checkpoint.
// The two sound requests in main_globals become the flags beside game_state_restore_selected_save.
// The first keeps ordinary music and loops with separate front and rear effect levels.
// Cinematic music needs both flags.
// If the checkpoint fails the checks before loading, game_state_restore_selected_save requests a map restart.
// @retail 0x12ba30
void main_perform_revert(void)
{
	// A true comparison gives 1, which is k_revert_keep_sounds_flag. A false comparison gives 0.
	dword restore_flags = main_globals.preserves_revert_sounds != 0;
	if (main_globals.preserves_cinematic_music)
		restore_flags |= k_revert_keep_cinematic_music_flag;
	else
		restore_flags &= ~k_revert_keep_cinematic_music_flag;
	if (main_globals.switch_structure_bsp)
	{
		main_globals.switch_structure_bsp = false;
		main_globals.requested_bsp_index = NONE;
	}
	game_state_restore_selected_save(restore_flags);
	main_globals.preserves_revert_sounds = false;
	main_globals.preserves_cinematic_music = false;
	main_globals.revert_pending = false;
}
