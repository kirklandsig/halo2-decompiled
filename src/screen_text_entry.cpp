// @flags /O1 /arch:SSE /Gr
/* The virtual keyboard edits names and messages in place. The entry type determines the prompt,
   what text the keyboard accepts and what happens when the player chooses Done.
   Start at virtual_keyboard_open or virtual_keyboard_open_for_variant. The rules for each entry type stand in
   g_virtual_keyboard_type_rules_table, and the handlers for Done (finish_...) near the end of the file.
   move_focus navigates the key grid. render draws the selection and the blinking cursor. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include <string.h>
#include <ctype.h>
#include <wchar.h>
#include <math.h>
#include "globals.h"
#include "bitmap_sequences.h"
#include "bitmap_pixels.h"
#include "render_pass_states.h"
#include "packed_shader_alpha.h"
#include "render_globals_definition.h"
#include "slot_handler.h"
#include "render_view_records.h"

#include "screen_text_entry.h"
#include "unicode_characters.h"
#include "menu_screens.h"
#include "window_manager.h"
#include "screen_widget_core.h"
#include "localized_string_tables.h"
#include "user_interface_text_parser.h"
#include "text_layout.h"
#include "unicode_strings.h"
#include "ui_drawing_and_resources.h"
#include "saved_game_catalog.h"
#include "saved_game_file_names.h"
#include "saved_preferences.h"
#include "player_profile_storage.h"
#include "player_slot_state.h"
#include "friends_and_clan_lists.h"
#include "record_pool.h"
#include "session_lobby.h"

/* This pragma keeps the memory clears consistent with the original's code. */
#pragma intrinsic(memset)
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "window_channels.h"
#include "ui_widget_base.h"
#include "dialog_screens.h"
#include "game_variant_validation.h"
#include "player_slot_sign_in.h"
#include "saved_game_storage.h"
#include "screen_ids.h"
#include "window_manager_variables.h"

c_ui_screen *__stdcall virtual_keyboard_screen_load(s_screen_parameters *parameters);
long online_team_create(long controller_index, XONLINE_TEAM_PROPERTIES const *properties);
bool gamertag_valid(word *string);

/* One key. Its button_index is the number of the key. */
class c_keyboard_key_widget : public c_menu_push_button
{
public:
	c_keyboard_key_widget();

	virtual bool handle_event(s_widget_event *event);
	virtual long get_image_frame();
};

enum
{
	k_keyboard_key_count = 0x2f,
	k_keyboard_row_count = 5,
	k_keyboard_column_count = 11,

	/* The first keys type their labels. The others control editing and the keyboard's layout. */
	k_keyboard_character_key_count = 36,
	_keyboard_key_backspace = k_keyboard_character_key_count,
	_keyboard_key_space,
	_keyboard_key_left,
	_keyboard_key_right,
	_keyboard_key_done,
	_keyboard_key_shift,
	_keyboard_key_accents,
	_keyboard_key_symbols,
	_keyboard_key_extra,
	/* shown in place of the two before when the entry allows no symbols; the focus cannot reach them */
	_keyboard_key_dead_symbols,
	_keyboard_key_dead_extra
};

/* The layouts that are on (c_virtual_keyboard_screen::key_flags), in the order of their keys. */
enum
{
	_keyboard_shift_bit = 0,
	_keyboard_accents_bit,
	_keyboard_symbols_bit,
	_keyboard_extra_bit,

	k_keyboard_shift_flag = 1 << _keyboard_shift_bit,
	k_keyboard_accents_flag = 1 << _keyboard_accents_bit,
	k_keyboard_symbols_flag = 1 << _keyboard_symbols_bit,
	k_keyboard_extra_flag = 1 << _keyboard_extra_bit
};

/* What check_string finds wrong with the text. */
enum e_keyboard_text_error
{
	_keyboard_text_accepted = 0,
	_keyboard_text_is_invalid,
	_keyboard_text_is_unavailable
};

/* The labels of the screen: the text that is typed, and the prompt. */
enum
{
	_keyboard_label_text = 2,
	_keyboard_label_prompt = 3
};

enum { k_keyboard_text_length = 0x100 };

/* The keyboard on screen and the text that it edits. */
class c_virtual_keyboard_screen : public c_ui_screen
{
public:
	c_virtual_keyboard_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual void render(long screen_rect_address);
	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	void update_title();
	char move_focus(long direction);
	long check_string();
	void press_key(short key);
	void finish();
	bool insert(word character);
	void clear_if_selected();
	void backspace();
	void move_cursor(long direction);
	void toggle_shift();
	void toggle_accents();
	void toggle_symbols();
	void toggle_extra();
	void update_keys();
	void update_string();
	void create_team();

	/* The entry type selects the keyboard rules. A variant can also supply a file type for name checks. */
	long type;
	long save_type;
	/* The keyboard saves this copy before shortening any names. Cancel restores as much
	   as the current length limit allows. */
	word original[k_keyboard_text_length];
	/* The length limit includes the terminator. */
	word *string;
	word *insertion_point;
	short maximum_length;
	/* The grid position determines which key has focus. */
	short row;
	short column;
	short key_flags;
	/* Typing replaces the entire initial string while it is selected. */
	bool is_all_selected;
	c_keyboard_key_widget keys[k_keyboard_key_count];
	/* A non-NONE value blocks press_key for messages. This screen initializes it to NONE
	   and never assigns it a task. */
	long team_task;
	/* The kinds for a clan edit its name, description, motto and URL in this record. */
	XONLINE_TEAM_PROPERTIES team;
};

/* s_keyboard_type::flags: what the text has to be like */
enum
{
	k_keyboard_needs_letter_or_digit_flag = 1 << 0,
	k_keyboard_allows_no_symbols_flag = 1 << 1,
	k_keyboard_allows_empty_text_flag = 1 << 2,
	k_keyboard_wants_gamertag_flag = 1 << 3
};

/* Each entry type combines character rules with an optional check for an available save name. */
struct s_keyboard_type
{
	dword flags;
	bool (__stdcall *check)(c_virtual_keyboard_screen *keyboard);
};

bool __stdcall virtual_keyboard_can_name_copy(c_virtual_keyboard_screen *keyboard);
bool __stdcall virtual_keyboard_can_name_profile(c_virtual_keyboard_screen *keyboard);
bool __stdcall virtual_keyboard_can_name_variant(c_virtual_keyboard_screen *keyboard);

/* by e_virtual_keyboard_type */
const s_keyboard_type g_virtual_keyboard_type_rules_table[] =
{
	{ k_keyboard_allows_no_symbols_flag, virtual_keyboard_can_name_profile },
	{ k_keyboard_allows_no_symbols_flag, virtual_keyboard_can_name_profile },
	{ k_keyboard_allows_no_symbols_flag, virtual_keyboard_can_name_profile },
	{ k_keyboard_allows_no_symbols_flag, virtual_keyboard_can_name_profile },
	{ k_keyboard_allows_no_symbols_flag, virtual_keyboard_can_name_profile },
	{ k_keyboard_allows_no_symbols_flag, virtual_keyboard_can_name_variant },
	{ k_keyboard_allows_no_symbols_flag, virtual_keyboard_can_name_variant },
	{ k_keyboard_allows_no_symbols_flag, virtual_keyboard_can_name_copy },
	{ k_keyboard_needs_letter_or_digit_flag, 0 },
	{ k_keyboard_needs_letter_or_digit_flag, 0 },
	{ k_keyboard_needs_letter_or_digit_flag, 0 },
	{ k_keyboard_needs_letter_or_digit_flag, 0 },
	{ k_keyboard_wants_gamertag_flag, 0 },
	{ k_keyboard_wants_gamertag_flag, 0 },
	{ k_keyboard_allows_empty_text_flag, 0 },
	{ k_keyboard_allows_empty_text_flag, 0 },
	{ k_keyboard_allows_no_symbols_flag, 0 },
	{ k_keyboard_allows_empty_text_flag, 0 },
	{ k_keyboard_allows_empty_text_flag, 0 },
	{ k_keyboard_allows_empty_text_flag, 0 },
	{ k_keyboard_allows_empty_text_flag, 0 }
};

