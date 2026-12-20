// MIT License - see LICENSE
#pragma once

#include <QtCoap/qcoapglobal.h>
#include <QtCoap/qcoapoption.h>
#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>

class QCoapMessage {
public:
    enum class Type { Confirmable, NonConfirmable, Acknowledgment, Reset };

    QCoapMessage();
    QCoapMessage(const QCoapMessage &other);
    QCoapMessage(QCoapMessage &&other) noexcept;
    QCoapMessage &operator=(const QCoapMessage &other);
    QCoapMessage &operator=(QCoapMessage &&other) noexcept;
    ~QCoapMessage();

    void swap(QCoapMessage &other) noexcept;

    quint8 version() const;
    Type type() const;
    QByteArray token() const;
    quint8 tokenLength() const;
    quint16 messageId() const;
    QByteArray payload() const;

    void setVersion(quint8 version);
    void setType(const Type &type);
    void setToken(const QByteArray &token);
    void setMessageId(quint16 id);
    void setPayload(const QByteArray &payload);

    QCoapOption optionAt(int index) const;
    QCoapOption option(QCoapOption::OptionName name) const;
    bool hasOption(QCoapOption::OptionName name) const;
    const QList<QCoapOption> &options() const;
    QList<QCoapOption> options(QCoapOption::OptionName name) const;
    int optionCount() const;
    bool isOptionsEmpty() const;

    void addOption(QCoapOption::OptionName name, const QByteArray &value = QByteArray());
    void addOption(const QCoapOption &option);
    void removeOption(const QCoapOption &option);
    void removeOption(QCoapOption::OptionName name);
    void clearOptions();

private:
    quint8 m_version = 1;
    Type m_type = Type::NonConfirmable;
    quint16 m_messageId = 0;
    QByteArray m_token;
    QList<QCoapOption> m_options;
    QByteArray m_payload;
};

Q_DECLARE_METATYPE(QCoapMessage)
