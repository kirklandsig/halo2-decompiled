/* The main loop handles requests to switch sections of a map or quit to the menu. */

#ifndef MAIN_QUIT_AND_BSP_SWITCH_H
#define MAIN_QUIT_AND_BSP_SWITCH_H

/* The first local campaign player gets the same message when a BSP switch finishes or is cancelled. Even a
   failed switch queues the message before recovery tries the main menu. */
void __fastcall main_perform_change_bsp(void);

/* Saves changed profiles. In solo campaign, first tries to restore the last checkpoint and saves the
   resulting game state to the profile. Pauses play behind the progress screen and requests the campaign
   lobby for cooperative play or the main menu otherwise. */
void __fastcall main_perform_quit(void);

#endif
