/* An approaching player can delay the removal of an abandoned item.
   A flag, bomb or ball that falls below the level's height limit can return home. */

#ifndef ITEM_ABANDONMENT_TESTS_H
#define ITEM_ABANDONMENT_TESTS_H

/* Returns true if a player less than 10 units away moves faster than 1.5 units per second
   and less than 15 degrees off a direct approach. The test ignores height and vertical speed. */
bool __fastcall object_has_approaching_player(long object_index);

/* Returns true if the item is below the height at which the level treats it as lost.
   A carried item uses the carrier's head position. A loose item uses its own world position.
   The first spawn settings entry gives this height, called the kill plane.
   A zero height disables the test. The item index check rejects zero and lets NONE through. */
bool __fastcall item_is_below_kill_plane(long item_index);

#endif
