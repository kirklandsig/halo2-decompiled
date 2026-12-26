/* Builds a friend or clan member's row from the player's online status, pending messages, session
   membership and cached appearance. */

#ifndef ONLINE_Y_MENU_PLAYER_ROW_H
#define ONLINE_Y_MENU_PLAYER_ROW_H

class c_y_menu_list;
class c_ui_widget;
struct s_friend;

/* Show the name, status and icons. When friends is true, omit clan invitations from the message
   count. Otherwise omit friend requests. An empty row offers a friend request on the friends tab,
   or an invitation or clan creation on the clan tab. A NULL datum leaves the row untouched. */
void __stdcall y_menu_fill_player_row(
	c_y_menu_list *list, bool friends, bool empty, c_ui_widget *item, s_friend *datum);

#endif
