/* Network games send unit actions, damage, weapon and projectile effects and game events
   between machines. Each event definition tells the dispatcher what to send and how to play it back. */

#ifndef EVENT_DEFINITIONS_H
#define EVENT_DEFINITIONS_H

#include "base_definitions.h"
#include "simulation_types.h"
#include "simulation_unit_events.h"
#include "simulation_item_events.h"
#include "simulation_event_shots.h"

enum { k_unit_seat_bits = 5 };

/* Decoded sizes in bytes for events whose payloads are local to their handlers. */
enum
{
	k_projectile_attachment_bytes = 0x18,
	k_bomb_effect_bytes = 0x10,
	k_boot_request_bytes = 8,
	k_game_engine_event_bytes = 0x24
};

/* An event as c_unit_pickup_event_definition::v6 reads it. kind points to the event's data, which starts with
   the kind of pickup. */
struct s_event_section_data
{
	byte unknown00[0x18];
	word *kind;
};

struct s_bitstream;

/* The dispatcher uses the same slots through c_simulation_event_definition.
   v0   event type in e_simulation_event
   v1   name for reports
   v2   bytes in the decoded payload, zero for an event with no data
   v3   number of entity references, from zero to two
   v4   whether the event may still go out while a referenced entity awaits deletion
   v5   whether this recipient should get the event
   v6   writes an estimate of the payload bits, zero by default
   v7   relevance to the observers in context, normally based on the referenced entities
        (maximum_distance_bits holds a real distance in world units)
   v8   describes the event and its relevance in a buffer of buffer_size bytes
   v9   writes the payload to the stream
   v10  reads the payload and returns false if the decoder rejects it
   v11  applies the event to the local objects for entities. The dispatcher ignores the result.

   data_size counts decoded bytes for v9 through v11. The bit estimate can differ from the encoded size. */
class c_event_definition
{
public:
	virtual long v0() { return 0; }
	virtual const char *v1() { return 0; }
	virtual long v2() { return 0; }
	virtual long v3() { return 0; }
	virtual bool v4() { return false; }
	virtual bool v5(long queued_event, long recipient) { return true; }
	virtual void v6(void *queued_event, long context, long *bits);
	virtual real v7(long queued_event, long context, long maximum_distance_bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer) {}
	virtual void v9(long data_size, void const *payload, s_bitstream *stream) {}
	virtual bool v10(long data_size, void *payload, s_bitstream *stream) { return true; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload) { return false; }
};

/* A living biped starts a normal strike (1) or a lunge (2). The target can be a biped, a vehicle
   or NONE. Damage follows separately. Apply always returns false. */
class c_unit_melee_initiate_event_definition : public c_event_definition
{
public:
	virtual long v0() { return _simulation_event_melee_start; }
	virtual long v2() { return (long)sizeof(s_unit_action_event_data); }
	virtual long v3() { return 2; }
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
};

/* Only the local user controlling the unit sees the pickup or blocked teleporter message.
   Ammunition adds a round count. */
class c_unit_pickup_event_definition : public c_event_definition
{
public:
	virtual long v0() { return _simulation_event_pickup; }
	virtual long v2() { return (long)sizeof(s_unit_pickup_event_data); }
	virtual long v3() { return 1; }
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *event_data);
};

/* The throw supplies the grenade type, position and direction. Speed comes from the local game. */
class c_unit_grenade_release_event_definition : public c_event_definition
{
public:
	virtual long v3() { return 1; }
	virtual long v0();
	virtual const char *v1();
	virtual long v2();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
};

/* The driver requests a trick from 0 to 3. The default estimate is zero even though the trick is sent. */
class c_vehicle_trick_event_definition : public c_event_definition
{
public:
	virtual long v0() { return _simulation_event_vehicle_trick; }
	virtual long v2() { return (long)sizeof(long); }
	virtual long v3() { return 1; }
	virtual const char *v1();
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
};

