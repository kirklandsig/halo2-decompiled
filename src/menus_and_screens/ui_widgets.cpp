// @flags /O1 /Oi /arch:SSE /Gr
/* The widgets that a menu screen is made of. c_ui_widget is the base of them all: a node in a tree that has
   bounds, an animation and perhaps the focus. Start at c_ui_widget::update_tree, which steps the animations of a
   whole screen each frame. c_ui_widget::update plays an animation and build_animation chooses it.
   Then come the lists of handlers (functions that others attach to a list or button), the texts and labels, the
   constructors of screens and lists, and the rows of a list (c_ui_list_entry), which are also called list items
   here. A row shows one record of the list's pool, or nothing. widget_text_draw draws a text.
   Most other methods of widgets and lists are in ui_list_navigation.cpp and list_widget_navigation.cpp, and those
   of screens in screen_widget_core.cpp and screen_widget_builder.cpp.
   Two assets of the map supply the look: the UI globals hold settings and animations for all menus, and the skin
   of a list holds the animations of its rows. */

#include "base_definitions.h"
#include <string.h>
#include <wchar.h>
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "render_view_records.h"
#include "globals.h"

#include "render_device.h"
#include "unicode_characters.h"
#include "user_interface_text_parser.h"
#include "text_layout.h"
#include "ui_drawing_and_resources.h"
#include "ui_heap_release_block.h"
#include "record_pool.h"
#include "name_buffer.h"
#include "shader_pass_parameters.h"
#include "window_manager.h"
#include "widget_groups.h"
#include "widget_event_delegates.h"
#include "settings_and_options_screens.h"
#include "list_widget_navigation.h"
#include "ui_definition.h"
#include "unicode_strings.h"
#include "timed_effects.h"
#include "scoreboard_cells.h"
#include "screen_ids.h"
#include "window_manager_variables.h"

enum
{
	/* room for the text with its substitutions made, including the final zero */
	k_drawn_text_capacity = 0x400,
	/* how far to look for unused groups of widgets to hide */
	k_item_group_limit = 0x10,

	/* For text that appears one character at a time when the map has no UI globals: the character shown at the
	   end of the text, and the milliseconds from one character to the next. */
	k_default_cursor_character = 0xdb,
	k_default_typing_delay = 50,

	/* room for the definition index shown instead of widget text in debug mode */
	k_widget_number_text_capacity = 16
};

/* A pulsing text fades out and in again in about two seconds. */
#define k_text_pulse_radians_per_millisecond 0.003f

/* Sets the style, justification and flags used to measure and draw text. */
static inline void text_draw_state_set_format(long style, long justification, long flags)
{
	g_text_draw_state.style = style;
	g_text_draw_state.justification = justification;
	g_text_draw_state.flags = flags;
}

// Measures the first length characters of a text in the box bounds, in window pixels.
// Measurement skips the widget's uppercase conversion and does not set its tab stops.
// cursor_bounds gets a one-pixel-wide cursor at the final pen position. text_bounds extends from the top
// left of the projected box to the text's right and bottom edges, both SHRT_MIN if no glyphs are visible.
// The box needs a nonzero width. length goes from 0 through k_drawn_text_capacity - 1 and counts characters
// before substitution, which replaces codes in the text by names, button pictures and the like.
// @retail 0x22d13d
void widget_text_measure_prefix(c_ui_text_base *text, short_rectangle2d const *bounds,
	real depth, short_rectangle2d const *window_bounds, short length,
	short_rectangle2d *cursor_bounds, short_rectangle2d *text_bounds)
{
	word buffer[k_drawn_text_capacity];
	word *string = text->get_characters();
	if (string && *string)
		unicode_string_copy(buffer, string, k_drawn_text_capacity);
	else
		buffer[0] = 0;
	buffer[length] = 0;
	parse_text_substitutions(buffer, k_drawn_text_capacity);
	text_set_font(text->font);
	text_draw_state_set_format(text->style, text->justification, text->draw_flags);
	point3f first, last;
	first.x = (real)bounds->left;
	first.y = (real)bounds->top;
	first.z = depth;
	last.x = (real)bounds->right;
	last.y = (real)bounds->bottom;
	last.z = depth;
	long width = bounds->right - bounds->left;
	ui_project_point(&first, window_bounds);
	ui_project_point(&last, window_bounds);
	short_rectangle2d projected, measured;
	projected.top = (short)first.y;
	long left = (long)first.x;
	projected.left = (short)left;
	projected.right = (short)last.x;
	projected.bottom = (short)last.y;
	text_measure_string(buffer, &projected, &measured, cursor_bounds,
		(last.x - first.x) * text->scale / (real)width);
	text_bounds->top = projected.top;
	text_bounds->left = (short)left;
	text_bounds->right = measured.right;
	text_bounds->bottom = measured.bottom;
}

// Initializes a widget of the given type for the controllers selected by user_flags.
// It starts visible and white, with zero bounds, no parent or children and no animation.
// @retail 0x22e27b abstract
c_ui_widget::c_ui_widget(long type, word user_flags)
{
	s_ui_transition_state animation;

	definition_index = NONE;
	unique_id = NONE;
	this->type = type;
	this->user_flags = user_flags;
	parent = 0;
	child = 0;
	next = 0;
	previous = 0;
	memset(&bounds, 0, sizeof(bounds));
	memset(&color, 0, sizeof(color));
	animation_index = NONE;
	layer = 0;
	is_heap_allocated = false;
	is_drawable = true;
	is_visible = true;
	// The original clears the bounds again after setting visibility.
	memset(&bounds, 0, sizeof(bounds));
	color.red = 1.0f;
	color.blue = 1.0f;
	color.green = 1.0f;

	memset(&animation, 0, sizeof(animation));
	animation.type = NONE;
	animation.direction = 1;
	animation.loop_mode = _animation_loop_none;
	set_animation(&animation);
}

// Clears the child list and destroys the children allocated on the heap.
// Embedded children keep their parent and sibling pointers.
// @retail 0x2bac9a deleting
c_ui_widget::~c_ui_widget()
{
	delete_children();
}

// Steps the animations of the widget and everything in it to the current time.
// @retail 0x22e391
void c_ui_widget::update_tree()
{
	update(g_window_manager_time_ms);
	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		widget->update_tree();
	}
}

/* Moves a point along a vector times scale. */
static inline void point3d_add_scaled_vector(point3f const *point, vector3f const *vector, real scale, point3f *result)
{
	result->x = vector->i * scale + point->x;
	result->y = vector->j * scale + point->y;
	result->z = vector->k * scale + point->z;
}

