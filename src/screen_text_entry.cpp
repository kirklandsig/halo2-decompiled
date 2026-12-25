// @flags /O1 /arch:SSE /Gr
/* The virtual keyboard edits names and messages in place. The entry type determines the prompt,
   what text the keyboard accepts and what happens when the player chooses Done. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include <string.h>
#include <ctype.h>
#include <wchar.h>
#include <math.h>
#include "globals.h"
#include "bitmap_sequences.h"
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

c_ui_screen *__stdcall virtual_keyboard_screen_load(s_screen_parameters *parameters);
long online_team_create(long controller_index, XONLINE_TEAM_PROPERTIES const *properties);
bool gamertag_valid(word *string);

class c_keyboard_key_widget : public c_menu_push_button
{
public:
	c_keyboard_key_widget();

	virtual bool handle_event(s_widget_event *event);
	virtual long v17();
};

enum
{
	k_keyboard_key_count = 0x2f,

	/* Keys 0 through 35 type their labels. These keys control editing and the keyboard layout. */
	_keyboard_key_backspace = 0x24,
	_keyboard_key_space,
	_keyboard_key_left,
	_keyboard_key_right,
	_keyboard_key_done,
	_keyboard_key_shift,
	_keyboard_key_accents,
	_keyboard_key_symbols,
	_keyboard_key_extra
};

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

	/* The entry type selects the keyboard rules. A variant also has a file type for name checks. */
	long type;
	long save_type;
	/* The keyboard saves this copy before shortening any names. Cancel restores as much
	   as the current length limit allows. */
	word original[0x100];
	/* The end pointer marks the insertion point. The length limit includes the terminator. */
	word *string;
	word *end;
	short maximum_length;
	/* The grid position determines which key has focus. */
	short row;
	short column;
	/* Bits 0 to 3 track Shift, Accents, Symbols and Extra in key order (0x29 to 0x2c). */
	short key_flags;
	/* Typing replaces the entire initial string while it is selected. */
	bool is_all_selected;
	c_keyboard_key_widget keys[k_keyboard_key_count];
	/* The message editor (type 14) ignores on-screen keys while a team task is pending. */
	long team_task;
	/* Types 16 through 19 edit the clan's name, description, motto and URL in this record. */
	XONLINE_TEAM_PROPERTIES team;
};

/* Each entry type combines character rules with an optional check for an available save name.
   Bit 0 requires a letter or digit. Bit 1 allows only letters, digits and whitespace.
   Bit 2 allows empty text. Bit 3 applies the gamertag rules. */
struct s_keyboard_type
{
	dword flags;
	bool (__stdcall *check)(c_virtual_keyboard_screen *keyboard);
};

bool __stdcall virtual_keyboard_can_name_copy(c_virtual_keyboard_screen *keyboard);
bool __stdcall virtual_keyboard_can_name_profile(c_virtual_keyboard_screen *keyboard);
bool __stdcall virtual_keyboard_can_name_variant(c_virtual_keyboard_screen *keyboard);

const s_keyboard_type g_virtual_keyboard_type_rules_table[] =
{
	{ 2, virtual_keyboard_can_name_profile },
	{ 2, virtual_keyboard_can_name_profile },
	{ 2, virtual_keyboard_can_name_profile },
	{ 2, virtual_keyboard_can_name_profile },
	{ 2, virtual_keyboard_can_name_profile },
	{ 2, virtual_keyboard_can_name_variant },
	{ 2, virtual_keyboard_can_name_variant },
	{ 2, virtual_keyboard_can_name_copy },
	{ 1, 0 },
	{ 1, 0 },
	{ 1, 0 },
	{ 1, 0 },
	{ 8, 0 },
	{ 8, 0 },
	{ 4, 0 },
	{ 4, 0 },
	{ 2, 0 },
	{ 4, 0 },
	{ 4, 0 },
	{ 4, 0 },
	{ 4, 0 }
};

/* Each layout maps key indices to localized labels. Keys 0x2d and 0x2e repeat the Symbols and Extra
   labels but have no cells in the focus grid. */
