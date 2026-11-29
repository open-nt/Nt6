// MIT License - see LICENSE
#pragma once

// The SMPTE colour bars of ntcast's test card, and the small HTTP server that hands them to a Cast device, which
// fetches what it shows by itself.

#include <QtCore/qbuffer.h>
#include <QtCore/qbytearray.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>
#include <QtNetwork/qtcpserver.h>
#include <QtNetwork/qtcpsocket.h>

#include <memory>

namespace NtCastTool {

// SMPTE EG 1-1990 colour bars at `size`: seven bars at 75%, the reverse-blue castellations under them, and a row of
// -I, 100% white, +Q, black and PLUGE (below black, black, above black) at the bottom.
inline QImage smpteBars(QSize size = QSize(1920, 1080)) {
    QImage image(size, QImage::Format_RGB32);
    const int w = size.width();
    const int h = size.height();
    const int topEnd = h * 2 / 3;
    const int middleEnd = h * 3 / 4;
    const auto x = [w](double sevenths) { return static_cast<int>(sevenths * w / 7.0 + 0.5); };
    const QColor black(19, 19, 19); // 7.5 IRE
    const QColor top[7] = {{192, 192, 192}, {192, 192, 0}, {0, 192, 192}, {0, 192, 0},
                           {192, 0, 192},   {192, 0, 0},   {0, 0, 192}};
    const QColor middle[7] = {{0, 0, 192}, black, {192, 0, 192}, black, {0, 192, 192}, black, {192, 192, 192}};
    QPainter p(&image);
    for (int i = 0; i < 7; ++i) {
        p.fillRect(QRect(x(i), 0, x(i + 1) - x(i), topEnd), top[i]);
        p.fillRect(QRect(x(i), topEnd, x(i + 1) - x(i), middleEnd - topEnd), middle[i]);
    }
    const int bottom = h - middleEnd;
    // -I, white and +Q are a bar and a quarter wide each; then black to the PLUGE under the red bar.
    const struct {
        double from, to;
        QColor color;
    } row[] = {{0, 1.25, QColor(0, 33, 76)},         {1.25, 2.5, QColor(255, 255, 255)},
               {2.5, 3.75, QColor(50, 0, 106)},      {3.75, 5, black},
               {5, 5 + 1.0 / 3, QColor(9, 9, 9)},    {5 + 1.0 / 3, 5 + 2.0 / 3, black},
               {5 + 2.0 / 3, 6, QColor(29, 29, 29)}, {6, 7, black}};
    for (const auto &part : row)
        p.fillRect(QRect(x(part.from), middleEnd, x(part.to) - x(part.from), bottom), part.color);
    p.end();
    return image;
}

inline QByteArray png(const QImage &image) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

// Answers every GET or HEAD with one file, and counts the GETs.
class FileServer : public QTcpServer {
public:
    FileServer(QByteArray body, QByteArray contentType, QObject *parent = nullptr)
        : QTcpServer(parent), m_body(std::move(body)), m_type(std::move(contentType)) {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = nextPendingConnection())
                serve(socket);
        });
    }

    int fetches() const { return m_fetches; }

private:
    void serve(QTcpSocket *socket) {
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        auto request = std::make_shared<QByteArray>(); // each connection's own
        connect(socket, &QIODevice::readyRead, socket, [this, socket, request] {
            *request += socket->readAll();
            if (!request->contains("\r\n\r\n") && request->size() < 8192)
                return;
            const QByteArray method = request->left(request->indexOf(' '));
            request->clear();
            QByteArray reply;
            if (method == "GET" || method == "HEAD") {
                reply = "HTTP/1.1 200 OK\r\nContent-Type: " + m_type +
                        "\r\nContent-Length: " + QByteArray::number(m_body.size()) +
                        "\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n";
                if (method == "GET") {
                    reply += m_body;
                    ++m_fetches;
                }
            } else {
                reply = "HTTP/1.1 405 Method Not Allowed\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            }
            socket->write(reply);
            socket->disconnectFromHost();
        });
    }

    QByteArray m_body;
    QByteArray m_type;
    int m_fetches = 0;
};

} // namespace NtCastTool
