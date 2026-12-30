#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>

int connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen)
{
	static int (*real_connect)(int, const struct sockaddr *, socklen_t);
	const char *denied = getenv("XMMS_TEST_DENY_SOCKET");

	if (!real_connect)
		real_connect = dlsym(RTLD_NEXT, "connect");
	if (denied && *denied && addr && addr->sa_family == AF_UNIX &&
	    addrlen > offsetof(struct sockaddr_un, sun_path))
	{
		const struct sockaddr_un *unix_addr =
			(const struct sockaddr_un *) addr;
		size_t path_size = sizeof(unix_addr->sun_path);
		size_t available = addrlen - offsetof(struct sockaddr_un, sun_path);
		size_t denied_len = strlen(denied);

		if (available < path_size)
			path_size = available;
		if (denied_len < path_size &&
		    memcmp(unix_addr->sun_path, denied, denied_len) == 0 &&
		    unix_addr->sun_path[denied_len] == '\0')
		{
			errno = ECONNREFUSED;
			return -1;
		}
	}
	return real_connect(sockfd, addr, addrlen);
}
