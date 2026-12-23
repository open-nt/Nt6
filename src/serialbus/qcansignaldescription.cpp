// MIT License - see LICENSE
#include <QtSerialBus/qcansignaldescription.h>

#include <QtCore/qnumeric.h>

class QCanSignalDescriptionPrivate : public QSharedData {
public:
    QString name;
    QString unit;
    QString receiver;
    QString comment;
    QtCanBus::DataSource source = QtCanBus::DataSource::Payload;
    QSysInfo::Endian endian = QSysInfo::BigEndian;
    QtCanBus::DataFormat format = QtCanBus::DataFormat::SignedInteger;
    quint16 startBit = 0;
    quint16 bitLength = 0;
    double factor = qQNaN();
    double offset = qQNaN();
    double scaling = qQNaN();
    double minimum = qQNaN();
    double maximum = qQNaN();
    QtCanBus::MultiplexState muxState = QtCanBus::MultiplexState::None;
    QCanSignalDescription::MultiplexSignalValues muxSignals;
};

/*!
    \class QCanSignalDescription
    \inmodule NtSerialBus
    \brief The QCanSignalDescription class describes one value, a signal, carried by the frames of a
    CAN message.
    \since 6.5

    A signal is a run of bits of the payload or of the frame identifier (dataSource()), read as an
    integer, a floating point number or text (dataFormat()), in an order (dataEndian()), and
    converted to a physical value:

    \c{physical = scaling * (raw * factor + offset)}

    Each of factor(), offset() and scaling() that is NaN, as it is by default, is left out of the
    conversion. Without any of them a signal decodes to an integer (\c qlonglong or
    \c qulonglong); with one, to a \c double.

    \section2 Bit numbering

    Bits are counted from the least significant bit of each byte: bit 0 is the least significant
    bit of the first byte and bit 15 the most significant bit of the second. For a little-endian
    signal startBit() is its least significant bit and the signal runs to higher bits; for a
    big-endian signal (the default) it is its most significant bit, and the signal runs down through
    the byte and on to the most significant bit of the next byte, as in DBC files. Two 12-bit
    values packed into three bytes start at bits 0 and 12 when they are little endian, and at bits
    7 and 11 when they are big endian. A signal in the frame identifier reads the identifier as the
    four bytes of a little-endian \c quint32.

    \section2 Multiplexing

    The value of a switch signal (QtCanBus::MultiplexState::MultiplexorSwitch) can choose which other
    signals a frame carries. Each multiplexed signal lists, with addMultiplexSignal(), the switches
    and the values of each for which it is present:

    \code
    QCanSignalDescription mode;                    // the switch
    mode.setName(QStringLiteral("Mode"));
    mode.setMultiplexState(QtCanBus::MultiplexState::MultiplexorSwitch);
    ...
    QCanSignalDescription temperature;             // present when Mode is 1
    temperature.setName(QStringLiteral("Temperature"));
    temperature.setMultiplexState(QtCanBus::MultiplexState::MultiplexedSignal);
    temperature.addMultiplexSignal(QStringLiteral("Mode"), 1);
    \endcode

    \differences
    minimum() and maximum() are kept for information: QCanFrameProcessor does not check decoded
    values against them, but clamps values to the bits of the signal when it encodes.
    \enddifferences

    \sa QCanMessageDescription, QCanFrameProcessor
*/

/*!
    \class QCanSignalDescription::MultiplexValueRange
    \inmodule NtSerialBus
    \brief The MultiplexValueRange struct holds a range of values of a switch signal.
    \since 6.5

    The range includes both its minimum and its maximum.
*/

/*!
    \variable QCanSignalDescription::MultiplexValueRange::minimum

    The lowest value of the range.
*/

/*!
    \variable QCanSignalDescription::MultiplexValueRange::maximum

    The highest value of the range.
*/

/*!
    \typedef QCanSignalDescription::MultiplexValues

    A list of MultiplexValueRange: the values of one switch for which a signal is present.
*/

/*!
    \typedef QCanSignalDescription::MultiplexSignalValues

    A hash of the names of switch signals to their MultiplexValues.
*/

/*!
    Constructs an empty description, which is not valid.
*/
QCanSignalDescription::QCanSignalDescription() : d(new QCanSignalDescriptionPrivate) {}

/*!
    Constructs a copy of \a other.
*/
QCanSignalDescription::QCanSignalDescription(const QCanSignalDescription &other) = default;