/* A living unit asks to turn a live vehicle upright. The two entity references suffice. */
class c_vehicle_flip_event_definition : public c_event_definition
{
public:
	virtual long v3() { return 2; }
	virtual long v0();
	virtual const char *v1();
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
};

/* A biped begins a throw with grenade type 0 or 1. */
class c_unit_grenade_initiate_event_definition : public c_event_definition
{
public:
	virtual long v2() { return (long)sizeof(s_unit_action_event_data); }
	virtual long v3() { return 1; }
	virtual long v0();
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
};

/* Boarding, entering and exiting all send a seat index in five bits. */
class c_unit_vehicle_event_definition : public c_event_definition
{
public:
	virtual void v6(void *queued_event, long context, long *bits) { *bits = k_unit_seat_bits; }
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
};

/* Moves the unit into the boarding seat before it can board. Estimates 32 bits for the five-bit seat. */
class c_unit_board_vehicle_event_definition : public c_unit_vehicle_event_definition
{
public:
	virtual long v0() { return _simulation_event_vehicle_board; }
	virtual long v2() { return (long)sizeof(long); }
	virtual long v3() { return 2; }
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
};

/* The unit must still occupy the specified vehicle and seat to request an exit. */
class c_unit_exit_vehicle_event_definition : public c_unit_vehicle_event_definition
{
public:
	virtual long v0() { return _simulation_event_vehicle_exit; }
	virtual long v2() { return (long)sizeof(long); }
	virtual long v3() { return 2; }
	virtual const char *v1();
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
};

/* A living biped hits an object or a breakable surface. A stale surface reference is discarded,
   but the hit still counts if the target object exists. Apply always returns false. */
class c_unit_melee_damage_event_definition : public c_event_definition
{
public:
	virtual long v2() { return (long)sizeof(s_unit_melee_damage_event_data); }
	virtual long v3() { return 2; }
	virtual long v0();
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *event_data);
};

/* An unattached unit requests a seat. Both the unit and vehicle must be alive. */
class c_unit_enter_vehicle_event_definition : public c_unit_vehicle_event_definition
{
public:
	virtual long v0() { return _simulation_event_vehicle_entry; }
	virtual long v2() { return (long)sizeof(long); }
	virtual long v3() { return 2; }
	virtual const char *v1();
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
};

/* Plays the effects of a break reported by the host. The surface group update changes the surface. Relevance
   is zero. */
class c_breakable_surface_damage_event_definition : public c_event_definition
{
public:
	virtual long v0() { return _simulation_event_surface_damage; }
	virtual const char *v1();
	virtual long v2();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual real v7(long queued_event, long context, long maximum_distance_bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *event_data);
};

/* Destroys a damage stage or starts its delay effect. Already destroyed stages are skipped. */
class c_damage_section_response_event_definition : public c_event_definition
{
public:
	virtual bool v4() { return true; }
	virtual long v0() { return _simulation_event_section_damage; }
	virtual long v2() { return (long)sizeof(s_damage_section_response_event_data); }
	virtual long v3() { return 1; }
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *event_data);
};

/* Rebuilds the damage report using the local attacker record. The base type number, zero, is damage aftermath. */
class c_damage_aftermath_event_definition : public c_event_definition
{
public:
	virtual long v2() { return (long)sizeof(s_damage_aftermath_event_data); }
	virtual long v3() { return 2; }
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *event_data);
};

/* Both impact events use the hit position to rate relevance to the recipient. */
class c_projectile_impact_event : public c_event_definition
{
public:
	virtual real v7(long queued_event, long context, long maximum_distance_bits);
};

