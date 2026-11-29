// MIT License - see LICENSE
#pragma once

#include <QtCore/qanystringview.h>
#include <QtCore/qbytearray.h>
#include <QtCore/qshareddata.h>
#include <QtCore/qstring.h>
#include <QtProtobuf/qabstractprotobufserializer.h>
#include <QtProtobuf/qprotobufmessage.h>

#include <optional>

namespace QtProtobuf {

class AnyPrivate;

class Any : public QProtobufMessage {
public:
    enum QtProtobufFieldEnum {
        TypeUrlProtoFieldNumber = 1,
        ValueProtoFieldNumber = 2,
    };

    Any();
    ~Any() override;
    Any(const Any &other);
    Any &operator=(const Any &other);
    Any(Any &&other) noexcept;
    Any &operator=(Any &&other) noexcept;

    QString typeUrl() const;
    void setTypeUrl(const QString &typeUrl);
    QByteArray value() const;
    void setValue(const QByteArray &value);

    template <typename T> std::optional<T> unpack(QAbstractProtobufSerializer *serializer) const {
        T message;
        if (!unpackTo(serializer, &message))
            return std::nullopt;
        return message;
    }
    template <typename T>
    static Any fromMessage(QAbstractProtobufSerializer *serializer, const T &message,
                           QAnyStringView typeUrlPrefix = QAnyStringView("type.googleapis.com")) {
        return fromMessageImpl(serializer, message, typeUrlPrefix);
    }

    static const QtProtobufPrivate::QProtobufPropertyOrdering staticPropertyOrdering;
    const QtProtobufPrivate::QProtobufPropertyOrdering *propertyOrdering() const override;
    static void registerTypes();

    friend bool operator==(const Any &lhs, const Any &rhs) noexcept { return lhs.equals(rhs); }
    friend bool operator!=(const Any &lhs, const Any &rhs) noexcept { return !lhs.equals(rhs); }

protected:
    void ntClear() override;
    void ntEncode(QtProtobufPrivate::Writer &writer) const override;
    bool ntDecode(QtProtobufPrivate::Reader &reader) override;
    void ntToJson(QJsonObject &object) const override;
    bool ntFromJson(const QJsonObject &object, QString *error) override;
    QVariant ntProperty(QAnyStringView name) const override;
    bool ntSetProperty(QAnyStringView name, const QVariant &value) override;
    bool ntToJsonValue(QJsonValue *value) const override;
    bool ntFromJsonValue(const QJsonValue &value, QString *error, bool *handled) override;

private:
    bool equals(const Any &other) const noexcept;
    bool unpackTo(QAbstractProtobufSerializer *serializer, QProtobufMessage *message) const;
    static Any fromMessageImpl(QAbstractProtobufSerializer *serializer, const QProtobufMessage &message,
                               QAnyStringView typeUrlPrefix);

    QSharedDataPointer<AnyPrivate> d;
};

using AnyRepeated = QList<Any>;

} // namespace QtProtobuf
