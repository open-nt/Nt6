// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>
#include <QtCore/qtmetamacros.h>

/*!
    \namespace QtCanBus
    \inmodule NtSerialBus
    \brief The QtCanBus namespace holds the enums that describe the signals of CAN frames.
    \since 6.5

    QCanSignalDescription, QCanMessageDescription and QCanUniqueIdDescription use them to say where a
    value lies in a frame and how it is stored, and QCanFrameProcessor to encode and decode frames.

    \sa QCanFrameProcessor, QCanDbcFileParser
*/
namespace QtCanBus {
Q_NAMESPACE

/*!
    \enum QtCanBus::DataSource

    This enum says which part of a frame holds a value.

    \value Payload The payload of the frame.
    \value FrameId The identifier of the frame.
*/
enum class DataSource : quint8 { Payload = 0, FrameId = 1 };
Q_ENUM_NS(DataSource)

/*!
    \enum QtCanBus::DataFormat

    This enum says how the bits of a value are read.

    \value SignedInteger A two's complement integer.
    \value UnsignedInteger An unsigned integer.
    \value Float A 32-bit IEEE 754 number.
    \value Double A 64-bit IEEE 754 number.
    \value AsciiString Bytes of text.
*/
enum class DataFormat : quint8 { SignedInteger = 0, UnsignedInteger = 1, Float = 2, Double = 3, AsciiString = 4 };
Q_ENUM_NS(DataFormat)

/*!
    \enum QtCanBus::MultiplexState

    This enum says what part a signal plays in multiplexing, where the value of one signal (the
    switch) chooses which other signals a frame carries.

    \value None The signal is always present and switches nothing.
    \value MultiplexorSwitch The signal is a switch.
    \value MultiplexedSignal The signal is present when its switches have the values of
           QCanSignalDescription::multiplexSignals().
    \value SwitchAndSignal The signal is both: a switch that is itself multiplexed.
*/
enum class MultiplexState : quint8 {
    None = 0x00,
    MultiplexorSwitch = 0x01,
    MultiplexedSignal = 0x02,
    SwitchAndSignal = MultiplexorSwitch | MultiplexedSignal
};
Q_ENUM_NS(MultiplexState)

/*!
    \enum QtCanBus::UniqueId

    The unique identifier of a message: the number that QCanUniqueIdDescription extracts from a
    frame, often its frame identifier. It has no named values; convert from and to \c quint32
    with \c static_cast.
*/
enum class UniqueId : quint32 {};

} // namespace QtCanBus
