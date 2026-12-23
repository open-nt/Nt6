// MIT License - see LICENSE
#pragma once

// The Linux kernel's socket interface to Bluetooth (AF_BLUETOOTH), as Nt Bluetooth uses it for RFCOMM and L2CAP:
// the constants and address structures of the kernel's public ABI, written out here so that neither libbluetooth nor
// its headers are needed, the conversion of a QBluetoothAddress to the six bytes of a BD_ADDR and back, and small
// helpers for sockets.
//
// A BD_ADDR is stored least significant byte first: "00:11:22:33:44:55" is {0x55, 0x44, 0x33, 0x22, 0x11, 0x00}.
// PSMs and CIDs are little-endian 16-bit numbers.

#include <QtBluetooth/qbluetooth.h>
#include <QtBluetooth/qbluetoothaddress.h>
#include <QtBluetooth/qbluetoothserviceinfo.h>
#include <QtCore/qendian.h>

#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace NtBluetoothNative {

inline constexpr int afBluetooth = 31; // AF_BLUETOOTH
inline constexpr int btprotoL2cap = 0;
inline constexpr int btprotoRfcomm = 3;
inline constexpr int solBluetooth = 274;
inline constexpr int solL2cap = 6;
inline constexpr int l2capOptions = 1; // getsockopt(SOL_L2CAP, L2CAP_OPTIONS): struct L2capOptions
inline constexpr int btSecurity = 4;   // setsockopt(SOL_BLUETOOTH, BT_SECURITY): struct BtSecurity

// The levels of BT_SECURITY.
inline constexpr quint8 securitySdp = 0;
inline constexpr quint8 securityLow = 1;
inline constexpr quint8 securityMedium = 2;
inline constexpr quint8 securityHigh = 3;
inline constexpr quint8 securityFips = 4;

inline constexpr quint8 bdaddrBredr = 0; // the address type of a classic (BR/EDR) device

inline constexpr quint16 sdpPsm = 1;
inline constexpr int rfcommChannelMax = 30;

struct BdAddr {
    quint8 b[6];
};

// struct sockaddr_rc
struct SockaddrRc {
    sa_family_t rc_family;
    BdAddr rc_bdaddr;
    quint8 rc_channel;
};

// struct sockaddr_l2
struct SockaddrL2 {
    sa_family_t l2_family;
    quint16 l2_psm; // little-endian
    BdAddr l2_bdaddr;
    quint16 l2_cid; // little-endian
    quint8 l2_bdaddr_type;
};

// struct bt_security
struct BtSecurity {
    quint8 level;
    quint8 key_size;
};

// struct l2cap_options
struct L2capOptions {
    quint16 omtu;
    quint16 imtu;
    quint16 flush_to;
    quint8 mode;
    quint8 fcs;
    quint8 max_tx;
    quint16 txwin_size;
};

static_assert(sizeof(BdAddr) == 6, "BdAddr must be the six bytes of a BD_ADDR");
static_assert(sizeof(SockaddrRc) == 10, "SockaddrRc must have the layout of struct sockaddr_rc");
static_assert(sizeof(SockaddrL2) == 14, "SockaddrL2 must have the layout of struct sockaddr_l2");
static_assert(sizeof(BtSecurity) == 2, "BtSecurity must have the layout of struct bt_security");

inline BdAddr toBdAddr(const QBluetoothAddress &address) {
    BdAddr result = {};
    quint64 value = address.toUInt64();
    for (quint8 &byte : result.b) {
        byte = static_cast<quint8>(value & 0xffu);
        value >>= 8;
    }
    return result;
}

inline QBluetoothAddress fromBdAddr(const BdAddr &address) {
    quint64 value = 0;
    for (int i = 5; i >= 0; --i)
        value = (value << 8) | address.b[i];
    return QBluetoothAddress(value);
}

// The socket type and protocol of a QBluetoothServiceInfo::Protocol: SOCK_STREAM for RFCOMM, SOCK_SEQPACKET for
// L2CAP. False for UnknownProtocol.
inline bool socketTypeOf(QBluetoothServiceInfo::Protocol protocol, int *type, int *proto) {
    if (protocol == QBluetoothServiceInfo::RfcommProtocol) {
        *type = SOCK_STREAM;
        *proto = btprotoRfcomm;
        return true;
    }
    if (protocol == QBluetoothServiceInfo::L2capProtocol) {
        *type = SOCK_SEQPACKET;
        *proto = btprotoL2cap;
        return true;
    }
    return false;
}

// A non-blocking, close-on-exec Bluetooth socket of `protocol`; -1 with errno set if there is none, as with
// EAFNOSUPPORT on a kernel without Bluetooth.
inline int makeSocket(QBluetoothServiceInfo::Protocol protocol) {
    int type = 0;
    int proto = 0;
    if (!socketTypeOf(protocol, &type, &proto)) {
        errno = EPROTONOSUPPORT;
        return -1;
    }
#if defined(SOCK_NONBLOCK) && defined(SOCK_CLOEXEC)
    return ::socket(afBluetooth, type | SOCK_NONBLOCK | SOCK_CLOEXEC, proto);
#else
    const int fd = ::socket(afBluetooth, type, proto);
    if (fd < 0)
        return fd;
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0 || ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        ::close(fd);
        return -1;
    }
    (void)::fcntl(fd, F_SETFD, FD_CLOEXEC);
    return fd;
