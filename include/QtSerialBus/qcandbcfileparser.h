// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qstringview.h>
#include <QtSerialBus/qcancommondefinitions.h>
#include <QtSerialBus/qcanmessagedescription.h>
#include <QtSerialBus/qcanuniqueiddescription.h>

#include <memory>

class QCanDbcFileParserPrivate;

class QCanDbcFileParser {
public:
    enum class Error : quint8 { None = 0, FileReading, Parsing };

    using ValueDescriptions = QHash<quint32, QString>;
    using SignalValueDescriptions = QHash<QString, ValueDescriptions>;
    using MessageValueDescriptions = QHash<QtCanBus::UniqueId, SignalValueDescriptions>;

    QCanDbcFileParser();
    QCanDbcFileParser(const QCanDbcFileParser &) = delete;
    QCanDbcFileParser &operator=(const QCanDbcFileParser &) = delete;
    ~QCanDbcFileParser();

    bool parse(const QString &fileName);
    bool parse(const QStringList &fileNames);
    bool parseData(QStringView data);

    QList<QCanMessageDescription> messageDescriptions() const;
    MessageValueDescriptions messageValueDescriptions() const;

    Error error() const;
    QString errorString() const;
    QStringList warnings() const;

    static QCanUniqueIdDescription uniqueIdDescription();

private:
    std::unique_ptr<QCanDbcFileParserPrivate> d;
};
