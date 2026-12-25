// @flags /O1 /arch:SSE /Gr
/* Draws the user interface's sprites, outlines and scrolling bitmaps, and projects widgets from their depth
   onto the screen. Also looks up the strings, sounds, cursors and dialogs that the user interface globals tag
   names, and starts the campaign map that the player has chosen. */

#include "interface_rectangle.h"
#include "base_definitions.h"
#include "globals.h"
#include <math.h>
#include "render_view_records.h"
#include "window_channels.h"
#include "player_slot_sign_in.h"
#include "dialog_screens.h"
#include <string.h>

#include "ui_definition.h"
#include "localized_string_tables.h"
#include "render_device.h"
#include "cached_language.h"
#include "sound_permutation_playback.h"
#include "sound_play_requests.h"
#include "record_pool.h"
#include "bitmap_tag_lookups.h"
#include "player_slot_state.h"
#include "window_manager.h"
#include "loading.h"
#include "game_options_defaults.h"
#include "game_time_and_random.h"
#include "main_map_resources.h"
#include "render_filters_and_visibility.h"
#include "language.h"
#include "level_catalog.h"
#include "game_loop.h"
#include "ui_drawing_and_resources.h"
#include "ui_widget_base.h"

#pragma intrinsic(memset)

/* Each UI sound slot references a sound tag. */
struct s_interface_sound_reference
{
	long index;
	byte unknown04[4];
};

/* The part of the user interface globals tag with the sounds, one for each e_ui_sound. */
struct s_interface_sound_globals
{
	byte unknown00[0x94];
	s_interface_sound_reference sounds[k_ui_sound_count];
};

/* s_sound_tag_view::flags: the sound has a pitch range for each language, named after it. */
enum { k_sound_has_language_ranges_flag = 0x80 };

/* The names of the languages (string ids). */
enum
{
	_string_id_english = 0x7000770,
	_string_id_japanese = 0x8000771,
	_string_id_german = 0x6000772,
	_string_id_french = 0x6000773,
	_string_id_spanish = 0x7000774,
	_string_id_italian = 0x7000775,
	_string_id_korean = 0x6000776,
	_string_id_chinese = 0x7000777,
	_string_id_portuguese = 0xa000778
};

/* The sets in a sound tag are pitch ranges in the sound globals. */
struct s_sound_tag_view
{
	byte flags;
	byte unknown01[7];
	short first_set;
	char set_count;
};

/* Each pitch range indexes the shared table of names. */
struct s_sound_set_view
{
	short name;
	byte unknown02[0xa];
};

/* All sound tags share these names and pitch ranges. */
struct s_sound_globals_view
{
	byte unknown00[0x14];
	long *names;
	byte unknown18[0xc];
	s_sound_set_view *sets;
};

/* sound_play_nonspatial_with_label reads object_index as a playback label. The first two bytes of set
   hold the pitch range and permutation, but that function passes a null variant to sound_play_request. */
struct s_sound_play
{
	long object_index;
	long tag_index;
	real scale;
	byte *set;
};

/* The UI globals reference the string list used by ui_definition_get_string. */
struct s_user_interface_globals_strings
{
	byte unknown00[0x11c];
	long string_list_index;
};

/* Each image in a bitmap tag occupies 0x74 bytes. */
struct s_bitmap_view
{
	byte unknown00[0x74];
};

/* The group lists the images to preload together. */
struct s_bitmap_group_view
{
	byte unknown00[0x44];
	long bitmap_count;
	s_bitmap_view *bitmaps;
};

struct D3DTexture;

/* Copies a string from the user interface globals' string list; the buffer gets an empty string if there is
   none. */
// @retail 0x23620d
void ui_definition_get_string(long string_handle, word *buffer)
{
	buffer[0] = 0;
	if (string_handle != NONE)
	{
		s_user_interface_globals_strings *globals = (s_user_interface_globals_strings *)ui_definition_get();
		if (globals && globals->string_list_index != NONE)
		{
			localized_text_copy(globals->string_list_index, string_handle, buffer);
		}
	}
}

/* Kept out of line to match the original's code. */
__declspec(noinline) void ui_preload_bitmap_group(long tag_index);

