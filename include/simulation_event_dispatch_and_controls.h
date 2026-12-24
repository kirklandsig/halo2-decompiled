/* SIMULATION_EVENT_DISPATCH_AND_CONTROLS.H: the classes whose vtables are at 0x450c94..0x450d5c (batch 19-2).
   The table holds seven vtables: 0x450c94 (9 slots), 0x450cb8 (6), 0x450cd0 (9),
   0x450cf4 (8), 0x450d14 (2), 0x450d1c (9) and 0x450d40 (8). The ones at 0x450c94
   and 0x450d1c share the same interface (c_view_replicator, which supplies slots 2 and 4). */

#ifndef SIMULATION_EVENT_DISPATCH_AND_CONTROLS_H
#define SIMULATION_EVENT_DISPATCH_AND_CONTROLS_H

#include <xtl.h>
#include "base_definitions.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "bitstream.h"

/* ---- shared structures ---- */

/* a block of the interface: x04 is the index of the target, the data pointers
   start at x40 (two dwords per entry) */
struct s_replication_receive_block
{
	long definition_index;
	long index;
	byte event_references[0x34];
	long count;
	void *data[16];
};

struct s_replication_stream_cursor
{
	byte unknown00[0x10];
	long count;
};

/* a record in a message: 8 bytes (size, type, data) */
struct s_replication_payload_item
{
	short size;
	short type;
	void *data;
};

/* ---- the interface of 0x450c94 and 0x450d1c ---- */

struct s_replication_event_node;

class c_view_replicator
{
public:
	virtual bool v0() { return false; }
	virtual long v1(long a1, long max_count, void *entries) { return 0; }
	virtual long v2();
	virtual void v3(s_replication_event_node *node, long a2, long a3, long key, s_bitstream *stream, long reserved_bits) {}
	virtual void v4(long a1, s_replication_stream_cursor *a2);
	virtual long v5(dword a1, s_bitstream *stream, long max_blocks, s_replication_receive_block *blocks, long *count) { return 0; }
	virtual void v6(s_replication_receive_block *block) {}
	virtual void v7(void *a1) {}
	virtual void v8(long a1, bool a2) {}
};

/* the entries v1 of the 0x450c94 class writes (20 bytes) */
struct s_replication_update_candidate
{
	long channel_index;
	real priority;
	long size;
	long entity_operation;
	long index;
};

/* the object used to look up the three tunables per entry */
class c_control_relevance_source
{
public:
	virtual void v0() {}
	virtual void v1(long a1, long a2, real *a3, long *a4) {}
};

struct s_dword34
{
	dword v[13];
};

struct s_dword40
{
	dword v[16];
};

/* the 0x450c94 class */
class c_control_replicator : public c_view_replicator
{
public:
	c_control_replicator() : initialized(false) {}
	~c_control_replicator();
	virtual bool v0();
	virtual long v1(long a1, long max_count, void *entries);
	virtual void v3(s_replication_event_node *node, long a2, long a3, long key, s_bitstream *stream, long reserved_bits);
	virtual long v5(dword a1, s_bitstream *stream, long max_blocks, s_replication_receive_block *blocks, long *count);
	virtual void v6(s_replication_receive_block *block);

	void reset(c_control_relevance_source *new_source);
	bool take_data18(long index, s_dword34 *data);
	void set_data720(long index, s_dword40 const *data);

	long child_index;
	bool initialized;
	byte unknown09[3];
	c_control_relevance_source *source;
	dword active_mask;
	dword received_control_mask;
	s_dword34 controls[32];
	dword times[32];
	dword pending_motion_mask;
	dword received_motion_mask;
	s_dword40 motion_states[32];
};

/* ---- the 0x450cb8 class: dispatches to a handler per message type ---- */

struct s_simulation_event_header
{
	long unknown00;
	long type;
	byte unknown08[8];
	long handles[2];
};

struct s_replication_entity_state_slot
{
	long handle;
	long unknown04;
	short state;
	byte unknown0a[10];
};

