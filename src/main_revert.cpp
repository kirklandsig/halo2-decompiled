// @flags /O2 /Gr
// The main loop tries to restore the selected checkpoint with the requested sound settings.
// After repeated quick reverts, game_state_count_quick_reverts can select the older checkpoint.
// The checkpoint supplies its own
// section of the map (BSP), so a pending switch no longer applies.

#include "base_definitions.h"
#include "main_globals.h"
#include "main_revert.h"
#include "game_state_memory.h"

#define k_revert_preserve_cinematic_music_flag 2

// Cancels any pending BSP switch and tries to restore the selected checkpoint.
// preserves_revert_sounds becomes bit 0 of restore_flags. It keeps ordinary music and looping sounds
// whose class uses separate front and rear effect levels. preserves_cinematic_music becomes bit 1.
// Keeping cinematic music requires both flags.
// If the checkpoint fails the checks before loading, game_state_restore_selected_save requests a map restart.
// @retail 0x12ba30
void main_perform_revert(void)
{
	dword restore_flags = main_globals.preserves_revert_sounds != 0;
	if (main_globals.preserves_cinematic_music)
		restore_flags |= k_revert_preserve_cinematic_music_flag;
	else
		restore_flags &= ~k_revert_preserve_cinematic_music_flag;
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
