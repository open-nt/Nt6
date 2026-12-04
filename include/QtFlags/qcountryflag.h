// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlocale.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qimage.h>

class QPainter;

class QCountryFlag {
public:
    QCountryFlag() = default;
    explicit QCountryFlag(QLocale::Territory territory);
    explicit QCountryFlag(QStringView isoCode, QStringView variant = {});
    explicit QCountryFlag(const char *isoCode, QStringView variant = {})
        : QCountryFlag(QString::fromLatin1(isoCode), variant) {}

    bool isNull() const { return m_index < 0; }
    QString isoCode() const;
    QString isoCode3() const;
    QString flagIsoCode() const;
    QString name() const;
    QString variant() const;
    QLocale::Territory territory() const;
    QSize proportions() const;

    QSize imageSize(int height) const;
    QImage toImage(int height) const;
    QByteArray toSvg(int height = 200) const;
    void paint(QPainter *painter, const QRectF &target) const;

    static QStringList availableIsoCodes();
    static QStringList variants(QStringView isoCode);
    static QStringList subdivisions(QStringView isoCode);
    static bool registerFlag(QStringView isoCode, QStringView variant, const QByteArray &svg,
                             const QString &name = QString());

    friend bool operator==(const QCountryFlag &a, const QCountryFlag &b) noexcept { return a.m_index == b.m_index; }
    friend bool operator!=(const QCountryFlag &a, const QCountryFlag &b) noexcept { return a.m_index != b.m_index; }

private:
    int m_index = -1;
};
