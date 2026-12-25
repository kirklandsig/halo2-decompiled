#ifndef ARRAY_CONSTRUCTION_H
#define ARRAY_CONSTRUCTION_H

typedef void *(__fastcall *constructor_proc)(void *);
void __stdcall vector_constructor_iterator(void *array, unsigned size, int count, constructor_proc constructor);

#endif
