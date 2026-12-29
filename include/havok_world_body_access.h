/* These accessors give Havok the world's collision filters, the fixed body that anchors
   constraints and a body's saved motion. The world uses the saved motion accessor to read
   its final post-simulation listener. If entity construction fails, Havok returns the
   allocated block to the game. */

#ifndef HAVOK_WORLD_BODY_ACCESS_H
#define HAVOK_WORLD_BODY_ACCESS_H

class c_havok_body_pair_filter;
struct s_havok_agent_dispatcher;
struct s_havok_pair_filter_view;

/* This view of c_havok_world has the fields that let the island listener rebuild missing collision handlers
   when an island wakes. filter_object is the world's collision_filter and body_pair_filter is its pair_filter.
   An island is a group of bodies simulated together. It keeps the pairs when it releases their handlers.
   filter_object decides which pairs may collide. The table in collision_input selects their handlers.
   The separate body pair filter selects pairs for a search for the time of first contact. */
class c_havok_collision_world_view
{
public:
	c_havok_body_pair_filter *first_contact_filter();
	char unknown00[0xcc];
	s_havok_agent_dispatcher *collision_input;
	s_havok_pair_filter_view *filter_object;
	char unknown_d4[0x250 - 0xd4];
	c_havok_body_pair_filter *body_pair_filter;
};

/* This view of a fixed or keyframed motion object holds the body's saved dynamic motion.
   The game moves keyframed bodies. Zero means the body has no saved motion and cannot resume dynamic motion.
   The post-simulation callback uses the same accessor for the world's final listener at 0xc0. */
struct s_havok_saved_motion_slot
{
	char unknown0[0xc0];
	long saved_dynamic_motion;

	long havok_get_saved_dynamic_motion() const;
};

struct s_havok_entity_allocation_header;
class hkWorld;

/* Frees the entity's block through the game allocator using its stored size and allocation tag 0x28. */
void __cdecl havok_entity_free_block(s_havok_entity_allocation_header *block);

/* Returns the world's fixed body without taking a reference. The game gives it component index NONE. */
unsigned char *__fastcall havok_world_get_fixed_body(hkWorld *world);

#endif
