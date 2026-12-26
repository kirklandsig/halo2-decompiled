// @flags /O1 /arch:SSE /Gr
/* A menu list lays out its rows and reuses their widgets as the player scrolls through the records.
   The selection can move to another widget or stay in place while the records move.
   Start at list_move_selection. */

#include "base_definitions.h"
#include "data_array.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "list_widget_navigation.h"
#include "record_pool_previous.h"
#include "record_pool.h"
#include "record_pool_last.h"
#include "ui_drawing_and_resources.h"
#include "widget_groups.h"
#include "widget_event_delegates.h"

enum
{
	k_list_default_skin_index = 0,
	k_list_focus_wraps_flag = 1 << 0,    /* s_list_definition::flags */
	k_arrow_flash_updates = 5
};

typedef long (__stdcall *datum_step_proc)(s_record_pool *pool, long datum_index);

/* The unused read of the child's type matches the original's code. The cast assumes the child is a list entry
   regardless of its type. */
static inline c_ui_list_entry *list_item(c_ui_widget *widget)
{
	volatile long type = widget->type;
	return (c_ui_list_entry *)widget;
}

/* The rows take occupied records in pool order. Extra rows stay empty. */
// @retail 0x24c0c4
void list_assign_initial_records(c_widget *widget)
{
	c_ui_item_list *list = (c_ui_item_list *)widget;

	if (list->data)
	{
		long datum = record_pool_next_used(list->data, NONE);
		c_ui_widget *child;

		for (child = list->child; child; child = child->next)
		{
			list_item(child)->datum_index = datum;
			if (datum != NONE)
			{
				datum = record_pool_next_used(list->data, datum);
			}
			else
			{
				datum = NONE;
			}
		}
	}
}

/* The current screen pane supplies the first list definition, or null if it has no lists. */
// @retail 0x24bbf3
s_list_definition *c_ui_item_list::get_list_definition()
{
	c_ui_screen *screen = (c_ui_screen *)parent;
	s_list_definition *result = 0;

	if (screen)
	{
		s_screen_pane *pane = screen->get_current_pane();
		if (pane && pane->list_count > 0)
		{
			result = pane->lists;
		}
	}
	return result;
}

// @retail 0x24c0b3
long c_ui_item_list::get_skin_index()
{
	s_list_definition *definition = get_list_definition();

	if (definition)
	{
		return definition->skin_index;
	}
	return k_list_default_skin_index;
}

/* Returns the item animation selected by an e_list_item_animation index from the list's skin.
   A list without a definition uses the default skin. */
// @retail 0x24bd3b
void *c_ui_item_list::get_item_animation(long index)
{
	s_list_definition *definition = get_list_definition();
	s_sprite_placement *skin;

	if (definition)
	{
		skin = ui_definition_get_skin(definition->skin_index);
	}
	else
	{
		skin = ui_definition_get_skin(k_list_default_skin_index);
	}
	return skin->item_animations + index * (long)sizeof(s_list_item_animation);
}

// @retail 0x24c177
long c_ui_widget::child_count()
{
	long count = 0;

	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		count++;
	}
	return count;
}

/* Only empty list entries are skipped. Children of other types count toward the total. */
// @retail 0x24c187
long c_ui_item_list::count_filled_items()
{
	long count = 0;

	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		switch (widget->type)
		{
		case _ui_widget_list_row:
			if (((c_ui_list_entry *)widget)->datum_index == NONE)
			{
				break;
			}
		default:
			count++;
			break;
		}
	}
	return count;
}

/* The low 16 bits select a slot in the pool. This lookup skips the salt check. */
// @retail 0x24c5f2
void *c_ui_item_list::list_widget_get_datum(long datum)
{
	void *result;
	if (data && datum != NONE)
	{
		result = data->data + (datum & k_record_pool_index_mask) * data->size;
	}
	else
	{
		result = 0;
	}
	return result;
}

// @retail 0x24c1a4
c_ui_widget *c_ui_widget::get_child(long index)
{
	c_ui_widget *result = 0;

	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		if (!index--)
		{
			result = widget;
			break;
		}
	}
	return result;
}