/* These keys perform an action instead of inserting their label. Space inserts one space. */
enum
{
	_text_key_done = 0x4000517,
	_text_key_shift = 0x5000518,
	_text_key_accents = 0x9000519,
	_text_key_symbols = 0x700051a,
	_text_key_extra = 0x700051b,
	_text_key_space = 0x500051c,
	_text_key_backspace = 0x900051d,
	_text_key_left = 0xa00051e,
	_text_key_right = 0xb00051f
};

/* Each layout lists the string IDs of its key labels in key order. The keyboard looks up each ID
   in the screen's localized string list. The first 36 IDs label the character keys, ten in each of
   the first three rows and six in the fourth. A press inserts the label one character at a time.
   The remaining IDs label controls such as Extra at the end of the top row. */
const long g_virtual_keyboard_accent_label_table[k_keyboard_key_count + 1] =
{
	0xb000463, 0xb000464, 0xd000465, 0xc000466, 0xc000467, 0xb000468, 0xd000469, 0xd00046a, 0xc00046b, 0xc00046c,
		0xb000491, 0xb000492,
	0xb000493, 0xb000494, 0xb000495, 0xb000496, 0xb000497, 0xb000498, 0xb000499, 0xb00049a, 0xb00049b, 0xb00049c,
		0xb00049d, 0xb00049e,
	0xb00049f, 0xb0004a0, 0xb0004a1, 0xb0004a2, 0xb0004a3, 0xb0004a4, 0xb0004a5, 0xb0004a6, 0xb0004a7, 0xb0004a8,
		0xb0004a9, 0xb0004aa,
	_text_key_backspace, _text_key_space, _text_key_left, _text_key_right, _text_key_done, _text_key_shift,
		_text_key_accents, _text_key_symbols, _text_key_extra,
	_text_key_symbols, _text_key_extra, 0
};
const long g_virtual_keyboard_symbol_label_table[k_keyboard_key_count + 1] =
{
	0xa0004ab, 0xa0004ac, 0xc0004ad, 0xb0004ae, 0xb0004af, 0xa0004b0, 0xc0004b1, 0xc0004b2, 0xb0004b3, 0xb0004b4,
		0x80004b5, 0x80004b6,
	0x80004b7, 0x80004b8, 0x80004b9, 0x80004ba, 0x80004bb, 0x80004bc, 0x80004bd, 0x80004be, 0x80004bf, 0x80004c0,
		0x80004c1, 0x80004c2,
	0x80004c3, 0x80004c4, 0x80004c5, 0x80004c6, 0x80004c7, 0x80004c8, 0x80004c9, 0x80004ca, 0x80004cb, 0x80004cc,
		0x80004cd, 0x80004ce,
	_text_key_backspace, _text_key_space, _text_key_left, _text_key_right, _text_key_done, _text_key_shift,
		_text_key_accents, _text_key_symbols, _text_key_extra,
	_text_key_symbols, _text_key_extra, 0
};
const long g_virtual_keyboard_shifted_symbol_table[k_keyboard_key_count + 1] =
{
	0x100004cf, 0x100004d0, 0x120004d1, 0x110004d2, 0x110004d3, 0x100004d4, 0x120004d5, 0x120004d6, 0x110004d7,
		0x110004d8, 0xe0004d9, 0xe0004da,
	0xe0004db, 0xe0004dc, 0xe0004dd, 0xe0004de, 0xe0004df, 0xe0004e0, 0xe0004e1, 0xe0004e2, 0xe0004e3, 0xe0004e4,
		0xe0004e5, 0xe0004e6,
	0xe0004e7, 0xe0004e8, 0xe0004e9, 0xe0004ea, 0xe0004eb, 0xe0004ec, 0xe0004ed, 0xe0004ee, 0xe0004ef, 0xe0004f0,
		0xe0004f1, 0xe0004f2,
	_text_key_backspace, _text_key_space, _text_key_left, _text_key_right, _text_key_done, _text_key_shift,
		_text_key_accents, _text_key_symbols, _text_key_extra,
	_text_key_symbols, _text_key_extra, 0
};
const long g_virtual_keyboard_extra_label_table[k_keyboard_key_count + 1] =
{
	0x120004f3, 0x120004f4, 0x140004f5, 0x130004f6, 0x130004f7, 0x120004f8, 0x140004f9, 0x140004fa, 0x130004fb,
		0x130004fc, 0x80004fd, 0x80004fe,
	0x80004ff, 0x8000500, 0x8000501, 0x8000502, 0x8000503, 0x8000504, 0x8000505, 0x8000506, 0x8000507, 0x8000508,
		0x8000509, 0x800050a,
	0x800050b, 0x800050c, 0x800050d, 0x800050e, 0x800050f, 0x8000510, 0x8000511, 0x8000512, 0x8000513, 0x8000514,
		0x8000515, 0x8000516,
	_text_key_backspace, _text_key_space, _text_key_left, _text_key_right, _text_key_done, _text_key_shift,
		_text_key_accents, _text_key_symbols, _text_key_extra,
	_text_key_symbols, _text_key_extra, 0
};
const long g_virtual_keyboard_uppercase_label_table[k_keyboard_key_count + 1] =
{
	0x9000487, 0x9000488, 0xb000489, 0xa00048a, 0xa00048b, 0x900048c, 0xb00048d, 0xb00048e, 0xa00048f, 0xa000490,
		0xb000491, 0xb000492,
	0xb000493, 0xb000494, 0xb000495, 0xb000496, 0xb000497, 0xb000498, 0xb000499, 0xb00049a, 0xb00049b, 0xb00049c,
		0xb00049d, 0xb00049e,
	0xb00049f, 0xb0004a0, 0xb0004a1, 0xb0004a2, 0xb0004a3, 0xb0004a4, 0xb0004a5, 0xb0004a6, 0xb0004a7, 0xb0004a8,
		0xb0004a9, 0xb0004aa,
	_text_key_backspace, _text_key_space, _text_key_left, _text_key_right, _text_key_done, _text_key_shift,
		_text_key_accents, _text_key_symbols, _text_key_extra,
	_text_key_symbols, _text_key_extra, 0
};
const long g_virtual_keyboard_lowercase_label_table[k_keyboard_key_count] =
{
	0xb000463, 0xb000464, 0xd000465, 0xc000466, 0xc000467, 0xb000468, 0xd000469, 0xd00046a, 0xc00046b, 0xc00046c,
		0xb00046d, 0xb00046e,
	0xb00046f, 0xb000470, 0xb000471, 0xb000472, 0xb000473, 0xb000474, 0xb000475, 0xb000476, 0xb000477, 0xb000478,
		0xb000479, 0xb00047a,
	0xb00047b, 0xb00047c, 0xb00047d, 0xb00047e, 0xb00047f, 0xb000480, 0xb000481, 0xb000482, 0xb000483, 0xb000484,
		0xb000485, 0xb000486,
	_text_key_backspace, _text_key_space, _text_key_left, _text_key_right, _text_key_done, _text_key_shift,
		_text_key_accents, _text_key_symbols, _text_key_extra,
	_text_key_symbols, _text_key_extra
};

/* Where the keys are. Repeated key indices let wide keys such as Space and Backspace span several columns. */
const char g_virtual_keyboard_key_grid_table[k_keyboard_row_count][k_keyboard_column_count] =
{
	{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, _keyboard_key_extra },
	{ 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, _keyboard_key_shift },
	{ 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, _keyboard_key_accents },
	{ 30, 31, 32, 33, 34, 35, _keyboard_key_backspace, _keyboard_key_backspace, _keyboard_key_backspace,
		_keyboard_key_backspace, _keyboard_key_symbols },
	{ _keyboard_key_space, _keyboard_key_space, _keyboard_key_space, _keyboard_key_space, _keyboard_key_space,
		_keyboard_key_space, _keyboard_key_left, _keyboard_key_left, _keyboard_key_right, _keyboard_key_right,
		_keyboard_key_done }
};

