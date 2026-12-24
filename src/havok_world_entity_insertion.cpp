// @flags /O2 /GL-
// Havok (third-party physics library): an owner taking in a member: the member
// gets the next id (counting down for fixed members, up for the others), joins
// a group and is entered into the pair finder with the owner locked, gains a
// reference, and listeners hear of it.

class hkEntity;
struct s_havok_event_listener_groups;

void __cdecl havok_world_notify_entity_inserted(s_havok_event_listener_groups *world, void *event);

struct s_havok_world_entity
{
	char unknown0[6];
	unsigned short reference_count;
	char unknown8[0x20 - 0x8];
	long id;
	char unknown24[0x40 - 0x24];
	bool fixed;
};

class c_havok_entity_inserter
{
public:
	void havok_world_assign_entity_island(s_havok_world_entity *member);
	void havok_broadphase_insert_entity(s_havok_world_entity *member);
};

// the owner's lock and its two id counters
struct s_havok_world_id_counters
{
	char unknown0[0x12c];
	char locked;
	char unknown12d[0x130 - 0x12d];
	long next_id;
	long next_fixed_id;
};

// the owner, as the game's callers declare it
class hkWorld
{
public:
	hkEntity *entity_world_insert(hkEntity *entity);
};

// returns the entity it inserted
// @retail 0x30f2d0
hkEntity *hkWorld::entity_world_insert(hkEntity *entity)
{
	s_havok_world_id_counters *owner = (s_havok_world_id_counters *)this;
	s_havok_world_entity *member = (s_havok_world_entity *)entity;
	long was_locked = owner->locked;
	owner->locked = 1;
	long id;
	if (member->fixed)
	{
		id = owner->next_fixed_id--;
	}
	else
	{
		id = owner->next_id++;
	}
	member->id = id;
	((c_havok_entity_inserter *)this)->havok_world_assign_entity_island(member);
	((c_havok_entity_inserter *)this)->havok_broadphase_insert_entity(member);
	owner->locked = (char)was_locked;
	member->reference_count++;
	havok_world_notify_entity_inserted((s_havok_event_listener_groups *)this, member);
	return entity;
}
