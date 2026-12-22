// MIT License - see LICENSE
#include <QtSerialBus/qcanmessagedescription.h>

class QCanMessageDescriptionPrivate : public QSharedData {
public:
    QtCanBus::UniqueId uniqueId{0};
    QString name;
    quint8 size = 0;
    QString transmitter;
    QString comment;
    QList<QCanSignalDescription> descriptions;
};

/*!
    \class QCanMessageDescription
    \inmodule NtSerialBus
    \brief The QCanMessageDescription class describes a message of a CAN bus and its signals.
    \since 6.5

    A message is the meaning of the frames of one unique identifier: their size and the signals
    that they carry. QCanFrameProcessor decodes and encodes frames with them, and
    QCanDbcFileParser reads them from DBC files.

    \code
    QCanSignalDescription speed;
    speed.setName(QStringLiteral("Speed"));
    speed.setDataEndian(QSysInfo::LittleEndian);
    speed.setDataFormat(QtCanBus::DataFormat::UnsignedInteger);
    speed.setStartBit(0);
    speed.setBitLength(16);
    speed.setFactor(0.01);
    speed.setPhysicalUnit(QStringLiteral("km/h"));

    QCanMessageDescription message;
    message.setUniqueId(QtCanBus::UniqueId{0x123});
    message.setName(QStringLiteral("VehicleSpeed"));
    message.setSize(8);
    message.addSignalDescription(speed);
    \endcode

    \differences
    None known.
    \enddifferences

    \sa QCanSignalDescription, QCanFrameProcessor
*/

/*!
    Constructs an empty description, which is not valid.
*/
QCanMessageDescription::QCanMessageDescription() : d(new QCanMessageDescriptionPrivate) {}

/*!
    Constructs a copy of \a other.
*/
QCanMessageDescription::QCanMessageDescription(const QCanMessageDescription &other) = default;

/*!
    Constructs a description by moving \a other into it.
*/
QCanMessageDescription::QCanMessageDescription(QCanMessageDescription &&other) noexcept = default;

/*!
    Destroys the description.
*/
QCanMessageDescription::~QCanMessageDescription() = default;

/*!
    Assigns \a other to this description and returns a reference to it.
*/
QCanMessageDescription &QCanMessageDescription::operator=(const QCanMessageDescription &other) = default;

/*!
    Moves \a other into this description and returns a reference to it.
*/
QCanMessageDescription &QCanMessageDescription::operator=(QCanMessageDescription &&other) noexcept = default;

/*!
    Returns \c true if the message has at least one signal description and all of them are valid;
    otherwise returns \c false.

    \sa QCanSignalDescription::isValid()
*/
bool QCanMessageDescription::isValid() const {
    if (d->descriptions.isEmpty())
        return false;
    for (const QCanSignalDescription &description : d->descriptions)
        if (!description.isValid())
            return false;
    return true;
}

/*!
    Returns the unique identifier of the message.

    \sa setUniqueId(), QCanUniqueIdDescription
*/
QtCanBus::UniqueId QCanMessageDescription::uniqueId() const { return d->uniqueId; }

/*!
    Sets the unique identifier of the message to \a id.

    \sa uniqueId()
*/
void QCanMessageDescription::setUniqueId(QtCanBus::UniqueId id) { d->uniqueId = id; }

/*!
    Returns the name of the message.

    \sa setName()
*/
QString QCanMessageDescription::name() const { return d->name; }

/*!
    Sets the name of the message to \a name.

    \sa name()
*/
void QCanMessageDescription::setName(const QString &name) { d->name = name; }

/*!
    Returns the size of the payload of the message, in bytes.

    \sa setSize()
*/
quint8 QCanMessageDescription::size() const { return d->size; }

/*!
    Sets the size of the payload of the message to \a size bytes: up to 8 for classic CAN and up to
    64 for CAN FD.

    \sa size()
*/
void QCanMessageDescription::setSize(quint8 size) { d->size = size; }

/*!
    Returns the name of the node that sends the message. It is for information only.

    \sa setTransmitter()
*/
QString QCanMessageDescription::transmitter() const { return d->transmitter; }

/*!
    Sets the name of the node that sends the message to \a transmitter.

    \sa transmitter()
*/
void QCanMessageDescription::setTransmitter(const QString &transmitter) { d->transmitter = transmitter; }

/*!
    Returns the comment on the message. It is for information only.

    \sa setComment()
*/
QString QCanMessageDescription::comment() const { return d->comment; }

/*!
    Sets the comment on the message to \a text.

    \sa comment()
*/
void QCanMessageDescription::setComment(const QString &text) { d->comment = text; }

/*!
    Returns the descriptions of the signals of the message.

    \sa setSignalDescriptions(), addSignalDescription()
*/
QList<QCanSignalDescription> QCanMessageDescription::signalDescriptions() const { return d->descriptions; }

/*!
    Returns the description of the signal \a name, or an empty description if the message has no
    such signal.
*/
QCanSignalDescription QCanMessageDescription::signalDescriptionForName(const QString &name) const {
    for (const QCanSignalDescription &description : d->descriptions)
        if (description.name() == name)
            return description;
    return QCanSignalDescription();
}

/*!
    Removes the descriptions of all signals.
*/
void QCanMessageDescription::clearSignalDescriptions() { d->descriptions.clear(); }

/*!
    Adds \a description to the signals of the message, replacing the description of a signal of
    the same name.
*/
void QCanMessageDescription::addSignalDescription(const QCanSignalDescription &description) {
    for (QCanSignalDescription &existing : d->descriptions) {
        if (existing.name() == description.name()) {
            existing = description;
            return;
        }
    }
    d->descriptions.append(description);
}

/*!
    Sets the signals of the message to \a descriptions. Of several descriptions with one name, the
    last is kept.
*/
void QCanMessageDescription::setSignalDescriptions(const QList<QCanSignalDescription> &descriptions) {
    d->descriptions.clear();
    for (const QCanSignalDescription &description : descriptions)
        addSignalDescription(description);
}