// Advances the animation to time, in milliseconds, and sets the widget's offset and opacity between two of its
// keyframes. A screen that has finished opening goes on to its idle animation. One that has finished closing
// is queued for removal if it is the root of the tree.
// A nonpositive keyframe count or cycle time, or a start still ahead of the window manager's clock, ends the
// transition at once, and then a closing child screen also goes on to its idle animation.
// @retail 0x22e3cd
void c_ui_widget::update(dword time)
{
	bool start_idle_animation = false;
	bool remove_screen;

	if (animation.keyframe_count > 0 && animation.cycle_time > 0 &&
		animation.last_step_time <= g_window_manager_time_ms)
	{
		word playback_flags = animation.kind_flags;
		long elapsed;
		dword next_time;
		long frame_time;

		frame_time = animation.cycle_time / (animation.keyframe_count - 1);
		next_time = animation.last_step_time + frame_time;
		elapsed = time - animation.last_step_time;
		remove_screen = false;

		// Step through elapsed keyframe intervals, even when paused, and handle transitions or loops at either end.
		// Reverse playback repeats the idle test and jumps in each case to match the original's code.
		while (time >= next_time)
		{
			short frame = animation.keyframe_index + animation.direction;

			remove_screen = false;
			if (frame < 0)
			{
				remove_screen = (playback_flags & (1 << _animation_closing_bit)) && type == _ui_widget_screen;
				if (remove_screen)
				{
					break;
				}
				start_idle_animation = type == _ui_widget_screen && ((playback_flags & (1 << _animation_opening_bit)) ||
					(playback_flags & (1 << _animation_closing_bit)));
				switch (animation.loop_mode)
				{
				case _animation_loop_none:
					frame = animation.keyframe_index;
					if (start_idle_animation)
					{
						goto finished_advancing;
					}
					goto commit_frame;
				case _animation_loop_repeat:
					frame = animation.keyframe_count - 1;
					if (start_idle_animation)
					{
						goto finished_advancing;
					}
					goto commit_frame;
				case _animation_loop_back_once:
					frame = animation.keyframe_index;
					if (start_idle_animation)
					{
						goto finished_advancing;
					}
					goto commit_frame;
				default:
					animation.direction = -animation.direction;
					frame = animation.keyframe_index;
					if (start_idle_animation)
					{
						goto finished_advancing;
					}
					goto commit_frame;
				}
			}
			else if (frame == animation.keyframe_count)
			{
				// A closing screen stops here even if its animation repeats.
				remove_screen = (playback_flags & (1 << _animation_closing_bit)) && type == _ui_widget_screen;
				if (remove_screen)
				{
					break;
				}
				start_idle_animation = type == _ui_widget_screen && ((playback_flags & (1 << _animation_opening_bit)) ||
					(playback_flags & (1 << _animation_closing_bit)));
				switch (animation.loop_mode)
				{
				case _animation_loop_none:
					frame = animation.keyframe_index;
					break;
				case _animation_loop_repeat:
					frame = 0;
					break;
				case _animation_loop_back_once:
					animation.direction = -animation.direction;
					frame = animation.keyframe_index;
					break;
				default:
					animation.direction = -animation.direction;
					frame = animation.keyframe_index;
					break;
				}
			}
			if (start_idle_animation)
			{
				break;
			}
commit_frame:
			// A paused animation keeps its keyframe. Interpolation below can still wrap the index.
			if (!(playback_flags & (1 << _animation_paused_bit)))
			{
				animation.keyframe_index = frame;
			}
			next_time += frame_time;
			animation.last_step_time = time;
			elapsed -= frame_time;
		}

finished_advancing:
		if (!remove_screen)
		{
			// between this keyframe and the next one
			short next = animation.keyframe_index + animation.direction;
			vector3f delta;
			real t;

			// A single trip back stops at the first keyframe.
			if (next < 0)
			{
				switch (animation.loop_mode)
				{
				case _animation_loop_none:
					next = animation.keyframe_index;
					break;
				case _animation_loop_repeat:
					animation.keyframe_index = animation.keyframe_count - 1;
					next = animation.keyframe_index - 1;
					break;
				case _animation_loop_back_once:
					next = animation.keyframe_index;
					break;
				default:
					animation.direction = -animation.direction;
					next = animation.keyframe_index + animation.direction;
					break;
				}
			}
			else if (next == animation.keyframe_count)
			{
				// Both reversing modes turn around at the last keyframe.
				switch (animation.loop_mode)
				{
				case _animation_loop_none:
					next = animation.keyframe_index;
					break;
				case _animation_loop_repeat:
					animation.keyframe_index = 0;
					next = 1;
					break;
				case _animation_loop_back_once:
					animation.direction = -animation.direction;
					next = animation.keyframe_index + animation.direction;
					break;
				default:
					animation.direction = -animation.direction;
					next = animation.keyframe_index + animation.direction;
					break;
				}
			}
			// Interpolation counts at least one millisecond toward the next keyframe.
			if (elapsed < 1)
			{
				elapsed = 1;
			}
			t = (real)elapsed / (real)frame_time;
			/* The transition stores the address of the key array as a long. */
			vector3d_from_points3d(&((s_widget_animation_key *)animation.keyframes)[animation.keyframe_index].offset,
				&((s_widget_animation_key *)animation.keyframes)[next].offset, &delta);
			point3d_add_scaled_vector(&((s_widget_animation_key *)animation.keyframes)[animation.keyframe_index].offset,
				&delta, t, &animation.offset);
			animation.opacity = (((s_widget_animation_key *)animation.keyframes)[next].opacity -
				((s_widget_animation_key *)animation.keyframes)[animation.keyframe_index].opacity) * t +
				((s_widget_animation_key *)animation.keyframes)[animation.keyframe_index].opacity;
		}
	}
	else
	{
		word playback_flags = animation.kind_flags;
		remove_screen = (playback_flags & (1 << _animation_closing_bit)) && type == _ui_widget_screen;
		start_idle_animation = type == _ui_widget_screen && ((playback_flags & (1 << _animation_opening_bit)) ||
			(playback_flags & (1 << _animation_closing_bit)));
	}
	// Only a screen at the root of the tree can queue itself for removal.
	if (remove_screen && get_screen() != this)
	{
		remove_screen = false;
	}
	if (remove_screen)
	{
		window_manager_queue_screen_removal((c_ui_screen *)this);
	}
	else if (start_idle_animation)
	{
		start_animation(_widget_animation_idle);
	}
}

// Clears each child list recursively. Only heap-allocated widgets are destroyed and returned to the pool.
// Children embedded in a screen or list keep their parent and sibling pointers.
// @retail 0x22e34b
void c_ui_widget::delete_children()
{
	c_ui_widget *widget = child;

	child = 0;
	while (widget)
	{
		c_ui_widget *next_widget = widget->next;

		widget->delete_children();
		if (widget->is_heap_allocated)
		{
			widget->~c_ui_widget();
			user_interface_memory_pool_return_block(widget);
		}
		widget = next_widget;
	}
}

// Copies a transition into the widget's animation, to start after its delay from zero offset and full opacity.
// The first step is due one frame interval after the delay. An earlier update during the delay can finish
// a screen transition immediately.
// @retail 0x22e89c
void c_ui_widget::set_animation(s_ui_transition_state *transition)
{
	long time = g_window_manager.time_milliseconds;
	long direction;

	animation.type = transition->type;
	animation.keyframes = transition->keyframes;
	animation.keyframe_count = transition->keyframe_count;
	animation.keyframe_index = transition->keyframe_index;
	if (transition->direction)
	{
		direction = transition->direction >= 0 ? 1 : -1;
	}
	else
	{
		direction = 0;
	}
	animation.direction = direction >= 0 ? 1 : -1;
	animation.kind_flags = transition->kind_flags;
	animation.delay = transition->delay;
	animation.loop_mode = transition->loop_mode;
	animation.start_time = time;
	animation.last_step_time = transition->delay + time;
	animation.cycle_time = transition->cycle_time;
	animation.offset.z = 0.0f;
	animation.offset.y = 0.0f;
	animation.offset.x = 0.0f;
	animation.opacity = 1.0f;
}

