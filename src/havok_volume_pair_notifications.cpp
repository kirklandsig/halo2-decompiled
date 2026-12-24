// @flags /O2 /GL-
// Havok (third-party physics library): tells each side of a new or removed
// pair about the other, when that side is of the kind that listens (2).

#include "havok_volume_notifications.h"

// @retail 0x315e70
void c_havok_volume_pair_notifier::slot_1(void const *value)
{
	s_havok_volume_overlap_pair const *pair = (s_havok_volume_overlap_pair const *)value;
	if (pair->a->type == 2)
	{
		c_havok_volume_pair_body *a = static_cast<c_havok_volume_pair_body *>(pair->a);
		c_havok_volume_pair_body *b = static_cast<c_havok_volume_pair_body *>(pair->b);
		c_havok_volume_overlap_receiver *handler = a->handler;
		handler->pair_added(b, s_havok_overlap_check_flag(false));
	}
	if (pair->b->type == 2)
	{
		c_havok_volume_pair_body *a = static_cast<c_havok_volume_pair_body *>(pair->a);
		c_havok_volume_pair_body *b = static_cast<c_havok_volume_pair_body *>(pair->b);
		c_havok_volume_overlap_receiver *handler = b->handler;
		handler->pair_added(a, s_havok_overlap_check_flag(false));
	}
}

// @retail 0x315ef0
void c_havok_volume_pair_notifier::slot_2(void const *value)
{
	s_havok_volume_overlap_pair const *pair = (s_havok_volume_overlap_pair const *)value;
	if (pair->a->type == 2)
	{
		c_havok_volume_pair_body *a = static_cast<c_havok_volume_pair_body *>(pair->a);
		c_havok_volume_pair_body *b = static_cast<c_havok_volume_pair_body *>(pair->b);
		a->handler->pair_removed(b);
	}
	if (pair->b->type == 2)
	{
		c_havok_volume_pair_body *a = static_cast<c_havok_volume_pair_body *>(pair->a);
		c_havok_volume_pair_body *b = static_cast<c_havok_volume_pair_body *>(pair->b);
		b->handler->pair_removed(a);
	}
}