const wchar_t g_gamertag_allowed_letters[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
wchar_t const *const g_gamertag_allowed_digits = L"0123456789";

/* Maximum lengths without the terminator. */
enum
{
	k_short_name_length = 16,
	k_long_text_length = 149
};

/* Gives the keyboard the text to edit. The original is saved for cancellation and the whole string selected.
   For a new clan, a null buffer tells the keyboard to use its own name field. */
// @retail 0x2381de
void virtual_keyboard_set_string(c_virtual_keyboard_screen *keyboard, word *string, short maximum_length)
{
	long length;

	if (keyboard->type == _virtual_keyboard_new_clan_name && !string)
	{
		string = keyboard->team.wszTeamName;
		maximum_length = k_short_name_length;
	}
	unicode_string_copy(keyboard->original, string, k_keyboard_text_length);
	keyboard->string = string;
	length = wcslen((wchar_t *)string);
	/* A variant copy loses the last two characters of its name if the name has at least three. */
	if (keyboard->type == _virtual_keyboard_copied_variant_name && length > 2)
	{
		keyboard->string[length - 2] = 0;
	}
	/* Short names normally have room for 16 characters and a terminator. The keyboard's own
	   clan name field has 16 slots including the terminator. A caller's clan name buffer follows
	   the normal short name limit. Longer fields keep existing text even past the insertion limit. */
	if (keyboard->type >= 0 && (keyboard->type <= _virtual_keyboard_unused_second_name_pair_b ||
		keyboard->type > _virtual_keyboard_message_text && keyboard->type <= _virtual_keyboard_new_clan_name))
	{
		keyboard->maximum_length = maximum_length > k_short_name_length + 1 ? k_short_name_length + 1 : maximum_length;
		if (maximum_length > k_short_name_length + 1)
		{
			keyboard->string[keyboard->maximum_length - 1] = 0;
		}
	}
	else
	{
		keyboard->maximum_length = maximum_length;
	}
	keyboard->maximum_length = keyboard->maximum_length > k_long_text_length + 1 ? k_long_text_length + 1 :
		keyboard->maximum_length;
	keyboard->insertion_point = keyboard->string + wcslen((wchar_t *)keyboard->string);
	keyboard->is_all_selected = true;
}

/* Opens the shared keyboard window for one controller. The caller must keep the buffer alive
   until the keyboard closes. For a clan name, description, motto or URL, the keyboard switches
   to the corresponding field in its own clan record when it builds the prompt. */
// @retail 0x238c21
void virtual_keyboard_open(long controller, long type, word *text, long maximum_count)
{
	s_screen_parameters parameters;
	c_virtual_keyboard_screen *keyboard;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, 1 << controller, _window_channel_keyboard,
		k_window_channel_shared_window, (long)virtual_keyboard_screen_load);
	keyboard = (c_virtual_keyboard_screen *)parameters.load(&parameters);
	keyboard->type = type;
	virtual_keyboard_set_string(keyboard, text, (short)maximum_count);
}

/* Opens the keyboard to name a new, saved or copied variant, as type says. save_type is the type of saved file
   whose names can conflict. For a copy, the keyboard trims the last two characters from names of at least
   three characters. */
// @retail 0x238c69
void virtual_keyboard_open_for_variant(long controller, long type, long save_type, word *name, long maximum_count)
{
	s_screen_parameters parameters;
	c_virtual_keyboard_screen *keyboard;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, 1 << controller, _window_channel_keyboard,
		k_window_channel_shared_window, (long)virtual_keyboard_screen_load);
	keyboard = (c_virtual_keyboard_screen *)parameters.load(&parameters);
	keyboard->type = type;
	virtual_keyboard_set_string(keyboard, name, (short)maximum_count);
	keyboard->save_type = save_type;
}

/* Sets the session name, clears the machine name and returns true so the keyboard closes.
   If networking is inactive, the names stay unchanged and the keyboard still closes. */
// @retail 0x238922
bool finish_session_name(c_virtual_keyboard_screen *keyboard)
{
	session_lobby_set_names(0, keyboard->string);
	return true;
}

// Creates a key without a number. The keyboard assigns its number later.
// @retail 0x23760b
c_keyboard_key_widget::c_keyboard_key_widget() :
	c_menu_push_button(NONE, 0)
{
}

// @retail 0x23763f destructor c_keyboard_key_widget

/* Handles input to the focused key and returns true if the key or a parent handles it.
   A presses the key. Other events go to the parent. When naming a new variant or a copy,
   B first deletes the file made for it if there is one. */
// @retail 0x237797
bool c_keyboard_key_widget::handle_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		c_virtual_keyboard_screen *keyboard = (c_virtual_keyboard_screen *)get_screen();

		if (event->param == _gamepad_button_a)
		{
			keyboard->press_key(button_index);
			return true;
		}
		if (event->param == _gamepad_button_b && (keyboard->type == _virtual_keyboard_copied_variant_name ||
			keyboard->type == _virtual_keyboard_new_variant_name) && g_window_manager.edited_variant_file_index != NONE)
		{
			saved_game_file_remove_from_storage(g_window_manager.edited_variant_file_index);
		}
	}
	return c_ui_widget::handle_event(event);
}

/* Returns the frame of the key's bitmap. A layout key that is on keeps the second frame even after focus moves
   to another key. */
// @retail 0x2377f6
long c_keyboard_key_widget::get_image_frame()
{
	c_virtual_keyboard_screen *keyboard = (c_virtual_keyboard_screen *)get_screen();

	switch (button_index)
	{
	case _keyboard_key_shift:
		if ((bool)(keyboard->key_flags & k_keyboard_shift_flag))
		{
			goto active;
		}
		return c_menu_push_button::get_image_frame();
	case _keyboard_key_accents:
		if ((bool)(((dword)(char)keyboard->key_flags >> _keyboard_accents_bit) & 1))
		{
			goto active;
		}
		return c_menu_push_button::get_image_frame();
	case _keyboard_key_symbols:
		if ((bool)(((dword)(char)keyboard->key_flags >> _keyboard_symbols_bit) & 1))
		{
			goto active;
		}
		return c_menu_push_button::get_image_frame();
	case _keyboard_key_extra:
		if ((bool)(((dword)(char)keyboard->key_flags >> _keyboard_extra_bit) & 1))
		{
			goto active;
		}
		return c_menu_push_button::get_image_frame();
	}
	return c_menu_push_button::get_image_frame();
active:
	return 1;
}

// Creates the keyboard screen, queues it in the window and returns it. The caller sets the entry type and
// buffer after the screen joins the queue and before the window builds it.
// @retail 0x23784f
c_ui_screen *__stdcall virtual_keyboard_screen_load(s_screen_parameters *parameters)
{
	c_virtual_keyboard_screen *screen = new c_virtual_keyboard_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

/* Initializes the keyboard and assigns each key its number and controller flags.
   The clan record is empty, there is no text and focus starts on Done, the last key of the grid. */
// @retail 0x23788f
c_virtual_keyboard_screen::c_virtual_keyboard_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_virtual_keyboard, channel, window_slot, user_flags),
	type(NONE),
	save_type(NONE),
	string(0),
	insertion_point(0),
	maximum_length(0),
	row(k_keyboard_row_count - 1),
	column(k_keyboard_column_count - 1),
	key_flags(0),
	is_all_selected(false),
	team_task(NONE)
{
	memset(&team, 0, sizeof(team));
	for (word key = 0; key < k_keyboard_key_count; key++)
	{
		keys[key].button_index = key;
		keys[key].user_flags = user_flags;
	}
	/* The team is cleared again after the keys are set up to match the original's code. */
	memset(&team, 0, sizeof(team));
}

// @retail 0x237958 deleting c_virtual_keyboard_screen
// @retail 0x237976 destructor c_virtual_keyboard_screen

// Gives the window the procedure that can create this screen again.
// @retail 0x237649
screen_load_proc c_virtual_keyboard_screen::get_load_proc()
{
	return virtual_keyboard_screen_load;
}

void virtual_keyboard_precache_key_glyphs(c_virtual_keyboard_screen *keyboard, long const *string_ids, long count);

/* Builds one pane of keys and requests the glyphs for their labels. An entry that allows no symbols shows the two dead
   keys in place of Symbols and Extra. */
