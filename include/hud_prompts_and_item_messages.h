/* The HUD offers actions for nearby objects, suggests a weapon change and reports pickups.
   Pickup messages use the local player slot and ignore NONE. */

#ifndef HUD_PROMPTS_AND_ITEM_MESSAGES_H
#define HUD_PROMPTS_AND_ITEM_MESSAGES_H

/* A grenade pickup adds one to the total and can change the message to its plural form. */
void __stdcall hud_message_item_announce_single(long definition_index, long local_player_index);

/* Ammunition pickups add the number of rounds taken from the other weapon. */
void __stdcall hud_message_item_announce_quantity(long local_player_index, long definition_index, short count);

/* The old total stays visible, but the next pickup starts a new count. */
void __stdcall hud_message_expire_item_count(long local_player_index, long definition_index);

/* Queue the item definition's pickup text without adding a count. */
void __stdcall hud_message_show_item_pickup(long definition_index, long local_player_index);

/* For a player with a visible HUD, draw_items updates the prompt and draws markers. Markers
   require a unit and a first person or following view. draw_messages draws the prompt and messages.
   The new HUD always checks its own visibility afterward. */
void __fastcall hud_draw_for_current_player(void);

#endif
