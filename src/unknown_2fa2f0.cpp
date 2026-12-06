// @flags /O2 /GL- /GX
// Havok (third-party physics library): a query against a container's parts
// that welds their contacts: each part's convex contact is gathered, the
// contacts are taken closest first, and a contact's surface hides the
// contacts behind it; each part's kept points are then brought up to date.
#include "stack_array_storage.h"
#include "welded_contact_entries.h"
#include "pair_agents_2eab70.h"
#include "child_query_2f9950.h"
#include "reference_counted_2d88a0.h"
#include "timer_mark_2ebc80.h"
#include <xmmintrin.h>

// a mark in the timing stream, when there is room for it
__forceinline void timer_add_2fa2f0(char const *label)
{
	timer_mark_2ebc80 *mark = (timer_mark_2ebc80 *)g_480154;
	bool const room = (char *)mark < g_480158;
	if (room)
	{
		mark->label = label;
		unsigned long time;
		__asm
		{
			rdtsc
			mov time, eax
		}
		mark->time = time;
		g_480154 = (char *)(mark + 1);
	}
}

// three axes and a position
struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

// where a body sits: two vectors, then its transform
struct placement_2fa2f0
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

// a vector, copied a lane group at a time (its assignment returns nothing),
// with its lanes as floats; it can be a direction turned back by a
// transform's axes (src/unknown_2da610.cpp)
struct vector_2da6e0
{
	__m128 value;

	vector_2da6e0() {}
	vector_2da6e0(vector_2da6e0 const &other) : value(other.value) {}
	void operator=(vector_2da6e0 const &other)
	{
		value = other.value;
	}
	float &operator()(int index)
	{
		return value.m128_f32[index];
	}
	void inverse_rotate(const c_query_transform *matrix, const __m128 *direction);
};

// a shape: its kind, and for a container, its parts; a shape that wraps
// another holds it in its fourth word
class shape_2fa2f0
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long kind() const { return 0; }
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void slot_12() {}
	// a container's part, built in the buffer given when it must be
	virtual shape_2fa2f0 const *part(long key, char *buffer) const { return 0; }

	char unknown4[8];
	shape_2fa2f0 const *child;
};

// one side of a query: a shape, a key, where it sits, and its parent side
struct body_2fa2f0
{
	shape_2fa2f0 const *shape;
	long key;
	placement_2fa2f0 const *placement;
	body_2fa2f0 const *parent;

	body_2fa2f0() {}
	void set_shape(shape_2fa2f0 const *shape_, long key_)
	{
		shape = shape_;
		key = key_;
	}
};

// whether a dispatcher's table has a convex handler for a pair of kinds
// (src/unknown_2daec0.cpp)
struct result_2f98a0
{
	char value;

	result_2f98a0(bool value_) : value((char)value_) {}
};

struct dispatcher_2f98a0;
typedef result_2f98a0 (__cdecl *pair_test_2daf00)(dispatcher_2f98a0 const *dispatcher, long first, long second);
extern pair_test_2daf00 g_461f0c;

struct limits_2f97e0;

struct input_2fa2f0
{
	dispatcher_2f98a0 const *dispatcher;
	long field_4;
	float tolerance;
	limits_2f97e0 const *limits;
};

// a part's contact as its agent finds it
struct contact_2fa2f0
{
	vector_2da6e0 field_0;
	vector_2da6e0 field_10;
	float field_20;
	float field_24;
	vector_2da6e0 field_30;
	vector_2da6e0 field_40;
};

// a ray: a point and a direction (src/unknown_2fa0d0.cpp)
struct ray_2f97e0
{
	__m128 start;
	__m128 direction;
};

struct surface_2f97e0
{
	vector_2da6e0 point;
	vector_2da6e0 direction;
};

class part_agent_2fa2f0;

// a part's contact as the welding keeps it: the contact, its surface in the
// container's frame, the part's agent, shape and key, whether it is a
// surface that hides others, and whether it was found
struct entry_2fa0d0
{
	contact_2fa2f0 contact;
	surface_2f97e0 surface;
	part_agent_2fa2f0 *agent;
	shape_2fa2f0 const *shape;
	long key;
	char state;
	char found;
};

