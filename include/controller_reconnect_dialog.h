/* When to ask a player to reconnect an unplugged controller. */

#ifndef CONTROLLER_RECONNECT_DIALOG_H
#define CONTROLLER_RECONNECT_DIALOG_H

/* Defers the prompt during cutscenes unless the main menu is running. */
bool __fastcall controller_reconnect_dialog_allowed(void);

#endif
