// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qobjectdefs.h>
#include <QtCore/qstring.h>

class QCoapOption {
    Q_GADGET

public:
    enum OptionName {
        Invalid = 0,
        IfMatch = 1,
        UriHost = 3,
        Etag = 4,
        IfNoneMatch = 5,
        Observe = 6,
        UriPort = 7,
        LocationPath = 8,
        Oscore = 9,
        UriPath = 11,
        ContentFormat = 12,
        MaxAge = 14,
        UriQuery = 15,
        HopLimit = 16,
        Accept = 17,
        LocationQuery = 20,
        Block2 = 23,
        Block1 = 27,
        Size2 = 28,
        ProxyUri = 35,
        ProxyScheme = 39,
        Size1 = 60
    };
    Q_ENUM(OptionName)

    QCoapOption(OptionName name = Invalid, const QByteArray &opaqueValue = QByteArray());
    QCoapOption(OptionName name, const QString &stringValue);
    QCoapOption(OptionName name, quint32 intValue);

    void swap(QCoapOption &other) noexcept;

    OptionName name() const;
    int length() const;
    QByteArray opaqueValue() const;
    quint32 uintValue() const;
    QString stringValue() const;
    bool isValid() const;

    bool operator==(const QCoapOption &other) const;
    bool operator!=(const QCoapOption &other) const;

private:
    OptionName m_name = Invalid;
    QByteArray m_value;
};

Q_DECLARE_METATYPE(QCoapOption)