const long g_virtual_keyboard_accent_label_table[0x30] =
{
	0xb000463, 0xb000464, 0xd000465, 0xc000466, 0xc000467, 0xb000468, 0xd000469, 0xd00046a, 0xc00046b, 0xc00046c, 0xb000491, 0xb000492,
	0xb000493, 0xb000494, 0xb000495, 0xb000496, 0xb000497, 0xb000498, 0xb000499, 0xb00049a, 0xb00049b, 0xb00049c, 0xb00049d, 0xb00049e,
	0xb00049f, 0xb0004a0, 0xb0004a1, 0xb0004a2, 0xb0004a3, 0xb0004a4, 0xb0004a5, 0xb0004a6, 0xb0004a7, 0xb0004a8, 0xb0004a9, 0xb0004aa,
	0x900051d, 0x500051c, 0xa00051e, 0xb00051f, 0x4000517, 0x5000518, 0x9000519, 0x700051a, 0x700051b, 0x700051a, 0x700051b, 0x0
};
const long g_virtual_keyboard_symbol_label_table[0x30] =
{
	0xa0004ab, 0xa0004ac, 0xc0004ad, 0xb0004ae, 0xb0004af, 0xa0004b0, 0xc0004b1, 0xc0004b2, 0xb0004b3, 0xb0004b4, 0x80004b5, 0x80004b6,
	0x80004b7, 0x80004b8, 0x80004b9, 0x80004ba, 0x80004bb, 0x80004bc, 0x80004bd, 0x80004be, 0x80004bf, 0x80004c0, 0x80004c1, 0x80004c2,
	0x80004c3, 0x80004c4, 0x80004c5, 0x80004c6, 0x80004c7, 0x80004c8, 0x80004c9, 0x80004ca, 0x80004cb, 0x80004cc, 0x80004cd, 0x80004ce,
	0x900051d, 0x500051c, 0xa00051e, 0xb00051f, 0x4000517, 0x5000518, 0x9000519, 0x700051a, 0x700051b, 0x700051a, 0x700051b, 0x0
};
const long g_virtual_keyboard_shifted_symbol_table[0x30] =
{
	0x100004cf, 0x100004d0, 0x120004d1, 0x110004d2, 0x110004d3, 0x100004d4, 0x120004d5, 0x120004d6, 0x110004d7, 0x110004d8, 0xe0004d9, 0xe0004da,
	0xe0004db, 0xe0004dc, 0xe0004dd, 0xe0004de, 0xe0004df, 0xe0004e0, 0xe0004e1, 0xe0004e2, 0xe0004e3, 0xe0004e4, 0xe0004e5, 0xe0004e6,
	0xe0004e7, 0xe0004e8, 0xe0004e9, 0xe0004ea, 0xe0004eb, 0xe0004ec, 0xe0004ed, 0xe0004ee, 0xe0004ef, 0xe0004f0, 0xe0004f1, 0xe0004f2,
	0x900051d, 0x500051c, 0xa00051e, 0xb00051f, 0x4000517, 0x5000518, 0x9000519, 0x700051a, 0x700051b, 0x700051a, 0x700051b, 0x0
};
const long g_virtual_keyboard_extra_label_table[0x30] =
{
	0x120004f3, 0x120004f4, 0x140004f5, 0x130004f6, 0x130004f7, 0x120004f8, 0x140004f9, 0x140004fa, 0x130004fb, 0x130004fc, 0x80004fd, 0x80004fe,
	0x80004ff, 0x8000500, 0x8000501, 0x8000502, 0x8000503, 0x8000504, 0x8000505, 0x8000506, 0x8000507, 0x8000508, 0x8000509, 0x800050a,
	0x800050b, 0x800050c, 0x800050d, 0x800050e, 0x800050f, 0x8000510, 0x8000511, 0x8000512, 0x8000513, 0x8000514, 0x8000515, 0x8000516,
	0x900051d, 0x500051c, 0xa00051e, 0xb00051f, 0x4000517, 0x5000518, 0x9000519, 0x700051a, 0x700051b, 0x700051a, 0x700051b, 0x0
};
const long g_virtual_keyboard_uppercase_label_table[0x30] =
{
	0x9000487, 0x9000488, 0xb000489, 0xa00048a, 0xa00048b, 0x900048c, 0xb00048d, 0xb00048e, 0xa00048f, 0xa000490, 0xb000491, 0xb000492,
	0xb000493, 0xb000494, 0xb000495, 0xb000496, 0xb000497, 0xb000498, 0xb000499, 0xb00049a, 0xb00049b, 0xb00049c, 0xb00049d, 0xb00049e,
	0xb00049f, 0xb0004a0, 0xb0004a1, 0xb0004a2, 0xb0004a3, 0xb0004a4, 0xb0004a5, 0xb0004a6, 0xb0004a7, 0xb0004a8, 0xb0004a9, 0xb0004aa,
	0x900051d, 0x500051c, 0xa00051e, 0xb00051f, 0x4000517, 0x5000518, 0x9000519, 0x700051a, 0x700051b, 0x700051a, 0x700051b, 0x0
};
const long g_virtual_keyboard_lowercase_label_table[0x2f] =
{
	0xb000463, 0xb000464, 0xd000465, 0xc000466, 0xc000467, 0xb000468, 0xd000469, 0xd00046a, 0xc00046b, 0xc00046c, 0xb00046d, 0xb00046e,
	0xb00046f, 0xb000470, 0xb000471, 0xb000472, 0xb000473, 0xb000474, 0xb000475, 0xb000476, 0xb000477, 0xb000478, 0xb000479, 0xb00047a,
	0xb00047b, 0xb00047c, 0xb00047d, 0xb00047e, 0xb00047f, 0xb000480, 0xb000481, 0xb000482, 0xb000483, 0xb000484, 0xb000485, 0xb000486,
	0x900051d, 0x500051c, 0xa00051e, 0xb00051f, 0x4000517, 0x5000518, 0x9000519, 0x700051a, 0x700051b, 0x700051a, 0x700051b
};

/* Repeated key indices let wide keys such as Space and Backspace span several columns. */
const char g_virtual_keyboard_key_grid_table[5][11] =
{
	{ 0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7, 0x8, 0x9, 0x2c },
	{ 0xa, 0xb, 0xc, 0xd, 0xe, 0xf, 0x10, 0x11, 0x12, 0x13, 0x29 },
	{ 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x2a },
	{ 0x1e, 0x1f, 0x20, 0x21, 0x22, 0x23, 0x24, 0x24, 0x24, 0x24, 0x2b },
	{ 0x25, 0x25, 0x25, 0x25, 0x25, 0x25, 0x26, 0x26, 0x27, 0x27, 0x28 }
};