// Finds the child of a type with this index among the children of that type, or NULL. If there are too few
// and recursive is set, each child's own subtree is searched in turn for the same index.
__declspec(noinline)
// @retail 0x22edb8
c_ui_widget *c_ui_widget::find_child(long type, short index, bool recursive)
{
	c_ui_widget *result = 0;
	c_ui_widget *widget;
	short original_index = index;

	if (index >= 0)
	{
		for (widget = child; widget; widget = widget->next)
		{
			if (widget->type == type && index-- == 0)
			{
				return widget;
			}
		}
	}
	if (recursive)
	{
		for (widget = child; widget; widget = widget->next)
		{
			result = widget->find_child(type, (short)original_index, recursive);
			if (result)
			{
				break;
			}
		}
	}
	return result;
}

/* Returns the topmost parent as a screen without checking its type.
   With no parent, a screen returns itself and any other widget returns NULL. */
// @retail 0x22eeee
c_ui_screen *c_ui_widget::get_screen()
{
	c_ui_widget *widget = parent;

	while (widget && widget->parent)
	{
		widget = widget->parent;
	}
	if (!widget && type == _ui_widget_screen)
	{
		widget = this;
	}
	return (c_ui_screen *)widget;
}

/* Returns true if the widget has a parent or is itself a screen.
   get_screen assumes the topmost parent is a screen without checking its type. */
// @retail 0x22ec84
bool c_ui_widget::has_screen()
{
	return get_screen() != 0;
}

/* Tells whether the focus of the widget's window is on this widget or on one inside it. */
// @retail 0x22ed7a
bool c_ui_widget::has_focus_in_subtree()
{
	bool result = false;

	if (has_screen())
	{
		for (c_ui_widget *widget = window_manager_get_focused_widget(get_screen_channel(),
			get_screen_window_slot()); widget; widget = widget->parent)
		{
			if (this == widget)
			{
				result = true;
				break;
			}
		}
	}
	return result;
}

/* Requests focus for this widget on its screen. Even a rejected request calls on_focus.
   With focus false, does nothing unless this subtree has focus. It then requests focus for the parent
   or clears focus at the root.
   Calls on_focus_lost up the old focus chain until a subtree still has focus. */
// @retail 0x22ecb4
void c_ui_widget::set_focus(bool focus)
{
	c_ui_widget *old_focus;

	if (focus)
	{
		old_focus = window_manager_get_focused_widget(get_screen_channel(), get_screen_window_slot());
		window_manager_set_focused_widget(get_screen_channel(), get_screen_window_slot(), this);
		on_focus();
	}
	else
	{
		if (!has_focus_in_subtree())
		{
			return;
		}
		old_focus = window_manager_get_focused_widget(get_screen_channel(), get_screen_window_slot());
		if (parent)
		{
			window_manager_set_focused_widget(get_screen_channel(), get_screen_window_slot(), parent);
		}
		else
		{
			window_manager_set_focused_widget(get_screen_channel(), get_screen_window_slot(), 0);
		}
	}
	while (old_focus)
	{
		if (old_focus->has_focus_in_subtree())
		{
			break;
		}
		old_focus->on_focus_lost();
		old_focus = old_focus->parent;
	}
}

// Gives the widget and everything in it new IDs.
// @retail 0x22e315
void c_ui_widget::initialize()
{
	unique_id = new_widget_id();
	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		widget->initialize();
	}
}

// Lets everything in the widget release what it holds, such as the records of a list.
// @retail 0x22e335
void c_ui_widget::dispose()
{
	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		widget->dispose();
	}
}

// Returns true if navigation can focus this widget. Screens, lists, list rows, buttons and tab bars qualify.
// The range also covers type 4, which no widget has. Direct calls to set_focus skip this check.
// @retail 0x22e37f
bool c_ui_widget::type_can_take_focus()
{
	if (type >= _ui_widget_screen && type <= _ui_widget_tab_bar)
	{
		return true;
	}
	return false;
}

/* Returns the widget's depth. Only its animation sets the depth. Larger values place it farther away. */
// @retail 0x22e9aa
real c_ui_widget::get_depth()
{
	point3f offset = animation.offset;

	return offset.z;
}

/* Gets the widget's bounds, moved by its animation in whole pixels. The offset loses its fraction. */
// @retail 0x22e9c6
void c_ui_widget::get_bounds(s_widget_bounds *result)
{
	point3f offset;

	*result = bounds;
	offset = animation.offset;
	short y = (short)offset.y;
	short x = (short)offset.x;
	result->left += x;
	result->right += x;
	result->top += y;
	result->bottom += y;
}

// Gets the widget's bounds, moved by its animation with fractions of a pixel.
// @retail 0x22e9ff
void c_ui_widget::get_real_bounds(box2f *result)
{
	point3f offset;

	result->x0 = bounds.left;
	result->x1 = bounds.right;
	result->y0 = bounds.top;
	result->y1 = bounds.bottom;
	offset = animation.offset;
	result->x0 += offset.x;
	result->y0 += offset.y;
	result->x1 += offset.x;
	result->y1 += offset.y;
}

/* Writes the animated bounds in pixels from the window's top left and returns rect. */
// @retail 0x22ea81
s_float_rect *widget_project_bounds(c_ui_widget *widget, s_float_rect *rect, short_rectangle2d const *window_bounds)
{
	point3f offset;

	rect->x0 = widget->bounds.left;
	rect->y0 = widget->bounds.top;
	rect->x1 = widget->bounds.right;
	rect->y1 = widget->bounds.bottom;
	offset = widget->animation.offset;
	rect->x0 += offset.x;
	rect->y0 += offset.y;
	rect->x1 += offset.x;
	rect->y1 += offset.y;
	ui_project_rectangle(rect, offset.z, window_bounds);
	return rect;
}

// Adds a widget as the last child. Taking it away from its former parent clears its ID.
// @retail 0x22eb18
void c_ui_widget::add_child(c_ui_widget *widget)
{
	if (widget->parent)
	{
		widget->parent->remove_child(widget);
	}
	if (child)
	{
		c_ui_widget *last = child;
		while (last->next)
		{
			last = last->next;
		}
		last->next = widget;
		widget->previous = last;
	}
	else
	{
		child = widget;
	}
	widget->parent = this;
}

// Unlinks a child, which loses its ID but is not destroyed.
// @retail 0x22eb43
void c_ui_widget::remove_child(c_ui_widget *widget)
{
	for (c_ui_widget *other = child; other; other = other->next)
	{
		if (other == widget)
		{
			if (widget->previous)
			{
				widget->previous->next = widget->next;
			}
			if (widget->next)
			{
				widget->next->previous = widget->previous;
			}
			if (widget == child)
			{
				child = widget->next;
			}
			widget->parent = 0;
			widget->next = 0;
			widget->previous = 0;
			widget->unique_id = NONE;
			return;
		}
	}
}

