/* Object placement changes can move the rigid bodies in the object's physics component. */

#ifndef HAVOK_OBJECT_TRANSFORM_H
#define HAVOK_OBJECT_TRANSFORM_H

/* Only an omitted position sets position_unchanged. A rejected move leaves it clear.
   Machines require force. Even with force, skip point-tracked components and skip rotation-only
   updates when rotation is locked. */
void __fastcall havok_object_sync_body_placement(long object_index, bool position_unchanged, bool force);

#endif