const wchar_t g_gamertag_allowed_letters[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
wchar_t const *const g_gamertag_allowed_digits = L"0123456789";

/* The longest texts, without the terminator, and the room for the text as it was before. */
enum
{
	k_short_name_length = 16,
	k_long_text_length = 149,
	k_keyboard_text_length = 0x100
};

/* Saves the original text for cancellation and selects the whole string. For a new clan, a null buffer tells
   the keyboard to use its own name field. */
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
	/* A short name is cut to its limit. The limit of the longer fields restricts insertion without truncating
	   existing text. */
	if (keyboard->type >= 0 && (keyboard->type <= _virtual_keyboard_last_short_name || keyboard->type > _virtual_keyboard_message_text && keyboard->type <= _virtual_keyboard_new_clan_name))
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
	keyboard->maximum_length = keyboard->maximum_length > k_long_text_length + 1 ? k_long_text_length + 1 : keyboard->maximum_length;
	keyboard->end = keyboard->string + wcslen((wchar_t *)keyboard->string);
	keyboard->is_all_selected = true;
}

/* Opens the shared keyboard window for one controller. The caller's buffer stays in use until
   the keyboard closes. */
// @retail 0x238c21
void virtual_keyboard_open(long controller, long type, word *name, long maximum_count)
{
	s_screen_parameters parameters;
	c_virtual_keyboard_screen *keyboard;

	parameters.field_c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << controller, _window_channel_2, k_window_channel_shared_window, (long)virtual_keyboard_screen_load);
	keyboard = (c_virtual_keyboard_screen *)parameters.load(&parameters);
	keyboard->type = type;
	virtual_keyboard_set_string(keyboard, name, (short)maximum_count);
}

/* The mode selects a new variant (5), a save (6) or a copy (7). The file type determines which
   saved names can conflict with the proposed name. */
// @retail 0x238c69
void virtual_keyboard_open_for_variant(long controller, long mode, long type, word *name, long maximum_count)
{
	s_screen_parameters parameters;
	c_virtual_keyboard_screen *keyboard;

	parameters.field_c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << controller, _window_channel_2, k_window_channel_shared_window, (long)virtual_keyboard_screen_load);
	keyboard = (c_virtual_keyboard_screen *)parameters.load(&parameters);
	keyboard->type = mode;
	virtual_keyboard_set_string(keyboard, name, (short)maximum_count);
	keyboard->save_type = type;
}

/* Sets the local session name. The keyboard closes even if networking is inactive. */
// @retail 0x238922
bool finish_session_name(c_virtual_keyboard_screen *keyboard)
{
	session_lobby_set_names(0, keyboard->string);
	return true;
}

// @retail 0x23760b
c_keyboard_key_widget::c_keyboard_key_widget() :
	c_menu_push_button(NONE, 0)
{
}

// @retail 0x23763f destructor c_keyboard_key_widget

/* A (button 0) presses the focused key. For a new variant or a copy, B (button 1) requests
   deletion of the edited file if its index is set, then passes the event to the screen. */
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
		if (event->param == _gamepad_button_b && (keyboard->type == _virtual_keyboard_copied_variant_name || keyboard->type == _virtual_keyboard_new_variant_name) && g_window_manager.edited_variant_file_index != NONE)
		{
			saved_game_file_remove_from_storage(g_window_manager.edited_variant_file_index);
		}
	}
	return c_ui_widget::handle_event(event);
}

/* An active layout key keeps its second bitmap frame even after focus moves to another key. */
// @retail 0x2377f6
long c_keyboard_key_widget::v17()
{
	c_virtual_keyboard_screen *keyboard = (c_virtual_keyboard_screen *)get_screen();

	switch (button_index)
	{
	case 0x29:
		if ((bool)(keyboard->key_flags & 1))
		{
			goto active;
		}
		return c_menu_push_button::v17();
	case 0x2a:
		if ((bool)(((dword)(char)keyboard->key_flags >> 1) & 1))
		{
			goto active;
		}
		return c_menu_push_button::v17();
	case 0x2b:
		if ((bool)(((dword)(char)keyboard->key_flags >> 2) & 1))
		{
			goto active;
		}
		return c_menu_push_button::v17();
	case 0x2c:
		if ((bool)(((dword)(char)keyboard->key_flags >> 3) & 1))
		{
			goto active;
		}
		return c_menu_push_button::v17();
	}
	return c_menu_push_button::v17();
active:
	return 1;
}

// The caller sets the entry type and buffer after the screen joins the queue and before the window builds it.
// @retail 0x23784f
c_ui_screen *__stdcall virtual_keyboard_screen_load(s_screen_parameters *parameters)
{
	c_virtual_keyboard_screen *screen = new c_virtual_keyboard_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

/* The keyboard opens on channel a at window index b. Its initial grid position is Done. */
// @retail 0x23788f
c_virtual_keyboard_screen::c_virtual_keyboard_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(0xa7, channel, window_slot, user_flags),
	type(NONE),
	save_type(NONE),
	string(0),
	end(0),
	maximum_length(0),
	row(4),
	column(10),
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
	/* Clearing the team twice matches the original's code. */
	memset(&team, 0, sizeof(team));
}

