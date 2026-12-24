// @flags /O1 /arch:SSE /Gr
/* LIST_WIDGET_NAVIGATION.CPP: a list's item widgets and the data they show: which
   item is focused, and moving the selection to a datum */

#include "base_definitions.h"
#include "data_array.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"

long record_pool_previous_used(s_record_pool *data, long datum_index);

typedef long (__stdcall *datum_step_proc)(s_record_pool *data, long datum_index);

/* a list's items are list item widgets; retail reads the widget's type
   (a check whose read survived) wherever it treats a child as one */
static inline c_ui_list_entry *list_item(c_ui_widget *widget)
{
	volatile long type = widget->type;
	return (c_ui_list_entry *)widget;
}

/* gives the list's items the list's data in order */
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

/* the list's definition in its screen's current pane */
// @retail 0x24bbf3
s_list_definition *c_ui_item_list::particle_system_lookup_source_block()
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
	s_list_definition *definition = particle_system_lookup_source_block();

	if (definition)
	{
		return definition->skin_index;
	}
	return 0;
}

/* an item animation of the list's skin (16 bytes each) */
// @retail 0x24bd3b
void *c_ui_item_list::get_item_animation(long index)
{
	s_list_definition *definition = particle_system_lookup_source_block();
	s_sprite_placement *skin;

	if (definition)
	{
		skin = ui_definition_get_skin(definition->skin_index);
	}
	else
	{
		skin = ui_definition_get_skin(0);
	}
	return skin->item_animations + index * 16;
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

/* the list's children, less the items that show no datum */
// @retail 0x24c187
long c_ui_item_list::count_filled_items()
{
	long count = 0;

	for (c_ui_widget *widget = child; widget; widget = widget->next)
	{
		switch (widget->type)
		{
		case 2:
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

/* a datum of the list's data */
// @retail 0x24c5f2
void *c_ui_item_list::list_widget_get_datum(long datum)
{
	void *result;
	if (data && datum != NONE)
	{
		result = data->data + (datum & 0xffff) * data->size;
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

// @retail 0x24bae6
c_ui_widget *c_ui_item_list::get_focused_item()
{
	c_ui_widget *widget;

	for (widget = child; widget; widget = widget->next)
	{
		if (widget->is_in_window())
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

/* the steps between the data of a list's items: with or without wrapping */

// @retail 0x24c6b7
long __stdcall datum_next_wrapping(s_record_pool *data, long datum_index)
{
	long result;

	if (data)
	{
		result = record_pool_next_used(data, datum_index);
		if (result != NONE)
		{
			return result;
		}
		result = record_pool_next_used(data, NONE);
		if (result != datum_index)
		{
			return result;
		}
	}
	return NONE;
}

// @retail 0x24c6e2
long __stdcall datum_previous_wrapping(s_record_pool *data, long datum_index)
{
	long result;

	if (data)
	{
		result = record_pool_previous_used(data, datum_index);
		if (result == NONE)
		{
			long index = result;
			while ((index = record_pool_next_used(data, index)) != NONE)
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

// @retail 0x24c71e
long __stdcall datum_next(s_record_pool *data, long datum_index)
{
	if (data && datum_index != NONE)
	{
		return record_pool_next_used(data, datum_index);
	}
	return NONE;
}

// @retail 0x24c73e
long __stdcall datum_previous(s_record_pool *data, long datum_index)
{
	long result = NONE;

	if (data && datum_index != NONE)
	{
		result = record_pool_previous_used(data, datum_index);
	}
	return result;
}

long data_last_index(s_record_pool *data);
void ui_play_sound(long sound);

/* the item next to this one in the step's direction */
static inline c_ui_widget *list_item_step(c_ui_widget *item, long step)
{
	return step >= 0 ? item->next : item->previous;
}

/* moves the list's focus one item in the direction; at either end the data
   scrolls through the items instead (or wraps to the other end) */
// @retail 0x24c1c5
void list_move_selection(c_widget *widget, char direction)
{
	c_ui_item_list *list = (c_ui_item_list *)widget;
	c_ui_widget *focused = list->get_focused_item();

	if (focused)
	{
		long old_datum = list->get_focused_datum();
		bool moved = false;
		bool blocked = false;
		long step = direction ? (direction >= 0 ? 1 : -1) : 0;

		if (step >= 0)
		{
			c_ui_widget *next = focused->next;

			if (next)
			{
				if (next->type == 2 && !((c_ui_list_entry *)next)->v17())
				{
					if (list->can_wrap_focus)
					{
						focused = list->child;
						if (((c_ui_list_entry *)focused)->v17())
						{
							list->v7(focused);
							moved = true;
						}
					}
					else
					{
						blocked = true;
					}
				}
				else
				{
					list->v7(list_item_step(focused, step));
					moved = true;
				}
			}
			else
			{
				long datum = list->get_focused_datum();

				if (datum != NONE && record_pool_next_used(list->data, datum) == NONE && list->can_wrap_focus)
				{
					focused = list->child;
					list->v7(focused);
					list_assign_initial_records(widget);
					moved = true;
				}
			}
			list->up_arrow_flash_ticks = 0;
			list->down_arrow_flash_ticks = 5;
		}
		else
		{
			c_ui_widget *previous = focused->previous;

			if (previous)
			{
				if (previous->type == 2 && !((c_ui_list_entry *)previous)->v17())
				{
					blocked = true;
				}
				else
				{
					list->v7(list_item_step(focused, step));
					moved = true;
				}
			}
			else
			{
				long datum = list->get_focused_datum();

				if (datum != NONE && record_pool_previous_used(list->data, datum) == NONE && list->can_wrap_focus)
				{
					long count = list->count_filled_items();

					if (count > 0)
					{
						focused = list->get_child(count - 1);
						list->v7(focused);
						datum = data_last_index(list->data);
						if (datum != NONE)
						{
							do
							{
								if (!focused) break;
								c_ui_widget *previous = focused->previous;
								((c_ui_list_entry *)focused)->datum_index = datum;
								focused = previous;
								datum = record_pool_previous_used(list->data, datum);
							} while (datum != NONE);
						}
						moved = true;
					}
				}
			}
			list->down_arrow_flash_ticks = 0;
			list->up_arrow_flash_ticks = 5;
		}
		if (!moved && !blocked)
		{
			datum_step_proc step_proc;

			if (list->wraps)
			{
				step_proc = step >= 0 ? datum_next_wrapping : datum_previous_wrapping;
			}
			else
			{
				step_proc = step >= 0 ? datum_next : datum_previous;
			}
			bool at_end = list->wraps ? false : step_proc(list->data, list_item(focused)->datum_index) == NONE;

			if (!at_end)
			{
				for (c_ui_widget *item = list->child; item; item = item->next)
				{
					c_ui_list_entry *entry = list_item(item);
					entry->datum_index = step_proc(list->data, entry->datum_index);
				}
			}
		}
		c_ui_widget *selected = list->get_focused_item();

		list_notify_focus(selected, widget);
		{
			long datum = list->get_focused_datum();

			if (datum != NONE && datum != old_datum)
			{
				ui_play_sound(0);
			}
		}
	}
}

/* shows the data around the datum in the items around the focused one */
// @retail 0x24c461
void c_ui_item_list::assign_items(long datum)
{
	c_ui_widget *focused = get_focused_item();
	datum_step_proc next = wraps ? datum_next_wrapping : datum_next;
	datum_step_proc previous = wraps ? datum_previous_wrapping : datum_previous;

	if (focused)
	{
		c_ui_widget *widget;
		long value;

		list_item(focused)->datum_index = datum;
		value = datum;
		for (widget = focused->next; value = next(data, value), widget; widget = widget->next)
		{
			list_item(widget)->datum_index = value;
		}
		value = datum;
		for (widget = focused->previous; value = previous(data, value), widget; widget = widget->previous)
		{
			list_item(widget)->datum_index = value;
		}

		if (notify_screen)
		{
			c_ui_screen *screen = get_screen();
			if (screen)
			{
				long focused_datum = get_focused_datum();
				if (focused_datum != NONE)
				{
					/* 0x230427 reads the datum's low word */
					screen->select_pane((short *)&focused_datum);
				}
			}
		}
	}
}

// @retail 0x24c515
void c_ui_item_list::select_datum(long datum)
{
	c_ui_widget *item = find_item(datum);

	if (!item)
	{
		long count = child_count();
		s_record_pool *items = data;
		long datum_count = items ? items->actual_count : 0;

		if (datum_count <= count)
		{
			return;
		}

		long datum_index = record_pool_next_used(items, NONE);
		long index = 0;
		for (; datum_index != NONE; datum_index = record_pool_next_used(items, datum_index), index++)
		{
			if (datum_index == datum)
			{
				item = get_child(index <= count - 1 ? index : count - 1);
				break;
			}
		}
		if (!item)
		{
			return;
		}
	}
	v7(item);
	assign_items(datum);
}

// @retail 0x24c591
void c_ui_item_list::select_item(short item)
{
	s_record_pool *items = data;
	long datum_index;

	for (datum_index = record_pool_next_used(items, NONE); datum_index != NONE; datum_index = record_pool_next_used(items, datum_index))
	{
		if ((datum_index & 0xffff) == item)
		{
			break;
		}
	}
	if (datum_index != NONE)
	{
		select_datum(datum_index);
	}
}

/* shows the text of the item's datum, looked up in a table of texts */
// @retail 0x24c75c
bool list_item_set_table_text(c_ui_item_list *list, c_ui_widget *item, s_list_item_text *table, long text_index, long count)
{
	bool result = false;

	if (item)
	{
		c_label_widget_base *text = (c_label_widget_base *)item->find_text(text_index);
		if (text)
		{
			s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(list->data, ((c_ui_list_entry *)item)->datum_index);
			if (datum)
			{
				short value = datum->item;
				for (long i = 0; i < count; i++)
				{
					if (table[i].item == value)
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

struct s_widget_group_definition;
void widget_group_build_children(c_ui_widget *widget, s_widget_group_definition *group, s_widget_point *point);
void widget_get_child_bounds(c_ui_widget *widget, s_widget_bounds *bounds);

/* takes an item out of the list, focusing its neighbour */
// @retail 0x24c102
void list_remove_item(c_ui_item_list *list, c_ui_widget *item)
{
	c_ui_widget *previous = item->previous;
	c_ui_widget *next = item->next;

	list->remove_child(item);
	list_assign_initial_records((c_widget *)list);
	if (item->is_in_window())
	{
		if (next)
		{
			list->v7(next);
			list_notify_focus(next, (c_widget *)list);
		}
		else if (previous)
		{
			list->v7(previous);
			list_notify_focus(previous, (c_widget *)list);
		}
		else
		{
			list->parent->v7(list);
		}
	}
}

/* lays the list's items out as its definition and skin describe; the items
   past the definition's count are removed when asked */
// @retail 0x24bc12
void list_layout_items(c_ui_item_list *list, bool remove_extra)
{
	s_list_definition *definition;
	c_ui_widget *item;

	list->v17();
	definition = list->particle_system_lookup_source_block();
	item = list->child;
	list->can_wrap_focus = (bool)(definition ? (definition->flags & 1) : 0);
	list->animation_index = definition ? definition->animation_index - 1 : 0;
	list->animation_delay_time = definition ? definition->intro_delay : 0;
	if (definition)
	{
		short width = 0;
		short height = 0;
		s_widget_group_definition *skin = (s_widget_group_definition *)ui_definition_get_skin(definition->skin_index);
		s_widget_point point;
		s_widget_bounds bounds;
		long i;

		point = *(s_widget_point const *)&definition->x;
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

/* takes every item out of the list */
// @retail 0x24c166
void list_detach_children(c_ui_item_list *list)
{
	c_ui_widget *item;

	while ((item = list->child) != 0)
	{
		list_remove_item(list, item);
	}
}

/* whether the item is the focused one */
// @retail 0x24c3f8
bool c_ui_item_list::v21(c_ui_widget *item)
{
	return get_focused_item() == item;
}

/* whether the item comes before the focused item */
// @retail 0x24c40b
bool list_item_is_before_focus(c_ui_item_list *list, c_ui_widget *item)
{
	bool result = false;

	if (!list->v21(item))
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

struct s_item_list;
void delegate_broadcast_argument(s_item_list *list, long a);

/* tells the list's focus handlers which datum the item shows */
// @retail 0x24c610
void list_notify_focus(void *item, c_widget *widget)
{
	c_ui_item_list *list = (c_ui_item_list *)widget;

	if (item)
	{
		long datum = list_item((c_ui_widget *)item)->datum_index;

		if (datum != NONE)
		{
			delegate_broadcast_argument((s_item_list *)&list->focus_handlers, (long)&datum);
		}
	}
}

/* whether the list's data has a datum before its first item's */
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

/* whether the list's data has a datum after its last item's */
// @retail 0x24c676
bool list_has_items_below(c_widget *widget)
{
	c_ui_item_list *list = (c_ui_item_list *)widget;
	bool result = false;

	if (list->child && list->data)
	{
		s_record_pool *data = list->data;
		c_ui_widget *last = list->child;

		while (last->next)
		{
			last = last->next;
		}

		long datum = list_item(last)->datum_index;

		if (datum != NONE && record_pool_next_used(data, datum) != NONE)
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