// Hands an event that the widget itself does not handle to its parent and tells whether something handled it.
// @retail 0x22ec73
bool c_ui_widget::on_event(s_widget_event *event)
{
	c_ui_widget *widget = parent;
	bool result = false;

	if (widget)
	{
		result = widget->on_event(event);
	}
	return result;
}

// Returns the label at this index among the direct child labels, or NULL.
// @retail 0x22ee17
c_ui_widget *c_ui_widget::find_text(long index)
{
	return find_child(_ui_widget_label, (short)index, false);
}

// Returns the image at this index among the direct child images, or NULL.
// @retail 0x22ee27
c_ui_widget *c_ui_widget::find_bitmap(long index)
{
	return find_child(_ui_widget_image, (short)index, false);
}

// Returns the group at this index among the direct child groups, or NULL.
// @retail 0x22ee37
c_ui_widget *c_ui_widget::find_group(short index)
{
	return find_child(_ui_widget_group, index, false);
}

// Shows or hides a child, if the widget has it.
// @retail 0x22ee47
void c_ui_widget::set_child_visible(long type, short index, bool visible)
{
	c_ui_widget *widget = find_child(type, index, false);

	if (widget)
	{
		widget->is_visible = visible;
	}
}

// Finds the widget with this ID, the widget itself or one inside it.
// @retail 0x22ee64
c_ui_widget *c_ui_widget::find_by_id(long id)
{
	c_ui_widget *result;

	if (unique_id == id)
	{
		return this;
	}
	result = 0;
	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		result = widget->find_by_id(id);
		if (result)
		{
			break;
		}
	}
	return result;
}

// Sets the users of the widget and everything in it, one bit for each controller.
// @retail 0x22ee92
void c_ui_widget::set_user_flags(short flags)
{
	user_flags = flags;
	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		widget->set_user_flags(flags);
	}
}

/* Returns the first focused descendant in the windows of the screen's channel, or NULL.
   The widget must be in a screen. The search starts at slot zero, so the screen must not be in the priority
   dialog, keyboard or online menu channel, where only the shared slot gives a window. */
// @retail 0x22eeb5
c_ui_widget *c_ui_widget::find_focused_descendant()
{
	c_ui_widget *result = 0;

	for (long index = 0; index < k_windows_per_channel; index++)
	{
		c_ui_widget *focused_widget = window_manager_get_focused_widget(get_screen_channel(), index);
		if (focused_widget)
		{
			for (c_ui_widget *widget = focused_widget->parent; widget; widget = widget->parent)
			{
				if (this == widget)
				{
					result = focused_widget;
					goto done;
				}
			}
		}
	}
done:
	return result;
}

// Issues the next widget ID of the screen and returns it. IDs are unique within a screen. The widget must be in one.
// @retail 0x22ef0f
long c_ui_widget::new_widget_id()
{
	c_ui_screen *screen = get_screen();

	screen->last_widget_id++;
	return screen->last_widget_id;
}

/* s_widget_animation_definition::idle_playback. The first and the last do the same. */
enum
{
	_idle_playback_once = 0,
	_idle_playback_back_and_forth,
	_idle_playback_repeat,
	_idle_playback_once_3
};

/* Fills in the animation of this kind (an e_widget_animation_kind: opening, closing or idle) from the entry at index
   in the UI globals. An index outside them gives an animation without keyframes. Without UI globals the output stays
   untouched.
   Two cases come before the animations of the UI globals. The menu background uses its window's fade for every
   index except NONE, which gives no keyframes. On other screens an idle list item uses its list's skin, whatever
   the index is. The skin has one animation for when the item or a descendant has focus and one for when not. */
// @retail 0x22e65e
void c_ui_widget::build_animation(s_ui_transition_state *animation, short index, long kind)
{
	s_ui_globals_definition *globals = ui_definition_get();

	if (globals)
	{
		/* The menu background and its children with an animation index fade as its window says. */
		bool is_menu_background = get_screen()->screen_id == _screen_menu_background;

		animation->type = kind;
		animation->keyframes = 0;
		animation->keyframe_count = 0;
		animation->keyframe_index = 0;
		animation->direction = 1;
		animation->kind_flags = 0;
		animation->delay = 0;
		// Only opening animations use the widget's intro delay.
		if (kind > _widget_animation_open_on_return)
		{
			/* The closing mask is 2. An idle animation adds it twice, which gives the idle mask of 4. */
			animation->kind_flags = (kind > _widget_animation_close) * (1 << _animation_closing_bit) +
				(1 << _animation_closing_bit);
		}
		else
		{
			animation->kind_flags = 1 << _animation_opening_bit;
			animation->delay = get_intro_delay();
		}
		animation->offset.z = 0.0f;
		animation->offset.y = 0.0f;
		animation->offset.x = 0.0f;
		animation->loop_mode = _animation_loop_none;
		animation->start_time = 0;
		animation->last_step_time = 0;
		animation->cycle_time = 0;
		animation->opacity = 1.0f;
		if (is_menu_background)
		{
			// Every animation index except NONE selects the same two opacity keys. NONE gives no keyframes.
			long cycle_time;
			short playback_sign;
			short frames;
			void *keys = g_window_manager.background_window.get_transition(index, &cycle_time, &playback_sign, &frames);
			short direction = (playback_sign ? (playback_sign >= 0 ? 1 : -1) : 0) >= 0 ? 1 : -1;

			animation->direction = direction;
			animation->last_step_time = g_window_manager.time_milliseconds;
			animation->cycle_time = cycle_time;
			animation->keyframe_count = frames;
			animation->keyframes = (long)keys;
			animation->keyframe_index = direction >= 0 ? 0 : frames - 1;
		}
		else if (type == _ui_widget_list_row && kind == _widget_animation_idle)
		{
			/* an item of a list has the animation of the list's skin */
			c_ui_item_list *list = (c_ui_item_list *)parent;
			s_list_item_animation *item_animation = (s_list_item_animation *)list->get_item_animation(
				has_focus_in_subtree() ? _list_item_gets_focus : _list_item_without_focus);

			animation->keyframes = item_animation->keyframes;
			animation->keyframe_count = item_animation->keyframe_count;
			animation->cycle_time = item_animation->playback_time;
		}
		else if (index >= 0 && index < globals->animation_count)
		{
			s_widget_animation_definition *definition = &globals->animations[index];

			// Returning to a screen plays both transitions backward.
			switch (kind)
			{
			case _widget_animation_open:
				animation->keyframes = definition->opening.keyframes;
				animation->keyframe_count = definition->opening.keyframe_count;
				animation->direction = 1;
				animation->cycle_time = definition->opening.playback_time;
				break;
			case _widget_animation_open_on_return:
				animation->keyframes = definition->replacing.keyframes;
				animation->keyframe_count = definition->replacing.keyframe_count;
				animation->keyframe_index = animation->keyframe_count > 0 ? animation->keyframe_count - 1 : 0;
				animation->direction = -1;
				animation->cycle_time = definition->replacing.playback_time;
				break;
			case _widget_animation_close_on_return:
				animation->keyframes = definition->opening.keyframes;
				animation->keyframe_count = definition->opening.keyframe_count;
				animation->keyframe_index = animation->keyframe_count > 0 ? animation->keyframe_count - 1 : 0;
				animation->direction = -1;
				animation->cycle_time = definition->opening.playback_time;
				break;
			case _widget_animation_close:
				animation->keyframes = definition->replacing.keyframes;
				animation->keyframe_count = definition->replacing.keyframe_count;
				animation->direction = 1;
				animation->cycle_time = definition->replacing.playback_time;
				break;
			case _widget_animation_idle:
				// The idle animation has its own loop mode.
				animation->keyframes = definition->idle_keyframes;
				animation->keyframe_count = definition->idle_keyframe_count;
				animation->direction = 1;
				switch (definition->idle_playback)
				{
				case _idle_playback_once:
					animation->loop_mode = _animation_loop_none;
					break;
				case _idle_playback_back_and_forth:
					animation->loop_mode = _animation_loop_back_and_forth;
					break;
				case _idle_playback_repeat:
					animation->loop_mode = _animation_loop_repeat;
					break;
				case _idle_playback_once_3:
					animation->loop_mode = _animation_loop_none;
					break;
				}
				animation->cycle_time = definition->idle_playback_time;
				break;
			}
		}
	}
}