// @retail 0x237998
void c_virtual_keyboard_screen::load(void *parameters)
{
	if (ui_definition_get_screen_tag(screen_id) != NONE)
	{
		c_ui_widget *buttons[k_keyboard_key_count];
		s_screen_layout layout =
		{
			0,
			1,
			{
				{ k_keyboard_key_count, buttons, 0, 0 }
			}
		};

		for (dword key = 0; key < k_keyboard_key_count; key++)
		{
			buttons[key] = &keys[key];
		}
		build(&layout);
	}
	c_ui_widget::initialize();
	virtual_keyboard_precache_key_glyphs(this, g_virtual_keyboard_lowercase_label_table, k_keyboard_key_count);
	virtual_keyboard_precache_key_glyphs(this, g_virtual_keyboard_accent_label_table, k_keyboard_key_count);
	virtual_keyboard_precache_key_glyphs(this, g_virtual_keyboard_extra_label_table, k_keyboard_key_count);
	virtual_keyboard_precache_key_glyphs(this, g_virtual_keyboard_symbol_label_table, k_keyboard_key_count);
	update_title();
	if (!(g_virtual_keyboard_type_rules_table[type].flags & (k_keyboard_allows_no_symbols_flag | k_keyboard_wants_gamertag_flag)))
	{
		keys[_keyboard_key_dead_extra].is_visible = false;
		keys[_keyboard_key_dead_symbols].is_visible = false;
	}
	else
	{
		keys[_keyboard_key_extra].is_visible = false;
		keys[_keyboard_key_symbols].is_visible = false;
	}
}

/* The titles and prompts of the entry types, as handles into the screen's string list.
   The unused name entries share a title and prompt in pairs, 8 with 9 and 10 with 11. */
enum
{
	_text_keyboard_title_profile = 0x20000449,
	_text_keyboard_title_variant = 0x1200044c,
	_text_keyboard_title_unused_first_name_pair = 0xd00044f,
	_text_keyboard_title_unused_second_name_pair = 0xf000451,
	_text_keyboard_title_friend = 0xe000453,
	_text_keyboard_title_clan_invite = 0x17000455,
	_text_keyboard_title_message = 0xd000457,
	_text_keyboard_title_session = 0x10000459,
	_text_keyboard_title_clan_name = 0x1100045b,
	_text_keyboard_title_clan_description = 0x1600045d,
	_text_keyboard_title_clan_motto = 0x1000045f,
	_text_keyboard_title_clan_url = 0xe000461,

	_text_keyboard_prompt_profile = 0x1d00044a,
	_text_keyboard_prompt_profile_without_editing = 0x2500044b,
	_text_keyboard_prompt_variant = 0x1600044d,
	_text_keyboard_prompt_variant_copy = 0x2500044e,
	_text_keyboard_prompt_unused_first_name_pair = 0x12000450,
	_text_keyboard_prompt_unused_second_name_pair = 0x14000452,
	_text_keyboard_prompt_friend = 0x12000454,
	_text_keyboard_prompt_clan_invite = 0x1b000456,
	_text_keyboard_prompt_message = 0x11000458,
	_text_keyboard_prompt_session = 0x1400045a,
	_text_keyboard_prompt_clan_name = 0x1500045c,
	_text_keyboard_prompt_clan_description = 0x1a00045e,
	_text_keyboard_prompt_clan_motto = 0x14000460,
	_text_keyboard_prompt_clan_url = 0x12000462
};

/* Sets the title and the prompt for this entry and moves focus to Done. Clan prompts also switch the edit buffer
   to the corresponding field of the clan record. */
// @retail 0x237a74
void c_virtual_keyboard_screen::update_title()
{
	c_label_widget_base *description = (c_label_widget_base *)find_child(_ui_widget_label, _keyboard_label_prompt,
		false);
	long title_id = _string_id_none;
	long description_id = _string_id_none;

	switch (type)
	{
	case _virtual_keyboard_new_profile:
	case _virtual_keyboard_new_profile_to_sign_in:
	case _virtual_keyboard_new_profile_to_edit:
	case _virtual_keyboard_profile_name:
		title_id = _text_keyboard_title_profile;
		description_id = _text_keyboard_prompt_profile;
		break;
	case _virtual_keyboard_new_profile_without_editing:
		title_id = _text_keyboard_title_profile;
		description_id = _text_keyboard_prompt_profile_without_editing;
		break;
	// A variant copy gets its own prompt under the same title.
	case _virtual_keyboard_new_variant_name:
	case _virtual_keyboard_saved_variant_name:
		title_id = _text_keyboard_title_variant;
		description_id = _text_keyboard_prompt_variant;
		break;
	case _virtual_keyboard_copied_variant_name:
		title_id = _text_keyboard_title_variant;
		description_id = _text_keyboard_prompt_variant_copy;
		break;
	case _virtual_keyboard_unused_first_name_pair_a:
	case _virtual_keyboard_unused_first_name_pair_b:
		title_id = _text_keyboard_title_unused_first_name_pair;
		description_id = _text_keyboard_prompt_unused_first_name_pair;
		break;
	case _virtual_keyboard_unused_second_name_pair_a:
	case _virtual_keyboard_unused_second_name_pair_b:
		title_id = _text_keyboard_title_unused_second_name_pair;
		description_id = _text_keyboard_prompt_unused_second_name_pair;
		break;
	case _virtual_keyboard_friend_gamertag:
		title_id = _text_keyboard_title_friend;
		description_id = _text_keyboard_prompt_friend;
		break;
	case _virtual_keyboard_clan_invite_gamertag:
		title_id = _text_keyboard_title_clan_invite;
		description_id = _text_keyboard_prompt_clan_invite;
		break;
	case _virtual_keyboard_message_text:
		title_id = _text_keyboard_title_message;
		description_id = _text_keyboard_prompt_message;
		break;
	case _virtual_keyboard_session_name:
		title_id = _text_keyboard_title_session;
		description_id = _text_keyboard_prompt_session;
		break;
	// The keyboard edits clan details directly in the clan record.
	case _virtual_keyboard_new_clan_name:
		title_id = _text_keyboard_title_clan_name;
		description_id = _text_keyboard_prompt_clan_name;
		virtual_keyboard_set_string(this, team.wszTeamName, k_short_name_length);
		break;
	case _virtual_keyboard_clan_description:
		title_id = _text_keyboard_title_clan_description;
		description_id = _text_keyboard_prompt_clan_description;
		virtual_keyboard_set_string(this, team.wszDescription, k_keyboard_text_length);
		break;
	case _virtual_keyboard_clan_motto:
		title_id = _text_keyboard_title_clan_motto;
		description_id = _text_keyboard_prompt_clan_motto;
		virtual_keyboard_set_string(this, team.wszMotto, k_keyboard_text_length);
		break;
	case _virtual_keyboard_clan_url:
		title_id = _text_keyboard_title_clan_url;
		description_id = _text_keyboard_prompt_clan_url;
		virtual_keyboard_set_string(this, team.wszURL, k_keyboard_text_length);
		break;
	}
	// The screen can show a title without a prompt.
	title.widget_text_set_from_screen(title_id);
	if (description)
	{
		description->widget_text_set_from_screen(description_id);
	}
	focus_first_child(&keys[_keyboard_key_done]);
}

// Advances the screen's animations. The keyboard adds nothing of its own.
// @retail 0x237bff
void c_virtual_keyboard_screen::update_tree()
{
	c_ui_screen::update_tree();
}

/* Moves the grid position in the direction of a widget event and returns the key there. It goes on until the
   key is a different one, wrapping at the edges of the grid. */
// @retail 0x237e06
char c_virtual_keyboard_screen::move_focus(long direction)
{
	char key = g_virtual_keyboard_key_grid_table[row][column];

	// Moving sideways skips the remaining columns of a wide key.
	switch (direction)
	{
	case _widget_event_up:
	{
		short *coordinate = &row;

		do
		{
			if (--*coordinate < 0)
			{
				*coordinate = k_keyboard_row_count - 1;
			}
		}
		while (g_virtual_keyboard_key_grid_table[row][column] == key);
		break;
	}
	case _widget_event_left:
	{
		short *coordinate = &column;

		do
		{
			if (--*coordinate < 0)
			{
				*coordinate = k_keyboard_column_count - 1;
			}
		}
		while (g_virtual_keyboard_key_grid_table[row][column] == key);
		break;
	}
	case _widget_event_down:
	{
		short *coordinate = &row;

		do
		{
			if (++*coordinate == k_keyboard_row_count)
			{
				*coordinate = 0;
			}
		}
		while (g_virtual_keyboard_key_grid_table[row][column] == key);
		break;
	}
	case _widget_event_right:
	{
		short *coordinate = &column;

		do
		{
			if (++*coordinate == k_keyboard_column_count)
			{
				*coordinate = 0;
			}
		}
		while (g_virtual_keyboard_key_grid_table[row][column] == key);
		break;
	}
	}
	return g_virtual_keyboard_key_grid_table[row][column];
}