// Requests the textures of all images of a bitmap tag, so that they are loaded before a screen shows them.
// @retail 0x23625d
void ui_preload_bitmap_group(long tag_index)
{
	if (tag_index != NONE)
	{
		s_bitmap_group_view *group = (s_bitmap_group_view *)g_tag_instances[tag_index & 0xffff].bytes;
		long count = group->bitmap_count;

		for (long i = 0; i < count; i++)
		{
			bitmap_request_texture(&group->bitmaps[i], 0.0f);
		}
	}
}

// Plays one of the menu sounds. A sound with a pitch range for each language plays only if it has one for the current
// language. The call still advances the permutation selection even though sound_play_nonspatial_with_label ignores
// the result.
// @retail 0x236299
void ui_play_sound(long sound)
{
	s_sound_play play;
	byte set[8];
	s_interface_sound_globals *globals = (s_interface_sound_globals *)ui_definition_get();
	if (globals)
	{
		long tag_index = sound < k_ui_sound_count ? globals->sounds[sound].index : NONE;
		if (tag_index != NONE)
		{
			s_sound_tag_view *tag = (s_sound_tag_view *)g_tag_instances[tag_index & 0xffff].bytes;
			if (tag->flags & k_sound_has_language_ranges_flag)
			{
				long name;
				switch (language_get_current())
				{
				case _language_english:
					name = _string_id_english;
					break;
				case _language_japanese:
					name = _string_id_japanese;
					break;
				case _language_german:
					name = _string_id_german;
					break;
				case _language_french:
					name = _string_id_french;
					break;
				case _language_spanish:
					name = _string_id_spanish;
					break;
				case _language_italian:
					name = _string_id_italian;
					break;
				case _language_korean:
					name = _string_id_korean;
					break;
				case _language_chinese:
					name = _string_id_chinese;
					break;
				case k_language_other:
					name = _string_id_portuguese;
					break;
				default:
					__assume(0);
				}

				for (long i = 0; i < tag->set_count; i++)
				{
					if (((s_sound_globals_view *)g_sound_globals_definition)->names[((s_sound_globals_view *)g_sound_globals_definition)->sets[tag->first_set + i].name] == name)
					{
						set[0] = (byte)i;
						set[1] = (byte)sound_pitch_range_next_permutation(i, (s_sound_definition const *)tag);
						play.object_index = NONE;
						play.tag_index = tag_index;
						play.scale = 1.f;
						play.set = set;
						sound_play_nonspatial_with_label((s_sound_label_play const *)&play);
						break;
					}
				}
			}
			else
			{
				sound_play_nonspatial(1.f, tag_index);
			}
		}
	}
}

/* The UI globals supply the cursor bitmap tag. */
struct s_user_interface_globals_cursor
{
	byte unknown00[0x114];
	long cursor_bitmap_index;
};

/* Gets an image of the cursor bitmap tag, or null if the user interface globals name no such tag. */
// @retail 0x236235
s_bitmap_element *ui_get_cursor_bitmap(short frame_index, short sequence_index)
{
	s_bitmap_element *result = 0;
	s_user_interface_globals_cursor *globals = (s_user_interface_globals_cursor *)ui_definition_get();

	if (globals && globals->cursor_bitmap_index != NONE)
	{
		result = bitmap_tag_get_sequence_bitmap(globals->cursor_bitmap_index, sequence_index, frame_index);
	}
	return result;
}

static __forceinline bool real_is_tiny(real value)
{
	return (real)fabs(value) < 0.0001f;
}

// Projects centered widget coordinates with y increasing upward into window coordinates measured
// from the top left with y increasing downward. The scale is depth divided by depth + z.
// Distances within one unit of the eye become -1 behind it and 1 otherwise, also changing the returned z.
// @retail 0x2360c3
void ui_project_point(point3f *point, short_rectangle2d const *bounds)
{
	real half_width = (real)(bounds->right - bounds->left) * 0.5f;
	real half_height = (real)(bounds->bottom - bounds->top) * 0.5f;
	real depth = g_window_manager.depth_range.green;
	real scale;

	if (real_is_tiny(g_window_manager.depth_range.green))
	{
		depth = 1.0f;
	}
	point->z += depth;
	if (point->z >= 0.0f)
	{
		point->z = point->z > 1.0f ? point->z : 1.0f;
	}
	else
	{
		point->z = -1.0f < point->z ? -1.0f : point->z;
	}
	scale = 1.0f / depth;
	scale = 1.0f / (scale * point->z);
	point->x = point->x * scale + half_width;
	point->y = half_height - point->y * scale;
	point->z -= depth;
}