/* Starts the animation of this kind (an e_widget_animation_kind) on the widget and its descendants.
   Requires a screen and UI globals. Each widget uses its own index until a list item
   shares its animation with everything in it. */
// @retail 0x22e957
void c_ui_widget::start_animation(long kind)
{
	s_ui_transition_state animation;

	build_animation(&animation, animation_index, kind);
	if (type == _ui_widget_list_row)
	{
		// A row shares its own keyframes with everything in it.
		set_subtree_animation(&animation);
	}
	else
	{
		set_animation(&animation);
		for (c_ui_widget *widget = child; widget; widget = widget->next)
		{
			widget->start_animation(kind);
		}
	}
}

// Returns true if is_drawable and is_visible are both set and the animation delay has elapsed.
// @retail 0x22e3b4
bool c_ui_widget::can_render()
{
	return is_drawable && is_visible && animation.last_step_time <= g_window_manager_time_ms;
}

/* Shows items[i], such as a player's name and emblem, in the widget's group i, and hides the unused groups
   among the first 16. A group whose cell names no group definition (a tag_index of NONE) is shown with its
   contents unchanged. With count zero, items may be NULL. */
// @retail 0x22f042
void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count)
{
	/* Taking the address of count keeps it on the stack for the second loop to match the original's code. */
	long const *count_reference = &count;
	long i;

	for (i = 0; i < count; i++)
	{
		c_ui_widget *child = widget->find_group((short)i);

		if (child)
		{
			widget_group_apply_item(&items[i], child);
			child->is_visible = true;
		}
	}
	for (i = *count_reference; i < k_item_group_limit; i++)
	{
		widget->set_child_visible(_ui_widget_group, (short)i, false);
	}
}

// Takes a node, the link of a handler, out of the list that it is in, if any.
// @retail 0x22f092
void list_node_detach(s_list_node *node)
{
	if (node->list)
	{
		list_remove(node->list, node);
		node->list = 0;
	}
}

// Empties a list of handlers without destroying its nodes.
// @retail 0x22f0a5
void list_remove_all(s_list_head *list)
{
	while (list->first)
	{
		list_remove(list, list->first);
	}
}

// Adds a node at the end of a list. The node must be free of all lists, including this one.
// @retail 0x22f0b7
void list_append(s_list_head *list, s_list_node *node)
{
	node->list = list;
	if (!list->first)
	{
		list->first = node;
	}
	else
	{
		s_list_node *last = list->first;
		while (last->next)
		{
			last = last->next;
		}
		last->next = node;
		node->previous = last;
	}
}

// Takes a node out of the list that it is in.
// @retail 0x22f0d2
void list_remove(s_list_head *list, s_list_node *node)
{
	s_list_node *next = node->next;

	if (node->previous)
	{
		node->previous->next = node->next;
	}
	if (node->next)
	{
		node->next->previous = node->previous;
	}
	node->next = 0;
	node->previous = 0;
	node->list = 0;
	if (list->first == node)
	{
		list->first = next;
	}
}

/* Returns true if the widget is opening or closing, even without keyframes.
   Opening and closing take precedence over a list item's focus animations.
   c_widget is a second description of c_ui_widget and the lists (ui_widget_base.h), so callers cast to it. */
// @retail 0x22f0ff
inline bool widget_is_transitioning(c_widget *widget)
{
	return ANIMATION_FLAG(widget->animation, _animation_closing_bit) ||
		TEST_FIELD_BIT(widget->animation.flags.is_opening);
}

// Appends a handler to a list or button. The handler must be unlinked.
// @retail 0x22f4cd
void delegate_register(s_list_head *list, c_list_item_delegate *delegate)
{
	list_append(list, delegate);
}

// Initializes the drawing and cursor settings for empty white text with no cursor.
// Each subclass supplies the buffer that holds the characters.
// @retail 0x22cc8e
c_ui_text_base::c_ui_text_base()
{
	font = k_interface_default_font;
	memset(&color, 0, sizeof(color));
	style = NONE;
	unused24 = NONE;
	cursor = NONE;
	flags = 0;
	tab_stop_count = 0;
	length = 0;
	cursor_update_time = 0;
	draw_flags = k_text_wraps_flag;
	justification = _text_justification_center;
	scale = 1.0f;
	color.blue = 1.0f;
	color.green = 1.0f;
	color.red = 1.0f;
}

// Sets the string and how the widget draws it.
// @retail 0x22cd0a
void c_ui_text_base::setup(word *text, long font, color3f const *color, short flags, long style, long justification,
	long unused24)
{
	set_text(text);
	this->font = font;
	this->color = *color;
	this->flags = flags;
	this->style = style;
	this->justification = justification;
	this->unused24 = unused24;
}

// Updates the stored length of the string. To be called after the string changes. A text that is being typed out
// starts again.
// @retail 0x22f4db
void c_ui_text_base::update_length()
{
	length = (short)wcslen(get_characters());
	if (cursor >= 0)
	{
		cursor = 0;
	}
}

// Returns a pointer to the characters in the long label's own full-size UI string buffer.
// @retail 0x22f52e
word *c_user_interface_text_buffer::get_characters()
{
	return buffer.text;
}

// Constructs the full-size text buffer with the default drawing settings.
// @retail 0x22f532
c_user_interface_text_buffer::c_user_interface_text_buffer()
{
}

// Copies up to 255 characters into the text's own buffer and records the length.
// @retail 0x22f545
void c_user_interface_text_buffer::set_text(word *string)
{
	/* s_name_buffer is a plain string of the same capacity. */
	name_buffer_set((s_name_buffer *)buffer.text, string);
	update_length();
}

/* Creates a label for the controllers selected by user_flags. Its opening animation has no delay
   until its definition sets one. The label classes below differ in the buffer that holds their text. */
