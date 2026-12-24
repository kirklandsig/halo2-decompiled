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
struct short_rectangle2d;
void text_draw_string(short_rectangle2d const *bounds, word const *text, void const *clip, void const *position, long line_gap, real scale, long color, void const *shadow);

void unicode_string_copy(word *destination, const word *source, long maximum_count);
void parse_text_substitutions(word *string, long maximum_length);
void text_set_font(long font);
void ui_project_point(point3f *point, short_rectangle2d const *bounds);
void text_measure_string(word const *text, short_rectangle2d const *bounds,
	short_rectangle2d *a, short_rectangle2d *b, real scale);

static inline void text_draw_state_set_format(long style, long justification, long flags)
{
	g_text_draw_state.style = style;
	g_text_draw_state.justification = justification;
	g_text_draw_state.flags = flags;
}

// Cuts the text at length before expanding substitutions and measures the result in screen coordinates.
// ink_bounds receives the cursor rectangle. output runs from the projected top left corner of the text box
// to the right and bottom edges of the measured text.
// @retail 0x22d13d
void widget_text_measure_prefix(c_ui_text_base *text, short_rectangle2d const *bounds,
	real depth, short_rectangle2d const *screen, short length,
	short_rectangle2d *ink_bounds, short_rectangle2d *output)
{
	word buffer[0x400];
	word *string = text->widget_get_text_buffer();
	if (string && *string)
		unicode_string_copy(buffer, string, 0x400);
	else
		buffer[0] = 0;
	buffer[length] = 0;
	parse_text_substitutions(buffer, 0x400);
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
	ui_project_point(&first, screen);
	ui_project_point(&last, screen);
	short_rectangle2d projected, measured;
	projected.top = (short)first.y;
	long left = (long)first.x;
	projected.left = (short)left;
	projected.right = (short)last.x;
	projected.bottom = (short)last.y;
	text_measure_string(buffer, &projected, &measured, ink_bounds,
		(last.x - first.x) * text->scale / (real)width);
	output->top = projected.top;
	output->left = (short)left;
	output->right = measured.right;
	output->bottom = measured.bottom;
}

#if !GAME_BUILD // in the PC version, a field of the window manager (globals.h)
extern dword g_window_manager_time_ms;
#endif

struct s_name_buffer;
void name_buffer_set(s_name_buffer *buffer, const wchar_t *name);

/* a widget's bounds, to copy them as a whole */
struct s_screen_bounds
{
	short bounds[4];
};

/* The display's rectangles: a is the whole screen, b the one that a new user interface screen fills. */
struct short_rect
{
	short v0, v1, v2, v3;
};

struct short_rect_pair
{
	short_rect a, b;
};

struct s_display_setup
{
    byte flag;
    short_rect_pair screen_rectangles;
};
extern s_display_setup g_render_display_setup;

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
	animation.loop_mode = 0;
	set_animation(&animation);
}

// @retail 0x2bac9a deleting
c_ui_widget::~c_ui_widget()
{
	delete_children();
}

// Steps the animations of the widget and everything in it to the current time.
// @retail 0x22e391
void c_ui_widget::v3()
{
	update(g_window_manager_time_ms);
	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		widget->v3();
	}
}

void window_manager_queue_screen_removal(c_ui_screen *screen);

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

