/* Object placement changes can move the rigid bodies in the object's physics component. */

#ifndef PHYSLIB_OBJECT_TRANSFORM_H
#define PHYSLIB_OBJECT_TRANSFORM_H

/* Moves the rigid bodies to the object's current placement.
   The caller sets position_omitted when it supplied no new position. A position that was supplied but
   rejected leaves it clear.
   Machines require force. Even with force, it skips point-tracked components (characters whose body
   follows an animation point) and skips rotation-only updates when rotation is locked. */
void __fastcall physlib_object_sync_body_placement(long object_index, bool position_omitted, bool force);

#endif
