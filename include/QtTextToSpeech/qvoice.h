// MIT License - see LICENSE
#pragma once

#include <QtCore/qlocale.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qobjectdefs.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>

#include <utility>

class QDataStream;
class QVoice;

namespace QtPrivate {
QVoice makeVoice(const QString &name, const QLocale &locale, int gender, int age, const QVariant &data);
QVariant voiceData(const QVoice &voice);
} // namespace QtPrivate

class QVoice {
    Q_GADGET
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(Gender gender READ gender CONSTANT)
    Q_PROPERTY(Age age READ age CONSTANT)
    Q_PROPERTY(QLocale locale READ locale CONSTANT)
    Q_PROPERTY(QLocale::Language language READ language CONSTANT)

public:
    enum Gender { Male, Female, Unknown };
    Q_ENUM(Gender)

    enum Age { Child, Teenager, Adult, Senior, Other };
    Q_ENUM(Age)

    QVoice();

    QString name() const { return m_name; }
    Gender gender() const { return m_gender; }
    Age age() const { return m_age; }
    QLocale locale() const { return m_locale; }
    QLocale::Language language() const { return m_locale.language(); }

    static QString genderName(QVoice::Gender gender);
    static QString ageName(QVoice::Age age);

    void swap(QVoice &other) noexcept {
        std::swap(m_name, other.m_name);
        std::swap(m_locale, other.m_locale);
        std::swap(m_gender, other.m_gender);
        std::swap(m_age, other.m_age);
        std::swap(m_data, other.m_data);
    }

    friend bool operator==(const QVoice &lhs, const QVoice &rhs) { return lhs.equals(rhs); }
    friend bool operator!=(const QVoice &lhs, const QVoice &rhs) { return !lhs.equals(rhs); }
    friend QDataStream &operator<<(QDataStream &stream, const QVoice &voice);
    friend QDataStream &operator>>(QDataStream &stream, QVoice &voice);

private:
    friend QVoice QtPrivate::makeVoice(const QString &, const QLocale &, int, int, const QVariant &);
    friend QVariant QtPrivate::voiceData(const QVoice &);
    bool equals(const QVoice &other) const;

    QString m_name;
    QLocale m_locale = QLocale::c();
    Gender m_gender = Unknown;
    Age m_age = Other;
    QVariant m_data; // what the engine knows the voice by
};

QDataStream &operator<<(QDataStream &stream, const QVoice &voice);
QDataStream &operator>>(QDataStream &stream, QVoice &voice);

Q_DECLARE_METATYPE(QVoice)
