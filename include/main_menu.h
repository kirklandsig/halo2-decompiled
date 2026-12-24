/* The main menu recreates a button press for the controller that chose Xbox Live
   so it can resume that choice after account sign-in. */

#ifndef MAIN_MENU_H
#define MAIN_MENU_H

#include "base_definitions.h"

/* The first three fields match s_widget_event. The source follows the button number. */
struct s_main_menu_selection
{
	long type;
	long controller_index;
	long param;
	short source;
};
typedef char assert_main_menu_selection_size[(sizeof(s_main_menu_selection) == 0x10) ? 1 : -1];

#endif
