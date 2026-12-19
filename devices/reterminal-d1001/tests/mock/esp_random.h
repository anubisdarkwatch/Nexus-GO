#pragma once
#include <sys/random.h>
#include <cassert>
inline void esp_fill_random(void *dst,size_t n){assert(getrandom(dst,n,0)==ssize_t(n));}
