/* Bends a chain of two bones, such as an arm, so that its end reaches a target. */

#ifndef TWO_BONE_CHAIN_H
#define TWO_BONE_CHAIN_H

struct transform4x3f;

/* Bends both bones in the plane through the root, the old middle joint and the target.
   Pulls the target within 98% of full reach and copies it to end. Leaves all transforms alone
   if either bone or the distance from root to target has squared length at most 0.0001. */
void __fastcall two_bone_chain_reach_target(
	transform4x3f *target, transform4x3f *end, transform4x3f *root, transform4x3f *mid);

#endif
