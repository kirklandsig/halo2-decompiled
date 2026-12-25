/* The dialogs that report an error or ask a question: one with an "ok" button and one with two choices
   (src/dialog_screens.cpp). */

#ifndef DIALOG_SCREENS_H
#define DIALOG_SCREENS_H

#include "base_definitions.h"
#include "screen_widgets.h"

/* A dialog's definition, as ui_definition_get_dialog reads it (0x20 bytes): the string list and the ids of
   its strings, and its screen. default_choice sets the initial focus: 1 the first, 2 the
   second. */
struct s_dialog_definition
{
	long dialog_id;
	byte unknown04[2];
	char default_choice;
	byte unknown07;
	long string_list_index;
	long title;
	long message;
	long first_choice;
	long second_choice;
	short screen_id;
	byte unknown1e[2];
};

/* Each update passes the screen and dialog ID. Returning true requests the closing animation. */
typedef bool (__stdcall *dialog_closed_callback)(c_ui_screen *screen, long dialog_id);

/* called when the player chooses, with the player's controller; true closes the dialog */
typedef bool (__stdcall *dialog_choice_callback)(long controller_index);

/* what the two dialogs have in common: the texts and the closing */
class c_dialog_screen : public c_ui_screen
{
public:
	c_dialog_screen(long screen_id, long channel, long window_slot, word user_flags);

	virtual void update_tree();
	/* Consumes B, Y and Back. The two-choice dialog intercepts B and Back first to select choice two. */
	virtual bool handle_event(s_widget_event *event);

	/* Each dialog builds its button or list before assigning new IDs to the widget tree. */
	virtual void load(void *parameters) { c_ui_widget::initialize(); }
	virtual screen_load_proc get_load_proc() = 0;

	void set_dialog(long dialog_id, bool unused);

	long dialog_id;
	word title[0x100];
	word message[0x100];
	word first_choice[0x100];
	word second_choice[0x100];
	char default_choice;
	byte unknowne15[3];
	dialog_closed_callback closed;
};

/* Opens the "ok" dialog. a and b are the window channel and the window, and user_flags has a bit for each
   controller that can answer. Without a choice callback, pressing OK closes the dialog. */
void dialog_ok_show(long a, long dialog_id, long b, short user_flags, dialog_choice_callback chosen, dialog_closed_callback closed);

/* opens the ok/cancel dialog; the second function gives it a callback for the first choice only */
void dialog_choice_show(long a, long dialog_id, long b, short user_flags, dialog_choice_callback first_chosen, dialog_choice_callback second_chosen, dialog_closed_callback closed);
void dialog_choice_show_default(long a, long b, short user_flags, dialog_choice_callback first_chosen, long dialog_id);

void ui_definition_get_dialog(s_dialog_definition *definition, long dialog_id);

#endif