#endif
}

// Makes `fd` non-blocking and close-on-exec; false if it cannot be.
inline bool makeNonBlocking(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0 || ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0)
        return false;
    (void)::fcntl(fd, F_SETFD, FD_CLOEXEC);
    return true;
}

// The address of `port` (an RFCOMM channel or an L2CAP PSM) on the device `address`, for bind() and connect().
union SockaddrBt {
    sockaddr base;
    SockaddrRc rc;
    SockaddrL2 l2;
    sockaddr_storage storage;
};

inline socklen_t makeAddress(QBluetoothServiceInfo::Protocol protocol, const QBluetoothAddress &address, quint16 port,
                             SockaddrBt *out) {
    std::memset(out, 0, sizeof *out);
    if (protocol == QBluetoothServiceInfo::RfcommProtocol) {
        out->rc.rc_family = afBluetooth;
        out->rc.rc_bdaddr = toBdAddr(address);
        out->rc.rc_channel = static_cast<quint8>(port);
        return sizeof(SockaddrRc);
    }
    out->l2.l2_family = afBluetooth;
    out->l2.l2_psm = qToLittleEndian(port);
    out->l2.l2_bdaddr = toBdAddr(address);
    out->l2.l2_bdaddr_type = bdaddrBredr;
    return sizeof(SockaddrL2);
}

// bind() to `port` of the local adapter `address` (any adapter for a null address). Returns 0 or the errno.
inline int bindTo(int fd, QBluetoothServiceInfo::Protocol protocol, const QBluetoothAddress &address, quint16 port) {
    SockaddrBt addr;
    const socklen_t length = makeAddress(protocol, address, port, &addr);
    return ::bind(fd, &addr.base, length) == 0 ? 0 : errno;
}

// connect() to `port` of the remote device `address`. Returns 0 if connected, EINPROGRESS if the connection is on its
// way (wait until the socket is writable, then read connectResult()), or another errno.
inline int connectTo(int fd, QBluetoothServiceInfo::Protocol protocol, const QBluetoothAddress &address, quint16 port) {
    SockaddrBt addr;
    const socklen_t length = makeAddress(protocol, address, port, &addr);
    int rc;
    do {
        rc = ::connect(fd, &addr.base, length);
    } while (rc != 0 && errno == EINTR);
    if (rc == 0)
        return 0;
    return errno == EAGAIN || errno == EWOULDBLOCK ? EINPROGRESS : errno;
}

// The outcome of a non-blocking connect() once the socket is writable: 0 or the errno.
inline int connectResult(int fd) {
    int error = 0;
    socklen_t length = sizeof error;
    if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) != 0)
        return errno;
    return error;
}

// The address and port of one end of a Bluetooth socket (getsockname or getpeername). False for a socket of another
// family, such as one end of a socketpair().
inline bool socketAddress(int fd, bool peer, QBluetoothAddress *address, quint16 *port) {
    SockaddrBt addr;
    std::memset(&addr, 0, sizeof addr);
    socklen_t length = sizeof addr;
    const int rc = peer ? ::getpeername(fd, &addr.base, &length) : ::getsockname(fd, &addr.base, &length);
    if (rc != 0 || addr.base.sa_family != afBluetooth)
        return false;
    int type = 0;
    socklen_t typeLength = sizeof type;
    if (::getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &typeLength) != 0)
        return false;
    if (type == SOCK_STREAM) {
        *address = fromBdAddr(addr.rc.rc_bdaddr);
        *port = addr.rc.rc_channel;
    } else {
        *address = fromBdAddr(addr.l2.l2_bdaddr);
        *port = qFromLittleEndian(addr.l2.l2_psm);
    }
    return true;
}

// The BT_SECURITY level for `flags`: Secure asks for high (authenticated, MITM-protected keys), Authentication and
// Encryption for medium (an encrypted link), Authorization and NoSecurity for low. Authorization is granted by the
// BlueZ agent, not by the kernel.
inline quint8 securityLevel(QBluetooth::SecurityFlags flags) {
    if (flags.testFlag(QBluetooth::Security::Secure))
        return securityHigh;
    if (flags.testFlag(QBluetooth::Security::Authentication) || flags.testFlag(QBluetooth::Security::Encryption))
        return securityMedium;
    return securityLow;
}

// Sets BT_SECURITY of `fd` for `flags`. Returns 0 or the errno.
inline int setSecurity(int fd, QBluetooth::SecurityFlags flags) {
    BtSecurity security = {securityLevel(flags), 0};
    return ::setsockopt(fd, solBluetooth, btSecurity, &security, sizeof security) == 0 ? 0 : errno;
}

} // namespace NtBluetoothNative
