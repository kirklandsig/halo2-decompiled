#ifndef PHYSLIB_FLOATING_POINT_H
#define PHYSLIB_FLOATING_POINT_H

/* Physics steps and queries mask x87 and SSE exceptions before the work and clear the status flags afterward.
   The x87 exception mask selects only the exception bits of k_fpu_default_control. The full mask also
   selects 53-bit precision and rounding to nearest.
   To clear the SSE status flags, AND the register with k_sse_clear_exception_flags_mask,
   the complement of k_sse_exception_status_mask. */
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
