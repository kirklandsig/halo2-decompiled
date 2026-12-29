// @flags /O1 /arch:SSE /Gr
/* Projects widgets from their depth onto the screen and draws sprites, outlines and scrolling bitmaps.
   A sprite is a bitmap image drawn in a rectangle. In split screen each player has a separate window.
   The file also looks up strings, sounds, cursors and dialogs in the UI globals, the tag (map asset) that
   all menus share, requests bitmaps ahead of use, lists signed-in players and requests a change to their
   chosen campaign map.
   Start at ui_project_point for projection, ui_draw_textured_rectangle for drawing
   and campaign_start_selected_map for the map change. */

#include "interface_rectangle.h"
#include "layout_checks.h"
#include "interface_bitmap_quad.h"
#include "bitstream_vectors.h"
#include "base_definitions.h"
#include "globals.h"
#include <math.h>
#include "render_view_records.h"
#include "window_channels.h"
#include "player_slots.h"
#include "machine_address.h"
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
#include "bitmap_sequences.h"
#include "player_slot_state.h"
#include "window_manager.h"
#include "loading.h"
#include "game_option_records.h"
#include "game_options_defaults.h"
#include "random_numbers.h"
#include "main_map_resources.h"
#include "render_filters_and_visibility.h"
#include "language.h"
#include "level_catalog.h"
#include "game_loop.h"
#include "ui_drawing_and_resources.h"
#include "ui_widget_base.h"
#include "sound_definition_records.h"

#pragma intrinsic(memset)

/* The names of the languages as string ids, numbers that stand for a text. The top byte is the text's length. */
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

struct D3DTexture;

/* Copies a string from the user interface globals' string list into a 256-word buffer. The buffer gets an empty
   string if there is none. */
// @retail 0x23620d
void ui_definition_get_string(long string_handle, word *buffer)
{
	buffer[0] = 0;
	if (string_handle != NONE)
	{
		s_ui_globals_definition *globals = ui_definition_get();
		if (globals && globals->string_list.tag_index != NONE)
		{
			localized_text_copy(globals->string_list.tag_index, string_handle, buffer);
		}
	}
}

/* This first declaration keeps the function out of line to match the original's code. */
__declspec(noinline) void ui_preload_bitmap_group(long tag_index);

// Requests every image of the bitmap tag without asking the cache to wait.
// The cache can still force a wait.
// @retail 0x23625d
void ui_preload_bitmap_group(long tag_index)
{
	if (tag_index != NONE)
	{
		s_bitmap_tag *bitmap = g_tag_instances[tag_index & k_tag_index_mask].bitmap;
		long count = bitmap->bitmap_count;

		for (long i = 0; i < count; i++)
		{
			bitmap_request_texture((s_bitmap_view *)&bitmap->bitmaps[i], 0.0f);
		}
	}
}

