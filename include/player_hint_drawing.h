/* Draws the message at the center of a player's view and the panel behind it: the betrayal prompt, a message of
   a script or the control hint that player_hints.cpp chose. */

#ifndef PLAYER_HINT_DRAWING_H
#define PLAYER_HINT_DRAWING_H

/* Selects and draws one message at the center of the player's view.
   A betrayal prompt takes priority over a scripted message, which in turn takes
   priority over the active hint. Disabling hints suppresses all three. */
void __fastcall player_hint_draw(long local_player_index);

#endif
