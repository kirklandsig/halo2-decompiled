/* Identify the front shared screen as the title screen, the virtual
   keyboard or another menu so the window can choose its controls.
   Follow the game's dispatch order and stop at the first window with
   a current or next screen. Only the current screen can give Escape
   a special role. With the default bindings a dialog over either screen
   still takes B. The window checks these records in the before-read callback. */
#include "window.h"
#ifndef __ANDROID__
#include "window_channels.h"
#include "screen_ids.h"

int PORT_WINDOW_CALL port_window_menu_screen(void)
{
	c_channel_window const *windows[] = {
		&g_window_manager.priority_dialog_window,
		&g_window_manager.dialog_windows[k_window_channel_shared_window],
		&g_window_manager.keyboard_window,
		&g_window_manager.submenu_windows[k_window_channel_shared_window],
		&g_window_manager.online_menu_window,
		&g_window_manager.menu_windows[k_window_channel_shared_window]
	};
	for (auto window : windows)
	{
		if (window->current)
		{
			switch (window->current->screen_id)
			{
			case _screen_title: return PORT_WINDOW_TITLE_SCREEN;
			case _screen_virtual_keyboard: return PORT_WINDOW_TYPING;
			default: return PORT_WINDOW_MENU;
			}
		}
		if (window->next)
			break;
	}
	return PORT_WINDOW_MENU;
}
#endif
