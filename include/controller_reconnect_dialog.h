/* Whether the dialog that asks for an unplugged controller may show now.
   controller_reconnect_dialog_update asks before it shows the dialog. */

#ifndef CONTROLLER_RECONNECT_DIALOG_H
#define CONTROLLER_RECONNECT_DIALOG_H

/* False during a cutscene, but always true while the game loop runs the main menu (state 3). */
bool __fastcall controller_reconnect_dialog_allowed(void);

#endif
