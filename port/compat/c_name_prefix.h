/* What the target's C compiler puts before a C name, as a string: an underscore on 32-bit Windows and nothing on ELF
   targets. A declaration that gives its name in __asm__ has to write it itself. */

#ifndef PORT_C_NAME_PREFIX_H
#define PORT_C_NAME_PREFIX_H

#if defined(__USER_LABEL_PREFIX__)
#define PORT_WORD_TEXT(word) #word
#define PORT_MACRO_TEXT(macro) PORT_WORD_TEXT(macro)  /* the text of what the macro stands for */
#define PORT_C_NAME_PREFIX PORT_MACRO_TEXT(__USER_LABEL_PREFIX__)
#else
#define PORT_C_NAME_PREFIX ""
#endif

#endif /* PORT_C_NAME_PREFIX_H */