// Interpolates the offset and opacity between keyframes. At the end of a screen transition, option 1
// starts the idle animation and option 2 queues the screen for removal. The same rules apply immediately
// if there are no keyframes, the cycle time is zero or the start time is still in the future.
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

		// Mode 0 holds the end frame, 1 wraps, 2 reverses at the last frame and stops at the first,
		// and 3 reverses at both ends. The repeated tests of restart and jumps match the original's code.
		while (time >= next_time)
		{
			short frame = animation.keyframe_index + animation.direction;

			dispose = false;
			if (frame < 0)
			{
				dispose = (playback_flags & 2) && type == 0;
				if (dispose)
				{
					break;
				}
				restart = type == 0 && ((playback_flags & 1) || (playback_flags & 2));
				switch (animation.loop_mode)
				{
				case 0:
					frame = animation.keyframe_index;
					if (restart) goto finished_advancing;
					goto commit_frame;
				case 1:
					frame = animation.keyframe_count - 1;
					if (restart) goto finished_advancing;
					goto commit_frame;
				case 2:
					frame = animation.keyframe_index;
					if (restart) goto finished_advancing;
					goto commit_frame;
				default:
					animation.direction = -animation.direction;
					frame = animation.keyframe_index;
					if (restart) goto finished_advancing;
					goto commit_frame;
				}
			}
			else if (frame == animation.keyframe_count)
			{
				dispose = (playback_flags & 2) && type == 0;
				if (dispose)
				{
					break;
				}
				restart = type == 0 && ((playback_flags & 1) || (playback_flags & 2));
				switch (animation.loop_mode)
				{
				case 0:
					frame = animation.keyframe_index;
					break;
				case 1:
					frame = 0;
					break;
				case 2:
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
			// Option 8 skips this index change. Interpolation below can still wrap the index.
			if (!(playback_flags & 8))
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
				case 0:
					next = animation.keyframe_index;
					break;
				case 1:
					animation.keyframe_index = animation.keyframe_count - 1;
					next = animation.keyframe_index - 1;
					break;
				case 2:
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
				case 0:
					next = animation.keyframe_index;
					break;
				case 1:
					animation.keyframe_index = 0;
					next = 1;
					break;
				case 2:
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
		dispose = (playback_flags & 2) && type == 0;
		restart = type == 0 && ((playback_flags & 1) || (playback_flags & 2));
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
		start_animation(4);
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
	long time = g_window_manager.m20;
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
	if (!widget && type == 0)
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

c_ui_screen *window_manager_get_focused_widget(long channel, long index);

/* Tells whether the focus of the widget's window is on this widget or on one inside it. */
// @retail 0x22ed7a
bool c_ui_widget::is_in_window()
{
	bool result = false;

	if (has_screen())
	{
		for (c_ui_widget *widget = window_manager_get_focused_widget(v11(), v12()); widget; widget = widget->parent)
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

void window_manager_set_focused_widget(long channel, long index, c_ui_screen *screen);

/* Gives the focus of the widget's window to the widget (and calls its v13), or takes it away and gives it to
   the parent. Every widget that had the focus, itself or inside it, and has lost it is told by its v14. */
// @retail 0x22ecb4
void c_ui_widget::function_22ecb4_2(bool focus)
{
	c_ui_widget *previous;

	if (focus)
	{
		previous = window_manager_get_focused_widget(v11(), v12());
		window_manager_set_focused_widget(v11(), v12(), (c_ui_screen *)this);
		v13();
	}
	else
	{
		if (!is_in_window())
		{
			return;
		}
		previous = window_manager_get_focused_widget(v11(), v12());
		if (parent)
		{
			window_manager_set_focused_widget(v11(), v12(), (c_ui_screen *)parent);
		}
		else
		{
			window_manager_set_focused_widget(v11(), v12(), 0);
		}
	}
	while (previous)
	{
		if (previous->is_in_window())
		{
			break;
		}
		previous->v14();
		previous = previous->parent;
	}
}

// Gives the widget and everything in it new IDs.
// @retail 0x22e315
void c_ui_widget::v1()
{
	unique_id = new_widget_id();
	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		widget->v1();
	}
}

// Lets everything in the widget release what it holds, such as the records of a list.
// @retail 0x22e335
void c_ui_widget::v2()
{
	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		widget->v2();
	}
}

// Tells whether the widget can take the focus: screens (0), lists (1), list items (2), buttons (3) and the
// types 4 and 5 can; texts (6), models (7), bitmaps (8) and groups (10) cannot.
// @retail 0x22e37f
bool c_ui_widget::has_valid_type()
{
	if (type >= 0 && type <= 5)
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

// Gets the same bounds without rounding the offset.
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
bool c_ui_widget::v10(s_widget_event *event)
{
	c_ui_widget *widget = parent;
	bool result = false;

	if (widget)
	{
		result = widget->v10(event);
	}
	return result;
}

// @retail 0x22ee17
c_ui_widget *c_ui_widget::find_text(long index)
{
	return find_child(6, (short)index, false);
}

// @retail 0x22ee27
c_ui_widget *c_ui_widget::find_bitmap(long index)
{
	return find_child(8, (short)index, false);
}

// Finds a group of widgets (type 10). The model widgets have type 7.
// @retail 0x22ee37
c_ui_widget *c_ui_widget::find_model(short index)
{
	return find_child(10, index, false);
}

// Shows or hides a child, if the widget has it.
// @retail 0x22ee47
void c_ui_widget::set_child_value6e(long type, short index, bool value)
{
	c_ui_widget *widget = find_child(type, index, false);

	if (widget)
	{
		widget->is_visible = value;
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
c_ui_screen *c_ui_widget::find_window_screen()
{
	c_ui_screen *result = 0;

	for (long index = 0; index < 5; index++)
	{
		c_ui_screen *screen = window_manager_get_focused_widget(v11(), index);
		if (screen)
		{
			for (c_ui_widget *widget = ((c_ui_widget *)screen)->parent; widget; widget = widget->parent)
			{
				if (this == widget)
				{
					result = screen;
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

/* Selects keyframes for opening a new screen (0), returning to one (1), leaving to go back (2),
   leaving for a new screen (3) or idling (4). The index selects an animation in the UI globals
   unless the background screen or a list item supplies its own keyframes. */
// @retail 0x22e65e
void c_ui_widget::build_animation(s_ui_transition_state *animation, short index, long type)
{
	s_ui_globals_definition *globals = ui_definition_get();

	if (globals)
	{
		/* The main menu background and all its children use the default window's transitions. */
		bool transition = get_screen()->screen_id == 5;

		animation->type = type;
		animation->target = 0;
		animation->keyframe_count = 0;
		animation->keyframe_index = 0;
		animation->direction = 1;
		animation->transition_options = 0;
		animation->duration = 0;
		if (type > 1)
		{
			animation->transition_options = (type > 3) * 2 + 2;
		}
		else
		{
			animation->transition_options = 1;
			animation->duration = v6();
		}
		animation->offset.z = 0.0f;
		animation->offset.y = 0.0f;
		animation->offset.x = 0.0f;
		animation->loop_mode = 0;
		animation->start_time = 0;
		animation->end_time = 0;
		animation->cycle_time = 0;
		animation->scale = 1.0f;
		if (transition)
		{
			long value;
			short count;
			short frames;
			void *keys = g_window_manager.default_window.get_transition(index, &value, &count, &frames);
			short direction = (count ? (count >= 0 ? 1 : -1) : 0) >= 0 ? 1 : -1;

			animation->direction = direction;
			animation->end_time = g_window_manager.m20;
			animation->cycle_time = value;
			animation->keyframe_count = frames;
			animation->target = (long)keys;
			animation->keyframe_index = direction >= 0 ? 0 : frames - 1;
		}
		else if (this->type == 2 && type == 4)
		{
			/* The list skin supplies idle animation 0 for an item with focus and 2 otherwise. */
			c_ui_item_list *list = (c_ui_item_list *)parent;
			s_widget_animation_definition *definition =
				(s_widget_animation_definition *)list->get_item_animation(is_in_window() ? 0 : 2);

			animation->target = definition->a.target;
			animation->keyframe_count = definition->a.frames;
			animation->cycle_time = definition->a.value;
		}
		else if (index >= 0 && index < globals->animation_count)
		{
			s_widget_animation_definition *definition = &globals->animations[index];

			switch (type)
			{
			case 0:
				animation->target = definition->a.target;
				animation->keyframe_count = definition->a.frames;
				animation->direction = 1;
				animation->cycle_time = definition->a.value;
				break;
			case 1:
				animation->target = definition->b.target;
				animation->keyframe_count = definition->b.frames;
				animation->keyframe_index = animation->keyframe_count > 0 ? animation->keyframe_count - 1 : 0;
				animation->direction = -1;
				animation->cycle_time = definition->b.value;
				break;
			case 2:
				animation->target = definition->a.target;
				animation->keyframe_count = definition->a.frames;
				animation->keyframe_index = animation->keyframe_count > 0 ? animation->keyframe_count - 1 : 0;
				animation->direction = -1;
				animation->cycle_time = definition->a.value;
				break;
			case 3:
				animation->target = definition->b.target;
				animation->keyframe_count = definition->b.frames;
				animation->direction = 1;
				animation->cycle_time = definition->b.value;
				break;
			case 4:
				animation->target = definition->idle_keyframes;
				animation->keyframe_count = definition->idle_keyframe_count;
				animation->direction = 1;
				switch (definition->mode)
				{
				case 0:
					animation->loop_mode = 0;
					break;
				case 1:
					animation->loop_mode = 3;
					break;
				case 2:
					animation->loop_mode = 1;
					break;
				case 3:
					animation->loop_mode = 0;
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
	if (this->type == 2)
	{
		v5((s_widget_event *)&animation);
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
bool c_ui_widget::v16()
{
	return value6d && is_visible && animation.end_time <= g_window_manager_time_ms;
}

void widget_group_apply_item(s_widget_item *item, c_ui_widget *widget);

/* Shows count items in the widget's groups, one item in each, and hides the rest of up to 16 groups. */
// @retail 0x22f042
void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count)
{
	/* Written this way to match the original's code. */
	long const *count_reference = &count;
	long i;

	for (i = 0; i < count; i++)
	{
		c_ui_widget *child = widget->find_model((short)i);

		if (child)
		{
			widget_group_apply_item(&items[i], child);
			child->is_visible = true;
		}
	}
	for (i = *count_reference; i < 0x10; i++)
	{
		widget->set_child_value6e(10, (short)i, false);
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

	return ANIMATION_FLAG(base->animation, 1) || TEST_FIELD_BIT(base->animation.flags.is_opening);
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
	draw_flags = 1;
	justification = 2;
	scale = 1.0f;
	color.blue = 1.0f;
	color.green = 1.0f;
	color.red = 1.0f;
}

// Sets the string and how it is drawn: value04 is the font, value14 the flags (see widget_text_draw), value18
// the style and value1c the justification.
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
	c_ui_widget(6, user_flags)
{
	animation_delay_time = 0;
}

/* Makes a text for the user of one controller, or for no particular user if it is NONE. */
// @retail 0x25371e abstract
c_label_widget_base::c_label_widget_base(long controller_index) :
	c_ui_widget(6, controller_index != NONE ? 1 << controller_index : 0)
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
long c_label_widget_base::v6()
{
	return animation_delay_time;
}

// @retail 0x22f57f
c_ui_text_base *c_long_label_widget::widget_get_text_buffer()
{
	return &text;
}

void unicode_string_copy(word *destination, const word *source, long maximum_count);

// @retail 0x22f4fa
inline c_user_interface_text_buffer_32::c_user_interface_text_buffer_32()
{
}

// @retail 0x22f50d
void c_user_interface_text_buffer_32::set_text(word *string)
{
	unicode_string_copy(buffer.text, string, 0x20);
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

// Makes a screen without panes yet, for the window with channel a and index b. The screen itself starts with
// ID 0, and its delegate lets a list pick the pane to show.
// @retail 0x22f5ca
c_ui_screen::c_ui_screen(long screen_id, long a, long b, word user_flags) :
	c_ui_widget(0, user_flags),
	screen_id(screen_id),
	a(a),
	b(b),
	next_widget_id(NONE),
	title((word)0),
	subtitle((word)0),
	current_pane_index(NONE),
	is_loaded(false),
	first_pane_index(0),
	ignores_overlying_windows(false),
	delegate(this, &c_ui_screen::select_pane)
{
	type = 0;
	unique_id = ++next_widget_id;
	value6d = true;
	*(s_screen_bounds *)&bounds = *(s_screen_bounds *)&g_render_display_setup.screen_rectangles.b;
}

// @retail 0x2c883c deleting c_ui_screen
// @retail 0x1473d0 destructor c_ui_screen

// @retail 0x24bb00 abstract
c_ui_item_list::c_ui_item_list(word user_flags) :
	c_ui_widget(1, user_flags),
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
	c_container_widget(2, 0),
	datum_index(NONE),
	animation_delay_time(0)
{
	type = 2;
	value6d = true;
}

// @retail 0x231e40 deleting c_ui_list_entry

void ui_play_sound(long sound);
struct s_item_list;
void delegate_broadcast_argument(s_item_list *list, long a);

// A press (5) of A (0) or start (12) on an item of a list runs the item's own handlers, plays the sound of a
// press and then lets the list handle the event too.
// @retail 0x24ac05
bool c_ui_list_entry::v10(s_widget_event *event)
{
	if (parent->type == 1 && event->type == 5 && (event->param == 0 || event->param == 12))
	{
		delegate_broadcast_argument((s_item_list *)&activation_handlers, (long)&event);
		ui_play_sound(1);
		parent->v10(event);
		return true;
	}
	return c_ui_widget::v10(event);
}

// An item without a record is not drawn.
// @retail 0x24ac57
bool c_ui_list_entry::v16()
{
	if (v17() && c_ui_widget::v16())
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

struct s_picture_widget_view;
bool bitmap_widget_has_focus_frames(s_picture_widget_view *widget);
void bitmap_widget_set_frame(s_picture_widget_view *widget, short index);
bool list_item_is_before_focus(c_ui_item_list *list, c_ui_widget *item);
bool widget_is_transitioning(c_widget *widget);

/* Shows by the item's bitmaps where the focus is: frame 0 for the focused item, 1 for an item before it and 2
   for one after it. */
// @retail 0x24add8
PRIVATE void list_item_update_bitmaps(c_ui_list_entry *item)
{
	c_ui_item_list *list = (c_ui_item_list *)item->parent;

	if (list && list->type == 1)
	{
		short frame;

		if (list->v21(item))
		{
			frame = 0;
		}
		else
		{
			frame = list_item_is_before_focus(list, item) ? 1 : 2;
		}
		for (c_ui_widget *child = item->child; child; child = child->next)
		{
			if (child->type == 8 && bitmap_widget_has_focus_frames((s_picture_widget_view *)child))
			{
				bitmap_widget_set_frame((s_picture_widget_view *)child, frame);
			}
		}
	}
}

// Lets the list fill in the item for its record, then updates it.
// @retail 0x24abe0
void c_ui_list_entry::v3()
{
	c_ui_item_list *list = (c_ui_item_list *)parent;
	long skin_index = list->get_skin_index();

	list->v20(this, skin_index);
	list_item_update_bitmaps(this);
	c_ui_widget::v3();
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
void c_ui_list_entry::v13()
{
	if (!widget_is_transitioning((c_widget *)this))
	{
		s_list_item_animation *item_animation = (s_list_item_animation *)((c_ui_item_list *)parent)->get_item_animation(0);
		s_ui_transition_state animation;

		animation.type = 4;
		animation.target = item_animation->target;
		animation.keyframe_count = item_animation->frame_count;
		animation.keyframe_index = 0;
		animation.direction = 1;
		animation.transition_options = 0;
		animation.duration = 0;
		animation.loop_mode = 0;
		animation.start_time = 0;
		animation.end_time = 0;
		animation.cycle_time = item_animation->playback_time;
		animation.offset.z = 0.0f;
		animation.offset.y = 0.0f;
		animation.offset.x = 0.0f;
		animation.scale = 1.0f;
		v5((s_widget_event *)&animation);
	}
	widget_delegates_invoke(&focus_handlers);
}

// Losing focus leaves an opening or closing item alone. Otherwise the list plays its second skin
// animation on the item. The first item gets an empty animation instead if the current time is
// within one millisecond after its animation's end_time.
// @retail 0x24ad0b
void c_ui_list_entry::v14()
{
	if (!widget_is_transitioning((c_widget *)this))
	{
		c_ui_item_list *list = (c_ui_item_list *)parent;

		if (list)
		{
			s_ui_transition_state animation;

			if (!previous && g_window_manager_time_ms - this->animation.end_time <= 1)
			{
				memset(&animation, 0, sizeof(animation));
				animation.type = 4;
				animation.direction = 1;
				animation.loop_mode = 0;
				v5((s_widget_event *)&animation);
			}
			else
			{
				s_list_item_animation *item_animation = (s_list_item_animation *)list->get_item_animation(1);

				memset(&animation, 0, sizeof(animation));
				animation.type = 4;
				animation.target = item_animation->target;
				animation.keyframe_count = item_animation->frame_count;
				animation.keyframe_index = 0;
				animation.direction = 1;
				animation.transition_options = 0;
				animation.duration = 0;
				animation.loop_mode = 0;
				animation.start_time = 0;
				animation.end_time = 0;
				animation.cycle_time = item_animation->playback_time;
				animation.offset.z = 0.0f;
				animation.offset.y = 0.0f;
				animation.offset.x = 0.0f;
				animation.scale = 1.0f;
				v5((s_widget_event *)&animation);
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
				word text[0x100];
				void load(c_widget *screen, long handle) { screen->screen_get_string(handle, text); }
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
    real depth, short_rectangle2d const *screen, short length, short_rectangle2d *ink_bounds)
{
    short_rectangle2d output;
    widget_text_measure_prefix(text, bounds, depth, screen, length, ink_bounds, &output);
}

// Finds the rectangle that highlights the whole text.
// @retail 0x22d108
void widget_text_get_selection_bounds(c_ui_text_base *text, short_rectangle2d const *bounds,
    real depth, short_rectangle2d const *screen, short_rectangle2d *output)
{
    short_rectangle2d ink_bounds;
    short length = (short)wcslen((wchar_t *)text->widget_get_text_buffer());
    widget_text_measure_prefix(text, bounds, depth, screen, length, &ink_bounds, output);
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

struct s_ui_globals_definition;
s_ui_globals_definition *ui_definition_get(void);
word *unicode_string_upper(word *string, long maximum_count);
void text_set_tab_stops(short const *tab_stops, short count);
void text_set_color(color4f const *color);
void text_set_shadow_color(color4f const *color);
bool text_string_is_ready(word const *string, long font);
void ui_draw_rectangle_outline(short_rectangle2d const *rectangle, real depth,
	short_rectangle2d const *screen, color4f const *color);

/* draws a white outline around the bounds of every text; nothing in the game sets it */
byte g_widget_text_outline_enabled;

/* Draws a text within its bounds, with its substitutions made. Flag 1 makes the text pulse, 2 turns it into
   upper case and 4 leaves out the shadow. While text->cursor is not NONE the text is typed out: it is cut off
   at the cursor's character, which moves on one place after each delay until the whole text shows. */
// @retail 0x22cd48
void widget_text_draw(c_ui_text_base *text, short_rectangle2d const *bounds,
	short_rectangle2d const *clip, real depth, real alpha, short_rectangle2d const *screen)
{
	word *string = text->widget_get_text_buffer();
	if (string && *string && bounds->right - bounds->left && bounds->bottom - bounds->top)
	{
		word buffer[0x400];
		{
		s_text_cursor_settings *settings = (s_text_cursor_settings *)ui_definition_get();
		word cursor_character = settings ? settings->character : 0xdb;
		unicode_string_copy(buffer, string, 0x400);
		short const cursor_position = text->cursor;
		if (cursor_position >= 0)
		{
			dword time = g_window_manager_time_ms;
			long cursor = 0x3fe;
			if (cursor_position <= (short)cursor)
				cursor = cursor_position;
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
				long delay = settings ? settings->delay : 50;
				if (time - text->cursor_update_time >= (dword)delay)
				{
					text->cursor_update_time = time;
					text->cursor = cursor + 1;
					if (text->cursor == text->length)
						text->cursor = NONE;
				}
			}
		}
		}
		parse_text_substitutions(buffer, 0x400);
		if (text->flags & 1)
			alpha *= (real)((cos(g_window_manager_time_ms * 0.003f) + 1.0f) * 0.5f);
		if (text->flags & 2)
			unicode_string_upper(buffer, 0x400);
		text_set_font(text->font);
		text_draw_state_set_format(text->style, text->justification, text->draw_flags);
		{
			color4f color;
			color4f shadow;
			color.alpha = alpha;
			*(color3f *)&color.red = text->color;
			shadow.alpha = text->flags & 4 ? 0.0f : alpha;
			shadow.blue = 0.0f;
			shadow.green = 0.0f;
			shadow.red = 0.0f;
			text_set_color(&color);
			text_set_shadow_color(&shadow);
		}
		point3f first, last;
		first.x = bounds->left;
		first.y = bounds->top;
		first.z = depth;
		last.x = bounds->right;
		last.y = bounds->bottom;
		last.z = depth;
		ui_project_point(&first, screen);
		ui_project_point(&last, screen);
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
			ui_project_point(&first, screen);
			ui_project_point(&last, screen);
			projected_clip.left = (short)first.x;
			projected_clip.top = (short)first.y;
			projected_clip.right = (short)last.x;
			projected_clip.bottom = (short)last.y;
		}
		else
		{
			projected_clip = projected;
		}
		short tab_stops[8];
		if (text->tab_stop_count > 0)
		{
			for (long i = 0; i < text->tab_stop_count; i++)
				tab_stops[i] = ((short *)text->tab_stops)[i] + projected.left;
			text_set_tab_stops(tab_stops, (short)text->tab_stop_count);
		}
		else
		{
			text_set_tab_stops(0, 0);
		}
		/* With a clip rectangle, the projected clip width determines the text scale. */
		real scale = (last.x - first.x) * text->scale / (real)(bounds->right - bounds->left);
		if (text_string_is_ready(buffer, g_text_draw_state.font))
			text_draw_string(&projected, (word const *)buffer, &projected_clip, 0, 0, scale, 0, 0);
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
            struct s_widget_string_buffer {
                word data[0x100];
                __forceinline void load(c_widget *screen, long handle) { screen->screen_get_string(handle, data); }
            } local;
            word *buffer = local.data;
            buffer[0] = 0;
            local.load((c_widget *)screen, string_handle);
            if (text_string_is_ready(local.data, widget->widget_get_text_buffer()->font))
                widget->widget_get_text_buffer()->set_text(buffer);
        }
    }
}

extern point3f *g_color_rgb_green;
extern color4f *g_color_argb_green;
void unicode_string_snprintf(word *buffer, long maximum_count, word const *format, ...);

// Draws the text in the text's color times the widget's, moved by the split screen offset. With the third
// debug display flag it draws the widget's definition index and a green outline instead.
// @retail 0x2538f5
void c_label_widget_base::v4(long screen_rect_address)
{
    short_rectangle2d const *screen = (short_rectangle2d const *)screen_rect_address;
    real alpha = animation.scale;
    real depth = get_depth();
    byte debug = g_window_manager.debug_display_flags[2];
    short x, y;
    ui_get_split_screen_offset(screen, &x, &y);
    short_rectangle2d rectangle;
    get_bounds((s_widget_bounds *)&rectangle);
    c_ui_text_base *original = widget_get_text_buffer();
    color3f saved = original->color;
    color3f widget_color = color;
    color3f tinted;
    tinted.red = saved.red * widget_color.red;
    tinted.green = saved.green * widget_color.green;
    tinted.blue = saved.blue * widget_color.blue;
    c_ui_text_base *text = widget_get_text_buffer();
    text->color = tinted;
    rectangle.left += x;
    rectangle.right += x;
    rectangle.top += y;
    rectangle.bottom += y;
    if (!debug)
        widget_text_draw(widget_get_text_buffer(), &rectangle, &rectangle, depth, alpha, screen);
    widget_get_text_buffer()->color = saved;
    if (debug)
    {
        c_user_interface_text_buffer_32 label;
        word buffer[16];
        unicode_string_snprintf(buffer, 16, (word const *)L"%d", definition_index);
        c_ui_text_base *label_text = &label;
        label_text->setup(buffer, 0, (color3f const *)g_color_rgb_green, 0, NONE, 0, NONE);
        widget_text_draw(label_text, &rectangle, &rectangle, depth, alpha, screen);
        ui_draw_rectangle_outline(&rectangle, depth, screen, g_color_argb_green);
    }
}
