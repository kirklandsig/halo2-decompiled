// @flags /O2 /GL-
// Notifies each query volume when another body's bounds begin or end an overlap with it.
// A handle of type k_physlib_broadphase_volume_kind belongs to a query volume. If both bodies are volumes, each
// receives the other body in its own overlap callbacks.

#include "physlib_shape_owner.h"
#include "physlib_volume_notifications.h"

// Tells each volume in the pair that the other body has entered its bounds.
// The broad phase reports a new pair, so the volume skips the duplicate check used during refiltering.
// @retail 0x315e70
void c_physlib_volume_pair_notifier::pair_added(void const *overlap)
{
	s_physlib_volume_overlap_pair const *pair = (s_physlib_volume_overlap_pair const *)overlap;
	if (pair->a->type == k_physlib_broadphase_volume_kind)
	{
		c_physlib_volume_pair_body *a = static_cast<c_physlib_volume_pair_body *>(pair->a);
		c_physlib_volume_pair_body *b = static_cast<c_physlib_volume_pair_body *>(pair->b);
		c_physlib_volume_overlap_receiver *handler = a->handler;
		handler->add_body(b, s_physlib_overlap_check_flag(false));
	}
	if (pair->b->type == k_physlib_broadphase_volume_kind)
	{
		c_physlib_volume_pair_body *a = static_cast<c_physlib_volume_pair_body *>(pair->a);
		c_physlib_volume_pair_body *b = static_cast<c_physlib_volume_pair_body *>(pair->b);
		c_physlib_volume_overlap_receiver *handler = b->handler;
		handler->add_body(a, s_physlib_overlap_check_flag(false));
	}
}

// Tells each volume in the pair that the other body has left its bounds.
// The volume receives the removal even if a listener rejected the body when the overlap began.
// @retail 0x315ef0
void c_physlib_volume_pair_notifier::pair_removed(void const *overlap)
{
	s_physlib_volume_overlap_pair const *pair = (s_physlib_volume_overlap_pair const *)overlap;
	if (pair->a->type == k_physlib_broadphase_volume_kind)
	{
		c_physlib_volume_pair_body *a = static_cast<c_physlib_volume_pair_body *>(pair->a);
		c_physlib_volume_pair_body *b = static_cast<c_physlib_volume_pair_body *>(pair->b);
		a->handler->remove_body(b);
	}
	if (pair->b->type == k_physlib_broadphase_volume_kind)
	{
		c_physlib_volume_pair_body *a = static_cast<c_physlib_volume_pair_body *>(pair->a);
		c_physlib_volume_pair_body *b = static_cast<c_physlib_volume_pair_body *>(pair->b);
		b->handler->remove_body(a);
	}
}
