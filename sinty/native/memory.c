#if defined(__GLIBC__)
#include <malloc.h>
#endif

void sinty_release_memory(void)
{
#if defined(__GLIBC__)
	malloc_trim(0);
#endif
}
