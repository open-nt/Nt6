// MIT License - see LICENSE
#pragma once

#include <QtCore/qurl.h>
#include <QtGui/qimage.h>

namespace QtQuickPrivate {

// The image of the live QQuickItemGrabResult whose url() is `url`, or a null image.
QImage grabbedImage(const QUrl &url);

} // namespace QtQuickPrivate
