// MIT License - see LICENSE
//
// Linux: ptp4l's management socket. Each request is a datagram from a socket bound to a path of our own, which ptp4l
// answers; pmc does the same.
#include "qtsnplatform_p.h"
#include "qtsnptpmanagement_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace QtTsnPrivate {

namespace {

std::atomic<unsigned> g_clientCount{0};
// The transportSpecific ptp4l last answered.
std::atomic<quint8> g_transportSpecific{0};

QString errnoText(int code) { return QString::fromLocal8Bit(std::strerror(code)); }

class ManagementClient {
public:
    ManagementClient() = default;
    ~ManagementClient() {
        if (fd >= 0)
            ::close(fd);
        if (!path.isEmpty())
            ::unlink(path.constData());
    }
    ManagementClient(const ManagementClient &) = delete;
    ManagementClient &operator=(const ManagementClient &) = delete;

    bool open(const QString &server, QString *error) {
        const QByteArray serverName = QFile::encodeName(server);
        if (serverName.size() >= static_cast<qsizetype>(sizeof(sockaddr_un::sun_path))) {
            *error = QStringLiteral("%1: the path is too long").arg(server);
            return false;
        }
        fd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        if (fd < 0) {
            *error = QStringLiteral("socket: %1").arg(errnoText(errno));
            return false;
        }
        // ptp4l answers to the sender's address, so the socket needs a path of its own.
        path = QFile::encodeName(QDir::tempPath()) + "/nt-pmc." + QByteArray::number(::getpid()) + '.' +
               QByteArray::number(g_clientCount.fetch_add(1));
        sockaddr_un local{};
        local.sun_family = AF_UNIX;
        if (path.size() >= static_cast<qsizetype>(sizeof local.sun_path)) {
            *error = QStringLiteral("%1: the path is too long").arg(QFile::decodeName(path));
            path.clear();
            return false;
        }
        std::memcpy(local.sun_path, path.constData(), static_cast<std::size_t>(path.size()));
        ::unlink(path.constData());
        if (::bind(fd, reinterpret_cast<sockaddr *>(&local), sizeof local) != 0) {
            *error = QStringLiteral("bind %1: %2").arg(QFile::decodeName(path), errnoText(errno));
            path.clear();
            return false;
        }
        std::memset(&remote, 0, sizeof remote);
        remote.sun_family = AF_UNIX;
        std::memcpy(remote.sun_path, serverName.constData(), static_cast<std::size_t>(serverName.size()));
        return true;
    }

    // The errno of the last request that could not be sent, or 0.
    int sendError = 0;
    // Whether the last request went unanswered.
    bool timedOut = false;
    // The transportSpecific of the requests: 0, or 1 for a ptp4l configured for 802.1AS (gPTP.cfg).
    quint8 transportSpecific = 0;

    bool get(quint16 id, quint8 domain, int timeoutMs, QByteArray *data, QString *error) {
        const quint16 sequence = ++lastSequence;
        timedOut = false;
        const QByteArray request =
            Ptp::managementMessage(id, Ptp::ActionGet, sequence, domain, QByteArray(), transportSpecific);
        if (::sendto(fd, request.constData(), static_cast<std::size_t>(request.size()), 0,
                     reinterpret_cast<const sockaddr *>(&remote), sizeof remote) < 0) {
            const int code = errno;
            sendError = code;
            *error = code == ENOENT || code == ECONNREFUSED ? QStringLiteral("ptp4l is not running (no socket at %1)")
                                                                  .arg(QString::fromLocal8Bit(remote.sun_path))
                                                            : QStringLiteral("ptp4l: %1").arg(errnoText(code));
            return false;
        }
        char buffer[1024];
        for (;;) {
            pollfd p{fd, POLLIN, 0};
            int rc = 0;
            do {
                rc = ::poll(&p, 1, timeoutMs);
            } while (rc < 0 && errno == EINTR);
            if (rc <= 0) {
                timedOut = rc == 0;
                *error = QStringLiteral("ptp4l did not answer (domain %1)").arg(domain);
                return false;
            }
            const ssize_t n = ::recv(fd, buffer, sizeof buffer, 0);
            if (n < 0) {
                *error = QStringLiteral("ptp4l: %1").arg(errnoText(errno));
                return false;
            }
            Ptp::Reply reply;
            if (!Ptp::parseManagement(QByteArray(buffer, static_cast<qsizetype>(n)), &reply) ||
                reply.sequenceId != sequence)
                continue; // an answer to an earlier request, or from another port
            if (reply.error) {
                *error = QStringLiteral("ptp4l refused management id 0x%1 (error 0x%2)")
                             .arg(id, 4, 16, QLatin1Char('0'))
                             .arg(reply.errorId, 4, 16, QLatin1Char('0'));
                return false;
            }
            if (reply.managementId != id)
                continue;
            *data = reply.data;
            return true;
        }
    }

