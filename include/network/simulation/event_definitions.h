/* Network games send unit actions, damage, weapon and projectile effects and game events
   between machines. Each event definition tells the dispatcher what to send and how to play it back.
   c_event_definition declares the methods that the dispatcher calls, and the events derived from it follow,
   except c_device_touch_event, which is in simulation_item_events.cpp.
   Only c_game_engine_event, the last class, has the same methods without deriving from it. */

#ifndef EVENT_DEFINITIONS_H
#define EVENT_DEFINITIONS_H

#include "base_definitions.h"
#include "simulation_types.h"
#include "simulation_unit_events.h"
#include "simulation_item_events.h"
#include "simulation_event_shots.h"

enum { k_unit_seat_bits = 5 };

/* Decoded event payload sizes in bytes. */
enum
{
	k_projectile_attachment_bytes = 0x18,
	k_bomb_effect_bytes = 0x10,
	k_boot_request_bytes = 8,
	k_game_engine_event_bytes = 0x24
};

struct s_replication_event_node;
struct s_bitstream;

/* Defines how the network game sends and applies one type of event. The dispatcher calls these
   methods through c_simulation_event_definition. The return values in the event descriptions
   below refer to apply. The result of decode says whether it accepts the payload.
   data_size counts decoded bytes.
   queued_event points to the queue entry whose first fields form an s_simulation_event_header.
   context and recipient point to the receiving machine's s_replication_observer_set.
   Some declarations here carry those addresses in longs. */
class c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_damage_aftermath; }
	virtual const char *get_event_name() { return 0; } /* for reports */
	virtual long payload_size() { return 0; } /* in decoded bytes, zero for an event with no data */
	virtual long entity_count() { return 0; } /* entities that the event refers to, from zero to two */

	/* Returns true if the dispatcher may send the event while an entity it names awaits deletion. */
	virtual bool allows_pending_deletion() { return false; }
	virtual bool applies_to_recipient(long queued_event, long recipient) { return true; }

	/* Writes an estimate of the payload bits, zero by default. It can differ from what encode writes. */
	virtual void estimate_bits(void *queued_event, long context, long *bits);

	/* Returns a score from 0 to 1 for the observers in context, normally based on the entities
	   the event names. The dispatcher uses a positive fixed priority if set. Otherwise it uses
	   the score to interpolate between the minimum and maximum priorities when the maximum
	   exceeds the minimum. In all other cases it uses the minimum.
	   maximum_distance_bits holds a real distance in world units. */
	virtual real relevance(long queued_event, long context, long maximum_distance_bits);

	/* Describes the event, usually with relevance, in buffer_size bytes. The base writes nothing.
	   Surface damage calls itself "damage section response". */
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer) {}
	virtual void encode(long data_size, void const *payload, s_bitstream *stream) {}

	/* Reads the event payload from the bitstream and returns true if it accepts the payload.
	   Returns false if it rejects it. */
	virtual bool decode(long data_size, void *payload, s_bitstream *stream) { return true; }

	/* Applies the event on this machine and returns true on a condition specific to the handler.
	   Some handlers return true when they issue a request, others only when the request succeeds.
	   Some always return false even when they act. The dispatcher ignores the result. */
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload) { return false; }
};

/* Requests a melee attack by a living biped and always returns false.
   Mode 1 requests a normal strike and mode 2 a lunge. The target can be a biped,
   a vehicle or NONE. Damage follows separately. */
class c_unit_melee_initiate_event_definition : public c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_melee_start; }
	virtual long payload_size() { return (long)sizeof(s_unit_action_event_data); }
	virtual long entity_count() { return 2; }
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
};

/* Shows a pickup or blocked teleporter message to the local user controlling the unit
   and always returns false. Ammunition adds a round count. */
class c_unit_pickup_event_definition : public c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_pickup; }
	virtual long payload_size() { return (long)sizeof(s_unit_pickup_event_data); }
	virtual long entity_count() { return 1; }
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *event_data);
};

