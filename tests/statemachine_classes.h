// MIT License - see LICENSE
//
// Objects for the state machine tests: an emitter whose signals carry arguments and a lamp with a property that
// states assign and animations animate.
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>

class Emitter : public QObject {
    Q_OBJECT
public:
    explicit Emitter(QObject *parent = nullptr) : QObject(parent) {}

signals:
    void ping() { emitSignal(&Emitter::ping); }
    void pong() { emitSignal(&Emitter::pong); }
    void valueChanged(int value, const QString &text) { emitSignal(&Emitter::valueChanged, value, text); }
};

class Lamp : public QObject {
    Q_OBJECT
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness)
    Q_PROPERTY(QString colour READ colour WRITE setColour)
public:
    explicit Lamp(QObject *parent = nullptr) : QObject(parent) {}
    int brightness() const { return m_brightness; }
    void setBrightness(int b) { m_brightness = b; }
    QString colour() const { return m_colour; }
    void setColour(const QString &c) { m_colour = c; }
    bool isOn() const { return m_on; }

public slots:
    void setOn(bool on) { m_on = on; }

private:
    bool m_on = false;
    int m_brightness = 0;
    QString m_colour = QStringLiteral("off");
};

// A class that ntmoc does not see: its signal is found through its member function pointer only.
class PlainEmitter : public QObject {
public:
    void fire(int n) { emitSignal(&PlainEmitter::fired, n); }
    void fired(int n) { emitSignal(&PlainEmitter::fired, n); }
};
