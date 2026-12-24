// stubs for the game functions outside 0x230000..0x23ffff that lane G's code
// calls and that are not decompiled yet (and a few of lane G's own, until
// they are written)
#include "base_definitions.h"
#include "screen_widgets.h"
#include "window_channels.h"
#include "user_interface_lists.h"
#include "online_y_menu.h"

/* callees of the campaign level select list and the game
   engine variant category list */








/* lane G's own, not written yet */


/* the screens' create functions (lane G, not written yet) */


/* callees of the screen widget code */



struct s_bitmap_view;


/* the custom game profile list (variant_selection_screens.cpp) */




/* settings_and_options_screens.cpp's list (only the member the stub defines) */
class c_potential_squad_leader_player_list
{
public:
	void handle_item(s_controller_reference **controller, long *item);
};


/* callees of user_interface_text_parser.cpp */

/* callees of the actions list (settings_and_options_screens.cpp) */


/* callees of the press start screen */



/* lane D */
struct _XONLINE_USER;

/* my own, not written yet */



/* lane D */



/* my own, not written yet */


struct s_widget_item;
class c_ui_widget;

/* callees of the campaign options list */

struct s_saved_game_header;
struct s_saved_game_read;
class c_campaign_options_list;

