/* DIALOG_SCREENS.H: the error dialog screens (dialog_screens.cpp) and the
   button widget the "ok" dialog holds */

#ifndef DIALOG_SCREENS_H
#define DIALOG_SCREENS_H

#include "base_definitions.h"
#include "screen_widgets.h"

/* a dialog's definition, as ui_definition_get_dialog reads it (0x20 bytes): the string list
   and the ids of its strings, the number of choices and its screen */
struct s_dialog_definition
{
	long dialog_id;
	byte unknown04[2];
	char choices;
	byte unknown07;
	long string_list_index;
	long title;
	long message;
	long first_choice;
	long second_choice;
	short screen_id;
	byte unknown1e[2];
};

/* called when a dialog closes, with the dialog id; true lets it close */
typedef bool (__stdcall *dialog_closed_callback)(c_ui_screen *screen, long dialog_id);

/* called when the player chooses, with the player's controller; true closes
   the dialog */
typedef bool (__stdcall *dialog_choice_callback)(long controller_index);

/* the base dialog screen (vtable 0x454640) */
class c_dialog_screen : public c_ui_screen
{
public:
	c_dialog_screen(long screen_id, long a, long b, word user_flags);

	virtual void v3();
	/* a press of B, back or start is the dialog's */
	virtual bool v10(s_widget_event *event);

	// The abstract dialog lays out its children; its concrete screen supplies the load procedure.
	virtual void v18(void *parameters) { c_ui_widget::v1(); }
	virtual screen_load_proc get_load_proc() = 0;

	void set_dialog(long dialog_id, bool unused);

	long dialog_id;
	word title[0x100];
	word message[0x100];
	word first_choice[0x100];
	word second_choice[0x100];
	char choices;
	byte unknowne15[3];
	dialog_closed_callback closed;
};

/* opens the "ok" dialog (0x19b527) */
void dialog_ok_show(long a, long dialog_id, long b, short user_flags, dialog_choice_callback chosen, dialog_closed_callback closed);

/* opens the ok/cancel dialog (0x19b5af), and without its second choice and
   closed callbacks (0x19b590) */
void dialog_choice_show(long a, long dialog_id, long b, short user_flags, dialog_choice_callback first_chosen, dialog_choice_callback second_chosen, dialog_closed_callback closed);
void dialog_choice_show_default(long a, long b, short user_flags, dialog_choice_callback first_chosen, long dialog_id);

void ui_definition_get_dialog(s_dialog_definition *definition, long dialog_id);

#endif
