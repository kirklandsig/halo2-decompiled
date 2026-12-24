#ifndef SIMULATION_OBJECTS_H
#define SIMULATION_OBJECTS_H

/* How the objects of the game are kept the same on all machines of a network game: the base class of the
   entity types that stand for objects, the turret and vehicle types, and the records that all of them share.
   The other types are in object_types_21_1.h, which also explains the numbered methods, and
   object_types_21_2.h. */

#include "base_definitions.h"
#include "bitstream.h"

/* The object fields read here. type is the kind of object, from 0 for a biped to 12 for a creature.
   placement_source is 2 for an object that was made during the game. network_entity_index is the object's
   simulation entity, or NONE, and is_body_depleted is set when the object is dead. */
struct s_object_view
{
	long definition_index;
	byte unknown04[8];
	long next_sibling;
	long first_child;
	long parent_index;
	byte unknown18[2];
	short scenario_placement_index;
	byte unknown1c[8];
	long emblem_settings;
	byte unknown28[0xaa - 0x28];
	signed char type;
	byte placement_source;
	byte unknownac[3];
	byte map_item_index;
	byte unknownb0[0xd4 - 0xb0];
	long network_entity_index;
	byte smoothing_flags;
	byte unknownd9[0x10a - 0xd9];
	word flag0 : 1;
	word flag1 : 1;
	word is_body_depleted : 1;
	word flag3 : 1;
	word flag4 : 1;
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 1;
	word flag9 : 1;
	word flag10 : 1;
	word flag11 : 1;
	word flag12 : 1;
	word flag13 : 1;
	word flag14 : 1;
	word flag15 : 1;
};

/* an entry of the object table; the first byte of type_and_cluster is the type */
struct s_object_header
{
	byte unknown00[2];
	byte flags;
	byte type_and_cluster[5];
	s_object_view *object;
};

/* The creation data of an entity. placement_index is the object's placement in the scenario, or NONE. From
   +0x10 on it depends on the type. A turret has the identifier of the entity it is mounted on (10 bits of
   index, and 4 bits of salt at the top). Vehicles and generic objects have the name of the model's variant
   there, sent from vehicle_data as 0x20 bits. A projectile has its player, its target and two flags. */
struct s_entity_info
{
	long placement_index;
	long definition_index;
	union
	{
		long field8;
		byte map_item_index;
		byte unknown08[8];
	};
	union
	{
		long identifier;
		byte vehicle_data[0x20];
	};
};

/* an entity; object_index is NONE while its object does not exist on this machine */
struct s_entity
{
	long entity_index;
	byte unknown04[2];
	bool has_live_object;
	byte unknown07;
	long object_index;
	byte unknown0c[8];
	s_entity_info *info;
};

/* the creation data once more, as v26 fills it in */
struct s_entity_state
{
	long placement_index;
	long definition_index;
	union
	{
		byte map_item_index;
		long field8_long;
	};
	long emblem_settings;
	long variant_or_parent_index;
};

/* The state of an entity. It starts with s_object_state (simulation_object_changes.cpp); block is the
   smoothed motion, and what belongs to the type alone follows. */
struct s_entity_data
{
	byte unknown00[0x68];
	long block[10];
};

/* an entity as v10 gets it; definition_index is the number of its type */
struct s_creation_request
{
	long entity_index;
	short definition_index;
	byte unknown06[2];
	long object_index;
};

/* The base of the entity types of objects. Its methods handle what all objects have in common, and a type
   overrides those that differ for it. */
