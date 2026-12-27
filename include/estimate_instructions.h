/* The processor's quick estimates of 1 / x and of 1 / the square root of x, for assembly blocks. Processors differ in
   the last digits of these, so the PC version may have a routine of its own for each (port/compat/msvc.h) that gives the
   same on every PC. What the console's processor gives is unknown. The matching build has the plain instruction. The
   names say the registers, and FROM a real in memory. */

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
