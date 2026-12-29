/* Macros for assembly blocks that estimate 1 / x (INVERSE) or 1 / the square root of x (INVERSE_ROOT).
   ROOTS works on all four reals in the register. The other macros work on the lowest real.
   The first register gets the result. The input comes from the second register if named, from memory
   with FROM, or from the first register otherwise.
   Processors differ in the last digits of these estimates, so the PC version may use its own routines
   (port/compat/msvc.h) to give the same results on every PC. What the console's processor gives is
   unknown. The matching build uses the plain instructions. */

#ifndef ESTIMATE_INSTRUCTIONS_H
#define ESTIMATE_INSTRUCTIONS_H

#if GAME_BUILD && defined(PORT_RSQRTPS_XMM0)
#define ESTIMATE_INVERSE_ROOTS_XMM0 PORT_RSQRTPS_XMM0
#define ESTIMATE_INVERSE_ROOT_XMM0 PORT_RSQRTSS_XMM0
#define ESTIMATE_INVERSE_ROOT_XMM0_FROM(x) PORT_RSQRTSS_XMM0_FROM(x)
#define ESTIMATE_INVERSE_XMM1_XMM0 PORT_RCPSS_XMM1_XMM0
#define ESTIMATE_INVERSE_XMM0_FROM(x) PORT_RCPSS_XMM0_FROM(x)
#else
#define ESTIMATE_INVERSE_ROOTS_XMM0 rsqrtps xmm0, xmm0
#define ESTIMATE_INVERSE_ROOT_XMM0 rsqrtss xmm0, xmm0
#define ESTIMATE_INVERSE_ROOT_XMM0_FROM(x) rsqrtss xmm0, x
#define ESTIMATE_INVERSE_XMM1_XMM0 rcpss xmm1, xmm0
#define ESTIMATE_INVERSE_XMM0_FROM(x) rcpss xmm0, x
#endif

#endif