/*!
    Constructs a description by moving \a other into it.
*/
QCanSignalDescription::QCanSignalDescription(QCanSignalDescription &&other) noexcept = default;

/*!
    Destroys the description.
*/
QCanSignalDescription::~QCanSignalDescription() = default;

/*!
    Assigns \a other to this description and returns a reference to it.
*/
QCanSignalDescription &QCanSignalDescription::operator=(const QCanSignalDescription &other) = default;

/*!
    Moves \a other into this description and returns a reference to it.
*/
QCanSignalDescription &QCanSignalDescription::operator=(QCanSignalDescription &&other) noexcept = default;

/*!
    Returns \c true if the description can be used: it has a name, a bit length from 1 to 64 (32
    for \c Float, 64 for \c Double, a multiple of 8 for \c AsciiString, which may be longer), and a
    multiplexed signal names at least one switch. Otherwise returns \c false.
*/
bool QCanSignalDescription::isValid() const {
    if (d->name.isEmpty() || d->bitLength == 0)
        return false;
    switch (d->format) {
    case QtCanBus::DataFormat::Float:
        if (d->bitLength != 32)
            return false;
        break;
    case QtCanBus::DataFormat::Double:
        if (d->bitLength != 64)
            return false;
        break;
    case QtCanBus::DataFormat::AsciiString:
        if (d->bitLength % 8 != 0)
            return false;
        break;
    default:
        if (d->bitLength > 64)
            return false;
        break;
    }
    const bool multiplexed = d->muxState == QtCanBus::MultiplexState::MultiplexedSignal ||
                             d->muxState == QtCanBus::MultiplexState::SwitchAndSignal;
    return !multiplexed || !d->muxSignals.isEmpty();
}

/*!
    Returns the name of the signal, by which QCanFrameProcessor reports and takes its value.

    \sa setName()
*/
QString QCanSignalDescription::name() const { return d->name; }

/*!
    Sets the name of the signal to \a name.

    \sa name()
*/
void QCanSignalDescription::setName(const QString &name) { d->name = name; }

/*!
    Returns the unit of the physical value, such as \c km/h. It is for information only.

    \sa setPhysicalUnit()
*/
QString QCanSignalDescription::physicalUnit() const { return d->unit; }

/*!
    Sets the unit of the physical value to \a unit.

    \sa physicalUnit()
*/
void QCanSignalDescription::setPhysicalUnit(const QString &unit) { d->unit = unit; }

/*!
    Returns the name of the node that receives the signal. It is for information only.

    \sa setReceiver()
*/
QString QCanSignalDescription::receiver() const { return d->receiver; }

/*!
    Sets the name of the node that receives the signal to \a receiver.

    \sa receiver()
*/
void QCanSignalDescription::setReceiver(const QString &receiver) { d->receiver = receiver; }

/*!
    Returns the comment on the signal. It is for information only.

    \sa setComment()
*/
QString QCanSignalDescription::comment() const { return d->comment; }

/*!
    Sets the comment on the signal to \a text.

    \sa comment()
*/
void QCanSignalDescription::setComment(const QString &text) { d->comment = text; }

/*!
    Returns the part of the frame that holds the signal; the payload by default.

    \sa setDataSource()
*/
QtCanBus::DataSource QCanSignalDescription::dataSource() const { return d->source; }

/*!
    Sets the part of the frame that holds the signal to \a source.

    \sa dataSource()
*/
void QCanSignalDescription::setDataSource(QtCanBus::DataSource source) { d->source = source; }

/*!
    Returns the byte order of the signal; big endian by default. It is ignored for text.

    \sa setDataEndian()
*/
QSysInfo::Endian QCanSignalDescription::dataEndian() const { return d->endian; }

/*!
    Sets the byte order of the signal to \a endian.

    \sa dataEndian()
*/
void QCanSignalDescription::setDataEndian(QSysInfo::Endian endian) { d->endian = endian; }

/*!
    Returns how the bits of the signal are read; a signed integer by default.

    \sa setDataFormat()
*/
QtCanBus::DataFormat QCanSignalDescription::dataFormat() const { return d->format; }

/*!
    Sets how the bits of the signal are read to \a format.

    \sa dataFormat()
*/
void QCanSignalDescription::setDataFormat(QtCanBus::DataFormat format) { d->format = format; }

