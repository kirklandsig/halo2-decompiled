/* port/compat/not_x86/x86_names.h: clang's own names of single x86 instructions that the port's C files use, on another
   processor. A build for one puts this in front of each of those files (-include), so it includes nothing itself: the
   file has still to say which of the C library's names it wants (_GNU_SOURCE). */
#ifndef PORT_NOT_X86_NAMES_H
#define PORT_NOT_X86_NAMES_H

#if !defined(__i386__) && !defined(__x86_64__)

#define PORT_X86_NAME static __inline__ __attribute__((__always_inline__, __unused__))

/* The processor's own word: what has happened in bits 0 to 4 and 7, the rounding in 22 and 23, small numbers taken for
   zero in 24. 64-bit ARM has the same bits in two words. */
#if defined(__arm__)
PORT_X86_NAME unsigned int port_float_word(void) { return __builtin_arm_get_fpscr(); }
PORT_X86_NAME void port_float_word_set(unsigned int word) { __builtin_arm_set_fpscr(word); }
#elif defined(__aarch64__)
PORT_X86_NAME unsigned int port_float_word(void)
{
	unsigned long long rules, happened;
	__asm__ __volatile__("mrs %0, fpcr\n\tmrs %1, fpsr" : "=r"(rules), "=r"(happened));
	return (unsigned int)(rules | (happened & 0x9f));
}
PORT_X86_NAME void port_float_word_set(unsigned int word)
{
	__asm__ __volatile__("msr fpcr, %0\n\tmsr fpsr, %1" : : "r"((unsigned long long)(word & ~0x9fu)),
		"r"((unsigned long long)(word & 0x9f)));
}
#endif

/* The control word, as a PC has it: bits 0 to 5 what has happened (no result,
   a very small operand, a division by zero, too large, too small, rounded), bit
   6 small operands taken for zero, bits 7 to 12 which of the six do not stop the
   program (all, always), bits 13 and 14 the rounding (nearest, down, up, toward
   zero), bit 15 small answers made zero. ARM has one bit for small operands and
   small answers together. */
#if defined(__arm__) || defined(__aarch64__)
PORT_X86_NAME unsigned int port_control_word(void)
{
	unsigned int word = port_float_word(), rounding = word >> 22 & 3;
	return (word & 1) | (word >> 7 & 1) << 1 | (word >> 1 & 0xf) << 2 | 0x1f80 |
		((rounding & 1) << 1 | rounding >> 1) << 13 | (word >> 24 & 1 ? 0x8040 : 0);
}
PORT_X86_NAME void port_control_word_set(unsigned int word)
{
	unsigned int rounding = word >> 13 & 3, own = port_float_word() & ~0x01c0009fu;
	port_float_word_set(own | (word & 1) | (word >> 1 & 1) << 7 | (word >> 2 & 0xf) << 1 |
		((rounding & 1) << 1 | rounding >> 1) << 22 | (word & 0x8040 ? 1u << 24 : 0));
}
#else
static __thread unsigned int port_control_word_kept __attribute__((__unused__)) = 0x1f80;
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
