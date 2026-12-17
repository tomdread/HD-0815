/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void *memset(void *s, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
char *strncpy(char *dst, const char *src, size_t n);
size_t strlen(const char *s);
#ifdef __cplusplus
}
#endif
