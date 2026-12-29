/* Give each C definition the assembler name that the game calls.
   PORT_SYMBOL(name, symbol) stands behind a declaration. It takes the plain
   C name and the x86 symbol. PORT_CC(letter) gives the letter of the calling
   convention inside a C++ name, as in "?SetFence@D3D@@Y" PORT_CC("G") "KK@Z".
   On 32-bit x86 a stdcall name is _Name@N, where N counts argument
   bytes. C++ names encode the calling convention with a letter.
   On ARM the C name stays plain and the C++ letter is always A. */

#ifndef PORT_SYMBOL_NAMES_H
#define PORT_SYMBOL_NAMES_H

#if defined(__i386__) || defined(__x86_64__)
#define PORT_SYMBOL(name, symbol) __asm__(symbol)
#define PORT_CC(letter) letter
#else
#define PORT_SYMBOL(name, symbol) __asm__(#name)
#define PORT_CC(letter) "A"
#endif

#endif /* PORT_SYMBOL_NAMES_H */