struct s_replication_entity_flag_entry
{
	byte flags;
	byte unknown01[7];
};

struct s_replication_entity_flag_table
{
	byte unknown00[0x44];
	s_replication_entity_flag_entry entries[0x400];
};

struct s_replication_entity_channel_view
{
	byte unknown00[0x14];
	s_replication_entity_flag_table *flags;
	byte unknown18[0xc];
	s_replication_entity_state_slot slots[0x400];
};

struct s_event_replication_storage
{
	byte unknown00[0x30];
	s_replication_entity_channel_view table;
};

struct s_event_recipient_view
{
	byte unknown00[8];
	s_event_replication_storage *block;
};

struct s_event_relevance_source
{
	byte unknown00[4];
	s_event_recipient_view *a;
};

struct s_simulation_event_context
{
	s_event_relevance_source *world;
};

bool replication_entity_is_being_deleted(s_event_relevance_source *world, long handle);

class c_simulation_event_definition
{
public:
	virtual long v0() { return 0; }
	virtual void v1() {}
	virtual long v2() { return 0; }
	virtual long v3() { return 0; }
	virtual bool v4() { return false; }
	virtual bool v5(s_simulation_event_header *a1, s_simulation_event_context *a2) { return false; }
	virtual void v6(s_simulation_event_header *a1, s_simulation_event_context *a2, long *a3) {}
	virtual real v7(s_simulation_event_header *a1, s_simulation_event_context *a2, long a3) { return 0.0f; }
	virtual void v8(s_simulation_event_header *a1, long a2, long a3, long a4, long a5) {}
	virtual void v9(long a1, long a2, long a3) {}
	virtual bool v10(long a1, void *a2, void *a3) { return false; }
	virtual void v11(long a1, long a2, long a3, void *a4) {}
};

struct s_simulation_event_definitions
{
	byte unknown00[0x84];
	long count;
	c_simulation_event_definition *handlers[1];
};

struct s_simulation_event_entity
{
	long handle;
	byte unknown04[3];
	byte counter;
	byte unknown08[0x18];
};

struct s_simulation_event_entity_table
{
	byte unknown00[0x14];
	s_simulation_event_entity data[0x400];
};

inline s_simulation_event_entity *simulation_event_entity_try_get(s_simulation_event_entity_table *datums, long handle)
{
	return datums->data[handle & 0x3ff].handle == handle ? &datums->data[handle & 0x3ff] : 0;
}

class c_simulation_event_dispatcher
{
public:
	virtual long v0(long index, long a2, long a3, long *count, s_replication_payload_item *items, void *a6);
	virtual void v1(long index, long a2, long a3, s_replication_payload_item *item);
	virtual void v2(long index, long a2, long a3, long a4);
	virtual void v3(s_simulation_event_header *a1);
	virtual void v4(s_simulation_event_header *a1, s_simulation_event_context *a2, real *a3, long *a4);
	virtual void v5(s_simulation_event_header *a1, long a2, long a3, long a4);

	byte world_binding[0xc];
	s_simulation_event_definitions *handlers;
	s_simulation_event_entity_table *datums;
};

#define g_simulation_control_timeout (g_network_configuration.control_expiry_time)

/* g_simulation_event_configuration_table: a table of 20-byte definitions indexed by the handler's v0 */
#define g_simulation_event_configuration_table (g_network_configuration.event_definitions)

/* a global tunable of 0x450c94 and the time source */
#define g_replication_event_irrelevant_timeout (g_network_configuration.irrelevant_event_expiry_time)


inline long time_now()
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

void *network_heap_allocate(long size);

/* ---- the bit stream (0x1959c0 reads, 0x195720 writes) ---- */


/* ---- the 0x450d1c class: a sibling of 0x450c94 that serves queued nodes ---- */

struct s_replication_event_candidate;

