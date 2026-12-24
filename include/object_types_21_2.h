#ifndef OBJECT_TYPES_21_2_H
#define OBJECT_TYPES_21_2_H

/* How items, projectiles, weapons and devices are kept the same on all machines of a network game: one
   definition class for each. The base class is in simulation_objects.h; the events sent beside these
   entities are in event_definitions.h. What the numbered methods do is explained in object_types_21_1.h. */

#include "base_definitions.h"
#include "simulation_objects.h"
#include "event_definitions.h"

/* Methods that are not explained there: v30 is asked before the object of a removed entity is deleted, and
   yes keeps the object; v33 is passed on to the function that writes the common part of an update; v34 and
   v35 read and store the smoothed motion that is kept with the state, and v34 answers no if there is none. */

/* an item: the common state of an object, and whether it is at rest (vtable at 0x451f68). The other three
   types keep many of its methods. */
class c_item_type : public c_object_type_definition
{
public:
	virtual long v0() { return 10; }
	virtual long v4() { return 11; }
	virtual bool v13(long a, s_entity_info *info, s_bitstream *stream);
	virtual bool v28(long index) { return true; }
	virtual bool v33() { return true; }
	virtual void v12(long a, s_entity_info *info, long c, s_bitstream *stream);
	virtual bool v19(long a, long info, long c, s_entity_data *data);
	virtual long v29(long a, s_entity_info *info, long *flags, long size, long state);
	virtual void v31(long a, long b, long c, long d);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long a, long b, long c, long d, s_bitstream *stream);
	virtual long v27(long a, long b, long c, long d);
	virtual const char *v1();
	virtual long v2();
	virtual long v3();
	virtual long v5();
	virtual void v9(long a, long b, long *size);
	virtual void v26(long index, long b, s_entity_state *state);
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual void v11(long a, long b, long c);
};

/* a projectile. Its creation data also has the player who fired it, its target with a node of the target,
   and whether it is a tracer and has its speed overridden. It is not created on a machine that does not know
   the target yet (v8). v30 raises its end action to at least 2 and still lets it be deleted
   (entries 23 to 58 of the original's table at 0x4521b4). */
class c_projectile_type : public c_item_type
{
public:
	virtual bool v28(long index) { return false; }
	virtual void v12(long a, s_entity_info *info, long c, s_bitstream *stream);
	virtual long v29(long a, s_entity_info *info, long *flags, long size, long state);
	virtual void v31(long a, long b, long c, long d);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long a, long b, long c, long d, s_bitstream *stream);
	virtual bool v8(long a, long b);
	virtual long v27(long a, long b, long c, long d);
	virtual long v0();
	virtual const char *v1();
	virtual long v3();
	virtual void v9(long a, long b, long *size);
	virtual void v21(s_entity *entity);
	virtual void v26(long index, long b, s_entity_state *state);
	virtual bool v30(long index);
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
    virtual bool v13(long a, s_entity_info *info, s_bitstream *stream);
};

/* a weapon: an item with its multiplayer state and team, its ammunition and its heat
   (entries 36 to 71 of the original's table at 0x4524d8) */
class c_weapon_type : public c_item_type
{
public:
	virtual long v0() { return 14; }
	virtual long v4() { return 14; }
	virtual bool v19(long a, long info, long c, s_entity_data *data);
	virtual long v29(long a, s_entity_info *info, long *flags, long size, long state);
	virtual bool v13(long a, s_entity_info *info, s_bitstream *stream);
	virtual bool v16(long a, long b, long c);
	virtual void v31(long a, long b, long c, long d);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long a, long b, long c, long d, s_bitstream *stream);
	virtual long v27(long a, long b, long c, long d);
	virtual const char *v1();
	virtual long v2();
	virtual long v5();
	virtual void v26(long index, long b, s_entity_state *state);
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual void v11(long a, long b, long c);
};

/* a device: its position and the position of its device group, both 0 to 1, take the place of the item's
   rest flag. It keeps no smoothed motion (vtable at 0x452848). */
class c_device_type : public c_item_type
{
public:
	virtual long v0() { return 16; }
	virtual long v4() { return 12; }
	virtual bool v33() { return false; }
	virtual void v35(long a, s_entity_data *data, long *block) {}
	virtual bool v19(long a, long info, long c, s_entity_data *data);
	virtual long v29(long a, s_entity_info *info, long *flags, long size, long state);
	virtual bool v16(long a, long b, long c);
	virtual void v31(long a, long b, long c, long d);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long a, long b, long c, long d, s_bitstream *stream);
	virtual long v27(long a, long b, long c, long d);
	virtual const char *v1();
	virtual long v2();
	virtual long v5();
	virtual bool v34(long a, s_entity_data *source, long *block);
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual void v11(long a, long b, long c);
};

#endif
