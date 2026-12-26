// @flags /O2 /arch:SSE /Gr
/* The network event tells a client to play the effects of a projectile hitting an object.
   simulation_item_events.cpp and simulation_object_entities.cpp handle the event's priority and encoding.
   simulation_event_shots.cpp sends it. */

#include "tag_groups.h"
#include "globals.h"
#include "event_definitions.h"
#include "map_tags_and_load_progress.h"
#include "projectiles.h"
#include "simulation_entity_object.h"
#if GAME_BUILD // whether an object has the node that a message names
#include "object_nodes_access.h"
#endif

// Playback reads the position and node in s_projectile_impact_payload as a point and a signed index.
// The first scale can come from the angle or damage, the second from the target's vitality.
struct s_projectile_object_hit
{
	long definition_index;
	real first_scale;
	real second_scale;
	vector3f direction;
	point3f position;
	vector3f normal;
	word material_index;
	byte unknown32[2];
	bool use_attached_effect;
	byte unknown35[3];
	long node_index;
};
CHECK_OFFSET(s_projectile_object_hit, first_scale, 4);
CHECK_OFFSET(s_projectile_object_hit, second_scale, 8);
CHECK_OFFSET(s_projectile_object_hit, direction, 0xc);
CHECK_OFFSET(s_projectile_object_hit, position, 0x18);
CHECK_OFFSET(s_projectile_object_hit, normal, 0x24);
CHECK_OFFSET(s_projectile_object_hit, material_index, 0x30);
CHECK_OFFSET(s_projectile_object_hit, use_attached_effect, 0x34);
CHECK_OFFSET(s_projectile_object_hit, node_index, 0x38);
CHECK_SIZE(s_projectile_object_hit, 0x3c);

// Plays the projectile's impact effects on the struck object's node and returns true even
// if it skips playback. When the event requests it, an attached effect defined by the tag
// replaces the material effects and sounds. A missing object, invalid tag or scale outside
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
			!(0.0f > event->first_scale || event->first_scale > 1.0f ||
			0.0f > event->second_scale || event->second_scale > 1.0f))
		{
			projectile_play_impact_effects(event->definition_index, event->first_scale, event->second_scale,
				&event->direction, &event->position, &event->normal, event->material_index, true,
#if GAME_BUILD /* Without such a node (a hit without one arrives as 255) the effect follows the object's first. */
				object_index, object_has_node(object_index, event->node_index) ? event->node_index : NONE,
				event->use_attached_effect);
#else
				object_index, event->node_index, event->use_attached_effect);
#endif
		}
	}
	return true;
}