struct s_replication_event_node
{
	long has_started;
	long definition_index;
	long time;
	long timeout;
	long first_entity_index;
	long second_entity_index;
	void *data;
	long size;
	dword active_mask;
	dword done_mask;
	s_replication_event_node *next;
};

struct s_replication_event_candidate
{
	long channel_index;
	real priority;
	long size;
	long entity_operation;
	s_replication_event_node *node;
};

class c_replication_event_dispatch
{
public:
	virtual long v0(long type, dword *items, long count, long *produced, dword *data, s_bitstream *stream) { return 0; }
	virtual void v1(long type, dword *items, long count, dword *data) {}
	virtual void v2(long type, long size, void const *data, s_bitstream *stream) {}
	virtual void v3(s_replication_event_node *node) {}
	virtual void v4(s_replication_event_node *node, long a1, real *a2, long *a3) {}
};

struct s_replication_event_queue
{
	byte unknown00[4];
	c_replication_event_dispatch *manager;
	byte unknown08[0x40];
	long count;
	s_replication_event_node *head;
};

void replication_node_remove(s_replication_event_queue *owner, s_replication_event_node *node);
s_replication_event_node *replication_node_free(s_replication_event_node *node, long flags);
class c_replication_event_channel;

/* a pending request: the nodes it waits on hang off x04 */
struct s_replication_packet_event_link
{
	s_replication_event_node *node;
	s_replication_packet_event_link *next;
};

struct s_replication_packet_events
{
	long key;
	s_replication_packet_event_link *links;
	s_replication_packet_events *next;
};

class c_replication_event_channel : public c_view_replicator
{
public:
	c_replication_event_channel() : is_initialized(0) {}
	~c_replication_event_channel();
	virtual bool v0();
	virtual long v1(long a1, long max_count, void *entries);
	virtual void v3(s_replication_event_node *node, long a2, long a3, long key, s_bitstream *stream, long reserved_bits);
	virtual long v5(dword a1, s_bitstream *stream, long max_blocks, s_replication_receive_block *blocks, long *count);
	virtual void v6(s_replication_receive_block *block);
	virtual void v7(void *a1);
	virtual void v8(long a1, bool a2);

	void settle_packet_events(long key, bool flag);

	long child_index;
	byte is_initialized;
	byte has_allocation_error;
	byte unknown0a[2];
	long player;
	s_replication_packet_events *requests;
	long request_count;
	s_replication_event_queue *owner;
	long delivered_event_count;
	long pending;
	long in_flight_event_count;
};

/* ---- the 0x450d40 base and the 0x450cf4 class (an aggregate of three children) ---- */

struct s_request;

/* a connection's client, the eight slots the link connection calls
   (c_connection_client in src/link_connection.cpp). The vtable at 0x450d40
   is a link connection's own client (s_link_connection::own_client,
   include/link_connection.h; 0x81390 stores it); 0x450cf4 overrides slots 2
   to 7 */
class c_link_connection_own_client
{
public:
	// Trivial folded default; canonical 0x99810 is marked in src/game_engine_defaults.cpp.
	virtual long v0() { return 0; }
	// Trivial folded default; canonical 0x2bcc80 is marked in src/simulation_vehicle_entity.cpp.
	virtual bool v1(long) { return false; }
	virtual bool v2(bool *a1) { return false; }
	// 0x450d4c: 0x2d9840, folded (`mov eax, 1; ret 8`): the bits reserved
	// for the client in each packet
	virtual long v3(long a1, long a2) { return 1; }
	// 0x450d50: 0x89340 (src/simulation_entity_table.cpp), ret 0x10
	virtual bool v4(long a1, s_bitstream *out, long a3, long reserved_bits);
	// 0x450d54: 0x89390 (src/simulation_entity_table.cpp), ret 8
	virtual long v5(dword *source, s_request *request);
	// 0x450d58 and 0x450d5c: 0x1edf40, folded (one `int 3`); the own client
	// is added for packets only (src/link_connection.cpp), so the delivered
	// and lost slots are never called on it
	virtual void v6(void *a) {}
	virtual void v7(long a, long b) {}
};

