// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qobjectdefs.h>
#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>
#include <QtGui/qclipboard.h>
#include <QtPdf/qtpdfglobal.h>

#include <memory>

class QPdfLink {
    Q_GADGET
    Q_PROPERTY(bool valid READ isValid)
    Q_PROPERTY(int page READ page)
    Q_PROPERTY(QPointF location READ location)
    Q_PROPERTY(qreal zoom READ zoom)
    Q_PROPERTY(QUrl url READ url)
    Q_PROPERTY(QString contextBefore READ contextBefore)
    Q_PROPERTY(QString contextAfter READ contextAfter)
    Q_PROPERTY(QList<QRectF> rectangles READ rectangles)

public:
    QPdfLink();
    ~QPdfLink();
    QPdfLink(const QPdfLink &other) noexcept;
    QPdfLink &operator=(const QPdfLink &other) noexcept;
    QPdfLink(QPdfLink &&other) noexcept;
    QPdfLink &operator=(QPdfLink &&other) noexcept;
    void swap(QPdfLink &other) noexcept { d.swap(other.d); }

    bool isValid() const;
    int page() const;
    QPointF location() const;
    qreal zoom() const;
    QUrl url() const;
    QString contextBefore() const;
    QString contextAfter() const;
    QList<QRectF> rectangles() const;
    Q_INVOKABLE QString toString() const;
    Q_INVOKABLE void copyToClipboard(QClipboard::Mode mode = QClipboard::Clipboard) const;

private:
    struct Data;
    explicit QPdfLink(std::shared_ptr<Data> data);
    std::shared_ptr<Data> d;
    friend struct QtPdfPrivate::Access;
};

Q_DECLARE_METATYPE(QPdfLink)