// @retail 0x237958 deleting c_virtual_keyboard_screen
// @retail 0x237976 destructor c_virtual_keyboard_screen

// @retail 0x237649
screen_load_proc c_virtual_keyboard_screen::get_load_proc()
{
	return virtual_keyboard_screen_load;
}

void virtual_keyboard_precache_key_glyphs(c_virtual_keyboard_screen *keyboard, long const *string_ids, long count);

/* Builds one pane of keys and requests the glyphs for their labels. For fields that disallow
   symbols, the visible Symbols and Extra buttons are copies that the player cannot select. */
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
	if (!(g_virtual_keyboard_type_rules_table[type].flags & 0xa))
	{
		keys[0x2e].is_visible = false;
		keys[0x2d].is_visible = false;
	}
	else
	{
		keys[_keyboard_key_extra].is_visible = false;
		keys[_keyboard_key_symbols].is_visible = false;
	}
}

/* Sets the prompt for this entry and moves focus to Done. Clan prompts also switch the edit buffer
   to the corresponding field of the clan record. */
// @retail 0x237a74
void c_virtual_keyboard_screen::update_title()
{
	c_label_widget_base *description = (c_label_widget_base *)find_child(_ui_widget_label, 3, false);
	long title_id = 0;
	long description_id = 0;

	switch (type)
	{
	case 0:
	case 1:
	case 2:
	case 4:
		title_id = 0x20000449;
		description_id = 0x1d00044a;
		break;
	case 3:
		title_id = 0x20000449;
		description_id = 0x2500044b;
		break;
	case 5:
	case 6:
		title_id = 0x1200044c;
		description_id = 0x1600044d;
		break;
	case 7:
		title_id = 0x1200044c;
		description_id = 0x2500044e;
		break;
	case 8:
	case 9:
		title_id = 0xd00044f;
		description_id = 0x12000450;
		break;
	case 10:
	case 11:
		title_id = 0xf000451;
		description_id = 0x14000452;
		break;
	case 12:
		title_id = 0xe000453;
		description_id = 0x12000454;
		break;
	case 13:
		title_id = 0x17000455;
		description_id = 0x1b000456;
		break;
	case 14:
		title_id = 0xd000457;
		description_id = 0x11000458;
		break;
	case 15:
		title_id = 0x10000459;
		description_id = 0x1400045a;
		break;
	case 16:
		title_id = 0x1100045b;
		description_id = 0x1500045c;
		virtual_keyboard_set_string(this, team.wszTeamName, 0x10);
		break;
	case 17:
		title_id = 0x1600045d;
		description_id = 0x1a00045e;
		virtual_keyboard_set_string(this, team.wszDescription, 0x100);
		break;
	case 18:
		title_id = 0x1000045f;
		description_id = 0x14000460;
		virtual_keyboard_set_string(this, team.wszMotto, 0x100);
		break;
	case 19:
		title_id = 0xe000461;
		description_id = 0x12000462;
		virtual_keyboard_set_string(this, team.wszURL, 0x100);
		break;
	}
	title.widget_text_set_from_screen(title_id);
	if (description)
	{
		description->widget_text_set_from_screen(description_id);
	}
	focus_first_child(&keys[_keyboard_key_done]);
}

// @retail 0x237bff
void c_virtual_keyboard_screen::update_tree()
{
	c_ui_screen::update_tree();
}

/* Returns the next distinct key, wrapping at the edges of the grid. Directions 1, 2, 3 and 4 mean
   up, left, down and right. */
// @retail 0x237e06
char c_virtual_keyboard_screen::move_focus(long direction)
{
	char key = g_virtual_keyboard_key_grid_table[row][column];

	switch (direction)
	{
	case 1:
	{
		short *value = &row;

		do
		{
			if (--*value < 0)
			{
				*value = 4;
			}
		}
		while (g_virtual_keyboard_key_grid_table[row][column] == key);
		break;
	}
	case 2:
	{
		short *value = &column;

		do
		{
			if (--*value < 0)
			{
				*value = 10;
			}
		}
		while (g_virtual_keyboard_key_grid_table[row][column] == key);
		break;
	}
	case 3:
	{
		short *value = &row;

		do
		{
			if (++*value == 5)
			{
				*value = 0;
			}
		}
		while (g_virtual_keyboard_key_grid_table[row][column] == key);
		break;
	}
	case 4:
	{
		short *value = &column;

		do
		{
			if (++*value == 11)
			{
				*value = 0;
			}
		}
		while (g_virtual_keyboard_key_grid_table[row][column] == key);
		break;
	}
	}
	return g_virtual_keyboard_key_grid_table[row][column];
}

/* Moving onto a layout key requests glyphs in advance. Start chooses Done. B and Back restore the
   saved text up to the length limit before the screen handles the button press. */