/* Projects two opposite corners of a rectangle that lies at one depth, in place, and returns the
   rectangle. */
// @retail 0x23618e
s_float_rect *ui_project_rectangle(s_float_rect *rect, real depth, short_rectangle2d const *bounds)
{
	point3f p0;
	point3f p1;

	p0.x = rect->x0;
	p0.y = rect->y0;
	p0.z = depth;
	p1.x = rect->x1;
	p1.y = rect->y1;
	p1.z = depth;
	ui_project_point(&p0, bounds);
	ui_project_point(&p1, bounds);
	rect->x0 = p0.x;
	rect->y0 = p0.y;
	rect->x1 = p1.x;
	rect->y1 = p1.y;
	return rect;
}

enum
{
	k_quarter_screen_width = 320,
	k_half_screen_height = 240,

	k_split_screen_side_offset = 20,
	k_split_screen_vertical_offset = 16
};

/* Gets how far the widgets of a split screen window move away from the edges of the whole screen: to the side and up or
   down in a quarter of the screen, only up or down in a half, and nothing in the full screen. y grows upward, so the
   windows at the top get a negative y. */
// @retail 0x2363d4
void ui_get_split_screen_offset(short_rectangle2d const *bounds, short *x, short *y)
{
	short bottom = bounds->bottom;
	short left = bounds->left;
	short top = bounds->top;
	short right = bounds->right;
	short width = right - left;
	short height = bottom - top;

	if (width == k_quarter_screen_width)
	{
		if (top == 0)
		{
			if (left == 0)
			{
				*x = k_split_screen_side_offset;
				*y = -k_split_screen_vertical_offset;
			}
			else
			{
				*x = -k_split_screen_side_offset;
				*y = -k_split_screen_vertical_offset;
			}
		}
		else
		{
			if (left == 0)
			{
				*x = k_split_screen_side_offset;
				*y = k_split_screen_vertical_offset;
			}
			else
			{
				*x = -k_split_screen_side_offset;
				*y = k_split_screen_vertical_offset;
			}
		}
	}
	else if (height == k_half_screen_height)
	{
		if (top == 0)
		{
			*x = 0;
			*y = -k_split_screen_vertical_offset;
		}
		else
		{
			*x = 0;
			*y = k_split_screen_vertical_offset;
		}
	}
	else
	{
		*x = 0;
		*y = 0;
	}
}

/* The session identifies a machine by its six-byte hardware address. */
struct s_machine_address
{
	byte bytes[6];
};

/* Each signed-in local player occupies 0xe4 bytes in the session player array. */
struct s_local_player_entry
{
	bool valid;
	byte unknown01;
	short session_user_index;
	long index;
	s_machine_address address;
	byte xuid[0x1c - 0xe];
	byte record[0xe4 - 0x1c];
};

enum { k_game_player_limit = 16 };

/* Lists signed-in players on this machine for the next game. The first argument points to space for
   k_game_player_limit s_local_player_entry records. The other two receive the machine address and player count. */
// @retail 0x23654b
void __stdcall player_slots_list_local_players(void *player_entries, void *machine_address, void *player_count)
{
	s_local_player_entry *entries = (s_local_player_entry *)player_entries;
	s_machine_address *address = (s_machine_address *)machine_address;
	long *count = (long *)player_count;

	*address = *(s_machine_address *)g_transport_and_bandwidth_globals.hardware_address;
	long entry_count = 0;
	memset(entries, 0, k_game_player_limit * sizeof(s_local_player_entry));
	s_local_player_entry *cursor = entries;
	long index = 0;
	do
	{
		if (TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_player_slots)[index].signed_in))
		{
			entry_count++;
			s_local_player_entry *entry = cursor++;

			entry->valid = true;
			entry->address = *address;
			entry->session_user_index = (short)((s_player_slot_view_04 *)g_player_slots)[index].session_user_index;
			entry->index = index;
			player_slot_get_session_record(index, (dword *)entry->xuid, (s_profile_record *)entry->record);
		}
		index = next_controller_index(index);
	}
	while (index != NONE);
	*count = entry_count;
}

/* The options a game starts with (0x1118 bytes), as far as campaign_start_selected_map fills them in: the
   map, the host and the local players. */
