/* Gives other code the view of a local player as the camera observer last computed it. */

#ifndef CAMERA_OBSERVER_VIEW_H
#define CAMERA_OBSERVER_VIEW_H

struct s_player_state;

/* Returns the view of a local player, or 0 if the index is NONE or no level part is loaded. */
s_player_state *__fastcall camera_observer_player_get_view_state(long index);

#endif