/* Requests immediate grenade release from a living biped and returns true once it issues the request.
   The biped can refuse. The event supplies the grenade type, position and direction.
   Speed comes from the local game. */
class c_unit_grenade_release_event_definition : public c_event_definition
{
public:
	virtual long entity_count() { return 1; }
	virtual long event_type();
	virtual const char *get_event_name();
	virtual long payload_size();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
};

/* Sets the trick and returns true for a vehicle and a trick number from 0 through 3.
   1 rolls left, 2 rolls right, 3 loops and 0 clears it. Driver and flight mode go unchecked.
   The trick is sent despite the default estimate of zero bits. */
class c_vehicle_trick_event_definition : public c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_vehicle_trick; }
	virtual long payload_size() { return (long)sizeof(long); }
	virtual long entity_count() { return 1; }
	virtual const char *get_event_name();
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
};

/* Requests a vehicle flip and returns true if the vehicle accepts the request.
   Both the unit and the vehicle must be alive. The two entity references suffice. */
class c_vehicle_flip_event_definition : public c_event_definition
{
public:
	virtual long entity_count() { return 2; }
	virtual long event_type();
	virtual const char *get_event_name();
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
};

/* Requests the throw animation from a living biped and returns true even if the biped refuses.
   One bit selects grenade definition 0 or 1. The controlling client reports release separately. */
class c_unit_grenade_initiate_event_definition : public c_event_definition
{
public:
	virtual long payload_size() { return (long)sizeof(s_unit_action_event_data); }
	virtual long entity_count() { return 1; }
	virtual long event_type();
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
};

/* Boarding, entering and exiting all send a seat index in five bits. */
class c_unit_vehicle_event_definition : public c_event_definition
{
public:
	virtual void estimate_bits(void *queued_event, long context, long *bits) { *bits = k_unit_seat_bits; }
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
};

/* Requests that a unit board a vehicle and returns true once requested, even if the unit refuses.
   The event names a boarding seat, from which the unit attacks the rider in another seat, its target seat.
   The target seat can be empty. The unit must occupy the boarding seat. On a live vehicle, if the unit
   is not there yet, the handler asks any other occupant to leave, then requests entry for the unit.
   Entry can fail. A wreck accepts only a unit already in the seat. The estimate is 32 bits for the five-bit seat. */
class c_unit_board_vehicle_event_definition : public c_unit_vehicle_event_definition
{
public:
	virtual long event_type() { return _simulation_event_vehicle_board; }
	virtual long payload_size() { return (long)sizeof(long); }
	virtual long entity_count() { return 2; }
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
};

/* Requests that the unit leave the vehicle and returns true once it issues the request,
   even if the unit refuses. The unit must still occupy the specified vehicle and seat. */
class c_unit_exit_vehicle_event_definition : public c_unit_vehicle_event_definition
{
public:
	virtual long event_type() { return _simulation_event_vehicle_exit; }
	virtual long payload_size() { return (long)sizeof(long); }
	virtual long entity_count() { return 2; }
	virtual const char *get_event_name();
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
};

/* Applies a living biped's melee hit to an object or a breakable surface and always returns false.
   The damage definition must be valid. The handler discards a stale surface reference,
   but the hit still counts if the target object exists. */
class c_unit_melee_damage_event_definition : public c_event_definition
{
public:
	virtual long payload_size() { return (long)sizeof(s_unit_melee_damage_event_data); }
	virtual long entity_count() { return 2; }
	virtual long event_type();
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *event_data);
};

/* Requests entry into a vehicle seat and returns true if the request handler accepts it.
   The unit must be unattached. Both the unit and vehicle must be alive. */
class c_unit_enter_vehicle_event_definition : public c_unit_vehicle_event_definition
{
public:
	virtual long event_type() { return _simulation_event_vehicle_entry; }
	virtual long payload_size() { return (long)sizeof(long); }
	virtual long entity_count() { return 2; }
	virtual const char *get_event_name();
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
};

