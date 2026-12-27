/* Implement x86 pause and floating-point control for the port's C
   files. This header comes before feature macros such as _GNU_SOURCE,
   so it must not include system headers. */
#ifndef PORT_NOT_X86_NAMES_H
#define PORT_NOT_X86_NAMES_H

#if !defined(__i386__) && !defined(__x86_64__)

#define PORT_X86_NAME static __inline__ __attribute__((__always_inline__, __unused__))

#define X86_EXCEPTION_MASKS 0x1f80u
#define X86_FLUSH_BITS 0x8040u
#define ARM_STATUS_FLAGS 0x9fu
#define ARM_REPLACED_FIELDS (ARM_STATUS_FLAGS | (3u << 22) | (1u << 24))

/* ARM stores status flags in bits 0..4 and 7, rounding in 22..23
   and flush-to-zero in 24. AArch64 splits control and status. */
#if defined(__arm__)
PORT_X86_NAME unsigned int port_float_word(void) { return __builtin_arm_get_fpscr(); }
PORT_X86_NAME void port_float_word_set(unsigned int word) { __builtin_arm_set_fpscr(word); }
#elif defined(__aarch64__)
PORT_X86_NAME unsigned int port_float_word(void)
{
	unsigned long long control, status;
	__asm__ __volatile__("mrs %0, fpcr\n\tmrs %1, fpsr" : "=r"(control), "=r"(status));
	return (unsigned int)(control | (status & ARM_STATUS_FLAGS));
}
PORT_X86_NAME void port_float_word_set(unsigned int word)
{
	__asm__ __volatile__("msr fpcr, %0\n\tmsr fpsr, %1" : : "r"((unsigned long long)(word & ~ARM_STATUS_FLAGS)),
		"r"((unsigned long long)(word & ARM_STATUS_FLAGS)));
}
#endif

/* ARM and x86 store the two rounding bits in opposite orders.
   Either x86 flush bit sets ARM's single flush bit. Reading it back
   sets both x86 bits. Report all x86 exceptions as masked. */
#if defined(__arm__) || defined(__aarch64__)
PORT_X86_NAME unsigned int port_control_word(void)
{
	unsigned int word = port_float_word(), rounding = word >> 22 & 3;
	return (word & 1) | (word >> 7 & 1) << 1 | (word >> 1 & 0xf) << 2 | X86_EXCEPTION_MASKS |
		((rounding & 1) << 1 | rounding >> 1) << 13 | (word >> 24 & 1 ? X86_FLUSH_BITS : 0);
}
PORT_X86_NAME void port_control_word_set(unsigned int word)
{
	unsigned int rounding = word >> 13 & 3, preserved = port_float_word() & ~ARM_REPLACED_FIELDS;
	port_float_word_set(preserved | (word & 1) | (word >> 1 & 1) << 7 | (word >> 2 & 0xf) << 1 |
		((rounding & 1) << 1 | rounding >> 1) << 22 | (word & X86_FLUSH_BITS ? 1u << 24 : 0));
}
#else
/* On other processors, remember the word per thread without changing the hardware. */
static __thread unsigned int port_control_word_kept __attribute__((__unused__)) = X86_EXCEPTION_MASKS;
PORT_X86_NAME unsigned int port_control_word(void) { return port_control_word_kept; }
PORT_X86_NAME void port_control_word_set(unsigned int word) { port_control_word_kept = word; }
#endif

#define __builtin_ia32_stmxcsr() port_control_word()
#define __builtin_ia32_ldmxcsr(word) port_control_word_set(word)
#if defined(__arm__) || defined(__aarch64__)
#define __builtin_ia32_pause() __asm__ __volatile__("yield")
#else
#define __builtin_ia32_pause() ((void)0)
#endif

#endif

#endif
