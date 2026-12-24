// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>
#include <QtCore/qhashfunctions.h>

#include <utility>

class QHttp1Configuration {
public:
    QHttp1Configuration() = default;

    void setNumberOfConnectionsPerHost(qsizetype amount);
    qsizetype numberOfConnectionsPerHost() const;

    /*!
        Swaps this configuration with \a other.
    */
    void swap(QHttp1Configuration &other) noexcept { std::swap(m_connections, other.m_connections); }

    /*!
        Returns \c true if \a lhs and \a rhs hold the same settings.
    */
    friend bool operator==(const QHttp1Configuration &lhs, const QHttp1Configuration &rhs) noexcept {
        return lhs.m_connections == rhs.m_connections;
    }
    /*!
        Returns \c true if \a lhs and \a rhs hold different settings.
    */
    friend bool operator!=(const QHttp1Configuration &lhs, const QHttp1Configuration &rhs) noexcept {
        return !(lhs == rhs);
    }
    /*!
        Returns a hash of \a key, mixed with \a seed.
    */
    friend std::size_t qHash(const QHttp1Configuration &key, std::size_t seed = 0) noexcept {
        return qHash(key.m_connections, seed);
    }

private:
    qsizetype m_connections = 6;
};
