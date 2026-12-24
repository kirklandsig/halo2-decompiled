// @flags /O2 /GL-
// The world queues pairs of entities whose simulation islands need to merge.

struct s_havok_island_overflow_state;
void __cdecl havok_island_merge_begin_tracking(void *context);
void __cdecl havok_island_merge_end_tracking(s_havok_island_overflow_state *state);

struct s_havok_merge_entity
{
	char unknown0[0x44];
	void *island;
};

struct s_havok_queued_entity_pair
{
	s_havok_merge_entity *a;
	s_havok_merge_entity *b;
};

class c_havok_island_merger
{
public:
	char unknown0[0x20];
	s_havok_queued_entity_pair *pending;
	int pending_count;

	void *havok_world_merge_islands(void *island, void *other);
	void havok_world_flush_island_merges();
};

// An earlier merge may already have joined the pair. If a merge changes the amount of overflow
// memory in use, the world marks the first island for recovery.
// @retail 0x30f6b0
void c_havok_island_merger::havok_world_flush_island_merges()
{
	for (int i = 0; i < pending_count; i++)
	{
		s_havok_queued_entity_pair *pair = &pending[i];
		void *island = pair->a->island;
		void *other = pair->b->island;
		if (island != other)
		{
			havok_island_merge_begin_tracking(island);
			havok_world_merge_islands(island, other);
			havok_island_merge_end_tracking((s_havok_island_overflow_state *)island);
		}
	}
	pending_count = 0;
}
