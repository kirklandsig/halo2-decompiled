/* At the center of the player's safe area, draws a panel with a betrayal prompt, a scripted message
   or the control hint that player_hints.cpp chose. */

#ifndef PLAYER_HINT_DRAWING_H
#define PLAYER_HINT_DRAWING_H

/* Draws one message at the center of the player's safe area.
   A betrayal prompt takes priority over a scripted message, which in turn takes
   priority over the active hint. Disabling hints suppresses all three. */
void __fastcall player_hint_draw(long local_user_index);

#endif
