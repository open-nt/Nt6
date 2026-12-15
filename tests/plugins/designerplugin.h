// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtUiPlugin/customwidget.h>
#include <QtWidgets/qframe.h>

// A widget of a program that Designer does not know: a frame with a level, and a panel that holds other widgets.
class TestGauge : public QFrame {
    Q_OBJECT
    Q_PROPERTY(int level READ level WRITE setLevel)
public:
    explicit TestGauge(QWidget *parent = nullptr) : QFrame(parent) {}
    int level() const { return m_level; }
    void setLevel(int level) { m_level = level; }

private:
    int m_level = 7;
};

class TestPanel : public QFrame {
    Q_OBJECT
public:
    explicit TestPanel(QWidget *parent = nullptr) : QFrame(parent) {}
};

class GaugePlugin : public QDesignerCustomWidgetInterface {
public:
    QString name() const override { return QStringLiteral("TestGauge"); }
    QString group() const override { return QStringLiteral("Test Widgets"); }
    QString toolTip() const override { return QStringLiteral("A gauge"); }
    QString whatsThis() const override { return QString(); }
    QString includeFile() const override { return QStringLiteral("testgauge.h"); }
    QIcon icon() const override { return QIcon(); }
    QString domXml() const override {
        return QStringLiteral(
            "<ui language=\"c++\"><widget class=\"TestGauge\" name=\"testGauge\">"
            "<property name=\"geometry\"><rect><x>0</x><y>0</y><width>150</width><height>40</height></rect></property>"
            "<property name=\"level\"><number>9</number></property></widget></ui>");
    }
    bool isContainer() const override { return false; }
    QWidget *createWidget(QWidget *parent) override { return new TestGauge(parent); }
    bool isInitialized() const override { return m_initialized; }
    void initialize(QDesignerFormEditorInterface *) override { m_initialized = true; }

private:
    bool m_initialized = false;
};

class PanelPlugin : public QDesignerCustomWidgetInterface {
public:
    QString name() const override { return QStringLiteral("TestPanel"); }
    QString group() const override { return QStringLiteral("Test Widgets"); }
    QString toolTip() const override { return QStringLiteral("A panel"); }
    QString whatsThis() const override { return QString(); }
    QString includeFile() const override { return QStringLiteral("testpanel.h"); }
    QIcon icon() const override { return QIcon(); }
    bool isContainer() const override { return true; }
    QWidget *createWidget(QWidget *parent) override { return new TestPanel(parent); }
};

class TestWidgets : public QObject, public QDesignerCustomWidgetCollectionInterface {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QDesignerCustomWidgetCollectionInterface_iid)
    Q_INTERFACES(QDesignerCustomWidgetCollectionInterface)
public:
    QList<QDesignerCustomWidgetInterface *> customWidgets() const override {
        return {const_cast<GaugePlugin *>(&m_gauge), const_cast<PanelPlugin *>(&m_panel)};
    }

private:
    GaugePlugin m_gauge;
    PanelPlugin m_panel;
};
