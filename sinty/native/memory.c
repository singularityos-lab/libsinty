#include <pwd.h>
#include <unistd.h>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

void sinty_release_memory(void)
{
#if defined(__GLIBC__)
	malloc_trim(0);
#endif
}

const char *sinty_passwd_home(void)
{
	struct passwd *account = getpwuid(getuid());

	return account ? account->pw_dir : NULL;
}
