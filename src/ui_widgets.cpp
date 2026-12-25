// @flags /O1 /Oi /arch:SSE /Gr
/* The base of all user interface widgets: the tree of parents and children, the focus, the bounds and the
   animations. Also the drawing of text, the constructors of the text, list, list item and screen widgets, and
   the linked lists in which widgets keep the handlers (delegates) that they call. */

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
#include "hud_message_display.h"
#include "settings_and_options_screens.h"
#include "list_widget_navigation.h"
#include "ui_definition.h"
#include "unicode_strings.h"
#include "timed_effects.h"
#include "frustum_projection.h"

/* Widget animation types (s_ui_transition_state::type). */
enum e_widget_animation_type
{
	_widget_animation_open = 0,
	_widget_animation_return,
	_widget_animation_close_back,
	_widget_animation_close_forward,
	_widget_animation_idle
};

/* Widget animation loop modes (s_ui_transition_state::loop_mode). */
enum e_animation_loop_mode
{
	_animation_loop_stop = 0,
	_animation_loop_repeat,
	_animation_loop_reverse_once,
	_animation_loop_reverse_repeat
};

/* Playback option flags for s_ui_transition_state::transition_options. */
enum
{
	k_animation_opening_flag = 1 << 0,
	k_animation_closing_flag = 1 << 1,
	k_animation_paused_flag = 1 << 3
};

#define k_animation_closing_bit 1

/* List skin item animation indices passed to c_ui_item_list::get_item_animation. */
enum e_list_item_animation
{
	_list_item_animation_focused = 0,
	_list_item_animation_focus_lost,
	_list_item_animation_unfocused
};

/* Bitmap frames selected by focus position within a list. */
enum e_list_item_focus_frame
{
	_list_item_frame_focused = 0,
	_list_item_frame_before_focus,
	_list_item_frame_after_focus
};

/* UI sound slots passed to ui_play_sound. */
enum e_ui_sound
{
	_ui_sound_activate = 1
};

/* Indices into g_window_manager.debug_display_flags. */
enum e_debug_display_flag
{
	_debug_display_widget_labels = 2
};

/* Text drawing flags (c_ui_text_base::draw_flags and c_ui_text_base::flags). */
enum
{
	k_text_draw_wrap_lines_flag = 1 << 0,
	k_widget_text_pulse_flag = 1 << 0,
	k_widget_text_uppercase_flag = 1 << 1,
	k_widget_text_no_shadow_flag = 1 << 2
};

/* Angular rate in radians per millisecond for pulsing text opacity. */
#define k_widget_text_pulse_rate 0.003f

/* Widget limits, string buffer capacities and typewriter defaults. */
enum
{
	k_last_focusable_widget_type = 5,
	k_window_channel_slot_count = 5,
	k_main_menu_background_screen_id = 5,
	k_maximum_widget_item_groups = 0x10,
	k_focus_lost_empty_animation_ms = 1,
	k_widget_text_buffer_length = 0x400,
	k_widget_text_maximum_cursor = 0x3fe,
	k_widget_text_maximum_tab_stops = 8,
	k_screen_string_buffer_length = 0x100,
	k_short_text_buffer_length = 0x20,
	k_debug_label_buffer_length = 16,
	k_default_typewriter_delay_ms = 50,
	k_default_typewriter_cursor_character = 0xdb
};

static inline void text_draw_state_set_format(long style, long justification, long flags)
{
	g_text_draw_state.style = style;
	g_text_draw_state.justification = justification;
	g_text_draw_state.flags = flags;
}

// Cuts the text at length before expanding substitutions and measures the result in screen coordinates.
// cursor_bounds receives the cursor rectangle. output runs from the projected top left corner of the text
// box to the right and bottom edges of the measured text.
// @retail 0x22d13d
void widget_text_measure_prefix(c_ui_text_base *text, short_rectangle2d const *bounds,
	real depth, short_rectangle2d const *screen, short length,
	short_rectangle2d *cursor_bounds, short_rectangle2d *output)
{
	word buffer[k_widget_text_buffer_length];
	word *string = text->widget_get_text_buffer();
	if (string && *string)
	{
		unicode_string_copy(buffer, string, k_widget_text_buffer_length);
	}
	else
	{
		buffer[0] = 0;
	}
	buffer[length] = 0;
	parse_text_substitutions(buffer, k_widget_text_buffer_length);
	text_set_font(text->font);
	text_draw_state_set_format(text->style, text->justification, text->draw_flags);
	point3f top_left, bottom_right;
	top_left.x = (real)bounds->left;
	top_left.y = (real)bounds->top;
	top_left.z = depth;
	bottom_right.x = (real)bounds->right;
	bottom_right.y = (real)bounds->bottom;
	bottom_right.z = depth;
	long width = bounds->right - bounds->left;
	ui_project_point(&top_left, screen);
	ui_project_point(&bottom_right, screen);
	short_rectangle2d projected, measured;
	projected.top = (short)top_left.y;
	long left = (long)top_left.x;
	projected.left = (short)left;
	projected.right = (short)bottom_right.x;
	projected.bottom = (short)bottom_right.y;
	text_measure_string(buffer, &projected, &measured, cursor_bounds,
		(bottom_right.x - top_left.x) * text->scale / (real)width);
	output->top = projected.top;
	output->left = (short)left;
	output->right = measured.right;
	output->bottom = measured.bottom;
}

#if !GAME_BUILD // in the PC version, a field of the window manager (globals.h)
extern dword g_window_manager_time_ms;
#endif

