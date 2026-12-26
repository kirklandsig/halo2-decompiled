/* When to ask a player to reconnect an unplugged controller. */

#ifndef CONTROLLER_RECONNECT_DIALOG_H
#define CONTROLLER_RECONNECT_DIALOG_H

/* Returns true if the game may ask the player to reconnect the controller.
   A cutscene defers the prompt unless the main menu is running. */
bool __fastcall controller_reconnect_dialog_allowed(void);

#endif
