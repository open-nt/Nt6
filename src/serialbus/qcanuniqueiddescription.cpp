// MIT License - see LICENSE
#include <QtSerialBus/qcanuniqueiddescription.h>

class QCanUniqueIdDescriptionPrivate : public QSharedData {
public:
    QtCanBus::DataSource source = QtCanBus::DataSource::FrameId;
    quint16 startBit = 0;
    quint8 bitLength = 0;
    QSysInfo::Endian endian = QSysInfo::LittleEndian;
};

/*!
    \class QCanUniqueIdDescription
    \inmodule NtSerialBus
    \brief The QCanUniqueIdDescription class says where the unique identifier of a message lies in a
    CAN frame.
    \since 6.5

    QCanFrameProcessor reads the unique identifier of each frame with it to find the
    QCanMessageDescription of the frame, and writes it when it prepares a frame. Most protocols
    use the frame identifier itself, which is what QCanDbcFileParser::uniqueIdDescription()
    returns; others, such as some of J1939's, keep it in the payload:

    \code
    QCanUniqueIdDescription id;
    id.setSource(QtCanBus::DataSource::FrameId);
    id.setStartBit(0);
    id.setBitLength(29);
    processor.setUniqueIdDescription(id);
    \endcode

    Bits are numbered as for QCanSignalDescription.

    \differences
    None known.
    \enddifferences

    \sa QCanFrameProcessor, QCanSignalDescription
*/

/*!
    Constructs an empty description: its source is the frame identifier, its endianness little
    endian, and its bit length 0, so that it is not valid.
*/
QCanUniqueIdDescription::QCanUniqueIdDescription() : d(new QCanUniqueIdDescriptionPrivate) {}

/*!
    Constructs a copy of \a other.
*/
QCanUniqueIdDescription::QCanUniqueIdDescription(const QCanUniqueIdDescription &other) = default;

/*!
    Constructs a description by moving \a other into it.
*/
QCanUniqueIdDescription::QCanUniqueIdDescription(QCanUniqueIdDescription &&other) noexcept = default;

/*!
    Destroys the description.
*/
QCanUniqueIdDescription::~QCanUniqueIdDescription() = default;

/*!
    Assigns \a other to this description and returns a reference to it.
*/
QCanUniqueIdDescription &QCanUniqueIdDescription::operator=(const QCanUniqueIdDescription &other) = default;

/*!
    Moves \a other into this description and returns a reference to it.
*/
QCanUniqueIdDescription &QCanUniqueIdDescription::operator=(QCanUniqueIdDescription &&other) noexcept = default;

/*!
    Returns \c true if the bit length is greater than 0 and at most 32, the size of
    QtCanBus::UniqueId; otherwise returns \c false.
*/
bool QCanUniqueIdDescription::isValid() const { return d->bitLength > 0 && d->bitLength <= 32; }

/*!
    Returns the part of the frame that holds the identifier.

    \sa setSource()
*/
QtCanBus::DataSource QCanUniqueIdDescription::source() const { return d->source; }

/*!
    Sets the part of the frame that holds the identifier to \a source.

    \sa source()
*/
void QCanUniqueIdDescription::setSource(QtCanBus::DataSource source) { d->source = source; }

/*!
    Returns the bit at which the identifier starts.

    \sa setStartBit()
*/
quint16 QCanUniqueIdDescription::startBit() const { return d->startBit; }

/*!
    Sets the bit at which the identifier starts to \a bit.

    \sa startBit()
*/
void QCanUniqueIdDescription::setStartBit(quint16 bit) { d->startBit = bit; }

/*!
    Returns the number of bits of the identifier.

    \sa setBitLength()
*/
quint8 QCanUniqueIdDescription::bitLength() const { return d->bitLength; }

/*!
    Sets the number of bits of the identifier to \a length.

    \sa bitLength()
*/
void QCanUniqueIdDescription::setBitLength(quint8 length) { d->bitLength = length; }

/*!
    Returns the byte order of the identifier.

    \sa setEndian()
*/
QSysInfo::Endian QCanUniqueIdDescription::endian() const { return d->endian; }

/*!
    Sets the byte order of the identifier to \a endian.

    \sa endian()
*/
void QCanUniqueIdDescription::setEndian(QSysInfo::Endian endian) { d->endian = endian; }
