// @flags /O2 /GL- /GX
// A change to the collision filter can enable or disable a child without changing which
// bounds overlap. The tree agent keeps the same keys and updates the agent for each one.
// When the agent rebuilds the list, it merges sorted keys into temporary storage.
#include "havok_bounded_pair_agent.h"
#include "havok_tree_agent_filter.h"
#include "havok_empty_agent_singleton.h"

// The tree agent creates agents for newly accepted children and refreshes those still accepted.
// Each new agent shares the pair's contact manager. Rejected children use the shared empty agent.
// @retail 0x2e9210
void c_havok_bounded_pair_agent::havok_tree_agent_update_filter(s_havok_tree_type_view **other, s_havok_tree_body_view const *tree_body, s_havok_tree_filter_context const *context)
{
	s_havok_tree_child_buffer buffer;
	s_havok_tree_child_body child;
	s_havok_tree_child_collection const *collection = (s_havok_tree_child_collection const *)tree_body->shape->inner;
	for (long i = 0; i < elements.size; i++)
	{
		s_havok_tree_type_view const *child_shape = collection->child(elements.data[i].key, &buffer);
		child.parent = tree_body;
		child.placement = tree_body->placement;
		child.key = elements.data[i].key;
		child.shape = (long)child_shape;
		if (context->filter->accept(context, other, tree_body, collection, elements.data[i].key).value)
		{
			s_havok_tree_child_agent *agent = (s_havok_tree_child_agent *)elements.data[i].agent;
			if ((s_havok_empty_agent_storage *)agent == havok_get_empty_pair_agent())
			{
				long child_contact_manager = contact_manager;
				s_havok_tree_agent_dispatcher *table = context->dispatcher;
				long other_type = (*other)->type();
				long child_type = ((s_havok_tree_type_view *)child.shape)->type();
				s_havok_tree_child_factory handler = table->handlers[other_type][child_type];
				s_havok_child_agent_entry *destination = &elements.data[i];
				destination->agent = handler(other, &child, context, child_contact_manager);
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

// The merge with the old agent list needs ascending keys. Both ends of the range are inclusive.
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

// If the stack has too little space, allocator slot 9 supplies an overflow block.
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

// The stack allocation rounds the space for 12-byte entries up to a multiple of 16 bytes.
// The high bit keeps the base array from freeing the stack block.
// @retail 0x2e93e0
s_havok_stack_child_agents::s_havok_stack_child_agents(long capacity)
{
	void *block = havok_stack_area_allocate((capacity * sizeof(s_havok_child_agent_entry) + 15) & ~15);
	data = (s_havok_child_agent_entry *)block;
	capacity_and_flags = capacity | 0x80000000;
	stack_block = (s_havok_child_agent_entry *)block;
	stack_capacity = capacity;
}

// The original block still belongs to the stack even if the array has grown into a larger block.
// @retail 0x2e9480
s_havok_stack_child_agents::~s_havok_stack_child_agents()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_havok_child_agent_entry) + 15) & ~15);
}