/* A world hit ends at the material. Both impact handlers return true even when they skip playback. */
class c_projectile_impact_effect_event : public c_projectile_impact_event
{
public:
	virtual long v0() { return _simulation_event_projectile_impact; }
	virtual long v2() { return (long)offsetof(s_projectile_impact_payload, has_stopped); }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* A detonation is rated by position. Only material effects include the normal and material. */
class c_projectile_effect_event : public c_event_definition
{
public:
	virtual long v0() { return _simulation_event_projectile_effect; }
	virtual real v7(long queued_event, long context, long maximum_distance_bits);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual const char *v1();
	virtual long v2();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* An object hit adds the struck node and whether the projectile stopped. Missing targets skip playback. */
class c_projectile_object_impact_effect_event : public c_projectile_impact_event
{
public:
	virtual long v0() { return _simulation_event_projectile_object_impact; }
	virtual long v3() { return 1; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual const char *v1();
	virtual long v2();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* An unparented projectile sticks to the second entity or to the world if that entity has no object. */
class c_projectile_attached_event : public c_event_definition
{
public:
	virtual long v0() { return _simulation_event_projectile_attached; }
	virtual long v2() { return k_projectile_attachment_bytes; }
	virtual long v3() { return 2; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
};

/* Dropping and putting away share the encoding of the hand, inventory slot and weapon tag. */
class c_weapon_object_event : public c_event_definition
{
public:
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
};

/* A living unit puts away the weapon if the hand, slot and definition still match. Apply always returns false. */
class c_weapon_put_away_event : public c_weapon_object_event
{
public:
	virtual long v0() { return _simulation_event_weapon_put_away; }
	virtual long v2() { return (long)sizeof(s_weapon_drop_payload); }
	virtual long v3() { return 1; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *v1();
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* Replays a shot from the weapon or a unit's inventory slot. Apply returns true if the shot was attempted. */
class c_weapon_fire_event : public c_event_definition
{
public:
	virtual long v0() { return _simulation_event_weapon_fire; }
	virtual long v3() { return 2; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual const char *v1();
	virtual long v2();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* Checks the unit's weapon set revision and both hand slots before requesting a pickup. */
class c_weapon_pickup_event : public c_event_definition
{
public:
	virtual long v0() { return _simulation_event_weapon_pickup; }
	virtual long v2() { return (long)sizeof(s_weapon_pickup_payload); }
	virtual long v3() { return 2; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
};

/* An Assault bomb detonates or returns. The receiving machine chooses the effect tag. */
class c_weapon_effect_event : public c_event_definition
{
public:
	virtual long v0() { return _simulation_event_weapon_effect; }
	virtual long v2() { return k_bomb_effect_bytes; }
	virtual long v3() { return 1; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
};

/* Checks the same hand, slot and definition as putting a weapon away. Apply always returns false. */
class c_weapon_drop_event : public c_weapon_object_event
{
public:
	virtual long v2() { return (long)sizeof(s_weapon_drop_payload); }
	virtual long v3() { return 1; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual long v0();
	virtual const char *v1();
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* Requests a reload for both hands of a living unit. Even if a request fails, the host or the
   client controlling the unit can forward the event. */
class c_weapon_reload_event : public c_event_definition
{
public:
	virtual long v0() { return _simulation_event_weapon_reload; }
	virtual long v3() { return 1; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *v1();
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* The victim asks the host to boot the betrayer's machine. The betrayer's slot comes first.
   Both player slots must still be occupied. Relevance is fixed at 0.8. */
class c_game_engine_request_boot_player_event : public c_event_definition
{
public:
	virtual long v2() { return k_boot_request_bytes; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual long v0();
	virtual const char *v1();
	virtual void v6(void *queued_event, long context, long *bits);
	virtual real v7(long queued_event, long context, long maximum_distance_bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
};

/* The game engine event has the same functions as c_event_definition but does not derive from it. Its v5 lets
   it through only to a recipient whose mask includes every player named. Relevance is zero. Apply
   fails if a named player has left. */
class c_game_engine_event
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual long v2() { return k_game_engine_event_bytes; }
	virtual long v3() { return 0; }
	virtual bool v4() { return false; }
	virtual bool v5(struct s_event_holder *queued_event, struct s_event_mask *recipient);
	virtual void v6(void *queued_event, long context, long *bits);
	virtual real v7(long queued_event, long context, long maximum_distance_bits);
	virtual void v8(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
};

#endif