struct entries_2fa0d0
{
	entry_2fa0d0 *data;
};

class ray_test_2f97e0
{
public:
	int function_2fa0d0(ray_2f97e0 const *ray, entries_2fa0d0 *entries, int first, int end, limits_2f97e0 const *limits);
};

typedef char assert_welded_contact_entry[sizeof(entry_2fa0d0) == 0x80 ? 1 : -1];


// a kept point of a pair: its points in the two bodies' frames and the normal
// (src/unknown_302eb0.cpp)
struct kept_point_2fa2f0
{
	__m128 first;
	__m128 second;
	__m128 normal;
};

// whether a part's agent found a contact: the flag in the first of the
// answer's four bytes (the caller keeps a four-byte cell for it)
struct found_2fa2f0
{
	char value;
	char unknown1[3];

	found_2fa2f0(bool value_) : value((char)value_) {}
};

// the agent kept for a part: its kind, and the points it keeps
class part_agent_2fa2f0
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4(void const *a, void const *b, void const *input, void *collector) {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual found_2fa2f0 slot_8(void const *a, void const *b, void const *input, contact_2fa2f0 *contact) { return false; }

	char unknown4[0x11];
	char kind;
	char unknown16[2];
	int count;
	char unknown1c[0x14];
	// up to four kept points, the first at 0x30
	char points[4 * sizeof(kept_point_2fa2f0)];
};

struct agent_entry_2fa2f0
{
	long key;
	long field_4;
	part_agent_2fa2f0 *agent;
};

class owner_302a10;

// the agents of the parts: an array, and its size
struct agent_entries_2fa2f0
{
	agent_entry_2fa2f0 *data;
	long size;
	long capacity_and_flags;

	long count() const { return size; }
};

class agents_2fa2f0
{
public:
	char unknown0[8];
	owner_302a10 *owner;
	agent_entries_2fa2f0 entries;
};

// the agent that stands for none (src/unknown_301a40.cpp)
struct object_4805a4;
object_4805a4 *__cdecl function_301a40();

struct candidate_302c70;
struct point_302a10;
struct body_302eb0;
struct input_302eb0;
struct contact_302eb0;
struct world_contacts_302eb0;
class id_owner_302eb0;

void __cdecl function_302c70(void const *a, void const *b, void const *input, candidate_302c70 const *candidate, owner_302a10 *owner, point_302a10 *points, int *count);
void __cdecl function_302eb0(body_302eb0 const *a, body_302eb0 const *b, input_302eb0 const *input, float minimum,
	contact_302eb0 *contacts, int *count, world_contacts_302eb0 **out_list, id_owner_302eb0 *ids);

inline void swap_2fa2f0(entry_2fa0d0 &first, entry_2fa0d0 &second)
{
	entry_2fa0d0 const held = first;
	first = second;
	second = held;
}

