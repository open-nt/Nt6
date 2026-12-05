// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qobjectdefs.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtGui/qclipboard.h>
#include <QtGui/qpolygon.h>
#include <QtPdf/qtpdfglobal.h>

#include <memory>

class QPdfSelection {
    Q_GADGET
    Q_PROPERTY(bool valid READ isValid)
    Q_PROPERTY(QList<QPolygonF> bounds READ bounds)
    Q_PROPERTY(QRectF boundingRectangle READ boundingRectangle)
    Q_PROPERTY(QString text READ text)
    Q_PROPERTY(int startIndex READ startIndex)
    Q_PROPERTY(int endIndex READ endIndex)

public:
    ~QPdfSelection();
    QPdfSelection(const QPdfSelection &other);
    QPdfSelection &operator=(const QPdfSelection &other);
    QPdfSelection(QPdfSelection &&other) noexcept;
    QPdfSelection &operator=(QPdfSelection &&other) noexcept;
    void swap(QPdfSelection &other) noexcept { d.swap(other.d); }

    bool isValid() const;
    QList<QPolygonF> bounds() const;
    QString text() const;
    QRectF boundingRectangle() const;
    int startIndex() const;
    int endIndex() const;
    void copyToClipboard(QClipboard::Mode mode = QClipboard::Clipboard) const;

private:
    struct Data;
    QPdfSelection();
    explicit QPdfSelection(std::shared_ptr<Data> data);
    std::shared_ptr<Data> d;
    friend struct QtPdfPrivate::Access;
};

Q_DECLARE_METATYPE(QPdfSelection)
