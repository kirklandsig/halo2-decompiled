/* Weapons, equipment and garbage share the item type. Items can be carried, stowed or dropped,
   react to impacts and start a detonation countdown. A stowed item belongs to a unit but is out of the world.
   item_set_owner_unit gives an item to a unit or drops it. */

#ifndef ITEMS_H
#define ITEMS_H

/* Flags in an item's flags word (s_item_data in items.cpp). Pickup and drop change the low byte.
   The cleanup bit lets the campaign clean up a player's dropped weapon even with ammunition left.
   Its second constant is the same bit in the high byte of the word. */
enum
{
	k_item_carried_flag = 1,
	k_item_campaign_cleanup_flag = 0x100,
	k_item_campaign_cleanup_high_flag = k_item_campaign_cleanup_flag >> 8
};

union point3f;
union vector3f;
struct s_item_type_definition;

extern s_item_type_definition g_object_type_item;

/* True if a unit carries the item and has not stowed it. A hidden weapon still counts as held in hand. */
bool __fastcall item_is_held_in_hand(long item_index);

/* Writes the world position of a loose item or, for a carried one, of its carrier's head. The markers over flags,
   bombs and balls stand there, and the test for items that fell out of the level uses it too. */
void __fastcall item_get_position_or_carrier_head(long item_index, point3f *position);

/* Returns true and writes the first active item with a running countdown. On failure leaves the index alone. */
bool __stdcall items_find_detonating(long *item_index);

/* Records whether the item's carrier is controlled by a player. A player's stowed items count too. For an
   objective weapon, such as a flag, an active game engine also records the player who controls the carrier it
   has on record. */
void __fastcall item_update_held_by_player(long item_index);

/* Starts an item's countdown to detonation and requests its effect. The random delay from its tag
   rounds from seconds to ticks. Zero ticks leaves no countdown. Further hits leave a running countdown alone. */
void __fastcall item_start_detonation(long item_index);

/* Unstows and shows the item. Requests resources other than bitmaps. If the structure is loaded, the item
   rejoins the clusters, the regions of the level that list the objects in them. Relinks lights when the hidden
   item returns to view in a cluster. */
void __fastcall item_take_out_of_inventory(long object_index);

/* Stows, detaches and hides the item and removes it from the level's clusters. The unit keeps ownership
   while the item is out of the world. */
void __fastcall item_put_in_inventory(long item_index);

/* Rights a loose item in the world if its tag requires it. Keeps its horizontal heading or uses
   world forward if the old heading was vertical. */
void __fastcall item_stand_upright(long object_index);

/* Adds impulse directly to linear velocity in world units per second and adds random spin.
   Skips attached items, carried items and items with the ignores_impulses flag.
   Outside multiplayer, can_start_countdown also lets it start the countdown of an item that detonates on impulse. */
void __fastcall item_apply_impulse(vector3f const *impulse, long item_index, bool can_start_countdown);

/* Gives an item to a unit, or drops it if owner_index is NONE. Pickup clears support and releases the
   item's simulation entity. A drop restarts its lifetime and requests a new simulation entity. Both changes
   update its scale and the holder of an objective weapon. */
void __fastcall item_set_owner_unit(long object_index, long owner_index);

/* Brings the weapon out of inventory and tries to attach its marker to the unit's marker. An empty marker_name
   selects the weapon's origin. A unit can hide attached weapons and their lights while keeping them in hand. */
void __fastcall item_attach_to_unit_marker(
	long weapon_index, long unit_index, long parent_marker_name, long marker_name);

#endif
