#ifndef SIMULATION_OBJECTS_H
#define SIMULATION_OBJECTS_H

/* SIMULATION_OBJECTS.H: the object type definition class hierarchy.

   Retail has one 36-slot vtable per object type (turret entity definition at
   0x452788, vehicle at 0x4520f0, and others at 0x452030 and 0x451f68).
   A slot that several vtables share is a method of the base
   class c_object_type_definition; a slot only one vtable holds is an
   override in that type's class. The methods are defined in
   simulation_object_entities.cpp (turret and the shared methods it holds),
   simulation_vehicle_entity.cpp (vehicle and the shared methods it holds) and
   simulation_object_definition_default.cpp (slot 32), each exactly once. */

#include "base_definitions.h"
#include "bitstream.h"


/* the object, as seen by this code */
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

struct s_object_header
{
	byte unknown00[2];
	byte flags;
	byte type_and_cluster[5];
	s_object_view *object;
};

/* the per-entity creation info: the definition index, and an identifier at
   +0x10 (10 bits of index and 4 bits of salt). The vehicle type keeps 0x20
   bytes of data there instead. */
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

/* the entity: field 8 is the object index once created */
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

struct s_entity_data
{
	byte unknown00[0x68];
	long block[10];
};

struct s_creation_request
{
	long entity_index;
	short definition_index;
	byte unknown06[2];
	long object_index;
};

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
	virtual bool v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8);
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

/* the turret simulation entity definition (vtable 0x452788) */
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

/* the vehicle object type (vtable 0x4520f0) */
class c_vehicle_type : public c_object_type_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual void v36(long a, long b, long c, long d) {}
};

/* the library routines the entity code calls; none are decompiled yet */
struct s_z_initial_state;
class c_object_type_definition;
bool simulation_object_build_initial_state(s_entity_info const *info, s_z_initial_state *state, c_object_type_definition const *definition);
bool simulation_object_read_update(long a, long b, s_bitstream *stream, c_object_type_definition const *definition);
/* object_minimum_update_bits: the base of the update sizes of the object types, from their
   update flags; the definition asking is passed but unused */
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
/* simulation_entities_get_relevance (src/simulation_relevance.cpp): how relevant the entities are to the
   observers, from their distance and whether an observer faces them */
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
