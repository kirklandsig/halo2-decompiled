/* Weapons, equipment and garbage share the item type. Items can be carried, stowed or dropped,
   react to impacts and start a detonation countdown. */

#ifndef ITEMS_H
#define ITEMS_H

/* Pickup and drop change the low byte. The campaign cleanup bit allows a player's dropped weapon to be
   cleaned up even with ammunition left. The last two constants test the same bit in the word and high byte. */
enum
{
	k_item_carried_flag = 1,
	k_item_campaign_cleanup = 0x100,
	k_item_allow_cleanup_high = k_item_campaign_cleanup >> 8
};

union point3f;
union vector3f;
struct s_item_type_definition;

extern s_item_type_definition g_object_type_item;

/* A hidden weapon still counts as held in hand until the carrier stows or drops it. */
bool __fastcall item_is_held_in_hand(long item_index);

/* Objective markers follow the carrier's head while the item is carried and the item itself when loose. */
void __fastcall item_get_carried_position(long item_index, point3f *position);

/* Returns true and writes the first active item with a running countdown. On failure leaves the index alone. */
bool __stdcall items_find_detonating(long *item_index);

/* A player's stowed items still count as carried. For an objective weapon the game also tracks which
   player controls the carrier. */
void __fastcall item_update_held_by_player(long item_index);

/* Start the countdown effect and convert a random delay from seconds to ticks. Further hits leave a
   running countdown alone. */
void __fastcall item_start_detonation(long item_index);

/* Unstows and shows the item. Requests resources other than bitmaps and rejoins clusters if the structure
   is loaded. Relinks lights when the hidden item returns to view in a cluster. */
void __fastcall item_take_out_of_inventory(long object_index);

/* Stowing detaches and hides the item and removes it from the level's clusters. The unit keeps ownership
   while the item is out of the world. */
void __fastcall item_put_in_inventory(long item_index);

/* Rights a loose item in the world if its tag requires it. Keeps its horizontal heading or uses
   world forward if the old heading was vertical. */
void __fastcall item_stand_upright(long object_index);

/* Ignores attached, carried and nonaccelerating items. Otherwise adds impulse directly to linear velocity
   in world units per second and adds random spin.
   Outside multiplayer, trigger_effect also starts the countdown for items that detonate on impulse. */
void __fastcall item_apply_impulse(vector3f const *impulse, long item_index, bool trigger_effect);

/* Pickup clears support and releases the item's simulation entity. Passing NONE for owner_index drops
   the item, resets its age and requests a new simulation entity. Both changes update its scale and
   the holder of an objective weapon. */
void __fastcall item_set_owner_unit(long object_index, long owner_index);

/* Bring the weapon out of inventory and join its marker to the unit's marker. A unit can hide attached
   weapons and their lights while keeping them in hand. */
void __fastcall item_attach_to_unit_marker(
	long weapon_index, long unit_index, long parent_marker_name, long marker_name);

#endif