struct s_game_options
{
	long game_type;
	byte unknown004[0x10 - 0x4];
	dword time;
	long campaign_id;
	long map_id;
	char map_path[0x104];
	byte unknown120[0x12a - 0x120];
	short selected_difficulty;
	bool split_screen;
	bool single_player;
	byte unknown12e[0x268 - 0x12e];
	long occupied_machine_slots;
	s_machine_address host_address;
	byte unknown272[0x2cc - 0x272];
	bool has_local_machine;
	s_machine_address address;
	byte unknown2d3;
	s_local_player_entry players[k_game_player_limit];
	byte unknown_end[0x1118 - 0x2d4 - k_game_player_limit * sizeof(s_local_player_entry)];
};

/* Starts the campaign map chosen in the menus with the players signed in on this machine, on a split screen
   if there are more than one. Does nothing until the map is in the cache. The volatile reads match the
   original's code. */
// @retail 0x23643f
void campaign_start_selected_map(void)
{
	long volatile map_id = g_window_manager.campaign_map_id;
	long difficulty = g_window_manager.selected_challenge_level;
	long campaign_id = g_window_manager.campaign_id;
	s_campaign_path_entry *entry = window_manager_get_campaign_map();
	char const *map_name;

	if (entry && (map_name = (char const *)entry + offsetof(s_campaign_path_entry, map_path)) != NULL && map_location_progress_get(map_name) == _map_copy_ready)
	{
		s_game_options options;
		s_machine_address address;
		long count;

		game_options_set_defaults(&options);
		options.selected_difficulty = *(short volatile *)&difficulty;
		options.map_id = map_id;
		options.game_type = _game_state_campaign;
		options.single_player = false;
		options.campaign_id = campaign_id;
		strncpy(options.map_path, map_name, sizeof(options.map_path));
		options.map_path[sizeof(options.map_path) - 1] = 0;
		options.time = random_seed_generate();
		player_slots_list_local_players(options.players, &address, &count);
		options.has_local_machine = true;
		options.address = address;
		options.occupied_machine_slots = 1;
		options.host_address = address;
		options.split_screen = count > 1;
		options.single_player = !options.split_screen;
		main_request_map_change(&options);
	}
}

/* A zero text handle or default choice inherits the group setting. */
struct s_dialog_entry
{
	long dialog_id;
	byte flags;
	byte unknown05;
	char default_choice;
	byte unknown07;
	long title;
	long message;
	long first_choice;
	long second_choice;
};

/* Dialogs in a group share a string list and default texts. */
struct s_dialog_group
{
	byte unknown00[4];
	byte flags;
	byte unknown05;
	char default_choice;
	byte unknown07[5];
	long string_list_index;
	long title;
	long message;
	long first_choice;
	long second_choice;
	long dialog_count;
	s_dialog_entry *dialogs;
};

/* The UI globals group dialogs by their shared defaults. */
struct s_dialog_globals_view
{
	byte unknown00[0x88];
	long group_count;
	s_dialog_group *groups;
};

/* s_dialog_group::flags and s_dialog_entry::flags */
enum { k_dialog_uses_other_screen_flag = 1 };

/* shows in place of a dialog that the globals do not have */
enum { k_fallback_dialog_id = 1 };

/* Uses the first matching dialog and inherits missing text and initial focus from its group. A failed lookup retries
   with the fallback dialog. If that also fails, the result keeps its ID, the usual screen and no string list. */
