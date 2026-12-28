#ifndef HAVOK_FLOATING_POINT_H
#define HAVOK_FLOATING_POINT_H

/* Physics steps and queries mask floating-point exceptions and clear the status flags. */
enum
{
	k_fpu_default_control = 0x9001f,
	k_fpu_exception_mask = 0x8001f,
	k_fpu_all_control_mask = 0xfffff
};

#define k_sse_exception_mask 0x1f80
#define k_sse_exception_status_mask 0x3f
#define k_sse_clear_exception_flags_mask 0xffffffc0

#endif