// @retail 0x237f2a
bool c_virtual_keyboard_screen::handle_event(s_widget_event *event)
{
	bool result = false;
	if (event->type == _widget_event_up || event->type == _widget_event_left || event->type == _widget_event_down || event->type == _widget_event_right)
	{
		char key = move_focus(event->type);
		long const *string_ids;

		switch (key)
		{
		case 0x29:
			string_ids = g_virtual_keyboard_uppercase_label_table;
			if (key_flags & 1)
				string_ids = g_virtual_keyboard_lowercase_label_table;
			break;
		case 0x2a:
			if (key_flags & 2)
				goto shifted_labels;
			string_ids = g_virtual_keyboard_accent_label_table;
			break;
		case 0x2b:
			if (key_flags & 4)
				goto shifted_labels;
			string_ids = g_virtual_keyboard_symbol_label_table;
			break;
		case 0x2c:
			if (key_flags & 8)
				goto shifted_labels;
			string_ids = g_virtual_keyboard_extra_label_table;
			break;
		default:
			goto labels_done;
		}
		goto replace_labels;
shifted_labels:
		string_ids = g_virtual_keyboard_lowercase_label_table;
replace_labels:
		virtual_keyboard_precache_key_glyphs(this, string_ids, k_keyboard_key_count);
labels_done:
		/* With bit 1 or 3 set in the entry rules, focus skips the hidden Symbols and Extra keys. */
		if (g_virtual_keyboard_type_rules_table[type].flags & 0xa && (key == 0x2b || key == 0x2c))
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

/* A result of 0 accepts the text. Done uses separate errors for a failed character rule (1)
   and a failed name check (2). */
// @retail 0x238114
long c_virtual_keyboard_screen::check_string()
{
	bool empty = string[0] == 0;
	s_keyboard_type const *keyboard_type = &g_virtual_keyboard_type_rules_table[type];
	bool has_alphanumeric = false;
	bool characters_valid = true;
	long result = 0;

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
	bool valid = (!(keyboard_type->flags & 1) || has_alphanumeric) &&
		(!(keyboard_type->flags & 2) || characters_valid) &&
		((keyboard_type->flags & 4) || !empty) &&
		(!(keyboard_type->flags & 8) || gamertag_valid(string));
	if (valid)
	{
		if (keyboard_type->check && !keyboard_type->check(this))
			result = 2;
	}
	else
		result = 1;
	return result;
}

/* A character key inserts as much of its label as fits. Done checks the text and leaves the
   keyboard open behind an error dialog if the check fails. */
// @retail 0x2382d6
void c_virtual_keyboard_screen::press_key(short key)
{
	if (type == 14 && team_task != NONE)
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
		if (type != NONE)
		{
			long dialog_id = 0;
			long error = check_string();

			if (error)
			{
				if (type > 4)
				{
					if (type > 7)
					{
						if (type > 9)
						{
							if (type > 11)
							{
								dialog_id = type > 13 ? 0x8e : 0xa7;
							}
							else if (error == 1)
								dialog_id = 0x5b;
							else if (error == 2)
								dialog_id = 0x49;
						}
						else if (error == 1)
							dialog_id = 0x5a;
						else if (error == 2)
							dialog_id = 0x48;
					}
					else if (error == 1)
						dialog_id = 0x59;
					else if (error == 2)
						dialog_id = 0x47;
				}
				else if (error == 1)
					dialog_id = 0x58;
				else if (error == 2)
					dialog_id = 0x46;
				dialog_ok_show(1, dialog_id, 4, user_flags, 0, 0);
				break;
			}
		}
		finish();
		break;
	case _keyboard_key_shift:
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
	case 0x0:
	case 0x1:
	case 0x2:
	case 0x3:
	case 0x4:
	case 0x5:
	case 0x6:
	case 0x7:
	case 0x8:
	case 0x9:
	case 0xa:
	case 0xb:
	case 0xc:
	case 0xd:
	case 0xe:
	case 0xf:
	case 0x10:
	case 0x11:
	case 0x12:
	case 0x13:
	case 0x14:
	case 0x15:
	case 0x16:
	case 0x17:
	case 0x18:
	case 0x19:
	case 0x1a:
	case 0x1b:
	case 0x1c:
	case 0x1d:
	case 0x1e:
	case 0x1f:
	case 0x20:
	case 0x21:
	case 0x22:
	case 0x23:
		{
			word const *text = keys[key].widget_get_text_buffer()->widget_get_text_buffer();

			for (long index = 0; text[index]; index++)
			{
				word character = text[index];

				/* A hollow square replaces each private-use character. */
				if (unicode_character_is_private_use(character))
				{
					character = 0x25a1;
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
bool finish_profile_create_1(c_virtual_keyboard_screen *keyboard);
bool finish_profile_create_2(c_virtual_keyboard_screen *keyboard);
bool finish_profile_create_3(c_virtual_keyboard_screen *keyboard);
bool finish_profile_rename(c_virtual_keyboard_screen *keyboard);
bool finish_variant_name(c_virtual_keyboard_screen *keyboard);
bool finish_variant_save(c_virtual_keyboard_screen *keyboard);
bool finish_friend_request_gamertag(c_virtual_keyboard_screen *keyboard);
bool finish_clan_invite_gamertag(c_virtual_keyboard_screen *keyboard);

/* The original jump table gives entries that need no further action their own empty case. */
PRIVATE inline void finish_nothing(c_virtual_keyboard_screen *keyboard)
{
}

/* A true result from the entry's handler starts the closing animation. Even a profile storage
   error lets the keyboard close once the error dialog opens. */
// @retail 0x238459
void c_virtual_keyboard_screen::finish()
{
	bool done = true;

	switch (type)
	{
	case 0:
		done = finish_profile_create(this);
		break;
	case 1:
		done = finish_profile_create_1(this);
		break;
	case 2:
		done = finish_profile_create_2(this);
		break;
	case 3:
		done = finish_profile_create_3(this);
		break;
	case 4:
		done = finish_profile_rename(this);
		break;
	case 5:
	case 7:
		done = finish_variant_name(this);
		break;
	case 6:
		done = finish_variant_save(this);
		break;
	case 12:
		done = finish_friend_request_gamertag(this);
		break;
	case 13:
		done = finish_clan_invite_gamertag(this);
		break;
	case 15:
		done = finish_session_name(this);
		break;
	case 16:
		create_team();
		break;
	case 14:
		done = team_task == NONE;
		break;
	case 8:
	case 9:
	case 10:
	case 11:
	case 17:
	case 18:
	case 19:
	case 20:
		finish_nothing(this);
		break;
	}
	if (done)
	{
		start_animation(3);
	}
}

/* Inserts a character at the cursor and releases Shift on success. A full buffer plays the error
   sound and leaves Shift unchanged. */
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
			long size = (length - (end - string)) * sizeof(word);

			if (size > 0)
			{
				memcpy(end + 1, end, size);
			}
			*end = character;
			end++;
			if (key_flags & 1)
			{
				toggle_shift();
			}
			ui_play_sound(7);
			result = true;
		}
		else
		{
			ui_play_sound(2);
		}
	}
	return result;
}

/* Typing or pressing Backspace clears the initial selection. Moving the cursor first keeps the text. */
// @retail 0x2389c7
void c_virtual_keyboard_screen::clear_if_selected()
{
	if (is_all_selected)
	{
		if (string)
		{
			unicode_string_copy(string, (word *)L"", maximum_length);
		}
		end = string;
		is_all_selected = false;
	}
}

/* With no selection, Backspace deletes the character to the left. The cursor sound plays even
   at the start of the string. */
// @retail 0x238a05
void c_virtual_keyboard_screen::backspace()
{
	clear_if_selected();
	if (end > string)
	{
		long size = (maximum_length - (end - string)) * sizeof(word);

		if (size > 0)
		{
			memcpy(end - 1, end, size);
		}
		string[maximum_length - 1] = 0;
		end--;
	}
	ui_play_sound(6);
}

/* Moving the cursor cancels the selection even if the cursor is already at the boundary. */
// @retail 0x238a63
void c_virtual_keyboard_screen::move_cursor(long direction)
{
	is_all_selected = false;
	if (direction > 0)
	{
		if (*end)
		{
			end++;
		}
	}
	else if (direction < 0)
	{
		if (end > string)
		{
			end--;
		}
	}
	ui_play_sound(6);
}

// @retail 0x238aa6
void c_virtual_keyboard_screen::toggle_shift()
{
	if (key_flags & 1)
		key_flags &= ~1;
	else
		key_flags |= 1;
	key_flags &= ~(2 | 8);
	update_keys();
}

// @retail 0x238acf
void c_virtual_keyboard_screen::toggle_accents()
{
	if (key_flags & 2)
		key_flags &= ~2;
	else
		key_flags |= 2;
	key_flags &= ~(1 | 4 | 8);
	update_keys();
}

// @retail 0x238af8
void c_virtual_keyboard_screen::toggle_symbols()
{
	if (key_flags & 4)
		key_flags &= ~4;
	else
		key_flags |= 4;
	key_flags &= ~(2 | 8);
	update_keys();
}

// @retail 0x238b21
void c_virtual_keyboard_screen::toggle_extra()
{
	if (key_flags & 8)
		key_flags &= ~8;
	else
		key_flags |= 8;
	key_flags &= ~(1 | 2 | 4);
	update_keys();
}

/* Shift selects capital letters or a second set of symbols. Accents and Extra each use a single
   layout and turn Shift off. */
// @retail 0x238b4a
void c_virtual_keyboard_screen::update_keys()
{
	bool accents = (bool)(((dword)key_flags >> 1) & 1);
	bool symbols = (bool)(((dword)key_flags >> 2) & 1);
	bool extra = (bool)(((dword)key_flags >> 3) & 1);
	bool shift = (bool)(key_flags & 1);
	c_keyboard_key_widget *key = keys;

	for (long i = 0; i < k_keyboard_key_count; i++, key++)
	{
		long string_handle;

		if (accents)
			string_handle = g_virtual_keyboard_accent_label_table[i];
		else if (symbols)
			string_handle = shift ? g_virtual_keyboard_shifted_symbol_table[i] : g_virtual_keyboard_symbol_label_table[i];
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

/* The keyboard layout uses the third text widget for the input and the fourth for instructions. */
// @retail 0x238cba
void c_virtual_keyboard_screen::update_string()
{
	c_ui_widget *text = find_child(_ui_widget_label, 2, false);

	if (text)
	{
		word *s = string;

		if (s)
		{
			text->widget_get_text_buffer()->set_text(s);
		}
	}
}

/* A gamertag has 1 to 15 characters and starts with an ASCII letter. The rest can contain ASCII
   letters, digits and single spaces between words. */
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
		for (; (short)i < 0x10; i++)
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
			if (*character != ' ' && !wcschr(g_gamertag_allowed_letters, *character) && !wcschr(g_gamertag_allowed_digits, *character))
			{
				result = false;
			}
			else
			{
				if (iswspace(*character))
				{
					if ((short)(i + 1) >= 0x10)
						goto next_character;
					if (iswspace(string[(short)(i + 1)]))
					{
						result = false;
						goto next_character;
					}
				}
				short next = i + 1;

				if (next < 0x10)
				{
					word current = *character;
					if (iswspace(current) && !string[next])
						result = false;
				}
			}
next_character:
			;
		}
		if (result)
		{
			result = (short)i < 0x10;
		}
	}
done:
	return result;
}

/* Expands the localized key labels and asks the font cache for any missing glyphs in font 1.
   The labels on screen stay unchanged. */
// @retail 0x238de7
void virtual_keyboard_precache_key_glyphs(c_virtual_keyboard_screen *keyboard, long const *string_ids, long count)
{
	word buffer[0x100];

	buffer[0] = 0;
	for (long i = 0; i < count; i++)
	{
		localized_text_copy(screen_get_definition(keyboard)->string_list_index, string_ids[i], buffer);
		parse_text(buffer);
		text_string_is_ready(buffer, 1);
	}
}

// A copy needs an available name even if the player leaves the suggested name unchanged.
// @retail 0x2380a6
bool __stdcall virtual_keyboard_can_name_copy(c_virtual_keyboard_screen *keyboard)
{
	return saved_game_name_is_available(keyboard->string, keyboard->save_type);
}

// Player profiles use saved game type 0.
// @retail 0x2380c0
bool __stdcall virtual_keyboard_can_name_profile(c_virtual_keyboard_screen *keyboard)
{
	return saved_game_name_is_available(keyboard->string, _saved_game_type_profile);
}

// A variant can keep its original name. A changed name must be available for that save type.
// @retail 0x2380d6
bool __stdcall virtual_keyboard_can_name_variant(c_virtual_keyboard_screen *keyboard)
{
	long result;
	wchar_t *value = (wchar_t *)keyboard->string;
	wchar_t **value_reference = &value;

	if (wcscmp(*value_reference, (wchar_t *)keyboard->original) == 0 || saved_game_name_is_available(keyboard->string, keyboard->save_type))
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

/* Type 0 assigns the new profile to the controller and opens the profile editor. */
// @retail 0x238537
bool finish_profile_create(c_virtual_keyboard_screen *keyboard)
{
	s_screen_parameters parameters;
	s_player_profile_settings settings;
	long profile_index;

	parameters.field_c = 0;
	profile_index = player_profile_make(keyboard->get_controller_index(), keyboard->string);
	if (profile_index != NONE)
	{
		player_profile_load(profile_index, &settings);
		profile_edit_begin(keyboard->get_controller_index(), &settings, profile_index);
		player_slot_profile_get(keyboard->get_controller_index())->set_profile(profile_index);
		screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, keyboard->user_flags, _window_channel_menu, k_window_channel_shared_window, (long)profile_edit_screen_load_new);
		parameters.load(&parameters);
	}
	else
	{
		dialog_show_profile_storage_error(g_saved_game_storage_globals.last_error, keyboard->user_flags);
	}
	return true;
}

/* Type 1 starts sign-in with the new profile. The player may need to choose an online account. */
// @retail 0x2385d6
bool finish_profile_create_1(c_virtual_keyboard_screen *keyboard)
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

/* Type 2 opens the profile editor without assigning the new profile to the controller. */
// @retail 0x238642
bool finish_profile_create_2(c_virtual_keyboard_screen *keyboard)
{
	s_player_profile_settings settings;
	long profile_index = player_profile_make(keyboard->get_controller_index(), keyboard->string);

	if (profile_index != NONE)
	{
		s_screen_parameters parameters;

		player_profile_load(profile_index, &settings);
		profile_edit_begin(keyboard->get_controller_index(), &settings, profile_index);
		parameters.field_c = 0;
		screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, keyboard->user_flags, _window_channel_menu, k_window_channel_shared_window, (long)profile_edit_screen_load_new);
		parameters.load(&parameters);
	}
	else
	{
		dialog_show_profile_storage_error(g_saved_game_storage_globals.last_error, keyboard->user_flags);
	}
	return true;
}

/* Type 3 assigns the new profile to the controller and ends editing immediately. */
// @retail 0x2386c5
bool finish_profile_create_3(c_virtual_keyboard_screen *keyboard)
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

/* Bit 21 of the file index marks a built-in profile. The controller's saved name changes only
   when its preferences refer to the profile being edited. */
// @retail 0x238742
bool finish_profile_rename(c_virtual_keyboard_screen *keyboard)
{
	long profile_index = g_window_manager.profile_edit.profile_index;
	long current;
	volatile long saved_profile_index = profile_index;
	long controller_index = keyboard->get_controller_index();

	if (!SAVED_GAME_INDEX_IS_BUILTIN(profile_index))
	{
		unicode_string_copy(g_window_manager.profile_edit.settings.name, keyboard->string, 0x20);
	}
	if (controller_index != NONE)
	{

		global_preferences_get_profile_index(&current, controller_index);
		long saved_value = saved_profile_index;
		if (current == saved_value)
		{
			global_preferences_set_profile_name(controller_index, (wchar_t const *)g_window_manager.profile_edit.settings.name);
		}
	}
	profile_edit_end();
	return true;
}

/* New variants and copies go to the variant editor after naming. Bit 21 marks a built-in variant. */
// @retail 0x2387a5
bool finish_variant_name(c_virtual_keyboard_screen *keyboard)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	if (!SAVED_GAME_INDEX_IS_BUILTIN(g_window_manager.edited_variant_file_index))
	{
		unicode_string_copy((word *)g_window_manager.edited_variant.name, keyboard->string, 0x20);
	}
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, keyboard->user_flags, _window_channel_menu, k_window_channel_shared_window, (long)variant_editing_screen_load);
	if (parameters.load)
	{
		parameters.load(&parameters);
	}
	return true;
}

