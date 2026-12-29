// @flags /O2 /arch:SSE /Gr
/* Plays the effects of a projectile hitting an object when the network event for the hit reaches a client.
   This file holds only the playback.
   simulation_item_events.cpp and simulation_object_entities.cpp handle the event's priority and encoding.
   simulation_event_shots.cpp sends it. */

#include "tag_groups.h"
#include "globals.h"
#include "event_definitions.h"
#include "map_tags_and_load_progress.h"
#include "projectiles.h"
#include "simulation_entity_object.h"
#include "message_checks.h"
#include "port_differences.h"

// What the event carries: a view of s_projectile_impact_payload (simulation_event_shots.h) that reads the position
// and node as a point and a signed index. effect_strength comes from the angle or the damage of the hit.
// The second effect scale is the remaining vitality reported by impact damage, or zero without impact damage.
struct s_projectile_object_hit
{
	long definition_index;
	real effect_strength;
	real remaining_target_vitality;
	vector3f direction;
	point3f position;
	vector3f normal;
	word material_index;
	byte unknown32[2];
	bool use_attached_effect;
	byte unknown35[3];
	long node_index;
};
CHECK_OFFSET(s_projectile_object_hit, effect_strength, 4);
CHECK_OFFSET(s_projectile_object_hit, remaining_target_vitality, 8);
CHECK_OFFSET(s_projectile_object_hit, direction, 0xc);
CHECK_OFFSET(s_projectile_object_hit, position, 0x18);
CHECK_OFFSET(s_projectile_object_hit, normal, 0x24);
CHECK_OFFSET(s_projectile_object_hit, material_index, 0x30);
CHECK_OFFSET(s_projectile_object_hit, use_attached_effect, 0x34);
CHECK_OFFSET(s_projectile_object_hit, node_index, 0x38);
CHECK_SIZE(s_projectile_object_hit, 0x3c);

// Plays the projectile's impact effects on the struck object's node and returns true even
// if it skips playback. The event can request the tag's attached effect, which is for a shot
// that sticks or comes near rest before its fuse starts. If the tag has one, it replaces the
// material effects and sounds. A missing object, invalid tag or scale outside
// [0, 1] skips playback.
// @retail 0xa1df0
bool c_projectile_object_impact_effect_event::apply(
	long entity_count, long const *entities, long data_size, void const *payload)
{
	// Even an ignored event returns true.
	long object_index = simulation_entity_get_object(entities[0]);
	if (object_index == NONE)
		return true;
	{
		s_projectile_object_hit const *event = (s_projectile_object_hit const *)payload;
		if (event->definition_index != NONE && cache_tag_get_in_group(_tag_code_projectile, event->definition_index) &&
			!(0.0f > event->effect_strength || event->effect_strength > 1.0f ||
			0.0f > event->remaining_target_vitality || event->remaining_target_vitality > 1.0f))
		{
			projectile_play_impact_effects(event->definition_index, event->effect_strength, event->remaining_target_vitality,
				&event->direction, &event->position, &event->normal, event->material_index, true,
				// A hit without a node arrives as 255. The console passes the index unchanged.
				// The port substitutes NONE for a missing node so the effect follows the object's first node.
				object_index, PORT_VALUE_IF(!object_node_exists(object_index, event->node_index), NONE) event->node_index,
				event->use_attached_effect);
		}
	}
	return true;
}
