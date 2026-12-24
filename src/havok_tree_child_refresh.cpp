// @flags /O2 /GL- /GX
// Havok (third-party physics library): bringing the objects kept for a
// wrapped collection's children up to date, with the two sides the other way
// round: a new object for each newly accepted child, the kept object told
// about each child still accepted, and the object of each child no longer
// accepted let go and replaced by the empty one. Then sorting keys, and the
// array of 12-byte elements whose storage comes from the stack area.
#include "havok_bounded_pair_agent.h"
#include "havok_tree_agent_filter.h"

// Creates, updates or releases each child agent according to the current collision filter.
// @retail 0x2e9210
void c_havok_bounded_pair_agent::havok_tree_agent_update_filter(s_havok_tree_type_view **other, s_havok_tree_body_view const *description, s_havok_tree_filter_context const *context)
{
	s_havok_tree_child_buffer buffer;
	s_havok_tree_child_body child;
	s_havok_tree_child_collection const *shape = (s_havok_tree_child_collection const *)description->shape->inner;
	for (long i = 0; i < elements.size; i++)
	{
		s_havok_tree_type_view const *element_part = shape->child(elements.data[i].key, &buffer);
		child.parent = description;
		child.placement = description->placement;
		child.index = elements.data[i].key;
		child.key = (long)element_part;
		if (context->filter->accept(context, other, description, shape, elements.data[i].key).value)
		{
			s_havok_tree_child_agent *agent = (s_havok_tree_child_agent *)elements.data[i].agent;
			if ((s_havok_empty_agent_storage *)agent == havok_get_empty_pair_agent())
			{
				long arg_3 = value;
				s_havok_tree_agent_dispatcher *table = context->dispatcher;
				long first = (*other)->type();
				long second = ((s_havok_tree_type_view *)child.key)->type();
				s_havok_tree_child_factory handler = table->handlers[first][second];
				s_havok_child_agent_entry *destination = &elements.data[i];
				destination->agent = handler(other, &child, context, arg_3);
			}
			else
			{
				agent->refresh(other, &child, context);
			}
		}
		else
		{
			s_havok_tree_child_agent *agent = (s_havok_tree_child_agent *)elements.data[i].agent;
			if ((s_havok_empty_agent_storage *)agent != havok_get_empty_pair_agent())
			{
				agent->release();
				s_havok_child_agent_entry *destination = &elements.data[i];
				destination->agent = (long)havok_get_empty_pair_agent();
			}
		}
	}
}

// Sorts a range of child keys from low to high.
// @retail 0x2e9360
void __cdecl havok_child_keys_sort_range(unsigned long *keys, int low, int high, s_havok_child_key_order order)
{
	int j = high;
	int i = low;
	unsigned long pivot = keys[(low + high) >> 1];
	do
	{
		while (keys[i] < pivot)
		{
			i++;
		}
		while (pivot < keys[j])
		{
			j--;
		}
		if (j >= i)
		{
			if (j != i)
			{
				__declspec(align(16)) unsigned long swap = keys[j];
				keys[j] = keys[i];
				keys[i] = swap;
			}
			j--;
			i++;
		}
	} while (i <= j);
	if (low < j)
	{
		havok_child_keys_sort_range(keys, low, j, order);
	}
	if (i < high)
	{
		havok_child_keys_sort_range(keys, i, high, order);
	}
}

// a block from the top of the allocator's stack area, or from its slot 9 when
// the area is too small
inline void *havok_stack_area_allocate(long size)
{
	c_havok_memory_allocator *memory = g_havok_block_allocator;
	long free = memory->stack_free;
	if (size > free)
	{
		return memory->allocate_stack_overflow(size);
	}
	char *block = memory->stack_cursor;
	memory->stack_cursor = block + size;
	memory->stack_free = free - size;
	return block;
}

// Reserves temporary space for child agent entries on the allocator stack and returns it on destruction.
// @retail 0x2e93e0
s_havok_stack_child_agents::s_havok_stack_child_agents(long capacity)
{
	void *block = havok_stack_area_allocate((capacity * sizeof(s_havok_child_agent_entry) + 15) & ~15);
	data = (s_havok_child_agent_entry *)block;
	capacity_and_flags = capacity | 0x80000000;
	stack_block = (s_havok_child_agent_entry *)block;
	stack_capacity = capacity;
}

// Reserves temporary space for child agent entries on the allocator stack and returns it on destruction.
// @retail 0x2e9480
s_havok_stack_child_agents::~s_havok_stack_child_agents()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_havok_child_agent_entry) + 15) & ~15);
}