/* An item also counts as focused when one of its descendants has focus. */
// @retail 0x24bae6
c_ui_widget *c_ui_item_list::get_focused_item()
{
	c_ui_widget *widget;

	for (widget = child; widget; widget = widget->next)
	{
		if (widget->has_focus_in_subtree())
		{
			break;
		}
	}
	return widget;
}

// @retail 0x24c447
long c_ui_item_list::get_focused_datum()
{
	c_ui_widget *item = get_focused_item();
	long datum = NONE;

	if (item)
	{
		datum = list_item(item)->datum_index;
	}
	return datum;
}

// @retail 0x24c5d0
c_ui_widget *c_ui_item_list::find_item(long datum)
{
	c_ui_widget *widget;

	for (widget = child; widget; widget = widget->next)
	{
		if (list_item(widget)->datum_index == datum)
		{
			break;
		}
	}
	return widget;
}

/* Both wrapping steps return NONE if wrapping would select the same record again. */
// @retail 0x24c6b7
long __stdcall datum_next_wrapping(s_record_pool *pool, long datum_index)
{
	long result;

	if (pool)
	{
		result = record_pool_next_used(pool, datum_index);
		if (result != NONE)
		{
			return result;
		}
		result = record_pool_next_used(pool, NONE);
		if (result != datum_index)
		{
			return result;
		}
	}
	return NONE;
}

/* To wrap past the first record, the list scans forward to the last occupied slot. */
// @retail 0x24c6e2
long __stdcall datum_previous_wrapping(s_record_pool *pool, long datum_index)
{
	long result;

	if (pool)
	{
		result = record_pool_previous_used(pool, datum_index);
		if (result == NONE)
		{
			long index = result;
			while ((index = record_pool_next_used(pool, index)) != NONE)
			{
				result = index;
			}
			if (result == datum_index)
			{
				result = NONE;
			}
		}
	}
	else
	{
		result = NONE;
	}
	return result;
}

/* Without wrapping, both directions stop at NONE so the remaining widgets stay empty. */
// @retail 0x24c71e
long __stdcall datum_next(s_record_pool *pool, long datum_index)
{
	if (pool && datum_index != NONE)
	{
		return record_pool_next_used(pool, datum_index);
	}
	return NONE;
}

// @retail 0x24c73e
long __stdcall datum_previous(s_record_pool *pool, long datum_index)
{
	long result = NONE;

	if (pool && datum_index != NONE)
	{
		result = record_pool_previous_used(pool, datum_index);
	}
	return result;
}

static inline c_ui_widget *list_item_step(c_ui_widget *item, long step)
{
	return step >= 0 ? item->next : item->previous;
}

/* A negative direction moves up. Zero or a positive direction moves down.
   At the ends, can_wrap_focus lets focus jump between widgets. The separate wraps flag
   lets records cycle through the widgets while focus stays put. */