/* Plays the effects of a break reported by the host and always returns false.
   The surface group update changes the surface. Relevance is zero. */
class c_breakable_surface_damage_event_definition : public c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_surface_damage; }
	virtual const char *get_event_name();
	virtual long payload_size();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual real relevance(long queued_event, long context, long maximum_distance_bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *event_data);
};

/* Destroys one stage of damage to a region of an object, or plays the effect that warns of it during
   the delay before destruction. Returns true if it passes the request to the damage system.
   Skips stages already destroyed and delay requests with no effect to play. */
class c_damage_section_response_event_definition : public c_event_definition
{
public:
	virtual bool allows_pending_deletion() { return true; }
	virtual long event_type() { return _simulation_event_section_damage; }
	virtual long payload_size() { return (long)sizeof(s_damage_section_response_event_data); }
	virtual long entity_count() { return 1; }
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *event_data);
};

/* Applies the host's damage report to the target of a hit, with its impulses and reactions.
   Returns true if the target exists. An invalid damage tag skips the report but leaves that result unchanged.
   With a valid tag, rebuilds the report using the attacker slot's current player and team or NONE for both.
   The base event type, zero, is damage aftermath. */
class c_damage_aftermath_event_definition : public c_event_definition
{
public:
	virtual long payload_size() { return (long)sizeof(s_damage_aftermath_event_data); }
	virtual long entity_count() { return 2; }
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *event_data);
};

/* Both impact events use the hit position to rate relevance to the recipient. */
class c_projectile_impact_event : public c_event_definition
{
public:
	virtual real relevance(long queued_event, long context, long maximum_distance_bits);
};

/* Plays projectile impacts without a target entity and returns true even if playback is skipped.
   The material index is sent last. The decoded record includes the next two bytes
   and ends just before use_attached_effect. */
class c_projectile_impact_effect_event : public c_projectile_impact_event
{
public:
	virtual long event_type() { return _simulation_event_projectile_impact; }
	virtual long payload_size() { return (long)offsetof(s_projectile_impact_payload, use_attached_effect); }
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* Plays detonation effects and sound and returns true even when it skips playback.
   An airburst effect uses the ordinary detonation flag, so the receiver requests the ordinary effect.
   The combined detonation flag takes precedence and selects the combined effect.
   The detonation position determines relevance. Only material effects include the normal and material. */
class c_projectile_effect_event : public c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_projectile_effect; }
	virtual real relevance(long queued_event, long context, long maximum_distance_bits);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual const char *get_event_name();
	virtual long payload_size();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* Plays the effects of a projectile that hits an object and returns true even when it skips playback.
   The payload adds the struck node and whether to play the attached effect.
   That effect is for a projectile that sticks or is nearly at rest before its timer starts.
   Missing targets skip playback. */
class c_projectile_object_impact_effect_event : public c_projectile_impact_event
{
public:
	virtual long event_type() { return _simulation_event_projectile_object_impact; }
	virtual long entity_count() { return 1; }
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual const char *get_event_name();
	virtual long payload_size();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* Sticks a projectile where it hit.
   Returns true if it calls projectile_attach_at_impact for an unparented projectile.
   The projectile attaches to the second entity's object or to the world if that object is absent.
   The target node flag must agree with the presence of a node index. */
class c_projectile_attached_event : public c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_projectile_attached; }
	virtual long payload_size() { return k_projectile_attachment_bytes; }
	virtual long entity_count() { return 2; }
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
};

/* Dropping and putting away share the encoding of the hand, inventory slot and weapon tag. */
class c_weapon_object_event : public c_event_definition
{
public:
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
};

/* Requests that a living unit put away a weapon and always returns false.
   The hand, slot and weapon definition must still match. The unit can refuse. */
