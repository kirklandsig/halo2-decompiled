/* port/compat/symbol_names.h: how the game's objects spell the names of the
   functions that the port's own C code gives them.

   The game's objects follow Microsoft's rules. On an x86 a standard-call C
   function is _Name@N, N the bytes of its arguments, and a C++ name has a
   letter for each calling convention in it. A processor that is not an x86 has
   one convention: there the C name is the plain one, and the letter is always
   A. The linker sees either spelling as an ordinary symbol, so the port's
   function takes it as its assembler name. */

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