    sockaddr_un remote{};
    QByteArray path;
    int fd = -1;
    quint16 lastSequence = 0;
};

} // namespace

namespace {

bool query(const QString &serverPath, int domain, int timeoutMs, QTsnTimeSync::Status *status, QString *error,
           int *sendError) {
    *status = QTsnTimeSync::Status();
    ManagementClient client;
    if (!client.open(serverPath, error))
        return false;
    const auto d = static_cast<quint8>(domain);
    client.transportSpecific = g_transportSpecific.load();
    for (quint16 id : {Ptp::CurrentDataSet, Ptp::PortDataSet, Ptp::ParentDataSet, Ptp::TimeStatusNp}) {
        QByteArray data;
        bool answered = client.get(id, d, timeoutMs, &data, error);
        if (!answered && client.timedOut && id == Ptp::CurrentDataSet) {
            // ptp4l ignores requests whose transportSpecific is not its own: 1 with 802.1AS (gPTP), 0 otherwise.
            client.transportSpecific = client.transportSpecific ? 0 : 1;
            answered = client.get(id, d, timeoutMs, &data, error);
            if (answered)
                g_transportSpecific = client.transportSpecific;
        }
        if (!answered) {
            *sendError = client.sendError;
            return false;
        }
        // TIME_STATUS_NP comes last: its offset is in whole nanoseconds, where CURRENT_DATA_SET's is rounded.
        if (!Ptp::readDataSet(id, data, status)) {
            *error = QStringLiteral("ptp4l sent a short data set 0x%1").arg(id, 4, 16, QLatin1Char('0'));
            return false;
        }
    }
    status->valid = true;
    return true;
}

} // namespace

bool queryTimeSync(const QString &serverPath, int domain, int timeoutMs, QTsnTimeSync::Status *status, QString *error) {
    int sendError = 0;
    if (query(serverPath, domain, timeoutMs, status, error, &sendError))
        return true;
    // ptp4l's own socket belongs to root; its read-only one (linuxptp 4) answers the same requests for anyone.
    const QString readOnly = QStringLiteral("/var/run/ptp4lro");
    if ((sendError == EACCES || sendError == EPERM) && serverPath == QLatin1String("/var/run/ptp4l")) {
        QString roError;
        int roSendError = 0;
        if (query(readOnly, domain, timeoutMs, status, &roError, &roSendError)) {
            error->clear();
            return true;
        }
        if (roSendError == EACCES || roSendError == EPERM)
            *error = QStringLiteral("ptp4l refused this program on %1 and %2; Ubuntu's AppArmor profile for ptp4l "
                                    "answers only programs whose socket is under /run, such as those run as root")
                         .arg(serverPath, readOnly);
        else if (roSendError != ENOENT && roSendError != ECONNREFUSED)
            *error = roError;
    }
    return false;
}

} // namespace QtTsnPrivate
