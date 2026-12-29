/* The main loop handles requests to switch sections of a map or quit to the menu. */

#ifndef MAIN_QUIT_AND_BSP_SWITCH_H
#define MAIN_QUIT_AND_BSP_SWITCH_H

/* Switches to the requested section of the map (BSP) and clears the request. In campaign, the first local
   player gets the HUD message for the end of a switch. Canceling a switch gives the same message.
   Even a failed switch queues the message before recovery tries the main menu. */
void __fastcall main_perform_change_bsp(void);

/* Saves changed profiles. In solo campaign, first tries to restore the last checkpoint and saves the
   resulting game state to the profile. Pauses play behind the progress screen and requests the campaign
   lobby for cooperative play or the main menu otherwise. */
void __fastcall main_perform_quit(void);

#endif
