/* The main loop handles requests to switch sections of a map or quit to the menu. */

#ifndef MAIN_QUIT_AND_BSP_SWITCH_H
#define MAIN_QUIT_AND_BSP_SWITCH_H

/* Switches to the requested section of the map (BSP) and clears the request. In campaign, requests the
   same HUD notice for the first local player on completion or cancellation. Even a failed switch
   requests it before recovery tries the main menu. */
void __fastcall main_perform_change_bsp(void);

/* Starts saving changed profiles. Solo campaign first tries to load the selected checkpoint and save
   the result to the profile. Pauses play behind the progress screen and requests the campaign
   lobby for cooperative play or the main menu otherwise. */
void __fastcall main_perform_quit(void);

#endif
