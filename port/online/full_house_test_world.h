/* port: Records the map's objects for comparison across copies of a full
   house. full_house_test.cpp runs the test.
   Start at world_frame and world_ends for the records of vehicles, crates,
   loose weapons and grenades, scenery and machines such as a wheel or gate.
   full_house_plans_test.cpp checks the ground under a crate in a made-up world.
   full_house_test_switch.h uses world_object_at to find the gate switch.

   A session gives each such object a number that every copy knows it by
   (replication_entity_index, include/network/simulation/simulation_objects.h), so what two copies say
   of one can be laid side by side. Twice a second each copy writes down a line
   for each free one it knows by number (DIR/NAME-world, with -2, -3 and so on
   for later games): the shared clock, number, type, three values, and 0 for a
   crate without ground under its middle or a side, else 1.
   The values are its place, or a machine's or control's power and position (normally 0 to 1) and a zero. The
   last line has -1 for the number, and the clock when the copy stopped looking.
   The players' grenades push vehicles and crates about. Nobody gets in here:
   who drives is the part of full_house_test_board.h and _drive.h. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_WORLD_H
#define PORT_ONLINE_FULL_HOUSE_TEST_WORLD_H

#include "data_array.h"
#include "object_datum.h"
#include "object_dispatch.h"

enum
{
	WORLD_NOTES = 250000,	/* the room for lines */
	WORLD_BYTES_PER_LINE = 76,	/* space for the formatted fields and newline */
	WORLD_EVERY = 500	/* milliseconds */
};

/* Offsets in the device record defined in machine_object_type.cpp. */
enum
{
	MACHINE_POWER = 0x134,
	MACHINE_POSITION = 0x140
};

static struct { unsigned int clock; long number; long type; real value[3]; bool on_ground; } world_notes[WORLD_NOTES];
static long world_note_count;
static unsigned int world_seen_until;	/* the shared clock when this copy last looked */

static void world_anew(void)
{
	world_note_count = 0;
	world_seen_until = 0;
}

/* Return true if the crate has ground within one unit below its center
   and all four sides. A crate on the rim of a pit may tip over. */
static bool world_on_ground(long thing, const real *at)
{
	static const real offsets[][2] = {
		{0.0f, 0.0f}, {0.4f, 0.0f}, {-0.4f, 0.0f}, {0.0f, 0.4f}, {0.0f, -0.4f}
	};
	for (const auto &offset : offsets)
		if (!ground_below(thing, at[0] + offset[0], at[1] + offset[1], at[2], 1.0f))
			return false;
	return true;
}

/* Return NULL for an empty slot. Otherwise give the object, its handle
   and optionally its header flags. The recorder keeps objects pending
   deletion, but the pickup search needs the flags to skip them. */
static const s_object_common_datum *world_object_at(long slot, long *handle, byte *flags = NULL)
{
	const s_object_header_datum *header = (const s_object_header_datum *)RECORD_POOL_SLOT_AT(g_object_headers, slot);
	if (!header->identifier || !header->object)
		return NULL;
	*handle = (long)(((dword)(word)header->identifier << k_record_pool_salt_shift) | (dword)slot);
	if (flags)
		*flags = header->flags;
	return header->object;
}

/* one frame in the map: twice a second a line for each object */
static void world_frame(void)
{
	unsigned int now = port_link_test_shared_milliseconds();
	if (!g_object_headers || (world_seen_until && now - world_seen_until < WORLD_EVERY))
		return;
	world_seen_until = now;
	for (long i = 0; i < g_object_headers->maximum_count && world_note_count < WORLD_NOTES; i++)
	{
		long handle;
		const s_object_common_datum *object = world_object_at(i, &handle);
		if (!object)
			continue;
		long type = object->object_type, number = object->replication_entity_index;
		bool machine = type == _object_kind_machine || type == _object_kind_control;
		bool item = type == _object_kind_weapon || type == _object_kind_equipment;
		/* one that hangs on another, or that the session does not know, is left out */
		if (number == NONE || object->parent_index != NONE ||
			!(machine || item || type == _object_kind_vehicle || type == _object_kind_crate || type == _object_kind_scenery))
			continue;
		auto &note = world_notes[world_note_count];
		note.clock = now;
		note.number = number;
		note.type = type;
		note.on_ground = true;
		if (machine)
		{
			note.value[0] = *(const real *)((const byte *)object + MACHINE_POWER);
			note.value[1] = *(const real *)((const byte *)object + MACHINE_POSITION);
			note.value[2] = 0.0f;
		}
		else
			memcpy(note.value, object->position.n, sizeof(note.value));
		if (type == _object_kind_crate)
			note.on_ground = world_on_ground(handle, note.value);
		world_note_count++;
	}
}

static void world_ends(const char *directory)
{
	static char text[(WORLD_NOTES + 1) * WORLD_BYTES_PER_LINE];
	int at = 0;
	for (long i = 0; i < world_note_count; i++)
	{
		const auto &note = world_notes[i];
		at += sprintf(text + at, "%u %ld %ld %.3f %.3f %.3f %d\n", note.clock, note.number, note.type,
			note.value[0], note.value[1], note.value[2], note.on_ground);
	}
	at += sprintf(text + at, "%u -1 0 0 0 0 0\n", world_seen_until);
	char file[1024];
	path(file, directory, house_file("world"));
	check(world_note_count < WORLD_NOTES && port_link_test_write(file, text, at) == 0, "and where this copy had the map's own things");
}

#endif