// @retail 0x24c1c5
void list_move_selection(c_widget *widget, char direction)
{
	c_ui_item_list *list = (c_ui_item_list *)widget;
	c_ui_widget *focused = list->get_focused_item();

	if (focused)
	{
		long previous_datum = list->get_focused_datum();
		bool focus_moved = false;
		bool empty_row_blocks_move = false;
		long step = direction ? (direction >= 0 ? 1 : -1) : 0;

		// Moving down can wrap at an empty row or at the end of the pool.
		if (step >= 0)
		{
			c_ui_widget *next = focused->next;

			if (next)
			{
				if (next->type == _ui_widget_list_row && !((c_ui_list_entry *)next)->has_record())
				{
					if (list->can_wrap_focus)
					{
						focused = list->child;
						if (((c_ui_list_entry *)focused)->has_record())
						{
							list->focus_first_child(focused);
							focus_moved = true;
						}
					}
					else
					{
						empty_row_blocks_move = true;
					}
				}
				else
				{
					list->focus_first_child(list_item_step(focused, step));
					focus_moved = true;
				}
			}
			else
			{
				long datum = list->get_focused_datum();

				if (datum != NONE && record_pool_next_used(list->data, datum) == NONE && list->can_wrap_focus)
				{
					focused = list->child;
					list->focus_first_child(focused);
					list_assign_initial_records(widget);
					focus_moved = true;
				}
			}
			list->up_arrow_flash_ticks = 0;
			list->down_arrow_flash_ticks = k_arrow_flash_updates;
		}
		else
		{
			// An empty row above blocks the move. Only the first row can wrap upward.
			c_ui_widget *previous = focused->previous;

			if (previous)
			{
				if (previous->type == _ui_widget_list_row && !((c_ui_list_entry *)previous)->has_record())
				{
					empty_row_blocks_move = true;
				}
				else
				{
					list->focus_first_child(list_item_step(focused, step));
					focus_moved = true;
				}
			}
			else
			{
				long datum = list->get_focused_datum();

				if (datum != NONE && record_pool_previous_used(list->data, datum) == NONE && list->can_wrap_focus)
				{
					long filled_count = list->count_filled_items();

					if (filled_count > 0)
					{
						// Wrap focus to the last filled row and fill backward from the last record.
						focused = list->get_child(filled_count - 1);
						list->focus_first_child(focused);
						datum = data_last_index(list->data);
						if (datum != NONE)
						{
							do
							{
								if (!focused)
									break;
								c_ui_widget *previous = focused->previous;
								((c_ui_list_entry *)focused)->datum_index = datum;
								focused = previous;
								datum = record_pool_previous_used(list->data, datum);
							} while (datum != NONE);
						}
						focus_moved = true;
					}
				}
			}
			list->down_arrow_flash_ticks = 0;
			list->up_arrow_flash_ticks = k_arrow_flash_updates;
		}

		// At a widget boundary, scroll the records under the focus if the pool permits it.
		if (!focus_moved && !empty_row_blocks_move)
		{
			datum_step_proc step_record;

			if (list->wraps)
			{
				step_record = step >= 0 ? datum_next_wrapping : datum_previous_wrapping;
			}
			else
			{
				step_record = step >= 0 ? datum_next : datum_previous;
			}
			bool at_end = list->wraps ? false : step_record(list->data, list_item(focused)->datum_index) == NONE;

			if (!at_end)
			{
				for (c_ui_widget *item = list->child; item; item = item->next)
				{
					c_ui_list_entry *entry = list_item(item);
					entry->datum_index = step_record(list->data, entry->datum_index);
				}
			}
		}

		c_ui_widget *selected = list->get_focused_item();

		// Even a blocked move notifies the handlers if the selected row has a record.
		// They can change the selection before the sound test.
		list_notify_focus(selected, widget);
		{
			long datum = list->get_focused_datum();

			if (datum != NONE && datum != previous_datum)
			{
				ui_play_sound(_ui_sound_move_focus);
			}
		}
	}
}

/* Assigns datum to the focused widget and fills the neighboring rows with the records on either side. The focused
   widget keeps its place. A dynamic screen also rebuilds the selected pane if the focused datum is not NONE. */
// @retail 0x24c461
void c_ui_item_list::assign_items(long datum)
{
	c_ui_widget *focused = get_focused_item();
	datum_step_proc next_record = wraps ? datum_next_wrapping : datum_next;
	datum_step_proc previous_record = wraps ? datum_previous_wrapping : datum_previous;

	if (focused)
	{
		c_ui_widget *widget;
		long neighbor_datum;

		list_item(focused)->datum_index = datum;
		// The step runs even on the final test, after the last widget on each side.
		neighbor_datum = datum;
		for (widget = focused->next;
			neighbor_datum = next_record(data, neighbor_datum), widget; widget = widget->next)
		{
			list_item(widget)->datum_index = neighbor_datum;
		}
		neighbor_datum = datum;
		for (widget = focused->previous;
			neighbor_datum = previous_record(data, neighbor_datum), widget; widget = widget->previous)
		{
			list_item(widget)->datum_index = neighbor_datum;
		}

		if (notify_screen)
		{
			c_ui_screen *screen = get_screen();
			if (screen)
			{
				long focused_datum = get_focused_datum();
				if (focused_datum != NONE)
				{
					/* select_pane uses the low 16 bits as the pane offset. */
					screen->select_pane((short *)&focused_datum);
				}
			}
		}
	}
}

