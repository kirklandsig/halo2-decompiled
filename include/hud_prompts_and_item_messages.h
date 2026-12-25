/* The HUD offers actions for nearby objects, suggests a weapon change and reports pickups. */

#ifndef HUD_PROMPTS_AND_ITEM_MESSAGES_H
#define HUD_PROMPTS_AND_ITEM_MESSAGES_H

/* A grenade pickup adds one to the total and can change the message to its plural form. */
void __stdcall hud_message_item_announce_single(long definition_index, long player_index);

/* Ammunition pickups add the number of rounds taken from the other weapon. */
void __stdcall hud_message_item_announce_quantity(long player_index, long definition_index, short count);

/* The old total stays visible, but the next pickup starts a new count. */
void __stdcall hud_message_expire_item_count(long player_index, long definition_index);

void __stdcall hud_message_show_item_pickup(long definition_index, long player_index);

/* Camera modes 2 and 3 hide the markers but still allow prompt updates. The new HUD checks its own
   visibility after the messages and markers. */
void __fastcall hud_draw_for_current_player(void);

#endif
