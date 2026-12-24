#ifndef HAVOK_EVENT_LISTENERS_H
#define HAVOK_EVENT_LISTENERS_H
// Havok (third-party physics library): an object holding four arrays of
// listeners. Each event goes to every listener of one array, last first;
// listeners may remove themselves while it does (leaving a null entry), and
// the null entries are squeezed out afterwards.

struct s_havok_contact_event_header
{
	char contact_payload[0x10];
	void *world;
};

class c_havok_world_event_listener
{
public:
	virtual void slot0(void *event) = 0;
	virtual void slot1(void *event) = 0;
	virtual void slot2(void *event) = 0;
	virtual void slot3(void *event) = 0;
};

struct s_havok_event_listener_array
{
	c_havok_world_event_listener **data;
	int size;
	int capacity;
};

struct s_havok_event_listener_groups
{
	char unknown0[0x3c];
	s_havok_event_listener_array action_listeners;
	s_havok_event_listener_array entity_listeners;
	s_havok_event_listener_array volume_listeners;
	s_havok_event_listener_array constraint_or_contact_listeners;
};

// sends the event to one slot of every listener in the array, last first,
// then squeezes out the listeners that removed themselves
#define LISTENER_WORLD_315D20_SEND(array, slot, event) \
	{ \
		for (int i = (array).size - 1; i >= 0; i--) \
		{ \
			c_havok_world_event_listener *listener = (array).data[i]; \
			if (listener) \
			{ \
				listener->slot(event); \
			} \
		} \
		for (int k = (array).size - 1; k >= 0; k--) \
		{ \
			if ((array).data[k] == 0) \
			{ \
				(array).size--; \
				for (int j = k; j < (array).size; j++) \
				{ \
					(array).data[j] = (array).data[j + 1]; \
				} \
			} \
		} \
	}

#endif