class c_weapon_put_away_event : public c_weapon_object_event
{
public:
	virtual long event_type() { return _simulation_event_weapon_put_away; }
	virtual long payload_size() { return (long)sizeof(s_weapon_drop_payload); }
	virtual long entity_count() { return 1; }
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *get_event_name();
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* Replays a shot from the weapon or a unit's inventory slot and returns true if it attempts the shot.
   A dry fire counts as an attempt. */
class c_weapon_fire_event : public c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_weapon_fire; }
	virtual long entity_count() { return 2; }
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual const char *get_event_name();
	virtual long payload_size();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* Requests a weapon pickup and returns true if the request handler accepts it.
   The unit's weapon set revision and both hand slots must match the event. */
class c_weapon_pickup_event : public c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_weapon_pickup; }
	virtual long payload_size() { return (long)sizeof(s_weapon_pickup_payload); }
	virtual long entity_count() { return 2; }
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
};

/* Plays the detonation or return effect of an Assault bomb and always returns false.
   The receiving machine chooses the effect tag. The host handles detonation damage separately. */
class c_weapon_effect_event : public c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_weapon_effect; }
	virtual long payload_size() { return k_bomb_effect_bytes; }
	virtual long entity_count() { return 1; }
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
};

/* Requests that a living unit drop its weapon and always returns false.
   Checks the same hand, slot and definition as putting a weapon away. */
class c_weapon_drop_event : public c_weapon_object_event
{
public:
	virtual long payload_size() { return (long)sizeof(s_weapon_drop_payload); }
	virtual long entity_count() { return 1; }
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual long event_type();
	virtual const char *get_event_name();
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* Requests a reload for both hands of a living unit and returns true once it issues both requests.
   It ignores their results. Even if a request fails, the host or the client controlling the unit
   can forward the event. */
class c_weapon_reload_event : public c_event_definition
{
public:
	virtual long event_type() { return _simulation_event_weapon_reload; }
	virtual long entity_count() { return 1; }
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *get_event_name();
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
};

/* Asks the host to remove the machine of a player who betrayed the sender.
   Returns true if it asks the game to remove the machine of the player now in the betrayer's slot.
   The victim sends the request to the host. The betrayer's slot comes first.
   Both slots must still be occupied. The request cannot identify their original occupants.
   Relevance is fixed at 0.8. */
class c_game_engine_request_boot_player_event : public c_event_definition
{
public:
	virtual long payload_size() { return k_boot_request_bytes; }
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
	virtual long event_type();
	virtual const char *get_event_name();
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual real relevance(long queued_event, long context, long maximum_distance_bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
};

/* Carries a game rules event (s_event) from the host to the other machines.
   Returns true if apply passes the event to game_engine_event_dispatch using the current
   occupants of the named player slots. An empty or out-of-range slot gives false.
   It cannot tell whether another player has taken that slot.
   This class has the same methods as c_event_definition but does not derive from it.
   applies_to_recipient lets it through only to a recipient whose mask includes every player named.
   Relevance is zero. */
class c_game_engine_event
{
public:
	virtual long event_type();
	virtual const char *get_event_name();
	virtual long payload_size() { return k_game_engine_event_bytes; }
	virtual long entity_count() { return 0; }
	virtual bool allows_pending_deletion() { return false; }
	virtual bool applies_to_recipient(s_replication_event_node *queued_event, struct s_replication_observer_set *recipient);
	virtual void estimate_bits(void *queued_event, long context, long *bits);
	virtual real relevance(long queued_event, long context, long maximum_distance_bits);
	virtual void describe(long queued_event, long context, long maximum_distance_bits, long buffer_size, char *buffer);
	virtual void encode(long data_size, void const *payload, s_bitstream *stream);
	virtual bool decode(long data_size, void *payload, s_bitstream *stream);
	virtual bool apply(long entity_count, long const *entities, long data_size, void const *payload);
};

#endif