/*!
    Returns the first bit of the signal; see \l{Bit numbering}.

    \sa setStartBit()
*/
quint16 QCanSignalDescription::startBit() const { return d->startBit; }

/*!
    Sets the first bit of the signal to \a bit.

    \sa startBit()
*/
void QCanSignalDescription::setStartBit(quint16 bit) { d->startBit = bit; }

/*!
    Returns the number of bits of the signal.

    \sa setBitLength()
*/
quint16 QCanSignalDescription::bitLength() const { return d->bitLength; }

/*!
    Sets the number of bits of the signal to \a length.

    \sa bitLength()
*/
void QCanSignalDescription::setBitLength(quint16 length) { d->bitLength = length; }

/*!
    Returns the factor of the conversion to the physical value, or NaN if there is none.

    \sa setFactor()
*/
double QCanSignalDescription::factor() const { return d->factor; }

/*!
    Sets the factor of the conversion to \a factor. A factor of 0 is taken as NaN: no factor.

    \sa factor()
*/
void QCanSignalDescription::setFactor(double factor) { d->factor = qFuzzyIsNull(factor) ? qQNaN() : factor; }

/*!
    Returns the offset of the conversion to the physical value, or NaN if there is none.

    \sa setOffset()
*/
double QCanSignalDescription::offset() const { return d->offset; }

/*!
    Sets the offset of the conversion to \a offset.

    \sa offset()
*/
void QCanSignalDescription::setOffset(double offset) { d->offset = offset; }

/*!
    Returns the scaling of the conversion to the physical value, or NaN if there is none.

    \sa setScaling()
*/
double QCanSignalDescription::scaling() const { return d->scaling; }

/*!
    Sets the scaling of the conversion to \a scaling. A scaling of 0 is taken as NaN: no scaling.

    \sa scaling()
*/
void QCanSignalDescription::setScaling(double scaling) { d->scaling = qFuzzyIsNull(scaling) ? qQNaN() : scaling; }

/*!
    Returns the lowest physical value of the signal, or NaN if there is no limit.

    \sa setRange(), maximum()
*/
double QCanSignalDescription::minimum() const { return d->minimum; }

/*!
    Returns the highest physical value of the signal, or NaN if there is no limit.

    \sa setRange(), minimum()
*/
double QCanSignalDescription::maximum() const { return d->maximum; }

/*!
    Sets the range of physical values of the signal to \a minimum and \a maximum. NaN for either
    means no limit.

    \sa minimum(), maximum()
*/
void QCanSignalDescription::setRange(double minimum, double maximum) {
    d->minimum = minimum;
    d->maximum = maximum;
}

/*!
    Returns the part that the signal plays in multiplexing.

    \sa setMultiplexState(), multiplexSignals()
*/
QtCanBus::MultiplexState QCanSignalDescription::multiplexState() const { return d->muxState; }

/*!
    Sets the part that the signal plays in multiplexing to \a state.

    \sa multiplexState()
*/
void QCanSignalDescription::setMultiplexState(QtCanBus::MultiplexState state) { d->muxState = state; }

/*!
    Returns the switches of a multiplexed signal, each with the values for which the signal is
    present. A frame carries the signal when every switch has one of its values.

    \sa addMultiplexSignal(), setMultiplexSignals()
*/
QCanSignalDescription::MultiplexSignalValues QCanSignalDescription::multiplexSignals() const { return d->muxSignals; }

/*!
    Removes all switches of the signal.
*/
void QCanSignalDescription::clearMultiplexSignals() { d->muxSignals.clear(); }

/*!
    Sets the switches of the signal to \a multiplexorSignals.

    \sa multiplexSignals()
*/
void QCanSignalDescription::setMultiplexSignals(const MultiplexSignalValues &multiplexorSignals) {
    d->muxSignals = multiplexorSignals;
}

/*!
    Makes the signal present when the switch \a name has a value in one of \a ranges, replacing
    the ranges of that switch.

    \sa multiplexSignals()
*/
void QCanSignalDescription::addMultiplexSignal(const QString &name, const MultiplexValues &ranges) {
    d->muxSignals.insert(name, ranges);
}

/*!
    \overload

    Makes the signal present when the switch \a name equals \a value.
*/
void QCanSignalDescription::addMultiplexSignal(const QString &name, const QVariant &value) {
    d->muxSignals.insert(name, MultiplexValues{MultiplexValueRange{value, value}});
}