/* Handles keyboard navigation and editing and returns true if the keyboard or a parent handles the event.
   Moving onto a layout key requests its glyphs in advance. Start chooses Done.
   B and Back restore the saved text up to the length limit before the base screen handles the press. */
// @retail 0x237f2a
bool c_virtual_keyboard_screen::handle_event(s_widget_event *event)
{
	bool result = false;
	if (event->type == _widget_event_up || event->type == _widget_event_left || event->type == _widget_event_down ||
		event->type == _widget_event_right)
	{
		/* Moving focus only precaches glyphs. Pressing a layout key changes the labels. */
		char key = move_focus(event->type);
		long const *string_ids;

		switch (key)
		{
		case _keyboard_key_shift:
			string_ids = g_virtual_keyboard_uppercase_label_table;
			if (key_flags & k_keyboard_shift_flag)
				string_ids = g_virtual_keyboard_lowercase_label_table;
			break;
		case _keyboard_key_accents:
			if (key_flags & k_keyboard_accents_flag)
				goto lowercase_labels;
			string_ids = g_virtual_keyboard_accent_label_table;
			break;
		case _keyboard_key_symbols:
			if (key_flags & k_keyboard_symbols_flag)
				goto lowercase_labels;
			string_ids = g_virtual_keyboard_symbol_label_table;
			break;
		case _keyboard_key_extra:
			if (key_flags & k_keyboard_extra_flag)
				goto lowercase_labels;
			string_ids = g_virtual_keyboard_extra_label_table;
			break;
		default:
			goto labels_done;
		}
		goto precache_labels;
lowercase_labels:
		string_ids = g_virtual_keyboard_lowercase_label_table;
precache_labels:
		virtual_keyboard_precache_key_glyphs(this, string_ids, k_keyboard_key_count);
labels_done:
		/* The focus goes past Symbols and Extra when the entry allows no symbols. */
		if (g_virtual_keyboard_type_rules_table[type].flags &
			(k_keyboard_allows_no_symbols_flag | k_keyboard_wants_gamertag_flag) &&
			(key == _keyboard_key_symbols || key == _keyboard_key_extra))
		{
			key = move_focus(event->type);
		}
		focus_first_child(&keys[key]);
		result = true;
	}
	else if (event->type == _widget_event_button)
	{
		/* The triggers move the cursor and either stick button toggles Shift.
		   X acts as Backspace and the white button inserts a space. */
		if (event->param == _gamepad_button_b || event->param == _gamepad_button_back)
		{
			if (string)
			{
				unicode_string_copy(string, original, maximum_length);
			}
		}
		else if (event->param == _gamepad_button_left_trigger)
		{
			move_cursor(-1);
			result = true;
		}
		else if (event->param == _gamepad_button_right_trigger)
		{
			move_cursor(1);
			result = true;
		}
		else if (event->param == _gamepad_button_x)
		{
			backspace();
			result = true;
		}
		else if (event->param == _gamepad_button_left_stick || event->param == _gamepad_button_right_stick)
		{
			toggle_shift();
			result = true;
		}
		else if (event->param == _gamepad_button_white)
		{
			insert(' ');
			result = true;
		}
		else if (event->param == _gamepad_button_start)
		{
			press_key(_keyboard_key_done);
			result = true;
		}
	}
	if (!result)
		result = c_ui_screen::handle_event(event);
	return result;
}

/* Checks the text by the rules of the entry. Returns an e_keyboard_text_error. */
// @retail 0x238114
long c_virtual_keyboard_screen::check_string()
{
	bool empty = string[0] == 0;
	s_keyboard_type const *keyboard_type = &g_virtual_keyboard_type_rules_table[type];
	bool has_alphanumeric = false;
	bool characters_valid = true;
	long result = _keyboard_text_accepted;

	for (long i = 0; string[i]; i++)
	{
		if (iswalnum(string[i]))
		{
			has_alphanumeric = true;
		}
		else if (!iswspace(string[i]))
		{
			characters_valid = false;
		}
	}
	bool valid = (!(keyboard_type->flags & k_keyboard_needs_letter_or_digit_flag) || has_alphanumeric) &&
		(!(keyboard_type->flags & k_keyboard_allows_no_symbols_flag) || characters_valid) &&
		((keyboard_type->flags & k_keyboard_allows_empty_text_flag) || !empty) &&
		(!(keyboard_type->flags & k_keyboard_wants_gamertag_flag) || gamertag_valid(string));
	if (valid)
	{
		if (keyboard_type->check && !keyboard_type->check(this))
			result = _keyboard_text_is_unavailable;
	}
	else
		result = _keyboard_text_is_invalid;
	return result;
}

/* Edits the text, changes the layout or finishes the entry according to the key pressed.
   A character key inserts as much of its label as fits. Done checks the text and leaves
   the keyboard open behind an error dialog if the check fails. */
// @retail 0x2382d6
void c_virtual_keyboard_screen::press_key(short key)
{
	if (type == _virtual_keyboard_message_text && team_task != NONE)
	{
		return;
	}
	switch (key)
	{
	case _keyboard_key_backspace:
		backspace();
		break;
	case _keyboard_key_space:
		insert(' ');
		break;
	case _keyboard_key_left:
		move_cursor(-1);
		break;
	case _keyboard_key_right:
		move_cursor(1);
		break;
	case _keyboard_key_done:
		// Without an entry type, Done accepts the text unchecked.
		if (type != NONE)
		{
			long dialog_id = 0;
			long error = check_string();

			if (error)
			{
				// Profile and variant names can be invalid or already taken.
				if (type > _virtual_keyboard_profile_name)
				{
					if (type > _virtual_keyboard_copied_variant_name)
					{
						if (type > _virtual_keyboard_unused_first_name_pair_b)
						{
							if (type > _virtual_keyboard_unused_second_name_pair_b)
							{
								dialog_id = type > _virtual_keyboard_clan_invite_gamertag ? _dialog_bad_message_text :
									_dialog_bad_gamertag;
							}
							else if (error == _keyboard_text_is_invalid)
								dialog_id = _dialog_bad_name_keyboard_types_10_and_11;
							else if (error == _keyboard_text_is_unavailable)
								dialog_id = _dialog_name_taken_keyboard_types_10_and_11;
						}
						else if (error == _keyboard_text_is_invalid)
							dialog_id = _dialog_bad_name_keyboard_types_8_and_9;
						else if (error == _keyboard_text_is_unavailable)
							dialog_id = _dialog_name_taken_keyboard_types_8_and_9;
					}
					else if (error == _keyboard_text_is_invalid)
						dialog_id = _dialog_bad_variant_name;
					else if (error == _keyboard_text_is_unavailable)
						dialog_id = _dialog_variant_name_taken;
				}
				else if (error == _keyboard_text_is_invalid)
					dialog_id = _dialog_bad_profile_name;
				else if (error == _keyboard_text_is_unavailable)
					dialog_id = _dialog_profile_name_taken;
				dialog_ok_show(_window_channel_dialog, dialog_id, k_window_channel_shared_window, user_flags, 0, 0);
				break;
			}
		}
		finish();
		break;
	case _keyboard_key_shift:
		// Shift changes letters and symbols but turns accents off.
		toggle_shift();
		break;
	case _keyboard_key_accents:
		toggle_accents();
		break;
	case _keyboard_key_symbols:
		toggle_symbols();
		break;
	case _keyboard_key_extra:
		toggle_extra();
		break;
	/* the keys that type their labels */
	case 0:
	case 1:
	case 2:
	case 3:
	case 4:
	case 5:
	case 6:
	case 7:
	case 8:
	case 9:
	case 10:
	case 11:
	case 12:
	case 13:
	case 14:
	case 15:
	case 16:
	case 17:
	case 18:
	case 19:
	case 20:
	case 21:
	case 22:
	case 23:
	case 24:
	case 25:
	case 26:
	case 27:
	case 28:
	case 29:
	case 30:
	case 31:
	case 32:
	case 33:
	case 34:
	case 35:
		{
			word const *text = keys[key].widget_get_text_buffer()->widget_get_text_buffer();

			for (long index = 0; text[index]; index++)
			{
				word character = text[index];

				// A hollow square replaces each private-use character.
				if (unicode_character_is_private_use(character))
				{
					character = k_hollow_square;
				}
				if (!insert(character))
				{
					break;
				}
			}
		}
		break;
	default:
		__assume(0);
	}
}

