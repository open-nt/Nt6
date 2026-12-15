// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>

class QDesignerCustomWidgetInterface;

// The widgets of Nt's own modules that the widget box does not have (the SVG, chart, video, map and OpenGL widgets), as
// custom widgets: only those of the modules that this build has. The objects live as long as the program.
QList<QDesignerCustomWidgetInterface *> ntDesignerWidgets();
