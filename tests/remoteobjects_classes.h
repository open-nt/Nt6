// MIT License - see LICENSE
//
// Objects for the Nt Remote Objects tests: a receiver of the signals of dynamic replicas, a counter shared as a plain
// QObject, and a lamp with the interface of lamp.rep that does not derive from the generated source.
#pragma once

#include "rep_lamp_merged.h"

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>

class Receiver : public QObject {
    Q_OBJECT
public:
    int lastInt = -1;
    QString lastText;

public slots:
    void onInt(int value) { lastInt = value; }
    void onBlink(int times, const QString &why) {
        lastInt = times;
        lastText = why;
    }
};

class Counter : public QObject {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    explicit Counter(QObject *parent = nullptr) : QObject(parent) {}
    int count() const { return m_count; }

public slots:
    void increment() { emit countChanged(++m_count); }

signals:
    void countChanged(int count);

private:
    int m_count = 0;
};

class DuckLamp : public QObject {
    Q_OBJECT
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)
    Q_PROPERTY(QString label READ label NOTIFY labelChanged)
    Q_PROPERTY(Colour colour READ colour NOTIFY colourChanged)
    Q_PROPERTY(Reading last READ last NOTIFY lastChanged)
    Q_PROPERTY(int maxBrightness READ maxBrightness CONSTANT)
    Q_PROPERTY(bool on READ on NOTIFY onChanged)
public:
    enum Colour { Red, Green = 4, Blue };
    Q_ENUM(Colour)

    int brightness() const { return m_brightness; }
    void setBrightness(int b) {
        m_brightness = b;
        emit brightnessChanged(b);
    }
    QString label() const { return QStringLiteral("duck"); }
    Colour colour() const { return Blue; }
    Reading last() const { return Reading(); }
    int maxBrightness() const { return 10; }
    bool on() const { return m_on; }

signals:
    void brightnessChanged(int brightness);
    void labelChanged(const QString &label);
    void colourChanged(Colour colour);
    void lastChanged(const Reading &last);
    void onChanged(bool on);
    void blinked(int times, const QString &why);

public slots:
    void pushLabel(const QString &) {}
    void pushOn(bool value) {
        m_on = value;
        emit onChanged(value);
    }
    void toggle() { pushOn(!m_on); }
    int add(int a, int b) { return a + b; }
    QString describe(const QString &prefix) { return prefix; }

private:
    int m_brightness = 1;
    bool m_on = false;
};