bool finish_profile_create(c_virtual_keyboard_screen *keyboard);
bool finish_profile_create_to_sign_in(c_virtual_keyboard_screen *keyboard);
bool finish_profile_create_to_edit(c_virtual_keyboard_screen *keyboard);
bool finish_profile_create_without_editing(c_virtual_keyboard_screen *keyboard);
bool finish_profile_rename(c_virtual_keyboard_screen *keyboard);
bool finish_variant_name(c_virtual_keyboard_screen *keyboard);
bool finish_variant_save(c_virtual_keyboard_screen *keyboard);
bool finish_friend_request_gamertag(c_virtual_keyboard_screen *keyboard);
bool finish_clan_invite_gamertag(c_virtual_keyboard_screen *keyboard);

/* Leaves the finished text in the edit buffer. These entries need no further action on Done. */
PRIVATE inline void finish_nothing(c_virtual_keyboard_screen *keyboard)
{
}

/* Uses the finished text as the entry type asks. A true result from the entry's handler starts the closing
   animation. Even a profile storage error lets the keyboard close once the error dialog opens. */
// @retail 0x238459
void c_virtual_keyboard_screen::finish()
{
	bool done = true;

	switch (type)
	{
	case _virtual_keyboard_new_profile:
		done = finish_profile_create(this);
		break;
	case _virtual_keyboard_new_profile_to_sign_in:
		done = finish_profile_create_to_sign_in(this);
		break;
	case _virtual_keyboard_new_profile_to_edit:
		done = finish_profile_create_to_edit(this);
		break;
	case _virtual_keyboard_new_profile_without_editing:
		done = finish_profile_create_without_editing(this);
		break;
	case _virtual_keyboard_profile_name:
		done = finish_profile_rename(this);
		break;
	case _virtual_keyboard_new_variant_name:
	case _virtual_keyboard_copied_variant_name:
		// New variants and copies open in the variant editor.
		done = finish_variant_name(this);
		break;
	case _virtual_keyboard_saved_variant_name:
		done = finish_variant_save(this);
		break;
	case _virtual_keyboard_friend_gamertag:
		done = finish_friend_request_gamertag(this);
		break;
	case _virtual_keyboard_clan_invite_gamertag:
		done = finish_clan_invite_gamertag(this);
		break;
	case _virtual_keyboard_session_name:
		done = finish_session_name(this);
		break;
	case _virtual_keyboard_new_clan_name:
		// The keyboard closes without waiting for the clan to form.
		create_team();
		break;
	case _virtual_keyboard_message_text:
		done = team_task == NONE;
		break;
	// These entries already hold the text the player typed.
	case _virtual_keyboard_unused_first_name_pair_a:
	case _virtual_keyboard_unused_first_name_pair_b:
	case _virtual_keyboard_unused_second_name_pair_a:
	case _virtual_keyboard_unused_second_name_pair_b:
	case _virtual_keyboard_clan_description:
	case _virtual_keyboard_clan_motto:
	case _virtual_keyboard_clan_url:
	case _virtual_keyboard_unused_without_prompt:
		finish_nothing(this);
		break;
	}
	if (done)
	{
		start_animation(_widget_animation_close);
	}
}

/* Returns true if it inserts the character at the cursor and releases Shift on success.
   A full buffer with no selection plays the error sound and leaves Shift unchanged. */
// @retail 0x238932
bool c_virtual_keyboard_screen::insert(word character)
{
	bool result = false;

	clear_if_selected();
	if (string)
	{
		long length = wcslen((wchar_t *)string) + 1;

		if (length < maximum_length)
		{
			long size = (length - (insertion_point - string)) * sizeof(word);

			if (size > 0)
			{
				memcpy(insertion_point + 1, insertion_point, size);
			}
			*insertion_point = character;
			insertion_point++;
			if (key_flags & k_keyboard_shift_flag)
			{
				toggle_shift();
			}
			ui_play_sound(_ui_sound_keyboard_character);
			result = true;
		}
		else
		{
			ui_play_sound(_ui_sound_error);
		}
	}
	return result;
}

/* Empties the text if the whole string is still selected, before typing or Backspace changes it. Moving the
   cursor first cancels the selection and keeps the text. */
// @retail 0x2389c7
void c_virtual_keyboard_screen::clear_if_selected()
{
	if (is_all_selected)
	{
		if (string)
		{
			unicode_string_copy(string, (word *)L"", maximum_length);
		}
		insertion_point = string;
		is_all_selected = false;
	}
}

/* Deletes the selected text or the character to the left of the cursor.
   If the initial text exceeds the insertion limit and the cursor is beyond that limit,
   Backspace cuts the text to the limit and moves the cursor one place left.
   The cursor sound plays even at the start of the string. */
// @retail 0x238a05
void c_virtual_keyboard_screen::backspace()
{
	clear_if_selected();
	if (insertion_point > string)
	{
		long size = (maximum_length - (insertion_point - string)) * sizeof(word);

		if (size > 0)
		{
			memcpy(insertion_point - 1, insertion_point, size);
		}
		string[maximum_length - 1] = 0;
		insertion_point--;
	}
	ui_play_sound(_ui_sound_keyboard_cursor);
}

/* Moves the cursor one character to the right for a positive direction or to the left for a negative one. This
   cancels the selection even if the cursor is already at the end. */
// @retail 0x238a63
void c_virtual_keyboard_screen::move_cursor(long direction)
{
	is_all_selected = false;
	if (direction > 0)
	{
		if (*insertion_point)
		{
			insertion_point++;
		}
	}
	else if (direction < 0)
	{
		if (insertion_point > string)
		{
			insertion_point--;
		}
	}
	ui_play_sound(_ui_sound_keyboard_cursor);
}

// Turns Shift on or off. It turns off Accents and Extra and keeps the current Symbols setting.
// @retail 0x238aa6
void c_virtual_keyboard_screen::toggle_shift()
{
	if (key_flags & k_keyboard_shift_flag)
		key_flags &= ~k_keyboard_shift_flag;
	else
		key_flags |= k_keyboard_shift_flag;
	key_flags &= ~(k_keyboard_accents_flag | k_keyboard_extra_flag);
	update_keys();
}

// Turns Accents on or off. It turns off Shift, Symbols and Extra.
// @retail 0x238acf
void c_virtual_keyboard_screen::toggle_accents()
{
	if (key_flags & k_keyboard_accents_flag)
		key_flags &= ~k_keyboard_accents_flag;
	else
		key_flags |= k_keyboard_accents_flag;
	key_flags &= ~(k_keyboard_shift_flag | k_keyboard_symbols_flag | k_keyboard_extra_flag);
	update_keys();
}

// Turns Symbols on or off. It turns off Accents and Extra and keeps the current Shift setting.
// @retail 0x238af8
void c_virtual_keyboard_screen::toggle_symbols()
{
	if (key_flags & k_keyboard_symbols_flag)
		key_flags &= ~k_keyboard_symbols_flag;
	else
		key_flags |= k_keyboard_symbols_flag;
	key_flags &= ~(k_keyboard_accents_flag | k_keyboard_extra_flag);
	update_keys();
}

// Turns Extra on or off. It turns off Shift, Accents and Symbols.
// @retail 0x238b21
void c_virtual_keyboard_screen::toggle_extra()
{
	if (key_flags & k_keyboard_extra_flag)
		key_flags &= ~k_keyboard_extra_flag;
	else
		key_flags |= k_keyboard_extra_flag;
	key_flags &= ~(k_keyboard_shift_flag | k_keyboard_accents_flag | k_keyboard_symbols_flag);
	update_keys();
}

/* Gives every key its label in the current layout. Shift selects capital letters or a second set of symbols.
   Accents and Extra each use a single layout and turn Shift off. */
