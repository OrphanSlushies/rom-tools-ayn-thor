/* string.h for the Android build (no system headers) */
#ifndef SHIM_STRING_H
#define SHIM_STRING_H
typedef __SIZE_TYPE__ size_t;
void *memset(void *, int, size_t);
void *memcpy(void *, const void *, size_t);
#endif
