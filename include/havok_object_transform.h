/* Object placement changes can move the rigid bodies in the object's physics component. */

#ifndef HAVOK_OBJECT_TRANSFORM_H
#define HAVOK_OBJECT_TRANSFORM_H

/* The caller sets position_unchanged only when no position is supplied. */
void __fastcall havok_object_sync_body_placement(long object_index, bool position_unchanged, bool force);

#endif