// @retail 0x23661f
void ui_definition_get_dialog(s_dialog_definition *definition, long dialog_id)
{
	bool found = false;
	s_dialog_globals_view *globals = (s_dialog_globals_view *)ui_definition_get();

	memset(definition, 0, sizeof(*definition));
	definition->dialog_id = dialog_id;
	definition->string_list_index = NONE;
	definition->title = 0;
	definition->message = 0;
	definition->screen_id = k_choice_dialog_screen_id;

	/* the first dialog with the ID, whose own texts go before those of its group */
	if (globals)
	{
		for (long i = 0; !found && i < globals->group_count; i++)
		{
			s_dialog_group *group = &globals->groups[i];

			for (long j = 0; !found && j < group->dialog_count; j++)
			{
				s_dialog_entry *entry = &group->dialogs[j];

				if (entry->dialog_id == dialog_id)
				{
					found = true;
					if (group->string_list_index != NONE)
					{
						definition->string_list_index = group->string_list_index;
					}
					if (entry->title)
					{
						definition->title = entry->title;
					}
					else if (group->title)
					{
						definition->title = group->title;
					}
					if (entry->message)
					{
						definition->message = entry->message;
					}
					else if (group->message)
					{
						definition->message = group->message;
					}
					if (entry->first_choice)
					{
						definition->first_choice = entry->first_choice;
					}
					else if (group->first_choice)
					{
						definition->first_choice = group->first_choice;
					}
					if (entry->second_choice)
					{
						definition->second_choice = entry->second_choice;
					}
					else if (group->second_choice)
					{
						definition->second_choice = group->second_choice;
					}
					definition->default_choice = group->default_choice;
					if (entry->default_choice)
					{
						definition->default_choice = entry->default_choice;
					}
					long screen_id;
					if ((group->flags & k_dialog_uses_other_screen_flag) || (entry->flags & k_dialog_uses_other_screen_flag))
					{
						screen_id = k_choice_dialog_other_screen_id;
					}
					else
					{
						screen_id = k_choice_dialog_screen_id;
					}
					definition->screen_id = (short)screen_id;
				}
			}
		}
	}
	if (!found && dialog_id != k_fallback_dialog_id)
	{
		ui_definition_get_dialog(definition, k_fallback_dialog_id);
	}
}

struct s_screen_point { short x, y; };

// Projects the corners of a rectangle at one depth and draws its outline.
// @retail 0x235d69
void ui_draw_rectangle_outline(short_rectangle2d const *rectangle, real depth,
    short_rectangle2d const *screen, color4f const *color)
{
	point3f a, b, c, d;
	a.x = (real)rectangle->left;
	a.y = (real)rectangle->top;
	a.z = depth;
	b.x = (real)rectangle->right;
	b.y = (real)rectangle->top;
	b.z = depth;
	c.x = (real)rectangle->left;
	c.y = (real)rectangle->bottom;
	c.z = depth;
	d.x = (real)rectangle->right;
	d.y = (real)rectangle->bottom;
	d.z = depth;
	ui_project_point(&a, screen);
	ui_project_point(&b, screen);
	ui_project_point(&c, screen);
	ui_project_point(&d, screen);
	s_screen_point points[5];
	points[0].x = (short)a.x;
	points[0].y = (short)a.y;
	points[1].x = (short)c.x;
	points[1].y = (short)c.y;
	points[2].x = (short)d.x;
	points[2].y = (short)d.y;
	points[3].x = (short)b.x;
	points[3].y = (short)b.y;
	points[4].x = (short)a.x;
	points[4].y = (short)a.y;
	immediate_draw_begin_screen();
	immediate_draw_line_strip(color, points, 5);
	immediate_draw_finish();
}

/* Coordinates span 0 to 1 across the image unless the bitmap uses pixels. */
struct s_texture_rect
{
	real left, top, right, bottom;
};

struct s_interface_draw_vertex
{
	point2f position;
	point2f texture;
	dword color;
};

/* Draws a part of an image in a rectangle of the screen, if the image's texture is loaded. The scales are 1,
   so the texture coordinates are used as they are. */
// @retail 0x23675a
void ui_draw_textured_rectangle(s_bitmap_view *bitmap, s_texture_rect const *texture, dword color, short mode, s_float_rect const *bounds)
{
	__assume(bounds != NULL);
	point2f corners[4];
	real width = bounds->x1 - bounds->x0;
	real height = bounds->y1 - bounds->y0;
	corners[0].x = bounds->x0;
	corners[0].y = bounds->y0;
	corners[1].x = bounds->x0 + width;
	corners[1].y = bounds->y0;
	corners[2].x = bounds->x0 + width;
	corners[2].y = bounds->y0 + height;
	corners[3].x = bounds->x0;
	corners[3].y = bounds->y0 + height;
	s_interface_draw_vertex vertices[4];
	for (long i = 0; i < 4; i++)
	{
		vertices[i].color = color;
		vertices[i].texture.x = i % 3 ? texture->right : texture->left;
		vertices[i].texture.y = i > 1 ? texture->bottom : texture->top;
		vertices[i].position = corners[i];
	}
	s_interface_quad_request request;
	memset(&request, 0, sizeof(request));
	request.blend_mode = mode;
	request.transform_scale_y = 1.0f;
	request.transform_scale_x = 1.0f;
	request.shader_scale_y = 1.0f;
	request.shader_scale_x = 1.0f;
	request.bitmaps[0] = (s_bitmap_element *)bitmap;
	if (bitmap_request_texture(bitmap, 0.0f))
	{
		interface_quad_draw(&request, vertices);
	}
}