/* Focuses the row for the requested record and fills the surrounding rows.
   If the record is off screen and there are more records than rows, its position in pool order
   selects the row, up to the last row. NONE selects the first empty row if there is one. */
// @retail 0x24c515
void c_ui_item_list::select_datum(long datum)
{
	c_ui_widget *item = find_item(datum);

	if (!item)
	{
		long row_count = child_count();
		s_record_pool *pool = data;
		long datum_count = pool ? pool->actual_count : 0;

		if (datum_count <= row_count)
		{
			return;
		}

		long datum_index = record_pool_next_used(pool, NONE);
		long ordinal = 0;
		for (; datum_index != NONE; datum_index = record_pool_next_used(pool, datum_index), ordinal++)
		{
			if (datum_index == datum)
			{
				item = get_child(ordinal <= row_count - 1 ? ordinal : row_count - 1);
				break;
			}
		}
		if (!item)
		{
			return;
		}
	}
	focus_first_child(item);
	assign_items(datum);
}

/* The caller supplies a pool slot. The list looks up its full datum index before selecting it. */
// @retail 0x24c591
void c_ui_item_list::select_item(short pool_slot)
{
	s_record_pool *pool = data;
	long datum_index;

	for (datum_index = record_pool_next_used(pool, NONE); datum_index != NONE;
		datum_index = record_pool_next_used(pool, datum_index))
	{
		if ((datum_index & k_record_pool_index_mask) == pool_slot)
		{
			break;
		}
	}
	if (datum_index != NONE)
	{
		select_datum(datum_index);
	}
}

/* Sets the item's label to the screen string listed for its value and returns true on a match.
   A missing entry leaves the label unchanged. */
// @retail 0x24c75c
bool list_item_set_table_text(c_ui_item_list *list, c_ui_widget *item, s_list_item_text *table,
	long text_index, long count)
{
	bool result = false;

	if (item)
	{
		c_label_widget_base *text = (c_label_widget_base *)item->find_text(text_index);
		if (text)
		{
			s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(
				list->data, ((c_ui_list_entry *)item)->datum_index);
			if (datum)
			{
				short item_value = datum->item;
				for (long i = 0; i < count; i++)
				{
					if (table[i].item == item_value)
					{
						text->widget_text_set_from_screen(table[i].string_handle);
						result = true;
						break;
					}
				}
			}
		}
	}
	return result;
}

/* Removing a row resets the remaining rows to the first records in the pool.
   The focus test runs after removal, so a detached list entry has no screen and fails the test.
   This skips the transfer of focus to the next row, the previous row or the list itself. */
// @retail 0x24c102
void list_remove_item(c_ui_item_list *list, c_ui_widget *item)
{
	c_ui_widget *previous = item->previous;
	c_ui_widget *next = item->next;

	list->remove_child(item);
	list_assign_initial_records((c_widget *)list);
	if (item->has_focus_in_subtree())
	{
		if (next)
		{
			list->focus_first_child(next);
			list_notify_focus(next, (c_widget *)list);
		}
		else if (previous)
		{
			list->focus_first_child(previous);
			list_notify_focus(previous, (c_widget *)list);
		}
		else
		{
			list->parent->focus_first_child(list);
		}
	}
}

/* The list stacks rows using the height of each row's children. With remove_extra set, the list drops widgets beyond
   the defined row count or all widgets if there is no definition. */