// @retail 0x238b4a
void c_virtual_keyboard_screen::update_keys()
{
	bool accents = (bool)(((dword)key_flags >> _keyboard_accents_bit) & 1);
	bool symbols = (bool)(((dword)key_flags >> _keyboard_symbols_bit) & 1);
	bool extra = (bool)(((dword)key_flags >> _keyboard_extra_bit) & 1);
	bool shift = (bool)(key_flags & k_keyboard_shift_flag);
	c_keyboard_key_widget *key = keys;

	for (long i = 0; i < k_keyboard_key_count; i++, key++)
	{
		long string_handle;

		if (accents)
			string_handle = g_virtual_keyboard_accent_label_table[i];
		else if (symbols)
			string_handle = shift ? g_virtual_keyboard_shifted_symbol_table[i] :
				g_virtual_keyboard_symbol_label_table[i];
		else if (extra)
			string_handle = g_virtual_keyboard_extra_label_table[i];
		else if (shift)
			string_handle = g_virtual_keyboard_uppercase_label_table[i];
		else
			string_handle = g_virtual_keyboard_lowercase_label_table[i];
		key->widget_text_set_from_screen(string_handle);
	}
}

/* Starts clan creation. The task screen waits for the result and refreshes the player's clan details. */
// @retail 0x238bf1
void c_virtual_keyboard_screen::create_team()
{
	long controller_index = get_controller_index();
	long task_index = online_team_create(controller_index, &team);

	if (task_index != NONE)
	{
		online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_change, 0, 0);
	}
}

/* Copies the current edit buffer into the keyboard's text label. */
// @retail 0x238cba
void c_virtual_keyboard_screen::update_string()
{
	c_ui_widget *text = find_child(_ui_widget_label, _keyboard_label_text, false);

	if (text)
	{
		word *edit_text = string;

		if (edit_text)
		{
			text->widget_get_text_buffer()->set_text(edit_text);
		}
	}
}

/* Returns true if the text meets the gamertag rules. A gamertag has 1 to 15 characters and starts
   with an ASCII letter. The rest can contain ASCII letters, digits and single spaces between words. */
// @retail 0x238ce9
bool gamertag_valid(word *string)
{
	bool result = true;
	long i = 0;

	if (!string[0] || string[0] == ' ' || !wcschr(g_gamertag_allowed_letters, string[0]))
	{
		result = false;
	}
	else
	{
		// Digits and spaces are allowed after the first letter.
		for (; (short)i < XONLINE_GAMERTAG_SIZE; i++)
		{
			word *character = &string[(short)i];

			if (!*character)
			{
				break;
			}
			if (!result)
			{
				goto done;
			}
			if (*character != ' ' && !wcschr(g_gamertag_allowed_letters, *character) &&
				!wcschr(g_gamertag_allowed_digits, *character))
			{
				result = false;
			}
			else
			{
				// A space cannot precede another space or end the gamertag.
				if (iswspace(*character))
				{
					if ((short)(i + 1) >= XONLINE_GAMERTAG_SIZE)
						goto next_character;
					if (iswspace(string[(short)(i + 1)]))
					{
						result = false;
						goto next_character;
					}
				}
				short next = i + 1;

				if (next < XONLINE_GAMERTAG_SIZE)
				{
					word current = *character;
					if (iswspace(current) && !string[next])
						result = false;
				}
			}
next_character:
			;
		}
		// The terminating zero must fit in the gamertag buffer.
		if (result)
		{
			result = (short)i < XONLINE_GAMERTAG_SIZE;
		}
	}
done:
	return result;
}

enum { k_keyboard_key_font = 1 };

/* Requests the glyphs for a set of key labels in advance, using the font of the keys.
   It does not wait for the glyphs to load. The labels on screen stay unchanged. */
// @retail 0x238de7
void virtual_keyboard_precache_key_glyphs(c_virtual_keyboard_screen *keyboard, long const *string_ids, long count)
{
	word buffer[k_keyboard_text_length];

	buffer[0] = 0;
	for (long i = 0; i < count; i++)
	{
		localized_text_copy(screen_get_definition(keyboard)->string_list_index, string_ids[i], buffer);
		parse_text(buffer);
		text_string_is_ready(buffer, k_keyboard_key_font);
	}
}

// Returns true if the name for a variant copy is available for that save type.
// The name must be available even if the player leaves the suggested name unchanged.
// @retail 0x2380a6
bool __stdcall virtual_keyboard_can_name_copy(c_virtual_keyboard_screen *keyboard)
{
	return saved_game_name_is_available(keyboard->string, keyboard->save_type);
}

// Returns true if the proposed profile name is available, even if the player leaves it unchanged.
// @retail 0x2380c0
bool __stdcall virtual_keyboard_can_name_profile(c_virtual_keyboard_screen *keyboard)
{
	return saved_game_name_is_available(keyboard->string, _saved_game_type_profile);
}

// Returns true if the variant keeps its original name or the new name is available for that save type.
// @retail 0x2380d6
bool __stdcall virtual_keyboard_can_name_variant(c_virtual_keyboard_screen *keyboard)
{
	long result;
	wchar_t *proposed_name = (wchar_t *)keyboard->string;
	// The extra reference keeps the pointer on the stack as in the original's code.
	wchar_t **proposed_name_reference = &proposed_name;

	if (wcscmp(*proposed_name_reference, (wchar_t *)keyboard->original) == 0 ||
		saved_game_name_is_available(keyboard->string, keyboard->save_type))
	{
		result = true;
	}
	else
	{
		result = false;
	}
	/* Reading the low byte of the result matches the original's code. */
	return *(bool *)&result;
}

/* Creates a profile for the controller, opens the editor and returns true to close the keyboard.
   If creation fails, it shows the storage error and still returns true. */
// @retail 0x238537
bool finish_profile_create(c_virtual_keyboard_screen *keyboard)
{
	s_screen_parameters parameters;
	s_player_profile_settings settings;
	long profile_index;

	parameters.unused0c = 0;
	profile_index = player_profile_make(keyboard->get_controller_index(), keyboard->string);
	if (profile_index != NONE)
	{
		player_profile_load(profile_index, &settings);
		profile_edit_begin(keyboard->get_controller_index(), &settings, profile_index);
		player_slot_profile_get(keyboard->get_controller_index())->set_profile(profile_index);
		screen_parameters_initialize(&parameters, 0, 0, keyboard->user_flags,
			_window_channel_menu, k_window_channel_shared_window, (long)profile_edit_screen_load_new);
		parameters.load(&parameters);
	}
	else
	{
		dialog_show_profile_storage_error(g_saved_game_storage_globals.last_error, keyboard->user_flags);
	}
	return true;
}

/* Creates a profile, starts sign-in and returns true to close the keyboard.
   The player may need to choose an online account. If creation fails, the keyboard
   still closes after the storage error appears. */
// @retail 0x2385d6
bool finish_profile_create_to_sign_in(c_virtual_keyboard_screen *keyboard)
{
	s_player_profile_settings settings;
	long profile_index = player_profile_make(keyboard->get_controller_index(), keyboard->string);

	if (profile_index != NONE)
	{
		player_profile_load(profile_index, &settings);
		profile_edit_begin(keyboard->get_controller_index(), &settings, profile_index);
		player_slot_sign_in_profile(keyboard->get_controller_index(), profile_index);
	}
	else
	{
		dialog_show_profile_storage_error(g_saved_game_storage_globals.last_error, keyboard->user_flags);
	}
	return true;
}

/* Creates a profile, opens its editor and returns true to close the keyboard.
   The controller does not take the new profile. If creation fails, the keyboard
   still closes after the storage error appears. */
// @retail 0x238642
bool finish_profile_create_to_edit(c_virtual_keyboard_screen *keyboard)
{
	s_player_profile_settings settings;
	long profile_index = player_profile_make(keyboard->get_controller_index(), keyboard->string);

	if (profile_index != NONE)
	{
		s_screen_parameters parameters;

		player_profile_load(profile_index, &settings);
		profile_edit_begin(keyboard->get_controller_index(), &settings, profile_index);
		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, 0, keyboard->user_flags,
			_window_channel_menu, k_window_channel_shared_window, (long)profile_edit_screen_load_new);
		parameters.load(&parameters);
	}
	else
	{
		dialog_show_profile_storage_error(g_saved_game_storage_globals.last_error, keyboard->user_flags);
	}
	return true;
}

/* Creates a profile for the controller and returns true to close the keyboard.
   The editor stays closed. If creation fails, the keyboard still closes after
   the storage error appears. */