class c_replication_relevance_source;

class c_replication_packet_client : public c_link_connection_own_client
{
public:
	c_replication_packet_client() { view_state[0] = 0; }
	~c_replication_packet_client();
	virtual bool v2(bool *a1);
	virtual long v3(long a1, long a2);
	virtual bool v4(long a1, s_bitstream *out, long a3, long reserved_bits);
	virtual long v5(dword *source, s_request *request);
	virtual void v6(void *a);
	virtual void v7(long a, long b);

	byte view_state[8];
	c_view_replicator *children[3];
	byte channel_reserved_bits[0xc];
	long total_reserved_bits;
	c_replication_relevance_source *source;
};

/* ---- the 0x450d14 class ---- */

struct s_relevance_vector
{
	real v[3];
};

struct s_replication_observer
{
	long player_index;
	long replicated_object_index;
	s_relevance_vector position;
	s_relevance_vector aim_goal;
	byte desired_zoom_level;
	byte unknown21[3];
};

struct s_replication_machine_address
{
	word v[3];
};

struct s_relevance_object_view
{
	byte unknown00[0x64];
	s_relevance_vector position;
	byte unknown70[0xd4 - 0x70];
	long replicated_object_index;
	byte unknownd8[0x15c - 0xd8];
	s_relevance_vector aim_goal;
	byte unknown168[0x241 - 0x168];
	byte desired_zoom_level;
};

struct s_relevance_player_view
{
	byte unknown00[0x1a];
	short unknown1a;
	short unknown1c;
	byte unknown1e[0x2c - 0x1e];
	long unit_index;
	long fallback_object_index;
	byte unknown34[0x21c - 0x34];
};

struct s_relevance_object_header
{
	byte unknown00[8];
	s_relevance_object_view *object;
};

struct s_replication_relevance_view
{
	byte unknown00[2];
	byte kind;
	byte unknown03[9];
	void *world;
	byte unknown10[4];
	s_replication_machine_address key;
	byte unknown1a[0x78 - 0x1a];
	byte is_synchronized;
	byte unknown79[3];
	long player_mask;
};

class c_replication_relevance_source;

struct s_replication_observer_set
{
	c_replication_relevance_source *owner;
	byte flag;
	byte unknown05[3];
	long value;
	long count;
	s_replication_observer entries[4];
};

class c_replication_relevance_source
{
public:
	virtual s_replication_observer_set *v0();
	virtual void v1(long a1, long a2, real *a3, long *a4);

	s_replication_relevance_view *world;
	s_replication_observer_set sub;
};

struct s_replication_world_player
{
	long unknown00;
	long player_record_index;
};

s_replication_world_player *__stdcall simulation_world_find_player_by_controller(void *table, s_replication_machine_address *key, long index);
long simulation_world_get_controlled_unit(void *table, long index);
void __stdcall simulation_object_get_update_interval(long object_index, struct s_relevance_observers const *observers, real *relevance, long *value);



/* ---- the 0x450cd0 class: the handle table of replication_entity_channel.h ---- */

class c_replication_entity_channel;
struct s_bitstream;
bool replication_entity_write_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long a3, long reserved_bits);
bool replication_entity_write_deletion(c_replication_entity_channel *self, long index, s_bitstream *stream, long reserved_bits);
bool replication_entity_write_chain_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long a3, long reserved_bits);
bool replication_entity_write_chain_deletion(c_replication_entity_channel *self, long index, s_bitstream *stream, long reserved_bits);
bool replication_entity_write_update(c_replication_entity_channel *self, s_bitstream *stream, long index, long a3, long reserved_bits);

#include "replication_entity_channel.h"

class c_replication_view_storage
{
public:
	c_replication_view_storage();
	long unknown00;
	c_replication_packet_client aggregate;
	c_replication_entity_channel handles;
	c_replication_event_channel sender;
	c_control_replicator updates;
	c_replication_relevance_source source;
};

#endif
