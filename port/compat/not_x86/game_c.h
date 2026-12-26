/* Declares malloc for the freestanding C files built with the game.
   Their size_t and pointers are both four bytes on ARM64. */
#include <stddef.h>
void *malloc(size_t size);
