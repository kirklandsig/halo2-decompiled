/* The HUD offers actions for nearby objects, suggests a weapon change and reports pickups.
   Pickup messages take a local player's slot and do nothing for NONE. hud_draw_for_current_player draws
   all of this for the current view, together with the markers and the widgets of the new HUD. */

#ifndef HUD_PROMPTS_AND_ITEM_MESSAGES_H
#define HUD_PROMPTS_AND_ITEM_MESSAGES_H

/* Adds one item to the count in the player's pickup message, as a grenade pickup does.
   The new total can change the message to its plural form. */
void __stdcall hud_message_item_announce_single(long definition_index, long local_player_index);

/* Adds count to the player's pickup message. Ammunition pickups count the rounds that the player's weapon receives. */
void __stdcall hud_message_item_announce_quantity(long local_player_index, long definition_index, short count);

/* Ends the count of an item in the player's pickup message. The old total stays visible, but the next
   pickup starts a new count. */
void __stdcall hud_message_expire_item_count(long local_player_index, long definition_index);

/* Queue the item definition's pickup text without adding a count. */
void __stdcall hud_message_show_item_pickup(long definition_index, long local_player_index);

/* Draws the HUD of the current view. For a player with a visible HUD,
   g_hud_visibility_flags->draw_prompt_and_markers (hud_message_display.h) updates the action prompt and draws
   markers. Markers require a unit and a first
   person or following view. g_hud_visibility_flags->draw_messages draws the prompt and messages.
   The new HUD (the layout widgets for units, seats, weapons and scores, drawn by new_hud_render_current_view)
   always checks its own visibility afterward. */
void __fastcall hud_draw_for_current_player(void);

#endif
