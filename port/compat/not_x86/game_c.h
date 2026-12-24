/* The freestanding C files on the game's side also call malloc. */
#include <stddef.h>
void *malloc(size_t size);