// @retail 0x2fa2f0
void class_2fa2f0::function_2fa2f0(void const *a_, void const *b_, void const *input_, void *collector)
{
	timer_add_2fa2f0("TtConvexWelder");
	body_2fa2f0 const *a = (body_2fa2f0 const *)a_;
	body_2fa2f0 const *b = (body_2fa2f0 const *)b_;
	input_2fa2f0 const *input = (input_2fa2f0 const *)input_;
	agents_2fa2f0 *agents = (agents_2fa2f0 *)this;
	body_2ea940 container_side((body_2ea940 const *)b, b->placement, (wrapper_2f9950 const *)b->shape);
	((class_2e96a0 *)this)->function_2e96a0(a, &container_side, input, function_2e90f0);
	welded_2fa2f0 welded;
	stack_array_2f9c10 buffers(agents->entries.count());
	buffers.size = agents->entries.count();

	// each part's contact through its agent, or the part passed on
	{
	body_2fa2f0 part;
	part.parent = b;
	part.placement = b->placement;
	shape_2fa2f0 const *container = (shape_2fa2f0 const *)container_side.shape;
	for (long i = 0; i < agents->entries.count(); i++)
	{
		agent_entry_2fa2f0 const *entry = &agents->entries.data[i];
		if ((object_4805a4 *)entry->agent == function_301a40())
		{
			continue;
		}
		shape_2fa2f0 const *shape = container->child->part(entry->key, buffers.data[i].bytes);
		part.set_shape(shape, entry->key);
		if (g_461f0c(input->dispatcher, a->shape->kind(), shape->kind()).value)
		{
			part_agent_2fa2f0 *agent = entry->agent;
			contact_2fa2f0 contact;
			found_2fa2f0 const found = agent->slot_8(a, &part, input, &contact);
			welded.function_2f9e80();
			welded.data[welded.size - 1].agent = agent;
			long const key = entry->key;
			welded.data[welded.size - 1].shape = shape;
			welded.data[welded.size - 1].key = key;
			welded.data[welded.size - 1].found = found.value;
			if (found.value)
			{
				welded.data[welded.size - 1].contact = contact;
				vector_2da6e0 direction;
				direction.inverse_rotate(&part.placement->transform, &contact.field_40.value);
				surface_2f97e0 *surface = &welded.data[welded.size - 1].surface;
				float const separation = contact.field_20;
				surface->point = contact.field_30;
				surface->direction = direction;
				surface->point(3) = separation;
				char const kind = agent->kind;
				welded.data[welded.size - 1].state = kind == 1 || kind == 2;
			}
		}
		else
		{
			entry->agent->slot_4(a, &part, input, collector);
		}
	}
	}

	// closest first; the contacts behind a closer one's surface are dropped
	// to the end
	long count = welded.size;
	for (long i = 0; i < count; i++)
	{
		entry_2fa0d0 *first = &welded.data[i];
		float closest_distance = first->contact.field_20;
		long closest = i;
		for (long j = i; j < count; j++)
		{
			if (welded.data[j].contact.field_20 < closest_distance)
			{
				closest_distance = welded.data[j].contact.field_20;
				closest = j;
			}
		}
		swap_2fa2f0(welded.data[closest], *first);
		surface_2f97e0 const *surface = &welded.data[i].surface;
		if (welded.data[i].found)
		{
			count = ((ray_test_2f97e0 *)this)->function_2fa0d0((ray_2f97e0 const *)surface,
				(entries_2fa0d0 *)&welded, i + 1, count, input->limits);
		}
	}

	// and those behind each part's kept points
	long const total = welded.size;
	for (long k = 0; k < total; k++)
	{
		part_agent_2fa2f0 *agent = welded.data[k].agent;
		kept_point_2fa2f0 const *point = (kept_point_2fa2f0 const *)agent->points;
		for (int remaining = agent->count; remaining > 0; remaining--)
		{
			float const distance = point->normal.m128_f32[3];
			ray_2f97e0 ray;
			ray.start = point->second;
			ray.start.m128_f32[3] = distance;
			vector_2da6e0 direction;
			direction.inverse_rotate(&b->placement->transform, &point->normal);
			ray.direction = direction.value;
			count = ((ray_test_2f97e0 *)this)->function_2fa0d0(&ray, (entries_2fa0d0 *)&welded, 0, count, input->limits);
			point++;
		}
	}

	// the contacts kept added to each part's points, and its points brought
	// up to date
	for (long k = 0; k < total; k++)
	{
		body_2fa2f0 part;
		part.parent = b;
		part.placement = b->placement;
		entry_2fa0d0 const *entry = &welded.data[k];
		part.set_shape(entry->shape, entry->key);
		part_agent_2fa2f0 *agent = entry->agent;
		if (k < count && entry->found)
		{
			function_302c70(a, &part, input, (candidate_302c70 const *)entry, agents->owner,
				(point_302a10 *)agent->points, &agent->count);
		}
		float const minimum = welded.data[k].contact.field_20 - 0.001f;
		function_302eb0((body_302eb0 const *)a, (body_302eb0 const *)&part, (input_302eb0 const *)input,
			minimum, (contact_302eb0 *)agent->points, &agent->count,
			(world_contacts_302eb0 **)collector, (id_owner_302eb0 *)agents->owner);
	}
	timer_add_2fa2f0("Et");
}