// @retail 0x253746 abstract
c_label_widget_base::c_label_widget_base(word user_flags) :
	c_ui_widget(_ui_widget_label, user_flags)
{
	animation_delay_time = 0;
}

/* Creates a label for the user of one controller, or for no particular user if controller_index is NONE. */
// @retail 0x25371e abstract
c_label_widget_base::c_label_widget_base(long controller_index) :
	c_ui_widget(_ui_widget_label, controller_index != NONE ? 1 << controller_index : 0)
{
	animation_delay_time = 0;
}

// Creates a short label for one controller. NONE leaves it unassigned.
// @retail 0x2bac52
c_text_widget_32::c_text_widget_32(long controller_index) :
	c_label_widget_base(controller_index)
{
}

// Creates a full-size label for one controller. NONE leaves it unassigned.
// @retail 0x2bac6a
c_long_label_widget::c_long_label_widget(long controller_index) :
	c_label_widget_base(controller_index)
{
}

// Returns the delay in milliseconds before the label's opening animation.
// @retail 0x253aee
long c_label_widget_base::get_intro_delay()
{
	return animation_delay_time;
}

// Returns the label's text object, which owns the character buffer and its drawing settings.
// @retail 0x22f57f
c_ui_text_base *c_long_label_widget::widget_get_text()
{
	return &text;
}

// Constructs the short text buffer with the default drawing settings.
// @retail 0x22f4fa
inline c_user_interface_text_buffer_32::c_user_interface_text_buffer_32()
{
}

// Copies the string into the text's own buffer, cut to 31 characters, and updates its length.
// @retail 0x22f50d
void c_user_interface_text_buffer_32::set_text(word *string)
{
	unicode_string_copy(buffer.text, string, k_short_ui_text_capacity);
	update_length();
}

// Creates a short label for the controllers selected by user_flags.
// @retail 0x22f561
c_text_widget_32::c_text_widget_32(word user_flags) :
	c_label_widget_base(user_flags)
{
}

// @retail 0x22cced deleting c_ui_text_base

// Creates a full-size label for the controllers selected by user_flags.
// @retail 0x22f583
c_long_label_widget::c_long_label_widget(word user_flags) :
	c_label_widget_base(user_flags)
{
}

// @retail 0x22f5a1 deleting c_long_label_widget

