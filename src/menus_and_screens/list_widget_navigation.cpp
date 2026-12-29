// @flags /O1 /arch:SSE /Gr
/* A menu list lays out its rows and reuses their widgets as the player scrolls through the records.
   The selection can move to another widget or stay in place while the records move.
   A row keeps the datum of its record: the slot in the list's pool in the low 16 bits and above it the salt, which
   tells the successive records of a slot apart.
   Start at list_move_selection for scrolling or list_layout_items for row placement.
   The widget helpers count children and find a child by its position in the list.
   Functions that take a c_widget expect a menu list and cast it to c_ui_item_list. c_widget is a second view of
   such a list (ui_widget_base.h). */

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
	k_arrow_flash_updates = 5    /* The arrow stays opaque for this many updates with more records in that direction.
	                                Even a blocked move starts the timer. */
};

typedef long (__stdcall *datum_step_proc)(s_record_pool *pool, long datum_index);

/* Returns a child of the list as a row. The cast assumes the child is a list entry regardless of its type. The unused
   read of the type matches the original's code. */
static inline c_ui_list_entry *list_item(c_ui_widget *widget)
{
	volatile long type = widget->type;
	return (c_ui_list_entry *)widget;
}

/* Fills the rows with the occupied records in pool order. Extra rows stay empty. */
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

/* Returns the definition of the list, the first one in the current screen pane, or null if the pane has no lists. */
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

/* Returns the index of the list's skin, which supplies its scroll arrows and row animations. */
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

/* Returns the item animation selected by an e_list_row_animation index from the list's skin.
   A list without a definition uses the default skin. */
// @retail 0x24bd3b
void *c_ui_item_list::get_item_animation(long index)
{
	s_list_definition *definition = get_list_definition();
	s_list_skin *skin;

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

/* Returns the number of children of a widget. */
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

/* Returns the number of children without the empty rows. Children of other types count toward the total. */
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

/* Returns the record of a datum, or null for NONE or a list without a pool. The low 16 bits select the slot.
   This lookup skips the salt check, so an old datum gives the record that uses the slot now. */
// @retail 0x24c5f2
void *c_ui_item_list::get_record(long datum)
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

/* Returns the child at index, or null if there are fewer. */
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

/* Returns the row with the focus, or null. An item also counts as focused when one of its descendants has focus. */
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

/* Returns the datum of the focused row, or NONE without one. */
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

/* Returns the row that shows a record, or null. */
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

/* Returns the next record, and after the last the first. This and datum_previous_wrapping return NONE if wrapping
   would select the same record again. */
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

/* Returns the previous record, and before the first the last. To find the last one it scans forward to the last
   occupied slot. */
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

/* Returns the next record without wrapping. This and datum_previous stop at NONE so the remaining widgets stay
   empty. */
// @retail 0x24c71e
long __stdcall datum_next(s_record_pool *pool, long datum_index)
{
	if (pool && datum_index != NONE)
	{
		return record_pool_next_used(pool, datum_index);
	}
	return NONE;
}

/* Returns the previous record without wrapping. */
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

/* Returns the row above for a negative step, otherwise the row below. */
static inline c_ui_widget *list_item_step(c_ui_widget *item, long step)
{
	return step >= 0 ? item->next : item->previous;
}

/* Moves the selection up for a negative direction and down otherwise. Focus moves to the neighboring row
   if it has a record. At the ends of the pool, can_wrap_focus lets focus jump from the last filled row
   to the first or back. At a widget boundary, records can scroll under the focused row. The wraps flag
   lets them cycle past the ends of the pool. An empty neighboring row can block scrolling. */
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
   widget keeps its place. With notify_screen set, the screen also selects and rebuilds the pane that belongs to the
   focused record, unless the focused datum is NONE. */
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

/* Selects the record in a pool slot. The list looks up its full datum index first. */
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

/* Sets the row's label at text_index to the screen string for the first table entry that matches the record's
   s_list_item_record::item. Returns true on a match. A missing entry leaves the label unchanged. */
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
			s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(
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

/* Removes a row from the list. The remaining rows then start again from the first records in the pool.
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

/* Creates the contents of the rows and stacks them by the height of each row's children. With remove_extra set, the
   list drops widgets beyond the defined row count or all widgets if there is no definition. */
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
		// The skin is one record with two types. s_list_skin names its first part, the arrows and row animations.
		// s_widget_group_definition names the rest, the contents of a row.
		s_widget_group_definition *skin = (s_widget_group_definition *)ui_definition_get_skin(definition->skin_index);
		short_point2d point;
		s_widget_bounds bounds;
		long i;

		// The adjacent x and y fields give the first row's position as a single point.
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

/* Removes all rows from the list. */
// @retail 0x24c166
void list_detach_children(c_ui_item_list *list)
{
	c_ui_widget *item;

	while ((item = list->child) != 0)
	{
		list_remove_item(list, item);
	}
}

/* Returns whether the item is the focused row. */
// @retail 0x24c3f8
bool c_ui_item_list::focus_is_on_item(c_ui_widget *item)
{
	return get_focused_item() == item;
}

/* Returns whether the item comes before the focused row. With no focused row, every child does. */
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

/* Tells the focus handlers which row has the focus. They receive a pointer to a temporary copy of its datum index.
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
			delegate_broadcast_argument(&list->focus_handlers, (long)&datum);
		}
	}
}

/* Returns whether a record precedes the first visible row, which is when the up arrow appears. */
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

/* Returns whether a record follows the last row, which is when the down arrow appears. An empty last row hides it. */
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