/* Type 6 saves the pending edits along with the name, except for built-in variants. */
// @retail 0x2387fe
bool finish_variant_save(c_virtual_keyboard_screen *keyboard)
{
	if (!SAVED_GAME_INDEX_IS_BUILTIN(g_window_manager.edited_variant_file_index))
	{
		unicode_string_copy((word *)g_window_manager.edited_variant.name, keyboard->string, 0x20);
		game_variant_commit_changes();
	}
	return true;
}

/* Opens a friend request addressed to the typed gamertag. */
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
	window_manager_set_target_player((s_target_player_selection *)&request, _target_player_clan_forget);
	parameters.field_c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, keyboard->user_flags, _window_channel_3, k_window_channel_shared_window, (long)xbox_live_message_send_screen_load_type1_to_gamertag);
	parameters.load(&parameters);
	return true;
}

/* Opens a clan invitation to the typed gamertag only if the cached clan identity is valid. */
// @retail 0x2388a1
bool finish_clan_invite_gamertag(c_virtual_keyboard_screen *keyboard)
{
	byte clan_info[0x6a4];

	if (local_clan_get((s_local_clan_info *)clan_info))
	{
		s_target_player_selection request;
		char name[XONLINE_GAMERTAG_SIZE];
		s_screen_parameters parameters;

		unicode_string_to_ascii(keyboard->string, name, XONLINE_GAMERTAG_SIZE);
		request.type = _target_player_typed_gamertag;
		strncpy(request.typed_gamertag, name, XONLINE_GAMERTAG_SIZE);
		request.typed_gamertag[XONLINE_GAMERTAG_SIZE - 1] = 0;
		window_manager_set_target_player((s_target_player_selection *)&request, _target_player_clan_forget);
		parameters.field_c = 0;
		screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, keyboard->user_flags, _window_channel_3, k_window_channel_shared_window, (long)xbox_live_message_send_screen_load_type2_to_gamertag);
		parameters.load(&parameters);
	}
	return true;
}