// @retail 0x24bc12
void list_layout_items(c_ui_item_list *list, bool remove_extra)
{
	s_list_definition *definition;
	c_ui_widget *item;

	// Read the wrapping and animation settings before creating the contents of each row.
	list->attach_items();
	definition = list->get_list_definition();
	item = list->child;
	list->can_wrap_focus = (bool)(definition ? (definition->flags & k_list_focus_wraps_flag) : 0);
	list->animation_index = definition ? definition->animation_index - 1 : 0;
	list->animation_delay_time = definition ? definition->intro_delay : 0;
	if (definition)
	{
		short width = 0;
		short height = 0;
		s_widget_group_definition *skin = (s_widget_group_definition *)ui_definition_get_skin(definition->skin_index);
		short_point2d point;
		s_widget_bounds bounds;
		long i;

		// Place the next row below the children of the current one.
		point = *(short_point2d const *)&definition->x;
		for (i = 0; i < definition->item_count && item; i++)
		{
			s_widget_bounds child_extents;

			widget_group_build_children(item, skin, &point);
			item->animation_index = list->animation_index;
			((c_ui_list_entry *)item)->animation_delay_time = list->animation_delay_time;
			widget_get_child_bounds(item, &child_extents);
			height = child_extents.top - child_extents.bottom;
			point.y -= height;
			width = child_extents.right - child_extents.left;
			item = item->next;
		}

		// top is now below the last row. bottom counts back up using the last row's height.
		bounds.left = point.x;
		bounds.right = point.x + width;
		bounds.top = point.y;
		bounds.bottom = (short)(i * height) + point.y;
		list->bounds = bounds;
	}

	if (remove_extra)
	{
		while (item)
		{
			c_ui_widget *next = item->next;

			list_remove_item(list, item);
			item = next;
		}
	}
}

// @retail 0x24c166
void list_detach_children(c_ui_item_list *list)
{
	c_ui_widget *item;

	while ((item = list->child) != 0)
	{
		list_remove_item(list, item);
	}
}

// @retail 0x24c3f8
bool c_ui_item_list::focus_is_on_item(c_ui_widget *item)
{
	return get_focused_item() == item;
}

/* With no focused row, every child counts as preceding the focus. */
// @retail 0x24c40b
bool list_item_is_before_focus(c_ui_item_list *list, c_ui_widget *item)
{
	bool result = false;

	if (!list->focus_is_on_item(item))
	{
		c_ui_widget *widget = list->child;
		c_ui_widget *focused = list->get_focused_item();

		for (; widget; widget = widget->next)
		{
			if (widget == focused)
			{
				break;
			}
			result = widget == item;
			if (result)
			{
				break;
			}
		}
	}
	return result;
}

/* Focus handlers receive a pointer to a temporary copy of the item's datum index.
   Empty rows send no notification. */
// @retail 0x24c610
void list_notify_focus(void *item, c_widget *widget)
{
	c_ui_item_list *list = (c_ui_item_list *)widget;

	if (item)
	{
		long datum = list_item((c_ui_widget *)item)->datum_index;

		if (datum != NONE)
		{
			delegate_broadcast_argument((s_list_head *)&list->focus_handlers, (long)&datum);
		}
	}
}

/* The up arrow appears when a record precedes the first visible row. */
// @retail 0x24c63e
bool list_has_items_above(c_widget *widget)
{
	c_ui_item_list *list = (c_ui_item_list *)widget;
	c_ui_widget *first = list->child;
	bool result = false;

	if (first && list->data)
	{
		long datum = list_item(first)->datum_index;

		if (datum != NONE && record_pool_previous_used(list->data, datum) != NONE)
		{
			result = true;
		}
		else
		{
			result = false;
		}
	}
	return result;
}

/* The down arrow needs a record after the last row. An empty last row hides it. */
// @retail 0x24c676
bool list_has_items_below(c_widget *widget)
{
	c_ui_item_list *list = (c_ui_item_list *)widget;
	bool result = false;

	if (list->child && list->data)
	{
		s_record_pool *pool = list->data;
		c_ui_widget *last = list->child;

		while (last->next)
		{
			last = last->next;
		}

		long datum = list_item(last)->datum_index;

		if (datum != NONE && record_pool_next_used(pool, datum) != NONE)
		{
			result = true;
		}
		else
		{
			result = false;
		}
	}
	return result;
}
