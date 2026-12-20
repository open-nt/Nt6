// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qglobal.h>

// The token of a CoAP exchange: zero to eight bytes that match a response to its request.
using QCoapToken = QByteArray;

// The message ID of a CoAP message, which matches an acknowledgment or reset to the message.
using QCoapMessageId = quint16;
