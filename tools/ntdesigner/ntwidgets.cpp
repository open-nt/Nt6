// MIT License - see LICENSE
#include "ntwidgets.h"

#include "widgetbox_p.h"

#include <QtUiPlugin/customwidget.h>
#include <QtWidgets/qwidget.h>

#ifdef NT_DESIGNER_SVG
#include <QtSvgWidgets/qsvgwidget.h>
#endif
#ifdef NT_DESIGNER_CHARTS
#include <QtCharts/qchartview.h>
#endif
#ifdef NT_DESIGNER_MULTIMEDIA
#include <QtMultimediaWidgets/qvideowidget.h>
#endif
#ifdef NT_DESIGNER_LOCATION
#include <QtLocationWidgets/qgeomapwidget.h>
#endif
#ifdef NT_DESIGNER_OPENGL
#include <QtOpenGLWidgets/qopenglwidget.h>
#endif

namespace {

// A widget class of a module of Nt, without extra properties.
template <typename W> class NtWidgetPlugin : public QDesignerCustomWidgetInterface {
public:
    NtWidgetPlugin(const char *name, const char *header, const char *group, const char *toolTip)
        : m_name(QLatin1String(name)), m_header(QLatin1String(header)), m_group(QLatin1String(group)),
          m_toolTip(QLatin1String(toolTip)) {}
    QString name() const override { return m_name; }
    QString group() const override { return m_group; }
    QString toolTip() const override { return m_toolTip; }
    QString whatsThis() const override { return QString(); }
    QString includeFile() const override { return m_header; }
    QIcon icon() const override { return QtDesignerPrivate::widgetBoxIcon(m_name); }
    QString domXml() const override {
        return QStringLiteral("<ui language=\"c++\"><widget class=\"%1\" name=\"%2\"><property name=\"geometry\"><rect>"
                              "<x>0</x><y>0</y><width>200</width><height>150</height></rect></property></widget></ui>")
            .arg(m_name, m_name.mid(1, 1).toLower() + m_name.mid(2));
    }
    bool isContainer() const override { return false; }
    QWidget *createWidget(QWidget *parent) override { return new W(parent); }
    bool isInitialized() const override { return m_initialized; }
    void initialize(QDesignerFormEditorInterface *) override { m_initialized = true; }

private:
    QString m_name, m_header, m_group, m_toolTip;
    bool m_initialized = false;
};

} // namespace

QList<QDesignerCustomWidgetInterface *> ntDesignerWidgets() {
    static QList<QDesignerCustomWidgetInterface *> widgets{
#ifdef NT_DESIGNER_SVG
        new NtWidgetPlugin<QSvgWidget>("QSvgWidget", "QtSvgWidgets/qsvgwidget.h", "Nt Widgets", "Shows an SVG image"),
#endif
#ifdef NT_DESIGNER_CHARTS
        new NtWidgetPlugin<QChartView>("QChartView", "QtCharts/qchartview.h", "Nt Widgets", "Shows a chart"),
#endif
#ifdef NT_DESIGNER_MULTIMEDIA
        new NtWidgetPlugin<QVideoWidget>("QVideoWidget", "QtMultimediaWidgets/qvideowidget.h", "Nt Widgets",
                                         "Shows video"),
#endif
#ifdef NT_DESIGNER_LOCATION
        new NtWidgetPlugin<QGeoMapWidget>("QGeoMapWidget", "QtLocationWidgets/qgeomapwidget.h", "Nt Widgets",
                                          "Shows a map"),
#endif
#ifdef NT_DESIGNER_OPENGL
        new NtWidgetPlugin<QOpenGLWidget>("QOpenGLWidget", "QtOpenGLWidgets/qopenglwidget.h", "Nt Widgets",
                                          "Renders with OpenGL"),
#endif
    };
    return widgets;
}