// Creates a screen without panes, with the given screen ID and widget ID 0.
// Its delegate lets a list pick the pane to show.
// @retail 0x22f5ca
c_ui_screen::c_ui_screen(long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_widget(_ui_widget_screen, user_flags),
	screen_id(screen_id),
	channel(channel),
	window_slot(window_slot),
	last_widget_id(NONE),
	title((word)0),
	subtitle((word)0),
	current_pane_index(NONE),
	is_loaded(false),
	first_pane_index(0),
	ignores_underlying_windows(false),
	delegate(this, &c_ui_screen::select_pane)
{
	type = _ui_widget_screen;
	unique_id = ++last_widget_id;
	is_drawable = true;
	// The safe area and widget bounds store the same four edges.
	bounds = *(s_widget_bounds const *)&g_render_display_setup.screen_rectangles.safe_area;
}

// @retail 0x2c883c deleting c_ui_screen
// @retail 0x1473d0 destructor c_ui_screen

// Creates an empty list for the controllers selected by user_flags.
// The list frees its record pool unless a class that shares the records clears owns_record_pool.
// @retail 0x24bb00 abstract
c_ui_item_list::c_ui_item_list(word user_flags) :
	c_ui_widget(_ui_widget_list, user_flags),
	data(0),
	up_arrow_flash_ticks(0),
	down_arrow_flash_ticks(0),
	animation_delay_time(0),
	can_wrap_focus(false),
	wraps(false),
	notify_screen(false),
	owns_record_pool(true)
{
}

// @retail 0x24bb44 deleting c_ui_item_list
// @retail 0x1474e8 destructor c_ui_item_list

// Creates a widget of the given type for the controllers selected by user_flags.
// List items and groups use this base because they have no text of their own.
// @retail 0x2bac82
c_container_widget::c_container_widget(long type, word user_flags) :
	c_ui_widget(type, user_flags)
{
}

// Creates a list item without a record. Although is_drawable starts true,
// can_render returns false until the item has a record.
// @retail 0x24abae
c_ui_list_entry::c_ui_list_entry() :
	c_container_widget(_ui_widget_list_row, 0),
	datum_index(NONE),
	animation_delay_time(0)
{
	type = _ui_widget_list_row;
	is_drawable = true;
}

// @retail 0x231e40 deleting c_ui_list_entry

// Handles list item input and returns true if the item or a parent handles it.
// A or Start on a list row runs its handlers, requests the choice sound and passes
// the event to the list, always returning true. Other events return the parent's answer.
// @retail 0x24ac05
bool c_ui_list_entry::on_event(s_widget_event *event)
{
	if (parent->type == _ui_widget_list && event->type == _widget_event_button &&
		(event->param == _gamepad_button_a || event->param == _gamepad_button_start))
	{
		delegate_broadcast_argument(&activation_handlers, (long)&event);
		ui_play_sound(_ui_sound_choose);
		parent->on_event(event);
		return true;
	}
	return c_ui_widget::on_event(event);
}

// Returns true if the item has a record and the widget is visible, drawable and past its animation delay.
// @retail 0x24ac57
bool c_ui_list_entry::can_render()
{
	if (has_record() && c_ui_widget::can_render())
	{
		return true;
	}
	return false;
}

// Returns true if the item has a record assigned, even when the item is hidden.
// @retail 0x24ac76
bool c_ui_list_entry::has_record()
{
	return datum_index != NONE;
}

/* a handler that takes no argument */
class c_widget_delegate : public s_list_node
{
public:
	virtual void invoke() = 0;
};

// Returns true if the widget is opening or closing.
// on_focus and on_focus_lost below pass the list row as a c_widget to the same function as screens use.
// It reads only animation, at the same offset in both widget classes.
bool widget_is_transitioning(c_widget *widget);

/* The frames of a bitmap that shows where the focus of its list is. */
enum
{
	_focus_frame_on_item = 0,
	_focus_frame_before_focus,
	_focus_frame_after_focus
};

/* Sets the list item's child images to show where the focus is.
   Frame 0 marks the focused row, 1 the rows before it and 2 the rows after it.
   When a postgame list disables selection, the focused row also uses frame 2.
   Without focus, all rows use frame 1. */
// @retail 0x24add8
PRIVATE void list_item_update_bitmaps(c_ui_list_entry *item)
{
	c_ui_item_list *list = (c_ui_item_list *)item->parent;

	if (list && list->type == _ui_widget_list)
	{
		short frame;

		if (list->focus_is_on_item(item))
		{
			frame = _focus_frame_on_item;
		}
		else
		{
			frame = list_item_is_before_focus(list, item) ? _focus_frame_before_focus : _focus_frame_after_focus;
		}
		for (c_ui_widget *child = item->child; child; child = child->next)
		{
			if (child->type == _ui_widget_image && bitmap_widget_has_focus_frames((c_ui_image *)child))
			{
				bitmap_widget_set_frame((c_ui_image *)child, frame);
			}
		}
	}
}

// Lets the list fill in the item for its record, then updates it.
// @retail 0x24abe0
void c_ui_list_entry::update_tree()
{
	c_ui_item_list *list = (c_ui_item_list *)parent;
	long skin_index = list->get_skin_index();

	list->bind_item_row(this, skin_index);
	list_item_update_bitmaps(this);
	c_ui_widget::update_tree();
}

// Calls every handler of the list.
// @retail 0x24ae28
PRIVATE void widget_delegates_invoke(s_list_head *list)
{
	for (s_list_node *node = list->first; node; node = node->next)
	{
		static_cast<c_widget_delegate *>(node)->invoke();
	}
}

// Starts the skin's focus animation on the item and its children, unless the item is opening or closing,
// and then runs the item's focus handlers. Both happen even if the window rejects the focus request.
// @retail 0x24ac80
void c_ui_list_entry::on_focus()
{
	if (!widget_is_transitioning((c_widget *)this))
	{
		s_list_item_animation *item_animation =
			(s_list_item_animation *)((c_ui_item_list *)parent)->get_item_animation(_list_item_gets_focus);
		s_ui_transition_state animation;

		animation.type = _widget_animation_idle;
		animation.keyframes = item_animation->keyframes;
		animation.keyframe_count = item_animation->keyframe_count;
		animation.keyframe_index = 0;
		animation.direction = 1;
		animation.kind_flags = 0;
		animation.delay = 0;
		animation.loop_mode = _animation_loop_none;
		animation.start_time = 0;
		animation.last_step_time = 0;
		animation.cycle_time = item_animation->playback_time;
		animation.offset.z = 0.0f;
		animation.offset.y = 0.0f;
		animation.offset.x = 0.0f;
		animation.opacity = 1.0f;
		set_subtree_animation(&animation);
	}
	widget_delegates_invoke(&focus_handlers);
}

// Starts the skin's focus-loss animation on the item and its descendants unless the item
// is opening, closing or without a parent. The first item gets an empty animation instead
// within one millisecond of the end of its initial delay or its last keyframe step.
// @retail 0x24ad0b
void c_ui_list_entry::on_focus_lost()
{
	if (!widget_is_transitioning((c_widget *)this))
	{
		c_ui_item_list *list = (c_ui_item_list *)parent;

		if (list)
		{
			s_ui_transition_state animation;

			if (!previous && g_window_manager_time_ms - this->animation.last_step_time <= 1)
			{
				memset(&animation, 0, sizeof(animation));
				animation.type = _widget_animation_idle;
				animation.direction = 1;
				animation.loop_mode = _animation_loop_none;
				set_subtree_animation(&animation);
			}
			else
			{
				s_list_item_animation *item_animation = (s_list_item_animation *)list->get_item_animation(
					_list_item_loses_focus);

				memset(&animation, 0, sizeof(animation));
				animation.type = _widget_animation_idle;
				animation.keyframes = item_animation->keyframes;
				animation.keyframe_count = item_animation->keyframe_count;
				animation.keyframe_index = 0;
				animation.direction = 1;
				animation.kind_flags = 0;
				animation.delay = 0;
				animation.loop_mode = _animation_loop_none;
				animation.start_time = 0;
				animation.last_step_time = 0;
				animation.cycle_time = item_animation->playback_time;
				animation.offset.z = 0.0f;
				animation.offset.y = 0.0f;
				animation.offset.x = 0.0f;
				animation.opacity = 1.0f;
				set_subtree_animation(&animation);
			}
		}
	}
}

// Sets the label from the screen's string list. An empty lookup clears it.
// NONE or a missing screen leaves it unchanged.
// @retail 0x253b1a
void c_label_widget_base::widget_text_set_from_screen(long string_handle)
{
	if (string_handle != NONE)
	{
		c_ui_screen *screen = get_screen();
		if (screen)
		{
			s_string_buffer buffer;

			buffer.text[0] = 0;
			buffer.load((c_widget *)screen, string_handle);
			widget_get_text()->set_text(buffer.text);
		}
	}
}

// Finds the rectangle of the cursor after a number of characters of the text.
// @retail 0x22d0e3
void widget_text_get_cursor_bounds(c_ui_text_base *text, short_rectangle2d const *bounds,
	real depth, short_rectangle2d const *window_bounds, short length, short_rectangle2d *cursor_bounds)
{
	short_rectangle2d text_bounds;
	widget_text_measure_prefix(text, bounds, depth, window_bounds, length, cursor_bounds, &text_bounds);
}

// Finds the rectangle that highlights the whole text. With no visible glyphs its right and bottom are SHRT_MIN.
// @retail 0x22d108
void widget_text_get_selection_bounds(c_ui_text_base *text, short_rectangle2d const *bounds,
	real depth, short_rectangle2d const *window_bounds, short_rectangle2d *text_bounds)
{
	short_rectangle2d cursor_bounds;
	short length = (short)wcslen((wchar_t *)text->get_characters());
	widget_text_measure_prefix(text, bounds, depth, window_bounds, length, &cursor_bounds, text_bounds);
}

// Finds the rectangle of the cursor at a character index before the split screen offset is applied. Here and below
// the widget's bounds go into a short_rectangle2d, which has the same four fields as s_widget_bounds.
// @retail 0x253a73
void c_label_widget_base::widget_text_project_cursor_bounds(short_rectangle2d const *window_bounds,
	long character_index, short_rectangle2d *output)
{
	real depth = get_depth();
	short_rectangle2d bounds;
	get_bounds((s_widget_bounds *)&bounds);
	widget_text_get_cursor_bounds(widget_get_text(), &bounds, depth, window_bounds, (short)character_index,
		output);
}

// Finds the rectangle that highlights the whole text before the split screen offset is applied.
// @retail 0x253ab4
void c_label_widget_base::widget_text_project_selection_bounds(short_rectangle2d const *window_bounds,
	short_rectangle2d *output)
{
	real depth = get_depth();
	short_rectangle2d bounds;
	get_bounds((s_widget_bounds *)&bounds);
	widget_text_get_selection_bounds(widget_get_text(), &bounds, depth, window_bounds, output);
}

/* draws a white outline around the bounds of every text; nothing in the game sets it */
byte g_widget_text_outline_enabled;

/* Draws the text in the box bounds, cut off at clip if one is given, with its codes replaced by the words and
   pictures they stand for. A nonnegative text->cursor types out the text one character per delay. Before the
   replacement the cursor character takes the place of the next character and ends the string there.
   The cursor advances even when pending glyphs prevent drawing. */
// @retail 0x22cd48
void widget_text_draw(c_ui_text_base *text, short_rectangle2d const *bounds,
	short_rectangle2d const *clip, real depth, real alpha, short_rectangle2d const *window_bounds)
{
	word *string = text->get_characters();
	if (string && *string && bounds->right - bounds->left && bounds->bottom - bounds->top)
	{
		word buffer[k_drawn_text_capacity];
		{
			s_ui_globals_definition *globals = ui_definition_get();
			word cursor_character = globals ? globals->cursor_character : k_default_cursor_character;
			unicode_string_copy(buffer, string, k_drawn_text_capacity);
			short const cursor_position = text->cursor;
			if (cursor_position >= 0)
			{
				dword time = g_window_manager_time_ms;
				long cursor = k_drawn_text_capacity - 2;
				if (cursor_position <= (short)cursor)
				{
					cursor = cursor_position;
				}
				word &glyph = buffer[(short)cursor];
				word &terminator = buffer[(short)cursor + 1];
				glyph = cursor_character;
				terminator = 0;
				text->cursor = (short)cursor;
				if (!text->cursor_update_time)
				{
					text->cursor_update_time = time;
				}
				else
				{
					long delay = globals ? globals->typing_delay : k_default_typing_delay;
					if (time - text->cursor_update_time >= (dword)delay)
					{
						text->cursor_update_time = time;
						text->cursor = cursor + 1;
						if (text->cursor == text->length)
						{
							text->cursor = NONE;
						}
					}
				}
			}
		}

		/* the text as it is shown */
		parse_text_substitutions(buffer, k_drawn_text_capacity);
		if (text->flags & k_text_pulses_flag)
		{
			alpha *= (real)((cos(g_window_manager_time_ms * k_text_pulse_radians_per_millisecond) + 1.0f) * 0.5f);
		}
		if (text->flags & k_text_upper_case_flag)
		{
			unicode_string_upper(buffer, k_drawn_text_capacity);
		}
		text_set_font(text->font);
		text_draw_state_set_format(text->style, text->justification, text->draw_flags);
		{
			color4f color;
			color4f shadow;
			color.alpha = alpha;
			color.rgb = text->color;
			shadow.alpha = text->flags & k_text_no_shadow_flag ? 0.0f : alpha;
			shadow.blue = 0.0f;
			shadow.green = 0.0f;
			shadow.red = 0.0f;
			text_set_color(&color);
			text_set_shadow_color(&shadow);
		}

		/* Project bounds and clip into window pixels. */
		point3f first, last;
		first.x = bounds->left;
		first.y = bounds->top;
		first.z = depth;
		last.x = bounds->right;
		last.y = bounds->bottom;
		last.z = depth;
		ui_project_point(&first, window_bounds);
		ui_project_point(&last, window_bounds);
		short_rectangle2d projected;
		projected.left = (short)first.x;
		projected.top = (short)first.y;
		projected.right = (short)last.x;
		projected.bottom = (short)last.y;
		short_rectangle2d projected_clip;
		if (clip)
		{
			first.x = clip->left;
			first.y = clip->top;
			first.z = depth;
			last.x = clip->right;
			last.y = clip->bottom;
			last.z = depth;
			ui_project_point(&first, window_bounds);
			ui_project_point(&last, window_bounds);
			projected_clip.left = (short)first.x;
			projected_clip.top = (short)first.y;
			projected_clip.right = (short)last.x;
			projected_clip.bottom = (short)last.y;
		}
		else
		{
			projected_clip = projected;
		}

		/* The layout measures tab stops from x = 0, not from the box, so the left edge is added to each.
		   It then multiplies the whole sum by the scale, the left edge included. */
		short tab_stops[k_text_tab_stop_limit];
		if (text->tab_stop_count > 0)
		{
			for (long i = 0; i < text->tab_stop_count; i++)
			{
				tab_stops[i] = text->tab_stops[i] + projected.left;
			}
			text_set_tab_stops(tab_stops, (short)text->tab_stop_count);
		}
		else
		{
			text_set_tab_stops(0, 0);
		}
		/* With a clip rectangle, the projected clip width determines the text scale. */
		real scale = (last.x - first.x) * text->scale / (real)(bounds->right - bounds->left);
		if (text_string_is_ready(buffer, g_text_draw_state.font))
		{
			text_draw_string(&projected, (word const *)buffer, &projected_clip, 0, 0, scale, 0, 0);
		}
	}
	if (g_widget_text_outline_enabled)
	{
		color4f outline = { alpha, 1.0f, 1.0f, 1.0f };
		ui_draw_rectangle_outline(bounds, depth, window_bounds, &outline);
	}
	text_set_tab_stops(0, 0);
}

// Sets the widget's text from the screen's string list if its glyphs are loaded. Otherwise requests them and
// leaves the old text. A missing font header skips the check. An empty lookup clears the text.
// Requires a text buffer. NONE or a missing screen leaves the text unchanged.
// @retail 0x253b65
void __stdcall widget_text_set_if_ready(c_ui_widget *widget, long string_handle)
{
	if (string_handle != NONE)
	{
		c_ui_screen *screen = widget->get_screen();
		if (screen)
		{
			struct s_widget_string_buffer
			{
				word text[k_ui_text_capacity];
				__forceinline void load(c_widget *screen, long handle) { screen->screen_get_string(handle, text); }
			} local;
			word *buffer = local.text;
			buffer[0] = 0;
			local.load((c_widget *)screen, string_handle);
			if (text_string_is_ready(local.text, widget->widget_get_text()->font))
			{
				widget->widget_get_text()->set_text(buffer);
			}
		}
	}
}

// Draws the label shifted by the split screen offset, multiplying the text and widget colors for this draw only.
// When the window manager shows widget numbers, it draws the widget's definition index
// and a green outline instead.
// @retail 0x2538f5
void c_label_widget_base::render(long screen_rect_address)
{
	short_rectangle2d const *window_bounds = (short_rectangle2d const *)screen_rect_address;
	real alpha = animation.opacity;
	real depth = get_depth();
	byte debug = g_window_manager.debug_display_flags[_debug_display_widget_numbers];
	short x, y;
	ui_get_split_screen_offset(window_bounds, &x, &y);
	short_rectangle2d label_bounds;
	get_bounds((s_widget_bounds *)&label_bounds);
	c_ui_text_base *original = widget_get_text();
	color3f saved = original->color;
	color3f widget_color = color;
	color3f tinted;
	tinted.red = saved.red * widget_color.red;
	tinted.green = saved.green * widget_color.green;
	tinted.blue = saved.blue * widget_color.blue;
	c_ui_text_base *text = widget_get_text();
	text->color = tinted;
	label_bounds.left += x;
	label_bounds.right += x;
	label_bounds.top += y;
	label_bounds.bottom += y;
	if (!debug)
	{
		widget_text_draw(widget_get_text(), &label_bounds, &label_bounds, depth, alpha, window_bounds);
	}
	widget_get_text()->color = saved;
	if (debug)
	{
		c_user_interface_text_buffer_32 label;
		word buffer[k_widget_number_text_capacity];
		unicode_string_snprintf(buffer, k_widget_number_text_capacity, (word const *)L"%d", definition_index);
		c_ui_text_base *label_text = &label;
		label_text->setup(buffer, k_interface_default_font, (color3f const *)g_color_rgb_green, 0, NONE,
			_text_justification_left, NONE);
		widget_text_draw(label_text, &label_bounds, &label_bounds, depth, alpha, window_bounds);
		ui_draw_rectangle_outline(&label_bounds, depth, window_bounds, g_color_argb_green);
	}
}
