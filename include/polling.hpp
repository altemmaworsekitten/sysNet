#pragma once

#ifndef NETWORK_POLLING_H
#define NETWORK_POLLING_H

#if defined(_WIN32) || defined(WIN32)

#include <windows.h>

using pollfd_t = WSAPOLLFD;

inline int poll(pollfd_t* pfd, unsigned long n, int timeout)
{
    return WSAPoll(pfd, n, timeout);
}

#else

#include <sys/poll.h>

using pollfd_t = struct pollfd;

#endif // _WIN32

#endif // NETWORK_POLLING_H