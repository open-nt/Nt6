// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>

#include <utility>

class QHttp2Configuration {
public:
    QHttp2Configuration() = default;

    void setServerPushEnabled(bool enable);
    bool serverPushEnabled() const;

    void setHuffmanCompressionEnabled(bool enable);
    bool huffmanCompressionEnabled() const;

    bool setSessionReceiveWindowSize(unsigned size);
    unsigned sessionReceiveWindowSize() const;

    bool setStreamReceiveWindowSize(unsigned size);
    unsigned streamReceiveWindowSize() const;

    bool setMaxFrameSize(unsigned size);
    unsigned maxFrameSize() const;

    void setMaxConcurrentStreams(unsigned value);
    unsigned maxConcurrentStreams() const;

    void swap(QHttp2Configuration &other) noexcept {
        std::swap(m_push, other.m_push);
        std::swap(m_huffman, other.m_huffman);
        std::swap(m_sessionWindow, other.m_sessionWindow);
        std::swap(m_streamWindow, other.m_streamWindow);
        std::swap(m_maxFrameSize, other.m_maxFrameSize);
        std::swap(m_maxConcurrentStreams, other.m_maxConcurrentStreams);
    }

    friend bool operator==(const QHttp2Configuration &a, const QHttp2Configuration &b) {
        return a.m_push == b.m_push && a.m_huffman == b.m_huffman && a.m_sessionWindow == b.m_sessionWindow &&
               a.m_streamWindow == b.m_streamWindow && a.m_maxFrameSize == b.m_maxFrameSize &&
               a.m_maxConcurrentStreams == b.m_maxConcurrentStreams;
    }
    friend bool operator!=(const QHttp2Configuration &a, const QHttp2Configuration &b) { return !(a == b); }

private:
    bool m_push = false;
    bool m_huffman = true;
    unsigned m_sessionWindow = 16U * 1024U * 1024U;
    unsigned m_streamWindow = 1024U * 1024U;
    unsigned m_maxFrameSize = 16384;
    unsigned m_maxConcurrentStreams = 100;
};