// Plays a menu sound, given by a nonnegative e_ui_sound index. Each of a sound's pitch ranges holds recordings
// called permutations. A sound with language ranges needs a range named for the current language, or it stays
// silent. Choosing a permutation here can affect the next choice even though sound_play_nonspatial_with_label
// ignores this one.
// @retail 0x236299
void ui_play_sound(long sound)
{
	s_sound_label_play play;
	/* Only the first two of the eight bytes are used. They are the pitch range and permutation indices of an
	   s_sound_permutation_choice. */
	byte variant[8];
	s_ui_globals_definition *globals = ui_definition_get();
	if (globals)
	{
		long tag_index = sound < k_ui_sound_count ? globals->sounds[sound].tag_index : NONE;
		if (tag_index != NONE)
		{
			// The sound_definition_get lookup is written out here to match the original's code.
			s_sound_definition *tag = (s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
			if (tag->flags & _sound_definition_has_language_ranges_flag)
			{
				long name;
				// The language name identifies the pitch range.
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
				case _language_portuguese:
					name = _string_id_portuguese;
					break;
				default:
					__assume(0);
				}

				// Try only the first matching range, even if playback fails.
				for (long i = 0; i < tag->pitch_range_count; i++)
				{
					if (g_sound_globals_definition->names[g_sound_globals_definition->pitch_ranges[tag->pitch_range_base + i].name_index] == name)
					{
						variant[0] = (byte)i;
						variant[1] = (byte)sound_pitch_range_next_permutation(i, tag);
						play.label = NONE;
						play.tag_index = tag_index;
						play.scale = 1.f;
						play.variant = (s_sound_permutation_choice const *)variant;
						sound_play_nonspatial_with_label(&play);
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

/* Gets an image of the cursor that the on-screen keyboard draws in its text, or null if the tag or image is
   missing. sequence_index selects one of the tag's sequences and frame_index a frame of it. No sequences means
   image zero.
   A sequence can list whole images or sprites, which here are parts of images. A sprite gives the image that it
   is part of. Whole images take priority over sprites.
   Supply nonnegative sequence and whole-image frame indices. Both wrap. The frame of a sprite must be in range.
   If the sequence gives NONE, the frame index selects the image directly. */
// @retail 0x236235
s_bitmap_element *ui_get_cursor_bitmap(short frame_index, short sequence_index)
{
	s_bitmap_element *result = 0;
	s_ui_globals_definition *globals = ui_definition_get();

	if (globals && globals->cursor_bitmap.tag_index != NONE)
	{
		result = bitmap_tag_get_sequence_bitmap(globals->cursor_bitmap.tag_index, sequence_index, frame_index);
	}
	return result;
}

/* Tells whether a value is zero apart from rounding. */
static __forceinline bool real_is_tiny(real value)
{
	return (real)fabs(value) < k_real_epsilon;
}

// Projects a point in place from coordinates around the window's center (y up) into pixels from its top left
// (y down). A widget at z = 0 keeps its size if the reference depth d has a magnitude of at least 1. Its x and
// y are scaled by d / (d + z). The window manager keeps three depths in a color, depth_range: near in red,
// reference in green and far in blue. So d is depth_range.green, or 1 if its magnitude is below k_real_epsilon.
// A distance d + z of less than one unit from the eye becomes -1 behind it and 1 otherwise, and the returned z
// follows.
// @retail 0x2360c3
void ui_project_point(point3f *point, short_rectangle2d const *window_bounds)
{
	real half_width = (real)(window_bounds->right - window_bounds->left) * 0.5f;
	real half_height = (real)(window_bounds->bottom - window_bounds->top) * 0.5f;
	real reference_depth = g_window_manager.depth_range.green;
	real scale;

	if (real_is_tiny(g_window_manager.depth_range.green))
	{
		reference_depth = 1.0f;
	}
	point->z += reference_depth;
	if (point->z >= 0.0f)
	{
		point->z = point->z > 1.0f ? point->z : 1.0f;
	}
	else
	{
		point->z = -1.0f < point->z ? -1.0f : point->z;
	}
	scale = 1.0f / reference_depth;
	scale = 1.0f / (scale * point->z);
	point->x = point->x * scale + half_width;
	point->y = half_height - point->y * scale;
	point->z -= reference_depth;
}

/* Projects two opposite corners of a rectangle that lies at one depth, in place, and returns the
   rectangle. */
// @retail 0x23618e
s_float_rect *ui_project_rectangle(s_float_rect *rect, real depth, short_rectangle2d const *window_bounds)
{
	point3f p0;
	point3f p1;

	p0.x = rect->x0;
	p0.y = rect->y0;
	p0.z = depth;
	p1.x = rect->x1;
	p1.y = rect->y1;
	p1.z = depth;
	ui_project_point(&p0, window_bounds);
	ui_project_point(&p1, window_bounds);
	rect->x0 = p0.x;
	rect->y0 = p0.y;
	rect->x1 = p1.x;
	rect->y1 = p1.y;
	return rect;
}

enum
{
	k_half_screen_width = 320,
	k_half_screen_height = 240,

	k_split_screen_side_offset = 20,
	k_split_screen_vertical_offset = 16
};

/* Gets the offsets that move split-screen widgets away from the edges of the whole screen.
   Quarter windows and side-by-side halves get both offsets. Top and bottom halves get only
   the vertical offset. The full screen gets neither. Positive y points up. */
// @retail 0x2363d4
void ui_get_split_screen_offset(short_rectangle2d const *window_bounds, short *x, short *y)
{
	short bottom = window_bounds->bottom;
	short left = window_bounds->left;
	short top = window_bounds->top;
	short right = window_bounds->right;
	short width = right - left;
	short height = bottom - top;

	// Side-by-side windows use the same offsets as the top quarters.
	if (width == k_half_screen_width)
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
		// Stacked windows keep the horizontal position of each widget.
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

/* Lists signed-in players on this machine for the next game. The first argument points to space for
   k_variant_player_limit s_session_player records. The other two receive the machine address and player count. */
// @retail 0x23654b
void __stdcall player_slots_list_local_players(void *player_entries, void *machine_address, void *player_count)
{
	s_session_player *entries = (s_session_player *)player_entries;
	s_machine_address *address = (s_machine_address *)machine_address;
	long *count = (long *)player_count;

	*address = *(s_machine_address *)g_transport_and_bandwidth_globals.hardware_address;
	long entry_count = 0;
	memset(entries, 0, k_variant_player_limit * sizeof(s_session_player));
	s_session_player *next_entry = entries;
	long controller_index = 0;
	do
	{
		if (TEST_FIELD_BIT(g_player_slots[controller_index].signed_in))
		{
			entry_count++;
			s_session_player *entry = next_entry++;

			entry->active = true;
			entry->machine = *address;
			/* The storage view exposes the session user index as bytes. */
			entry->machine_user_index = (short)((s_player_slot_view *)g_player_slots)[controller_index].session_user_index;
			entry->controller = controller_index;
			/* s_player_properties spans name through the field before loadouts. */
			player_slot_get_session_record(controller_index, (dword *)&entry->id, (s_player_properties *)entry->name);
		}
		controller_index = next_controller_index(controller_index);
	}
	while (controller_index != NONE);
	*count = entry_count;
}

/* Requests a change to the selected campaign map if its copy on the hard disk is ready, and otherwise does
   nothing. More than one local player makes it a cooperative game in split screen.
   Reads the map ID and difficulty through volatile variables to match the original's code. */
// @retail 0x23643f
void campaign_start_selected_map(void)
{
	long volatile map_id = g_window_manager.campaign_map_id;
	long difficulty = g_window_manager.selected_challenge_level;
	long campaign_id = g_window_manager.campaign_id;
	s_campaign_path_entry *entry = window_manager_get_campaign_map();
	char const *map_name;

	/* The sum is the address of entry->map_path, written out for the test against NULL to match the original's code. */
	if (entry && (map_name = (char const *)entry + offsetof(s_campaign_path_entry, map_path)) != NULL &&
		map_copy_state_get(map_name) == _map_copy_ready)
	{
		s_game_options options;
		s_machine_address address;
		long count;

		game_options_set_defaults(&options);
		options.selected_difficulty = *(short volatile *)&difficulty;
		options.map_id = map_id;
		options.game_mode = _game_mode_campaign_level;
		options.is_solo_start = false;
		options.campaign_id = campaign_id;
		strncpy(options.map_path, map_name, sizeof(options.map_path));
		options.map_path[sizeof(options.map_path) - 1] = 0;
		options.initial_random_state = random_seed_generate();
		player_slots_list_local_players(options.players, &address, &count);
		options.local_machine_valid = true;
		options.local_machine = address;
		/* Only machine 0, this console, takes part in the game. */
		options.machine_mask = 1;
		options.machines[0] = address;
		options.is_cooperative = count > 1;
		options.is_solo_start = !options.is_cooperative;
		main_request_map_change(&options);
	}
}

/* s_dialog_group::flags and s_dialog_entry::flags. The flag selects a second two-choice screen
   (k_choice_dialog_other_screen_id) instead of the usual one (k_choice_dialog_screen_id). */
enum { k_dialog_uses_other_screen_flag = 1 };

/* The lookup tries this dialog once if the requested ID is missing. */
enum { k_fallback_dialog_id = 1 };

/* Gets the text, screen and initial focus of a dialog from the UI globals, which keep dialogs in groups that
   share a string list. The first dialog with the ID counts. Zero string IDs and initial focus inherit the
   group's values. A missing ID falls back to dialog 1. If that too is missing, the result has ID 1, the
   usual choice screen, zero string IDs, no string list and no default choice. The caller then looks up the
   strings in the screen's own list. */
// @retail 0x23661f
void ui_definition_get_dialog(s_dialog_definition *definition, long dialog_id)
{
	bool found = false;
	s_ui_globals_definition *globals = ui_definition_get();

	memset(definition, 0, sizeof(*definition));
	definition->dialog_id = dialog_id;
	definition->string_list_index = NONE;
	definition->title = 0;
	definition->message = 0;
	definition->screen_id = k_choice_dialog_screen_id;

	/* The first match overrides group defaults with nonzero IDs. */
	if (globals)
	{
		for (long i = 0; !found && i < globals->dialog_group_count; i++)
		{
			s_dialog_group *group = &globals->dialog_groups[i];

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
					// A zero choice leaves the group's initial focus in place.
					definition->default_choice = group->default_choice;
					if (entry->default_choice)
					{
						definition->default_choice = entry->default_choice;
					}
					// Either the group or the dialog can request the other screen.
					long screen_id;
					if ((group->flags & k_dialog_uses_other_screen_flag) ||
						(entry->flags & k_dialog_uses_other_screen_flag))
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
	// The fallback dialog gets just one try.
	if (!found && dialog_id != k_fallback_dialog_id)
	{
		ui_definition_get_dialog(definition, k_fallback_dialog_id);
	}
}

/* The four corners of a rectangle, and the first again. */
enum { k_rectangle_outline_point_count = 5 };

// Projects the corners of a rectangle at one depth and draws its outline.
// @retail 0x235d69
void ui_draw_rectangle_outline(short_rectangle2d const *rectangle, real depth,
	short_rectangle2d const *window_bounds, color4f const *color)
{
	point3f top_left, top_right, bottom_left, bottom_right;
	top_left.x = (real)rectangle->left;
	top_left.y = (real)rectangle->top;
	top_left.z = depth;
	top_right.x = (real)rectangle->right;
	top_right.y = (real)rectangle->top;
	top_right.z = depth;
	bottom_left.x = (real)rectangle->left;
	bottom_left.y = (real)rectangle->bottom;
	bottom_left.z = depth;
	bottom_right.x = (real)rectangle->right;
	bottom_right.y = (real)rectangle->bottom;
	bottom_right.z = depth;
	ui_project_point(&top_left, window_bounds);
	ui_project_point(&top_right, window_bounds);
	ui_project_point(&bottom_left, window_bounds);
	ui_project_point(&bottom_right, window_bounds);
	short_point2d points[k_rectangle_outline_point_count];
	points[0].x = (short)top_left.x;
	points[0].y = (short)top_left.y;
	points[1].x = (short)bottom_left.x;
	points[1].y = (short)bottom_left.y;
	points[2].x = (short)bottom_right.x;
	points[2].y = (short)bottom_right.y;
	points[3].x = (short)top_right.x;
	points[3].y = (short)top_right.y;
	points[4].x = (short)top_left.x;
	points[4].y = (short)top_left.y;
	immediate_draw_begin_screen();
	immediate_draw_line_strip(color, points, k_rectangle_outline_point_count);
	immediate_draw_finish();
}

/* The part of an image to draw. Its edges go from 0 to 1 across the image, or count pixels for a linear bitmap. */
struct s_texture_rect
{
	real left, top, right, bottom;
};

/* Draws part of an image in a rectangle of the window if the texture cache has a texture for it, even a
   substitute. Only the view that goes to the screen (_view_mode_screen) shows it. There interface_quad_draw
   requests the texture again and asks to wait. Texture coordinates pass through unchanged. */
// @retail 0x23675a
void ui_draw_textured_rectangle(s_bitmap_view *bitmap, s_texture_rect const *texture, dword color, short mode,
	s_float_rect const *bounds)
{
	__assume(bounds != NULL);
	point2f corners[k_quad_corner_count];
	real width = bounds->x1 - bounds->x0;
	real height = bounds->y1 - bounds->y0;
	corners[_quad_top_left].x = bounds->x0;
	corners[_quad_top_left].y = bounds->y0;
	corners[_quad_top_right].x = bounds->x0 + width;
	corners[_quad_top_right].y = bounds->y0;
	corners[_quad_bottom_right].x = bounds->x0 + width;
	corners[_quad_bottom_right].y = bounds->y0 + height;
	corners[_quad_bottom_left].x = bounds->x0;
	corners[_quad_bottom_left].y = bounds->y0 + height;
	/* The corners go clockwise from the top left: 1 and 2 lie on the right, 2 and 3 at the bottom. */
	s_interface_quad_vertex vertices[k_quad_corner_count];
	for (long i = 0; i < (long)k_quad_corner_count; i++)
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

/* Draws a sprite in the rectangle to. Supply a full s_bitmap_element for the texture flags.
   Sampling starts at the image's top left and uses only the width and height of the rectangle from, in pixels.
   A nonzero low byte of clamp caps the right and bottom coordinates before conversion to linear texture pixels. */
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

enum
{
	_scroll_piece_top_left,
	_scroll_piece_top_right,
	_scroll_piece_bottom_left,
	_scroll_piece_bottom_right,
	k_scroll_piece_count
};

/* Draws an image that scrolls through the destination rectangle and comes in again at the opposite edge.
   The caller supplies a full s_bitmap_element for the texture flags. Opposite edges of the image meet at
   split (0 to 1 on each axis), which cuts the rectangle into four parts. Each part needs its own
   successful texture request and a width and height of at least one pixel. */
// @retail 0x235f31
void ui_draw_scrolling_bitmap(s_sprite_element *element, s_float_rect const *destination, point2f const *split, dword color,
	short mode)
{
	/* Taking their addresses keeps color and mode on the stack to match the original's code. */
	(void)&color;
	(void)&mode;
	/* Split the destination at split and the image at 1 minus split on each axis.
	   Each piece takes its pixels from the opposite corner of the image.
	   For example, the bottom right of the image fills the top left of the destination.
	   Linear textures need the image coordinates converted to pixels before drawing. */
	s_float_rect bounds;
	s_texture_rect texture;
	long i = 0;
	do
	{
		switch (i)
		{
		case _scroll_piece_top_left:
			bounds.x0 = destination->x0;
			bounds.x1 = (destination->x1 - destination->x0) * split->x + destination->x0;
			bounds.y0 = destination->y0;
			bounds.y1 = (destination->y1 - destination->y0) * split->y + destination->y0;
			texture.left = 1.0f - split->x;
			texture.top = 1.0f - split->y;
			texture.right = 1.0f;
			texture.bottom = 1.0f;
			break;
		case _scroll_piece_top_right:
			bounds.x0 = (destination->x1 - destination->x0) * split->x + destination->x0;
			bounds.x1 = destination->x1;
			bounds.y0 = destination->y0;
			bounds.y1 = (destination->y1 - destination->y0) * split->y + destination->y0;
			texture.left = 0.0f;
			texture.top = 1.0f - split->y;
			texture.right = 1.0f - split->x;
			texture.bottom = 1.0f;
			break;
		case _scroll_piece_bottom_left:
			bounds.x0 = destination->x0;
			bounds.x1 = (destination->x1 - destination->x0) * split->x + destination->x0;
			bounds.y0 = (destination->y1 - destination->y0) * split->y + destination->y0;
			bounds.y1 = destination->y1;
			texture.left = 1.0f - split->x;
			texture.top = 0.0f;
			texture.right = 1.0f;
			texture.bottom = 1.0f - split->y;
			break;
		case _scroll_piece_bottom_right:
			bounds.x0 = (destination->x1 - destination->x0) * split->x + destination->x0;
			bounds.x1 = destination->x1;
			bounds.y0 = (destination->y1 - destination->y0) * split->y + destination->y0;
			bounds.y1 = destination->y1;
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
	} while (i < (long)k_scroll_piece_count);
}
