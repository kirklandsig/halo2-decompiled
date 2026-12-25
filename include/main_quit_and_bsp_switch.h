/* The main loop handles requests to switch sections of a map or quit to the menu. */

#ifndef MAIN_QUIT_AND_BSP_SWITCH_H
#define MAIN_QUIT_AND_BSP_SWITCH_H

/* The first local campaign player gets the same message when a BSP switch finishes or is cancelled. Even a
   failed switch queues the message before recovery tries the main menu. */
void __fastcall main_perform_change_bsp(void);

/* Quitting saves changed profiles and, for a solo campaign, the last checkpoint. The menu request can be
   made immediately because a map load waits for outstanding saves. */
void __fastcall main_perform_quit(void);

#endif
