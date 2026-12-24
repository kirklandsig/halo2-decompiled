// @flags /O1 /Oi /arch:SSE /Gr
/* UNKNOWN_2CB350.CPP: refreshing the player color screen (built with SSE,
   apart from its neighbours in unknown_2c4e9c.cpp) */

#include <string.h>
#include "unknown_11c920.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "unknown_19b510.h"
#include "user_interface_lists.h"
#include "unknown_19b516.h"
#include "unknown_234c64.h"

void function_2b10a3(c_class_2b0b5e *widget, dword const *appearance, long type);

/* a screen that edits the profile settings, keeping a copy to restore */
class c_screen_45d2b8 : public c_screen_with_menu
{
public:
	c_screen_45d2b8(long screen_id, long a, long b, word user_flags, void *list);

	virtual bool v10(s_widget_event *event);
	virtual screen_load_proc get_load_proc() = 0;

	bool changed;
	byte unknown615[3];
	dword settings[0x78];
};

/* the player color screen (vtable 0x45d398): one screen for each of the
   four colors */
class c_screen_45d398 : public c_screen_45d2b8
{
public:
	c_screen_45d398(long a, long b, word user_flags);
	virtual void v3();

	/* focuses the color the profile has */
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_choose_player_color_list list;
	long index;
};

// @retail 0x2cb350
void c_screen_45d398::v3()
{
	if (!ANIMATION_FLAG(animation, 1))
	{
		short color = (short)list.get_focused_datum();
		long index = this->index;
		long previous_color = (char)g_54e5d0.settings.colors[index];
		long valid_color = color < -1 ? -1 : (color > 17 ? 17 : color);
		if (valid_color == color)
			previous_color = color;
		g_54e5d0.settings.colors[index] = (byte)previous_color;
	}
	c_class_2b0b5e *model = (c_class_2b0b5e *)find_child(7, 0, false);
	if (model)
		function_2b10a3(model, (dword const *)g_54e5d0.settings.colors, 0);
	model = (c_class_2b0b5e *)find_child(7, 1, false);
	if (model)
		function_2b10a3(model, (dword const *)g_54e5d0.settings.colors, 1);
	c_class_1a2c81::v3();
}
