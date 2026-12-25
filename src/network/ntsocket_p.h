// MIT License - see LICENSE
#pragma once
// The socket functions that Nt Network uses, under one name for the BSD sockets of POSIX and for Winsock.
//
// On POSIX the names in NtSocket are the functions of the system themselves. On Windows they are small functions
// around those of Winsock that take and return what the POSIX ones do: a socket is an int (-1 when there is none),
// a function that fails returns -1 and sets errno to the POSIX value of the error of Winsock, a buffer is a void
// pointer and a length is a size_t. So the code that calls them is the same on both.
//
// A SOCKET of Windows is a handle of the kernel, which fits in an int: Windows keeps handles below 2^24.

#ifdef _WIN32

#include <winsock2.h>

#include <ws2tcpip.h>

#include <cerrno>
#include <cstddef>
#include <cstring>
#include <string>

// Winsock does not raise SIGPIPE, and a socket of Nt is non-blocking in any case.
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#ifndef MSG_DONTWAIT
#define MSG_DONTWAIT 0
#endif
// Not errors of the C runtime of Windows; the values are those of Linux, which nothing else uses here.
#ifndef EHOSTDOWN
#define EHOSTDOWN 112112
#endif

namespace NtSocket {

// Starts Winsock for the process, once. Every function that makes a socket or looks up a name calls it.
inline void startup() {
    static const int started = [] {
        WSADATA data;
        return ::WSAStartup(MAKEWORD(2, 2), &data);
    }();
    (void)started;
}

// The POSIX error for an error of Winsock.
inline int toErrno(int wsa) {
    switch (wsa) {
    case 0:
        return 0;
    case WSAEINTR:
        return EINTR;
    case WSAEBADF:
        return EBADF;
    case WSAEACCES:
        return EACCES;
    case WSAEFAULT:
        return EFAULT;
    case WSAEINVAL:
        return EINVAL;
    case WSAEMFILE:
        return EMFILE;
    case WSAEWOULDBLOCK:
        return EWOULDBLOCK;
    case WSAEINPROGRESS:
        return EINPROGRESS;
    case WSAEALREADY:
        return EALREADY;
    case WSAENOTSOCK:
        return ENOTSOCK;
    case WSAEDESTADDRREQ:
        return EDESTADDRREQ;
    case WSAEMSGSIZE:
        return EMSGSIZE;
    case WSAEPROTOTYPE:
        return EPROTOTYPE;
    case WSAENOPROTOOPT:
        return ENOPROTOOPT;
    case WSAEPROTONOSUPPORT:
        return EPROTONOSUPPORT;
    case WSAESOCKTNOSUPPORT:
        return EPROTONOSUPPORT;
    case WSAEOPNOTSUPP:
        return EOPNOTSUPP;
    case WSAEAFNOSUPPORT:
        return EAFNOSUPPORT;
    case WSAEADDRINUSE:
        return EADDRINUSE;
    case WSAEADDRNOTAVAIL:
        return EADDRNOTAVAIL;
    case WSAENETDOWN:
        return ENETDOWN;
    case WSAENETUNREACH:
        return ENETUNREACH;
    case WSAENETRESET:
        return ENETRESET;
    case WSAECONNABORTED:
        return ECONNABORTED;
    case WSAECONNRESET:
        return ECONNRESET;
    case WSAENOBUFS:
        return ENOBUFS;
    case WSAEISCONN:
        return EISCONN;
    case WSAENOTCONN:
        return ENOTCONN;
    case WSAESHUTDOWN:
        return EPIPE;
    case WSAETIMEDOUT:
        return ETIMEDOUT;
    case WSAECONNREFUSED:
        return ECONNREFUSED;
    case WSAELOOP:
        return ELOOP;
    case WSAENAMETOOLONG:
        return ENAMETOOLONG;
    case WSAEHOSTDOWN:
        return EHOSTDOWN;
    case WSAEHOSTUNREACH:
        return EHOSTUNREACH;
    case WSANOTINITIALISED:
        return EINVAL;
    case WSA_NOT_ENOUGH_MEMORY:
        return ENOMEM;
    default:
        return EIO;
    }
}

// Sets errno from the last error of Winsock and returns -1.
inline int failed() {
    errno = toErrno(::WSAGetLastError());
    return -1;
}

inline SOCKET native(int fd) { return fd < 0 ? INVALID_SOCKET : static_cast<SOCKET>(static_cast<unsigned>(fd)); }

inline int socket(int family, int type, int protocol) {
    startup();
    const SOCKET s = ::socket(family, type, protocol);
    if (s == INVALID_SOCKET)
        return failed();
    // A program that this one starts does not get the socket.
    ::SetHandleInformation(reinterpret_cast<HANDLE>(s), HANDLE_FLAG_INHERIT, 0);
    return static_cast<int>(s);
}

inline int close(int fd) { return ::closesocket(native(fd)) == 0 ? 0 : failed(); }

inline int connect(int fd, const sockaddr *address, socklen_t length) {
    if (::connect(native(fd), address, length) == 0)
        return 0;
    // What POSIX calls "in progress" for a non-blocking socket, Winsock calls "would block".
    const int error = ::WSAGetLastError();
    errno = error == WSAEWOULDBLOCK ? EINPROGRESS : toErrno(error);
    return -1;
}

inline int bind(int fd, const sockaddr *address, socklen_t length) {
    return ::bind(native(fd), address, length) == 0 ? 0 : failed();
}

inline int listen(int fd, int backlog) { return ::listen(native(fd), backlog) == 0 ? 0 : failed(); }

inline int accept(int fd, sockaddr *address, socklen_t *length) {
    const SOCKET s = ::accept(native(fd), address, length);
    if (s == INVALID_SOCKET)
        return failed();
    ::SetHandleInformation(reinterpret_cast<HANDLE>(s), HANDLE_FLAG_INHERIT, 0);
    return static_cast<int>(s);
}

inline int getsockname(int fd, sockaddr *address, socklen_t *length) {
    return ::getsockname(native(fd), address, length) == 0 ? 0 : failed();
}

inline int getpeername(int fd, sockaddr *address, socklen_t *length) {
    return ::getpeername(native(fd), address, length) == 0 ? 0 : failed();
}

inline int setsockopt(int fd, int level, int name, const void *value, socklen_t length) {
    return ::setsockopt(native(fd), level, name, static_cast<const char *>(value), length) == 0 ? 0 : failed();
}

inline int getsockopt(int fd, int level, int name, void *value, socklen_t *length) {
    if (::getsockopt(native(fd), level, name, static_cast<char *>(value), length) != 0)
        return failed();
    // The error of a socket is one of Winsock as well.
    if (level == SOL_SOCKET && name == SO_ERROR && *length == static_cast<socklen_t>(sizeof(int))) {
        int error = 0;
        std::memcpy(&error, value, sizeof error);
        error = toErrno(error);
        std::memcpy(value, &error, sizeof error);
    }
    return 0;
}

// The sizes of Winsock are ints; what is longer is sent or received in part, as POSIX allows too.
inline int clamped(std::size_t size) { return size > 0x7fffffffu ? 0x7fffffff : static_cast<int>(size); }

inline ssize_t send(int fd, const void *data, std::size_t size, int flags) {
    const int n = ::send(native(fd), static_cast<const char *>(data), clamped(size), flags);
    return n == SOCKET_ERROR ? failed() : n;
}

inline ssize_t recv(int fd, void *data, std::size_t size, int flags) {
    const int n = ::recv(native(fd), static_cast<char *>(data), clamped(size), flags);
    return n == SOCKET_ERROR ? failed() : n;
}

inline ssize_t sendto(int fd, const void *data, std::size_t size, int flags, const sockaddr *address,
                      socklen_t length) {
    const int n = ::sendto(native(fd), static_cast<const char *>(data), clamped(size), flags, address, length);
    return n == SOCKET_ERROR ? failed() : n;
}

// A datagram that is longer than the buffer is cut, and its start returned, as POSIX does; Winsock calls it an error.
inline ssize_t recvfrom(int fd, void *data, std::size_t size, int flags, sockaddr *address, socklen_t *length) {
    const int n = ::recvfrom(native(fd), static_cast<char *>(data), clamped(size), flags, address, length);
    if (n == SOCKET_ERROR && ::WSAGetLastError() == WSAEMSGSIZE)
        return clamped(size);
    return n == SOCKET_ERROR ? failed() : n;
}

inline int poll(pollfd *fds, unsigned long count, int timeoutMs) {
    startup();
    // WSAPoll() refuses POLLPRI; Nt does not ask for it.
    const int n = ::WSAPoll(fds, count, timeoutMs);
    return n == SOCKET_ERROR ? failed() : n;
}

// Makes the socket non-blocking. Returns false if the system refuses.
inline bool setNonBlocking(int fd) {
    u_long on = 1;
    return ::ioctlsocket(native(fd), static_cast<long>(FIONBIO), &on) == 0;
}

// How many bytes the next datagram of a UDP socket has, or -1 if there is none.
inline long long pendingDatagramSize(int fd) {
    // FIONREAD counts what is queued, and says 0 both for nothing and for an empty datagram; a look tells them apart.
    u_long queued = 0;
    if (::ioctlsocket(native(fd), static_cast<long>(FIONREAD), &queued) != 0)
        return -1;
    if (queued > 0) {
        // The size of the first datagram alone: a buffer for all that is queued takes it whole.
        char small[1];
        WSABUF buffer{1, small};
        DWORD received = 0, flags = MSG_PEEK;
        if (::WSARecv(native(fd), &buffer, 1, &received, &flags, nullptr, nullptr) == 0)
            return received;
        if (::WSAGetLastError() != WSAEMSGSIZE)
            return -1;
        std::string all(queued, '\0');
        const int n = ::recv(native(fd), all.data(), clamped(all.size()), MSG_PEEK);
        return n == SOCKET_ERROR ? static_cast<long long>(queued) : n;
    }
    char c;
    const int n = ::recv(native(fd), &c, 1, MSG_PEEK);
    if (n >= 0 || ::WSAGetLastError() == WSAEMSGSIZE)
        return n > 0 ? n : 0;
    return -1;
}

// A pollfd for the socket.
inline pollfd pollEntry(int fd, short events) {
    pollfd p{};
    p.fd = native(fd);
    p.events = events;
    return p;
}

// What strerror() says, for the errors of sockets too, which the C runtime of Windows has no text for.
inline const char *errorString(int error) {
    switch (error) {
    case ECONNREFUSED:
        return "Connection refused";
    case ETIMEDOUT:
        return "Connection timed out";
    case EADDRINUSE:
        return "Address already in use";
    case EADDRNOTAVAIL:
        return "Cannot assign requested address";
    case ENETUNREACH:
        return "Network is unreachable";
    case EHOSTUNREACH:
        return "No route to host";
    case ENETDOWN:
        return "Network is down";
    case EHOSTDOWN:
        return "Host is down";
    case ECONNRESET:
        return "Connection reset by peer";
    case ECONNABORTED:
        return "Software caused connection abort";
    case ENOBUFS:
        return "No buffer space available";
    case EAFNOSUPPORT:
        return "Address family not supported by protocol";
    case EPROTONOSUPPORT:
        return "Protocol not supported";
    case EOPNOTSUPP:
        return "Operation not supported";
    case EMSGSIZE:
        return "Message too long";
    case ENOTCONN:
        return "Transport endpoint is not connected";
    case EISCONN:
        return "Transport endpoint is already connected";
    case EINPROGRESS:
        return "Operation now in progress";
    case EWOULDBLOCK:
        return "Resource temporarily unavailable";
    case ENOTSOCK:
        return "Socket operation on non-socket";
    default:
        return std::strerror(error);
    }
}

} // namespace NtSocket

#else // POSIX

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>

namespace NtSocket {

using ::accept;
using ::bind;
using ::close;
using ::connect;
using ::getpeername;
using ::getsockname;
using ::getsockopt;
using ::listen;
using ::poll;
using ::recv;
using ::recvfrom;
using ::send;
using ::sendto;
using ::setsockopt;
using ::socket;

inline void startup() {}

inline bool setNonBlocking(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    return flags >= 0 && ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) >= 0;
}

inline pollfd pollEntry(int fd, short events) { return pollfd{fd, events, 0}; }

// How many bytes the next datagram of a UDP socket has, or -1 if there is none.
inline long long pendingDatagramSize(int fd) {
    char c;
    const ssize_t n = ::recv(fd, &c, 1, MSG_PEEK | MSG_TRUNC | MSG_DONTWAIT);
    return n < 0 ? -1 : n;
}

inline const char *errorString(int error) { return std::strerror(error); }

} // namespace NtSocket

#endif