#if !GAME_BUILD // On PC, globals.h reads the timer directly from the window manager to avoid a second copy.
extern dword g_window_manager_time_ms;
#endif

/* Draws the selection and cursor after the text's initial delay and hides them while it closes.
   The cursor fades in and out about once every 2.1 seconds. */
// @retail 0x237c04
void c_virtual_keyboard_screen::render(long screen_rect_address)
{
	short_rectangle2d const *screen = (short_rectangle2d const *)screen_rect_address;
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	update_string();
	if (text && string && (dword)text->animation.end_time <= g_window_manager_time_ms && !ANIMATION_FLAG(text->animation, 1))
	{
		if (is_all_selected && string[0])
		{
			byte *settings = g_globals_tag->render_globals_count ? g_globals_tag->render_globals : 0;
			long tag_index = ((s_render_globals_definition *)settings)->default_bitmap.tag_index;
			s_sprite_element *sprite = (s_sprite_element *)((s_bitmap_tag *)g_tag_instances[tag_index & 0xffff].bytes)->bitmaps;
			sprite = (s_sprite_element *)((byte *)sprite + sizeof(s_bitmap_element));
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
			ui_draw_sprite(sprite, &from, &to, 0xffffffff, 1, 0);
		}
		s_sprite_element *cursor = (s_sprite_element *)ui_get_cursor_bitmap(0, 0);
		if (cursor)
		{
			// The const pointer keeps the time comparison above in the original operand order.
			real fade = (real)((cos(*(dword const *)&g_window_manager_time_ms * 0.003f) + 1.0f) * 0.5f);
			fade *= animation.scale;
			fade *= 255.0f;
			long alpha = real_to_long(fade);
			s_float_rect from, to;
			from.y0 = 0.0f;
			from.x0 = 0.0f;
			from.x1 = cursor->width;
			from.y1 = cursor->height;
			short_rectangle2d position;
			text->widget_text_project_cursor_bounds(screen, (end - string), &position);
			to.x0 = position.left;
			to.x1 = position.right;
			to.y0 = position.top;
			to.y1 = position.bottom;
			ui_draw_sprite(cursor, &from, &to, ((dword)alpha << 24) | 0xffffff, 0, 0);
		}
	}
}
