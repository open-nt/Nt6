// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qhash.h>

#include <chrono>
#include <optional>
#include <utility>

class QGrpcCallOptions {
public:
    QGrpcCallOptions() = default;

    void swap(QGrpcCallOptions &other) noexcept {
        std::swap(m_timeout, other.m_timeout);
        std::swap(m_metadata, other.m_metadata);
    }

    std::optional<std::chrono::milliseconds> deadlineTimeout() const noexcept { return m_timeout; }
    QGrpcCallOptions &setDeadlineTimeout(std::chrono::milliseconds timeout);

    const QHash<QByteArray, QByteArray> &metadata() const & noexcept { return m_metadata; }
    QGrpcCallOptions &setMetadata(const QHash<QByteArray, QByteArray> &metadata);

private:
    std::optional<std::chrono::milliseconds> m_timeout;
    QHash<QByteArray, QByteArray> m_metadata;
};