class c_object_type_definition
{
public:
	virtual long v0() { return 0; }
	virtual const char *v1() { return 0; }
	virtual long v2();
	virtual long v3();
	virtual long v4();
	virtual long v5();
	virtual bool v6(s_entity *entity);
	virtual bool v7(s_entity *entity);
	virtual bool v8(long a, long b);
	virtual void v9(long a, long b, long *size);
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer) {}
	virtual void v11(long a, long b, long c);
	virtual void v12(long a, s_entity_info *info, long c, s_bitstream *stream);
	virtual bool v13(long a, s_entity_info *info, s_bitstream *stream);
	virtual bool v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits);
	virtual bool v15(long a, long b, long c, long d, s_bitstream *stream);
	virtual bool v16(long a, long b, long c);
	virtual bool v17(long a, long b, long c);
	virtual void v18(s_entity *entity, long b, s_entity_state *state);
	virtual bool v19(long a, long b, long c, s_entity_data *data);
	virtual bool v20(s_entity *entity, long *index, long c, long d);
	virtual void v21(s_entity *entity);
	virtual bool v22(s_entity *entity, long b, s_entity_info *info, long d, long e, long f);
	virtual bool v23(s_entity *entity, long b, long c, long d);
	virtual bool v24(s_entity *entity);
	virtual bool v25(s_entity *entity);
	virtual void v26(long index, long b, s_entity_state *state);
	virtual long v27(long a, long b, long c, long d);
	virtual bool v28(long index);
	virtual long v29(long a, s_entity_info *info, long *c, long d, long e);
	virtual bool v30(long index);
	virtual void v31(long a, long b, long c, long d);
	virtual bool v32(long a);
	virtual bool v33();
	virtual bool v34(long a, s_entity_data *source, long *block);
	virtual void v35(long a, s_entity_data *data, long *block);
};

/* a turret that is mounted on another object. v29 does not create it but finds it among the children of that
   object, and v30 keeps it as long as it is mounted (vtable at 0x452788). */
class c_turret_entity_definition : public c_object_type_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual void v9(long a, long b, long *size);
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual void v12(long a, s_entity_info *info, long c, s_bitstream *stream);
	virtual bool v13(long a, s_entity_info *info, s_bitstream *stream);
	virtual void v21(s_entity *entity);
	virtual void v26(long index, long b, s_entity_state *state);
	virtual long v29(long a, s_entity_info *info, long *c, long d, long e);
	virtual bool v30(long index);
};

/* a vehicle, for which nearly all methods of the base are right (vtable at 0x4520f0) */
class c_vehicle_type : public c_object_type_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual void v36(long a, long b, long c, long d) {}
};

/* The functions that the methods call. A state, a stream or flags that are passed as a long are addresses.
   The parameters of simulation_object_write_update are, in order: whether it is a creation, the requested
   flags, the flags written, the state, the stream, whether to keep the position inside the world, and the
   number of bits to leave free. */
struct s_z_initial_state;
class c_object_type_definition;
bool simulation_object_build_initial_state(s_entity_info const *info, s_z_initial_state *state, c_object_type_definition const *definition);
bool simulation_object_read_update(long a, long b, s_bitstream *stream, c_object_type_definition const *definition);
/* The flags of the parts of an object that wait to be sent. object_minimum_update_bits gives the size of the
   smallest of the common parts; it does not use the definition. */
struct s_object_update_flags
{
	dword flags;
	void object_minimum_update_bits(long *result_pointer, c_object_type_definition const *definition) const;
};
long simulation_object_get_owned_entity(long a);
long simulation_object_collect_changes(long a, long b, long c, c_object_type_definition const *definition);
long simulation_entity_get_object(long a);
void simulation_object_state_take_over(c_object_type_definition const *definition, long a, long b, long c);
struct s_relevance_observers;
/* how relevant the entities are to the observers, 0 to 1, by their distance and by who faces them */
real simulation_entities_get_relevance(long count, long const *entity_indices, real maximum_distance,
	s_relevance_observers const *observers, bool *exact);
char *string_format_bounded(char *buffer, long size, const char *format, ...);
void __stdcall simulation_object_write_creation(s_entity_info const *info, s_bitstream *stream, c_object_type_definition const *definition);
void simulation_write_entity_identifier(long identifier, s_bitstream *stream);
bool simulation_object_read_creation(s_entity_info *info, s_bitstream *stream, c_object_type_definition const *definition);
bool simulation_object_write_update(long a, long b, long c, long d, long e, bool f, long g);
bool simulation_object_states_match(long a, long b, c_object_type_definition const *definition);
void __stdcall object_request_deletion(long a);
bool simulation_object_fill_placement(void *data, s_entity_info *info, long *c, long e, c_object_type_definition const *definition);
long __stdcall simulation_object_create_from_scenario(s_entity_info *info);
long __stdcall object_new_from_placement(void *creation);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);

#endif