/* a widget's bounds, to copy them as a whole */
struct s_screen_bounds
{
	short bounds[4];
};

/* The display's rectangles: a is the whole screen, b the one that a new user interface screen fills. */
#include "camera_storage.h"

struct short_rect_pair
{
	short_rectangle2d a, b;
};

struct s_display_setup
{
	byte flag;
	short_rect_pair screen_rectangles;
};

// A new widget is visible and white, has no bounds, parent or children, and stands still.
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
	value6d = true;
	is_visible = true;
	memset(&bounds, 0, sizeof(bounds));
	color.red = 1.0f;
	color.blue = 1.0f;
	color.green = 1.0f;

	memset(&animation, 0, sizeof(animation));
	animation.type = NONE;
	animation.direction = 1;
	animation.loop_mode = _animation_loop_stop;
	set_animation(&animation);
}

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

/* a keyframe of a widget animation: the opacity (scale) and the offset from the widget's own place */
struct s_widget_animation_key
{
	long unknown00;
	real scale;
	point3f offset;
};

static inline void point3d_add_scaled_vector(point3f const *point, vector3f const *vector, real t, point3f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
	result->z = vector->k * t + point->z;
}

static inline real interpolate_linear(real a, real b, real t)
{
	return (b - a) * t + a;
}

// Interpolates the offset and opacity between keyframes. At the end of a screen transition, the opening
// flag starts the idle animation and the closing flag queues the screen for removal. The same rules apply
// immediately if there are no keyframes, the cycle time is zero or the start time is still in the future.
// @retail 0x22e3cd
void c_ui_widget::update(dword time)
{
	bool restart = false;
	bool dispose;

	if (animation.keyframe_count > 0 && animation.cycle_time > 0 && animation.end_time <= g_window_manager_time_ms)
	{
		word playback_flags = animation.transition_options;
		long elapsed;
		dword next_time;
		long frame_time;

		// end_time starts at the end of the delay and then records the last frame advance in milliseconds.
		frame_time = animation.cycle_time / (animation.keyframe_count - 1);
		next_time = animation.end_time + frame_time;
		elapsed = time - animation.end_time;
		dispose = false;

		// _animation_loop_reverse_once reverses at the last frame and stops at the first, and default
		// (_animation_loop_reverse_repeat) reverses at both ends. The repeated tests of restart and jumps
		// match the original's code.
		while (time >= next_time)
		{
			short frame = animation.keyframe_index + animation.direction;

			dispose = false;
			if (frame < 0)
			{
				dispose = (playback_flags & k_animation_closing_flag) && type == _ui_widget_screen;
				if (dispose)
				{
					break;
				}
				restart = type == _ui_widget_screen &&
					((playback_flags & k_animation_opening_flag) || (playback_flags & k_animation_closing_flag));
				switch (animation.loop_mode)
				{
				case _animation_loop_stop:
					frame = animation.keyframe_index;
					if (restart)
					{
						goto finished_advancing;
					}
					goto commit_frame;
				case _animation_loop_repeat:
					frame = animation.keyframe_count - 1;
					if (restart)
					{
						goto finished_advancing;
					}
					goto commit_frame;
				case _animation_loop_reverse_once:
					frame = animation.keyframe_index;
					if (restart)
					{
						goto finished_advancing;
					}
					goto commit_frame;
				default:
					animation.direction = -animation.direction;
					frame = animation.keyframe_index;
					if (restart)
					{
						goto finished_advancing;
					}
					goto commit_frame;
				}
			}
			else if (frame == animation.keyframe_count)
			{
				dispose = (playback_flags & k_animation_closing_flag) && type == _ui_widget_screen;
				if (dispose)
				{
					break;
				}
				restart = type == _ui_widget_screen &&
					((playback_flags & k_animation_opening_flag) || (playback_flags & k_animation_closing_flag));
				switch (animation.loop_mode)
				{
				case _animation_loop_stop:
					frame = animation.keyframe_index;
					break;
				case _animation_loop_repeat:
					frame = 0;
					break;
				case _animation_loop_reverse_once:
					animation.direction = -animation.direction;
					frame = animation.keyframe_index;
					break;
				default:
					animation.direction = -animation.direction;
					frame = animation.keyframe_index;
					break;
				}
			}
			if (restart)
			{
				break;
			}
		commit_frame:
			// Paused animations hold the keyframe index, though interpolation below can still wrap it.
			if (!(playback_flags & k_animation_paused_flag))
			{
				animation.keyframe_index = frame;
			}
			next_time += frame_time;
			animation.end_time = time;
			elapsed -= frame_time;
		}

	finished_advancing:
		if (!dispose)
		{
			short next = animation.keyframe_index + animation.direction;
			vector3f delta;
			real t;

			if (next < 0)
			{
				switch (animation.loop_mode)
				{
				case _animation_loop_stop:
					next = animation.keyframe_index;
					break;
				case _animation_loop_repeat:
					animation.keyframe_index = animation.keyframe_count - 1;
					next = animation.keyframe_index - 1;
					break;
				case _animation_loop_reverse_once:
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
				switch (animation.loop_mode)
				{
				case _animation_loop_stop:
					next = animation.keyframe_index;
					break;
				case _animation_loop_repeat:
					animation.keyframe_index = 0;
					next = 1;
					break;
				case _animation_loop_reverse_once:
					animation.direction = -animation.direction;
					next = animation.keyframe_index + animation.direction;
					break;
				default:
					animation.direction = -animation.direction;
					next = animation.keyframe_index + animation.direction;
					break;
				}
			}
			if (elapsed < 1)
			{
				elapsed = 1;
			}
			t = (real)elapsed / (real)frame_time;
			vector3d_from_points3d(&((s_widget_animation_key *)animation.target)[animation.keyframe_index].offset,
				&((s_widget_animation_key *)animation.target)[next].offset, &delta);
			point3d_add_scaled_vector(&((s_widget_animation_key *)animation.target)[animation.keyframe_index].offset, &delta, t, &animation.offset);
			animation.scale = (((s_widget_animation_key *)animation.target)[next].scale -
				((s_widget_animation_key *)animation.target)[animation.keyframe_index].scale) * t +
				((s_widget_animation_key *)animation.target)[animation.keyframe_index].scale;
		}
	}
	else
	{
		word playback_flags = animation.transition_options;
		dispose = (playback_flags & k_animation_closing_flag) && type == _ui_widget_screen;
		restart = type == _ui_widget_screen &&
			((playback_flags & k_animation_opening_flag) || (playback_flags & k_animation_closing_flag));
	}
	if (dispose && get_screen() != this)
	{
		dispose = false;
	}
	if (dispose)
	{
		window_manager_queue_screen_removal((c_ui_screen *)this);
	}
	else if (restart)
	{
		start_animation(_widget_animation_idle);
	}
}

// Clears each child list recursively. Only heap-allocated widgets are destroyed and returned to the pool.
// Children embedded in a screen or list remain part of their owner.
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

// Starts an animation from its definition. duration is a delay in milliseconds before the first step.
// @retail 0x22e89c
void c_ui_widget::set_animation(s_ui_transition_state *definition)
{
	long time = g_window_manager.time_milliseconds;
	long direction;

	animation.type = definition->type;
	animation.target = definition->target;
	animation.keyframe_count = definition->keyframe_count;
	animation.keyframe_index = definition->keyframe_index;
	if (definition->direction)
	{
		direction = definition->direction >= 0 ? 1 : -1;
	}
	else
	{
		direction = 0;
	}
	animation.direction = direction >= 0 ? 1 : -1;
	animation.transition_options = definition->transition_options;
	animation.duration = definition->duration;
	animation.loop_mode = definition->loop_mode;
	animation.start_time = time;
	animation.end_time = definition->duration + time;
	animation.cycle_time = definition->cycle_time;
	animation.offset.z = 0.0f;
	animation.offset.y = 0.0f;
	animation.offset.x = 0.0f;
	animation.scale = 1.0f;
}

// Finds the child of a type with this index among the children of that type. With recursive set, a widget
// that has too few of them is searched one child after the other, each with the same index.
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

/* Gets the topmost parent, which is the screen. A widget without a parent has none, unless it is a screen. */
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
		for (c_ui_widget *widget = window_manager_get_focused_widget(get_screen_channel(), get_screen_window_slot()); widget; widget = widget->parent)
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

/* Focus moves to this widget or back to its parent, and each widget that loses focus receives on_focus_lost. */
// @retail 0x22ecb4
void c_ui_widget::set_focus(bool focus)
{
	c_ui_widget *previous_focus;

	if (focus)
	{
		previous_focus = window_manager_get_focused_widget(get_screen_channel(), get_screen_window_slot());
		window_manager_set_focused_widget(get_screen_channel(), get_screen_window_slot(), (c_ui_screen *)this);
		on_focus();
	}
	else
	{
		if (!has_focus_in_subtree())
		{
			return;
		}
		previous_focus = window_manager_get_focused_widget(get_screen_channel(), get_screen_window_slot());
		if (parent)
		{
			window_manager_set_focused_widget(get_screen_channel(), get_screen_window_slot(), (c_ui_screen *)parent);
		}
		else
		{
			window_manager_set_focused_widget(get_screen_channel(), get_screen_window_slot(), 0);
		}
	}
	while (previous_focus)
	{
		if (previous_focus->has_focus_in_subtree())
		{
			break;
		}
		previous_focus->on_focus_lost();
		previous_focus = previous_focus->parent;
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

// Tells whether the widget can take the focus: screens, lists, list items, buttons and the types 4 and 5 can;
// labels, models, images, emblems and groups cannot.
// @retail 0x22e37f
bool c_ui_widget::has_valid_type()
{
	if (type >= _ui_widget_screen && type <= k_last_focusable_widget_type)
	{
		return true;
	}
	return false;
}

/* The widget's depth, which only its animation sets; a larger one is farther away. */
// @retail 0x22e9aa
real c_ui_widget::get_depth()
{
	point3f offset = animation.offset;

	return offset.z;
}

/* Gets the widget's bounds, moved by its animation. */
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

// Gets the same bounds without truncating the offset to whole pixels.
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

/* Gets where the widget, moved by its animation, shows in a window with the bounds frame. */
// @retail 0x22ea81
s_float_rect *widget_project_bounds(c_ui_widget *widget, s_float_rect *rect, short_rectangle2d const *frame)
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
	ui_project_rectangle(rect, offset.z, frame);
	return rect;
}

// Adds a widget as the last child and takes it away from its former parent.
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

// An event that the widget does not handle goes up to its parent.
// @retail 0x22ec73
bool c_ui_widget::handle_event(s_widget_event *event)
{
	c_ui_widget *widget = parent;
	bool result = false;

	if (widget)
	{
		result = widget->handle_event(event);
	}
	return result;
}

// @retail 0x22ee17
c_ui_widget *c_ui_widget::find_text(long index)
{
	return find_child(_ui_widget_label, (short)index, false);
}

// @retail 0x22ee27
c_ui_widget *c_ui_widget::find_bitmap(long index)
{
	return find_child(_ui_widget_image, (short)index, false);
}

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

/* Finds a widget inside this one that has the focus in one of the five windows of its channel. */
// @retail 0x22eeb5
c_ui_screen *c_ui_widget::find_focused_descendant()
{
	c_ui_screen *result = 0;

	for (long window_slot = 0; window_slot < k_window_channel_slot_count; window_slot++)
	{
		c_ui_screen *focused_widget = window_manager_get_focused_widget(get_screen_channel(), window_slot);
		if (focused_widget)
		{
			for (c_ui_widget *widget = ((c_ui_widget *)focused_widget)->parent; widget; widget = widget->parent)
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

// IDs are unique within a screen. The widget must be in one.
// @retail 0x22ef0f
long c_ui_widget::new_widget_id()
{
	c_ui_screen *screen = get_screen();

	screen->next_widget_id++;
	return screen->next_widget_id;
}

/* Selects keyframes for opening, returning, closing or idling. The index selects an animation in the UI
   globals unless the main menu background screen or a list item supplies its own keyframes. */
// @retail 0x22e65e
void c_ui_widget::build_animation(s_ui_transition_state *animation, short index, long type)
{
	s_ui_globals_definition *globals = ui_definition_get();

	if (globals)
	{
		bool is_menu_background = get_screen()->screen_id == k_main_menu_background_screen_id;

		animation->type = type;
		animation->target = 0;
		animation->keyframe_count = 0;
		animation->keyframe_index = 0;
		animation->direction = 1;
		animation->transition_options = 0;
		animation->duration = 0;
		if (type > _widget_animation_return)
		{
			// Closing animations set bit 1 (closing); idle sets bit 2.
			animation->transition_options = (type > _widget_animation_close_forward) * 2 + 2;
		}
		else
		{
			animation->transition_options = k_animation_opening_flag;
			animation->duration = get_intro_delay();
		}
		animation->offset.z = 0.0f;
		animation->offset.y = 0.0f;
		animation->offset.x = 0.0f;
		animation->loop_mode = _animation_loop_stop;
		animation->start_time = 0;
		animation->end_time = 0;
		animation->cycle_time = 0;
		animation->scale = 1.0f;

		// The main menu background and its children get keyframes from the default window.
		if (is_menu_background)
		{
			long cycle_time;
			short raw_direction;
			short keyframe_count;
			void *keys = g_window_manager.default_window.get_transition(index, &cycle_time, &raw_direction, &keyframe_count);
			short direction = (raw_direction ? (raw_direction >= 0 ? 1 : -1) : 0) >= 0 ? 1 : -1;

			animation->direction = direction;
			animation->end_time = g_window_manager.time_milliseconds;
			animation->cycle_time = cycle_time;
			animation->keyframe_count = keyframe_count;
			animation->target = (long)keys;
			animation->keyframe_index = direction >= 0 ? 0 : keyframe_count - 1;
		}
		// List rows get idle keyframes from their list skin based on focus.
		else if (this->type == _ui_widget_list_row && type == _widget_animation_idle)
		{
			c_ui_item_list *list = (c_ui_item_list *)parent;
			s_widget_animation_definition *definition =
				(s_widget_animation_definition *)list->get_item_animation(
					has_focus_in_subtree() ? _list_item_animation_focused : _list_item_animation_unfocused);

			animation->target = definition->a.target;
			animation->keyframe_count = definition->a.frames;
			animation->cycle_time = definition->a.value;
		}
		else if (index >= 0 && index < globals->animation_count)
		{
			s_widget_animation_definition *definition = &globals->animations[index];

			switch (type)
			{
			case _widget_animation_open:
				animation->target = definition->a.target;
				animation->keyframe_count = definition->a.frames;
				animation->direction = 1;
				animation->cycle_time = definition->a.value;
				break;
			case _widget_animation_return:
				animation->target = definition->b.target;
				animation->keyframe_count = definition->b.frames;
				animation->keyframe_index = animation->keyframe_count > 0 ? animation->keyframe_count - 1 : 0;
				animation->direction = -1;
				animation->cycle_time = definition->b.value;
				break;
			case _widget_animation_close_back:
				animation->target = definition->a.target;
				animation->keyframe_count = definition->a.frames;
				animation->keyframe_index = animation->keyframe_count > 0 ? animation->keyframe_count - 1 : 0;
				animation->direction = -1;
				animation->cycle_time = definition->a.value;
				break;
			case _widget_animation_close_forward:
				animation->target = definition->b.target;
				animation->keyframe_count = definition->b.frames;
				animation->direction = 1;
				animation->cycle_time = definition->b.value;
				break;
			case _widget_animation_idle:
				animation->target = definition->idle_keyframes;
				animation->keyframe_count = definition->idle_keyframe_count;
				animation->direction = 1;
				switch (definition->mode)
				{
				case 0:
					animation->loop_mode = _animation_loop_stop;
					break;
				case 1:
					animation->loop_mode = _animation_loop_reverse_repeat;
					break;
				case 2:
					animation->loop_mode = _animation_loop_repeat;
					break;
				case 3:
					animation->loop_mode = _animation_loop_stop;
					break;
				}
				animation->cycle_time = definition->idle_playback_time;
				break;
			}
		}
	}
}

/* Starts an animation of this type (see build_animation) on the widget and everything in it. Each widget uses
   its own animation index, but everything in a list item moves with the item. */
// @retail 0x22e957
void c_ui_widget::start_animation(long type)
{
	s_ui_transition_state animation;

	build_animation(&animation, animation_index, type);
	if (this->type == _ui_widget_list_row)
	{
		set_subtree_animation((s_widget_event *)&animation);
	}
	else
	{
		set_animation(&animation);
		for (c_ui_widget *widget = child; widget; widget = widget->next)
		{
			widget->start_animation(type);
		}
	}
}

// Drawing requires both value6d and is_visible to be set and the animation delay to have elapsed.
// @retail 0x22e3b4
bool c_ui_widget::can_render()
{
	return value6d && is_visible && animation.end_time <= g_window_manager_time_ms;
}

/* Shows count items in the widget's groups, one item in each, and hides the rest of up to 16 groups. */
// @retail 0x22f042
void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count)
{
	/* Written this way to match the original's code. */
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
	for (i = *count_reference; i < k_maximum_widget_item_groups; i++)
	{
		widget->set_child_visible(_ui_widget_group, (short)i, false);
	}
}

// Takes a node out of the list that it is in, if any.
// @retail 0x22f092
void list_node_detach(s_list_node *node)
{
	if (node->list)
	{
		list_remove(node->list, node);
		node->list = 0;
	}
}

// @retail 0x22f0a5
void list_remove_all(s_list_head *list)
{
	while (list->first)
	{
		list_remove(list, list->first);
	}
}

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

/* Tells whether the widget is opening or closing. Declared inline to match the original's code. */
// @retail 0x22f0ff
inline bool widget_is_transitioning(c_widget *widget)
{
	c_ui_widget *base = (c_ui_widget *)(void *)widget;

	return ANIMATION_FLAG(base->animation, k_animation_closing_bit) || TEST_FIELD_BIT(base->animation.flags.is_opening);
}

// @retail 0x22f4cd
void delegate_register(s_list_head *list, c_list_item_delegate *delegate)
{
	list_append(list, delegate);
}

// A new text is white and empty and has no cursor.
// @retail 0x22cc8e
c_ui_text_base::c_ui_text_base()
{
	font = 0;
	memset(&color, 0, sizeof(color));
	style = NONE;
	value24 = NONE;
	cursor = NONE;
	flags = 0;
	tab_stop_count = 0;
	length = 0;
	cursor_update_time = 0;
	draw_flags = k_text_draw_wrap_lines_flag;
	justification = _text_justification_center;
	scale = 1.0f;
	color.blue = 1.0f;
	color.green = 1.0f;
	color.red = 1.0f;
}

// Sets the string and its drawing properties (see widget_text_draw for flags).
// @retail 0x22cd0a
void c_ui_text_base::setup(word *text, long value04, color3f const *color, short value14, long value18, long value1c, long value24)
{
	set_text(text);
	this->font = value04;
	this->color = *color;
	this->flags = value14;
	this->style = value18;
	this->justification = value1c;
	this->value24 = value24;
}

// To be called after the string changes. A text that is being typed out starts again.
// @retail 0x22f4db
void c_ui_text_base::update_length()
{
	length = (short)wcslen(widget_get_text_buffer());
	if (cursor >= 0)
	{
		cursor = 0;
	}
}

// @retail 0x22f52e
word *c_user_interface_text_buffer::widget_get_text_buffer()
{
	return buffer.text;
}

// @retail 0x22f532
c_user_interface_text_buffer::c_user_interface_text_buffer()
{
}

// @retail 0x22f545
void c_user_interface_text_buffer::set_text(word *string)
{
	name_buffer_set((s_name_buffer *)buffer.text, string);
	update_length();
}

// @retail 0x253746 abstract
c_label_widget_base::c_label_widget_base(word user_flags) :
	c_ui_widget(_ui_widget_label, user_flags)
{
	animation_delay_time = 0;
}

/* Makes a text for the user of one controller, or for no particular user if it is NONE. */
// @retail 0x25371e abstract
c_label_widget_base::c_label_widget_base(long controller_index) :
	c_ui_widget(_ui_widget_label, controller_index != NONE ? 1 << controller_index : 0)
{
	animation_delay_time = 0;
}

// @retail 0x2bac52
c_text_widget_32::c_text_widget_32(long controller_index) :
	c_label_widget_base(controller_index)
{
}

// @retail 0x2bac6a
c_long_label_widget::c_long_label_widget(long controller_index) :
	c_label_widget_base(controller_index)
{
}

// @retail 0x253aee
long c_label_widget_base::get_intro_delay()
{
	return animation_delay_time;
}

// @retail 0x22f57f
c_ui_text_base *c_long_label_widget::widget_get_text_buffer()
{
	return &text;
}

// @retail 0x22f4fa
inline c_user_interface_text_buffer_32::c_user_interface_text_buffer_32()
{
}

// @retail 0x22f50d
void c_user_interface_text_buffer_32::set_text(word *string)
{
	unicode_string_copy(buffer.text, string, k_short_text_buffer_length);
	update_length();
}

// @retail 0x22f561
c_text_widget_32::c_text_widget_32(word user_flags) :
	c_label_widget_base(user_flags)
{
}

// @retail 0x22cced deleting c_ui_text_base

// @retail 0x22f583
c_long_label_widget::c_long_label_widget(word user_flags) :
	c_label_widget_base(user_flags)
{
}

// @retail 0x22f5a1 deleting c_long_label_widget

// Makes a screen without panes yet for the given window channel and slot. The screen starts with
// unique ID 0, and its delegate lets a list pick the pane to show.
// @retail 0x22f5ca
c_ui_screen::c_ui_screen(long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_widget(_ui_widget_screen, user_flags),
	screen_id(screen_id),
	channel(channel),
	window_slot(window_slot),
	next_widget_id(NONE),
	title((word)0),
	subtitle((word)0),
	current_pane_index(NONE),
	is_loaded(false),
	first_pane_index(0),
	ignores_underlying_windows(false),
	delegate(this, &c_ui_screen::select_pane)
{
	type = _ui_widget_screen;
	unique_id = ++next_widget_id;
	value6d = true;
	*(s_screen_bounds *)&bounds = *(s_screen_bounds *)&g_render_display_setup.screen_rectangles.b;
}

// @retail 0x2c883c deleting c_ui_screen
// @retail 0x1473d0 destructor c_ui_screen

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

// The base of the widgets that have no text of their own, such as list items and groups.
// @retail 0x2bac82
c_container_widget::c_container_widget(long type, word user_flags) :
	c_ui_widget(type, user_flags)
{
}

// A new list item shows no record, so it is not drawn.
// @retail 0x24abae
c_ui_list_entry::c_ui_list_entry() :
	c_container_widget(_ui_widget_list_row, 0),
	datum_index(NONE),
	animation_delay_time(0)
{
	type = _ui_widget_list_row;
	value6d = true;
}

// @retail 0x231e40 deleting c_ui_list_entry

// Pressing A or Start on a list item runs the item's activation handlers, plays the activation sound,
// and then lets the list handle the event.
// @retail 0x24ac05
bool c_ui_list_entry::handle_event(s_widget_event *event)
{
	if (parent->type == _ui_widget_list && event->type == _widget_event_button && (event->param == _gamepad_button_a || event->param == _gamepad_button_start))
	{
		delegate_broadcast_argument((s_item_list *)&activation_handlers, (long)&event);
		ui_play_sound(_ui_sound_activate);
		parent->handle_event(event);
		return true;
	}
	return c_ui_widget::handle_event(event);
}

// An item without a record is not drawn.
// @retail 0x24ac57
bool c_ui_list_entry::can_render()
{
	if (v17() && c_ui_widget::can_render())
	{
		return true;
	}
	return false;
}

// Tells whether the item shows a record.
// @retail 0x24ac76
bool c_ui_list_entry::v17()
{
	return datum_index != NONE;
}

/* an item animation of a list's skin (16 bytes); target is the address of the keyframes */
struct s_list_item_animation
{
	long unknown00;
	long playback_time;
	short frame_count;
	short unknown0a;
	long target;
};

/* a handler that takes no argument */
class c_widget_delegate : public s_list_node
{
public:
	virtual void invoke() = 0;
};

bool widget_is_transitioning(c_widget *widget);

/* Selects the item's bitmap frame from list focus: focused, before focus or after focus. */
// @retail 0x24add8
PRIVATE void list_item_update_bitmaps(c_ui_list_entry *item)
{
	c_ui_item_list *list = (c_ui_item_list *)item->parent;

	if (list && list->type == _ui_widget_list)
	{
		short frame;

		if (list->focus_is_on_item(item))
		{
			frame = _list_item_frame_focused;
		}
		else
		{
			frame = list_item_is_before_focus(list, item) ? _list_item_frame_before_focus : _list_item_frame_after_focus;
		}
		for (c_ui_widget *child = item->child; child; child = child->next)
		{
			if (child->type == _ui_widget_image && bitmap_widget_has_focus_frames((s_picture_widget_view *)child))
			{
				bitmap_widget_set_frame((s_picture_widget_view *)child, frame);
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

// @retail 0x24ae28
PRIVATE void widget_delegates_invoke(s_list_head *list)
{
	for (s_list_node *node = list->first; node; node = node->next)
	{
		static_cast<c_widget_delegate *>(node)->invoke();
	}
}

// An item that gets the focus starts the first item animation of the list's skin, unless it is opening or
// closing, and runs its focus handlers.
// @retail 0x24ac80
void c_ui_list_entry::on_focus()
{
	if (!widget_is_transitioning((c_widget *)this))
	{
		s_list_item_animation *item_animation = (s_list_item_animation *)((c_ui_item_list *)parent)->get_item_animation(_list_item_animation_focused);
		s_ui_transition_state animation;

		animation.type = _widget_animation_idle;
		animation.target = item_animation->target;
		animation.keyframe_count = item_animation->frame_count;
		animation.keyframe_index = 0;
		animation.direction = 1;
		animation.transition_options = 0;
		animation.duration = 0;
		animation.loop_mode = _animation_loop_stop;
		animation.start_time = 0;
		animation.end_time = 0;
		animation.cycle_time = item_animation->playback_time;
		animation.offset.z = 0.0f;
		animation.offset.y = 0.0f;
		animation.offset.x = 0.0f;
		animation.scale = 1.0f;
		set_subtree_animation((s_widget_event *)&animation);
	}
	widget_delegates_invoke(&focus_handlers);
}

// Losing focus leaves an opening or closing item alone. Otherwise the list plays its second skin
// animation on the item. The first item gets an empty animation instead if the current time is
// within one millisecond after its animation's end_time.
// @retail 0x24ad0b
void c_ui_list_entry::on_focus_lost()
{
	if (!widget_is_transitioning((c_widget *)this))
	{
		c_ui_item_list *list = (c_ui_item_list *)parent;

		if (list)
		{
			s_ui_transition_state animation;

			if (!previous && g_window_manager_time_ms - this->animation.end_time <= k_focus_lost_empty_animation_ms)
			{
				memset(&animation, 0, sizeof(animation));
				animation.type = _widget_animation_idle;
				animation.direction = 1;
				animation.loop_mode = _animation_loop_stop;
				set_subtree_animation((s_widget_event *)&animation);
			}
			else
			{
				s_list_item_animation *item_animation = (s_list_item_animation *)list->get_item_animation(_list_item_animation_focus_lost);

				memset(&animation, 0, sizeof(animation));
				animation.type = _widget_animation_idle;
				animation.target = item_animation->target;
				animation.keyframe_count = item_animation->frame_count;
				animation.keyframe_index = 0;
				animation.direction = 1;
				animation.transition_options = 0;
				animation.duration = 0;
				animation.loop_mode = _animation_loop_stop;
				animation.start_time = 0;
				animation.end_time = 0;
				animation.cycle_time = item_animation->playback_time;
				animation.offset.z = 0.0f;
				animation.offset.y = 0.0f;
				animation.offset.x = 0.0f;
				animation.scale = 1.0f;
				set_subtree_animation((s_widget_event *)&animation);
			}
		}
	}
}

// Shows a string of the screen's string list.
// @retail 0x253b1a
void c_label_widget_base::widget_text_set_from_screen(long string_handle)
{
	if (string_handle != NONE)
	{
		c_ui_screen *screen = get_screen();
		if (screen)
		{
			struct s_string_buffer
			{
				word text[k_screen_string_buffer_length];
				void load(c_widget *screen, long handle)
				{
					screen->screen_get_string(handle, text);
				}
			} buffer;

			buffer.text[0] = 0;
			buffer.load((c_widget *)screen, string_handle);
			widget_get_text_buffer()->set_text(buffer.text);
		}
	}
}

// Finds the rectangle of the cursor after a number of characters of the text.
// @retail 0x22d0e3
void widget_text_get_cursor_bounds(c_ui_text_base *text, short_rectangle2d const *bounds,
	real depth, short_rectangle2d const *screen, short length, short_rectangle2d *cursor_bounds)
{
	short_rectangle2d selection_bounds;
	widget_text_measure_prefix(text, bounds, depth, screen, length, cursor_bounds, &selection_bounds);
}

// Finds the rectangle that highlights the whole text.
// @retail 0x22d108
void widget_text_get_selection_bounds(c_ui_text_base *text, short_rectangle2d const *bounds,
	real depth, short_rectangle2d const *screen, short_rectangle2d *output)
{
	short_rectangle2d cursor_bounds;
	short length = (short)wcslen((wchar_t *)text->widget_get_text_buffer());
	widget_text_measure_prefix(text, bounds, depth, screen, length, &cursor_bounds, output);
}

// Finds the rectangle of the cursor at a character index where the widget is on the screen now.
// @retail 0x253a73
void c_label_widget_base::widget_text_project_cursor_bounds(short_rectangle2d const *screen, long character_index, short_rectangle2d *output)
{
	real depth = get_depth();
	short_rectangle2d bounds;
	get_bounds((s_widget_bounds *)&bounds);
	widget_text_get_cursor_bounds(widget_get_text_buffer(), &bounds, depth, screen, (short)character_index, output);
}

// Finds the rectangle that highlights the whole text where the widget is on the screen now.
// @retail 0x253ab4
void c_label_widget_base::widget_text_project_selection_bounds(short_rectangle2d const *screen, short_rectangle2d *output)
{
	real depth = get_depth();
	short_rectangle2d bounds;
	get_bounds((s_widget_bounds *)&bounds);
	widget_text_get_selection_bounds(widget_get_text_buffer(), &bounds, depth, screen, output);
}

/* the part of the user interface globals tag for a text that is typed out: the delay for each character in
   milliseconds, and the character that shows as the cursor */
struct s_text_cursor_settings
{
	byte unknown00[0x48];
	short delay;
	word character;
};

/* draws a white outline around the bounds of every text; nothing in the game sets it */
byte g_widget_text_outline_enabled;

/* Draws a text within its bounds, with its substitutions made. Text flags can pulse opacity, convert the
   text to upper case and suppress the drop shadow. While text->cursor is not NONE the text is typed out: it
   is cut off at the cursor's character, which moves on one place after each delay until the whole text shows. */
// @retail 0x22cd48
void widget_text_draw(c_ui_text_base *text, short_rectangle2d const *bounds,
	short_rectangle2d const *clip, real depth, real alpha, short_rectangle2d const *screen)
{
	word *string = text->widget_get_text_buffer();
	if (string && *string && bounds->right - bounds->left && bounds->bottom - bounds->top)
	{
		word buffer[k_widget_text_buffer_length];
		{
			s_text_cursor_settings *settings = (s_text_cursor_settings *)ui_definition_get();
			word cursor_character = settings ? settings->character : k_default_typewriter_cursor_character;
			unicode_string_copy(buffer, string, k_widget_text_buffer_length);
			short const cursor_position = text->cursor;
			if (cursor_position >= 0)
			{
				dword time = g_window_manager_time_ms;
				long cursor = k_widget_text_maximum_cursor;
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
					long delay = settings ? settings->delay : k_default_typewriter_delay_ms;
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
		parse_text_substitutions(buffer, k_widget_text_buffer_length);
		if (text->flags & k_widget_text_pulse_flag)
		{
			alpha *= (real)((cos(g_window_manager_time_ms * k_widget_text_pulse_rate) + 1.0f) * 0.5f);
		}
		if (text->flags & k_widget_text_uppercase_flag)
		{
			unicode_string_upper(buffer, k_widget_text_buffer_length);
		}
		text_set_font(text->font);
		text_draw_state_set_format(text->style, text->justification, text->draw_flags);
		{
			color4f color;
			color4f shadow;
			color.alpha = alpha;
			*(color3f *)&color.red = text->color;
			shadow.alpha = text->flags & k_widget_text_no_shadow_flag ? 0.0f : alpha;
			shadow.blue = 0.0f;
			shadow.green = 0.0f;
			shadow.red = 0.0f;
			text_set_color(&color);
			text_set_shadow_color(&shadow);
		}
		point3f top_left, bottom_right;
		top_left.x = bounds->left;
		top_left.y = bounds->top;
		top_left.z = depth;
		bottom_right.x = bounds->right;
		bottom_right.y = bounds->bottom;
		bottom_right.z = depth;
		ui_project_point(&top_left, screen);
		ui_project_point(&bottom_right, screen);
		short_rectangle2d projected;
		projected.left = (short)top_left.x;
		projected.top = (short)top_left.y;
		projected.right = (short)bottom_right.x;
		projected.bottom = (short)bottom_right.y;
		short_rectangle2d projected_clip;
		if (clip)
		{
			top_left.x = clip->left;
			top_left.y = clip->top;
			top_left.z = depth;
			bottom_right.x = clip->right;
			bottom_right.y = clip->bottom;
			bottom_right.z = depth;
			ui_project_point(&top_left, screen);
			ui_project_point(&bottom_right, screen);
			projected_clip.left = (short)top_left.x;
			projected_clip.top = (short)top_left.y;
			projected_clip.right = (short)bottom_right.x;
			projected_clip.bottom = (short)bottom_right.y;
		}
		else
		{
			projected_clip = projected;
		}
		short tab_stops[k_widget_text_maximum_tab_stops];
		if (text->tab_stop_count > 0)
		{
			for (long i = 0; i < text->tab_stop_count; i++)
			{
				tab_stops[i] = ((short *)text->tab_stops)[i] + projected.left;
			}
			text_set_tab_stops(tab_stops, (short)text->tab_stop_count);
		}
		else
		{
			text_set_tab_stops(0, 0);
		}
		/* With a clip rectangle, the projected clip width determines the text scale. */
		real scale = (bottom_right.x - top_left.x) * text->scale / (real)(bounds->right - bounds->left);
		if (text_string_is_ready(buffer, g_text_draw_state.font))
		{
			text_draw_string(&projected, (word const *)buffer, &projected_clip, 0, 0, scale, 0, 0);
		}
	}
	if (g_widget_text_outline_enabled)
	{
		color4f outline = { alpha, 1.0f, 1.0f, 1.0f };
		ui_draw_rectangle_outline(bounds, depth, screen, &outline);
	}
	text_set_tab_stops(0, 0);
}

// Shows a string of the screen's string list if the font has all its characters ready. Until then the old
// text stays.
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
				word text[k_screen_string_buffer_length];
				__forceinline void load(c_widget *screen, long handle)
				{
					screen->screen_get_string(handle, text);
				}
			} string_buffer;
			word *buffer = string_buffer.text;
			buffer[0] = 0;
			string_buffer.load((c_widget *)screen, string_handle);
			if (text_string_is_ready(string_buffer.text, widget->widget_get_text_buffer()->font))
			{
				widget->widget_get_text_buffer()->set_text(buffer);
			}
		}
	}
}

// Draws the text in the text's color times the widget's, moved by the split screen offset. With the third
// debug display flag it draws the widget's definition index and a green outline instead.
// @retail 0x2538f5
void c_label_widget_base::render(long screen_rect_address)
{
	short_rectangle2d const *screen = (short_rectangle2d const *)screen_rect_address;
	real alpha = animation.scale;
	real depth = get_depth();
	byte show_debug_label = g_window_manager.debug_display_flags[_debug_display_widget_labels];
	short offset_x, offset_y;
	ui_get_split_screen_offset(screen, &offset_x, &offset_y);
	short_rectangle2d rectangle;
	get_bounds((s_widget_bounds *)&rectangle);
	c_ui_text_base *original = widget_get_text_buffer();
	color3f saved_color = original->color;
	color3f widget_color = color;
	color3f tinted;
	tinted.red = saved_color.red * widget_color.red;
	tinted.green = saved_color.green * widget_color.green;
	tinted.blue = saved_color.blue * widget_color.blue;
	c_ui_text_base *text = widget_get_text_buffer();
	text->color = tinted;
	rectangle.left += offset_x;
	rectangle.right += offset_x;
	rectangle.top += offset_y;
	rectangle.bottom += offset_y;
	if (!show_debug_label)
	{
		widget_text_draw(widget_get_text_buffer(), &rectangle, &rectangle, depth, alpha, screen);
	}
	widget_get_text_buffer()->color = saved_color;
	if (show_debug_label)
	{
		c_user_interface_text_buffer_32 label;
		word buffer[k_debug_label_buffer_length];
		unicode_string_snprintf(buffer, k_debug_label_buffer_length, (word const *)L"%d", definition_index);
		c_ui_text_base *label_text = &label;
		label_text->setup(buffer, 0, (color3f const *)g_color_rgb_green, 0, NONE, _text_justification_left, NONE);
		widget_text_draw(label_text, &rectangle, &rectangle, depth, alpha, screen);
		ui_draw_rectangle_outline(&rectangle, depth, screen, g_color_argb_green);
	}
}