// @retail 0x2386c5
bool finish_profile_create_without_editing(c_virtual_keyboard_screen *keyboard)
{
	s_player_profile_settings settings;
	long profile_index = player_profile_make(keyboard->get_controller_index(), keyboard->string);

	if (profile_index != NONE)
	{
		player_profile_load(profile_index, &settings);
		profile_edit_begin(keyboard->get_controller_index(), &settings, profile_index);
		player_slot_profile_get(keyboard->get_controller_index())->set_profile(profile_index);
		profile_edit_end();
	}
	else
	{
		dialog_show_profile_storage_error(g_saved_game_storage_globals.last_error, keyboard->user_flags);
	}
	return true;
}

/* Renames the profile, ends the edit and returns true to close the keyboard.
   Ending the edit tries to save the profile and clears the edit buffer even if no profile is saved.
   A built-in profile keeps its name.
   The controller's preferences get the new name only if they refer to the profile being edited. */
// @retail 0x238742
bool finish_profile_rename(c_virtual_keyboard_screen *keyboard)
{
	long profile_index = g_window_manager.profile_edit.profile_index;
	long current;
	// The volatile copy keeps the original's separate read after the preferences lookup.
	volatile long saved_profile_index = profile_index;
	long controller_index = keyboard->get_controller_index();

	if (!SAVED_GAME_INDEX_IS_BUILTIN(profile_index))
	{
		unicode_string_copy(g_window_manager.profile_edit.settings.name, keyboard->string, k_profile_name_capacity);
	}
	if (controller_index != NONE)
	{
		global_preferences_get_profile_index(&current, controller_index);
		long saved_value = saved_profile_index;
		if (current == saved_value)
		{
			global_preferences_set_profile_name(controller_index,
				(wchar_t const *)g_window_manager.profile_edit.settings.name);
		}
	}
	profile_edit_end();
	return true;
}

/* Names a new variant or copy, opens the variant editor and returns true to close the keyboard.
   A built-in variant keeps its name. */
// @retail 0x2387a5
bool finish_variant_name(c_virtual_keyboard_screen *keyboard)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	if (!SAVED_GAME_INDEX_IS_BUILTIN(g_window_manager.edited_variant_file_index))
	{
		unicode_string_copy((word *)g_window_manager.edited_variant.name, keyboard->string, k_variant_name_capacity);
	}
	screen_parameters_initialize(&parameters, 0, 0, keyboard->user_flags, _window_channel_menu,
		k_window_channel_shared_window, (long)variant_editing_screen_load);
	if (parameters.load)
	{
		parameters.load(&parameters);
	}
	return true;
}

/* Requests a save of the name and pending edits and returns true to close the keyboard.
   The window manager clears the edit buffer even if the save fails.
   A built-in variant skips the save and keeps the edit buffer. The keyboard still closes. */
// @retail 0x2387fe
bool finish_variant_save(c_virtual_keyboard_screen *keyboard)
{
	if (!SAVED_GAME_INDEX_IS_BUILTIN(g_window_manager.edited_variant_file_index))
	{
		unicode_string_copy((word *)g_window_manager.edited_variant.name, keyboard->string, k_variant_name_capacity);
		game_variant_commit_changes();
	}
	return true;
}

/* Opens a friend request addressed to the typed gamertag and returns true to close the keyboard. */
// @retail 0x23882f
bool finish_friend_request_gamertag(c_virtual_keyboard_screen *keyboard)
{
	s_target_player_selection request;
	char name[XONLINE_GAMERTAG_SIZE];
	s_screen_parameters parameters;

	unicode_string_to_ascii(keyboard->string, name, XONLINE_GAMERTAG_SIZE);
	request.type = _target_player_typed_gamertag;
	strncpy(request.typed_gamertag, name, XONLINE_GAMERTAG_SIZE);
	request.typed_gamertag[XONLINE_GAMERTAG_SIZE - 1] = 0;
	window_manager_set_target_player(&request, _target_player_clan_forget);
	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, keyboard->user_flags,
		_window_channel_submenu, k_window_channel_shared_window,
		(long)xbox_live_message_send_screen_load_friend_request_to_gamertag);
	parameters.load(&parameters);
	return true;
}

/* Opens a clan invitation to the typed gamertag when the cached clan identity is valid
   and always returns true to close the keyboard. An invalid identity skips the invitation. */
// @retail 0x2388a1
bool finish_clan_invite_gamertag(c_virtual_keyboard_screen *keyboard)
{
	byte clan_info[k_local_clan_buffer_size];

	if (local_clan_get((s_local_clan_info *)clan_info))
	{
		s_target_player_selection request;
		char name[XONLINE_GAMERTAG_SIZE];
		s_screen_parameters parameters;

		unicode_string_to_ascii(keyboard->string, name, XONLINE_GAMERTAG_SIZE);
		request.type = _target_player_typed_gamertag;
		strncpy(request.typed_gamertag, name, XONLINE_GAMERTAG_SIZE);
		request.typed_gamertag[XONLINE_GAMERTAG_SIZE - 1] = 0;
		window_manager_set_target_player(&request, _target_player_clan_forget);
		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, 0, keyboard->user_flags,
			_window_channel_submenu, k_window_channel_shared_window,
			(long)xbox_live_message_send_screen_load_clan_invite_to_gamertag);
		parameters.load(&parameters);
	}
	return true;
}

#define k_opaque_white 0xffffffff

enum
{
	k_keyboard_clamp_selection = 1,
	k_keyboard_unclamped_cursor = 0
};

/* the pace of the cursor, which fades in and out about once every 2.1 seconds */
#define k_cursor_radians_per_millisecond 0.003f

/* Draws the selection and the cursor once the text has appeared, and hides them while it closes. */
// @retail 0x237c04
void c_virtual_keyboard_screen::render(long screen_rect_address)
{
	short_rectangle2d const *screen = (short_rectangle2d const *)screen_rect_address;
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, _keyboard_label_text, false);
	update_string();
	if (text && string && (dword)text->animation.last_step_time <= g_window_manager_time_ms &&
		!ANIMATION_FLAG(text->animation, _animation_closing_bit))
	{
		if (is_all_selected && string[0])
		{
			// Draw a white rectangle behind the text with the second image of the default bitmap.
			// Both draws use alpha blending. Only the selection clamps sampling to the image edges.
			byte *settings = g_globals_tag->render_globals_count ? g_globals_tag->render_globals : 0;
			long tag_index = ((s_render_globals_definition *)settings)->default_bitmap.tag_index;
			s_bitmap_element *sprite = &g_tag_instances[tag_index & k_tag_index_mask].bitmap->bitmaps[1];
			short_rectangle2d selected;
			text->widget_text_project_selection_bounds(screen, &selected);
			s_float_rect from, to;
			from.y0 = 0.0f;
			from.x0 = 0.0f;
			from.x1 = sprite->width;
			from.y1 = sprite->height;
			to.x0 = selected.left;
			to.x1 = selected.right;
			to.y0 = selected.top;
			to.y1 = selected.bottom;
			// ui_draw_sprite takes the first fields of a bitmap but also reads the flags behind them.
			ui_draw_sprite((s_sprite_element *)sprite, &from, &to, k_opaque_white,
				k_keyboard_clamp_selection, _blend_mode_alpha);
		}
		s_bitmap_element *cursor = ui_get_cursor_bitmap(0, 0);
		if (cursor)
		{
			// The const pointer keeps the time comparison above in the original operand order.
			real fade =
				(real)((cos(*(dword const *)&g_window_manager_time_ms * k_cursor_radians_per_millisecond) + 1.0f) * 0.5f);
			fade *= animation.scale;
			fade *= k_shader_alpha_scale;
			long alpha = real_to_long(fade);
			s_float_rect from, to;
			from.y0 = 0.0f;
			from.x0 = 0.0f;
			from.x1 = cursor->width;
			from.y1 = cursor->height;
			short_rectangle2d position;
			text->widget_text_project_cursor_bounds(screen, (insertion_point - string), &position);
			to.x0 = position.left;
			to.x1 = position.right;
			to.y0 = position.top;
			to.y1 = position.bottom;
			// White, with the fade as its opacity.
			ui_draw_sprite((s_sprite_element *)cursor, &from, &to,
				((dword)alpha << k_ui_alpha_shift) | k_pixel32_rgb_mask, k_keyboard_unclamped_cursor, _blend_mode_alpha);
		}
	}
}