/* Samples from the image's top left using only the width and height of the source rectangle in pixels.
   A nonzero low byte of clamp limits sampling to the right and bottom edges. A linear texture has its
   coordinates in pixels. */
// @retail 0x235e5e
void ui_draw_sprite(s_sprite_element *element, s_float_rect *from, s_float_rect *to, dword color, long clamp, long mode)
{
	real width = element->width;
	real height = element->height;
	real draw_width = from->x1 - from->x0;
	real draw_height = from->y1 - from->y0;
	s_texture_rect texture;
	texture.top = 0.0f;
	texture.left = 0.0f;
	texture.right = draw_width / (1.0f > width ? 1.0f : width);
	texture.bottom = draw_height / (1.0f > height ? 1.0f : height);
	if ((byte)clamp)
	{
		if (texture.right > 1.0f)
			texture.right = 1.0f;
		if (texture.bottom > 1.0f)
			texture.bottom = 1.0f;
	}
	if (((s_bitmap_element *)element)->low_flags & k_bitmap_linear_flag)
	{
		real scale_width = element->width;
		real scale_height = element->height;
		texture.left = scale_width * texture.left;
		texture.right = scale_width * texture.right;
		texture.top = scale_height * texture.top;
		texture.bottom = scale_height * texture.bottom;
	}
	ui_draw_textured_rectangle((s_bitmap_view *)element, &texture, color, (short)mode, to);
}

/* Draws an image that scrolls around in its rectangle. split, 0 to 1 on each axis, is where the image's edges
   meet: the four parts around that point are drawn one by one, and a part under one pixel wide or high is
   left out. */
// @retail 0x235f31
void ui_draw_scrolling_bitmap(s_sprite_element *element, s_float_rect const *from, point2f const *split, dword color, short mode)
{
	/* Written this way to match the original's code. */
	(void)&color;
	(void)&mode;
	s_float_rect bounds;
	s_texture_rect texture;
	long i = 0;
	do
	{
		switch (i)
		{
		case 0:
			bounds.x0 = from->x0;
			bounds.x1 = (from->x1 - from->x0) * split->x + from->x0;
			bounds.y0 = from->y0;
			bounds.y1 = (from->y1 - from->y0) * split->y + from->y0;
			texture.left = 1.0f - split->x;
			texture.top = 1.0f - split->y;
			texture.right = 1.0f;
			texture.bottom = 1.0f;
			break;
		case 1:
			bounds.x0 = (from->x1 - from->x0) * split->x + from->x0;
			bounds.x1 = from->x1;
			bounds.y0 = from->y0;
			bounds.y1 = (from->y1 - from->y0) * split->y + from->y0;
			texture.left = 0.0f;
			texture.top = 1.0f - split->y;
			texture.right = 1.0f - split->x;
			texture.bottom = 1.0f;
			break;
		case 2:
			bounds.x0 = from->x0;
			bounds.x1 = (from->x1 - from->x0) * split->x + from->x0;
			bounds.y0 = (from->y1 - from->y0) * split->y + from->y0;
			bounds.y1 = from->y1;
			texture.left = 1.0f - split->x;
			texture.top = 0.0f;
			texture.right = 1.0f;
			texture.bottom = 1.0f - split->y;
			break;
		case 3:
			bounds.x0 = (from->x1 - from->x0) * split->x + from->x0;
			bounds.x1 = from->x1;
			bounds.y0 = (from->y1 - from->y0) * split->y + from->y0;
			bounds.y1 = from->y1;
			texture.left = 0.0f;
			texture.top = 0.0f;
			texture.right = 1.0f - split->x;
			texture.bottom = 1.0f - split->y;
			break;
		default:
			__assume(0);
		}
		if (bounds.x1 - bounds.x0 >= 1.0f && bounds.y1 - bounds.y0 >= 1.0f)
		{
			if (((s_bitmap_element *)element)->low_flags & k_bitmap_linear_flag)
			{
				real width = element->width;
				real height = element->height;
				texture.left = width * texture.left;
				texture.right = width * texture.right;
				texture.top = height * texture.top;
				texture.bottom = height * texture.bottom;
			}
			ui_draw_textured_rectangle((s_bitmap_view *)element, &texture, color, mode, &bounds);
		}
		i++;
	} while (i < 4);
}
