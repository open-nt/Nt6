// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtGui/qpagesize.h>

class QComboBox;

namespace QtPrivate {

// The page sizes offered where the printer names none.
QList<QPageSize> commonPageSizes();
// Fills `combo` with the names of `sizes` and selects `current`, adding it if it is not among them.
void fillPageSizes(QComboBox *combo, const QList<QPageSize> &sizes, const QPageSize &current);

} // namespace QtPrivate
