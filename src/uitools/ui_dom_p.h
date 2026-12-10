// MIT License - see LICENSE
#pragma once

// The .ui file as a tree: the format of Qt Widgets Designer, version 4.0. Core only, so that ntuic does not link
// Widgets. The tree keeps every element and attribute it reads, so that a form Nt does not understand completely is
// still written back as it was read. Typed access to the parts the form builder needs is by the member functions.

#include <QtCore/qbytearray.h>
#include <QtCore/qiodevice.h>
#include <QtCore/qlist.h>
#include <QtCore/qmap.h>
#include <QtCore/qstring.h>

#include <memory>

namespace QtUiPrivate {

struct DomNode {
    QString tag;
    QList<std::pair<QString, QString>> attributes; // in the order of the file
    QString text;                                  // the characters directly inside the element
    QList<std::shared_ptr<DomNode>> children;

    bool hasAttribute(const QString &name) const;
    QString attribute(const QString &name, const QString &fallback = QString()) const;
    void setAttribute(const QString &name, const QString &value);
    // The first child with this tag, or nullptr.
    const DomNode *child(const QString &tag) const;
    DomNode *child(const QString &tag);
    QList<const DomNode *> childrenNamed(const QString &tag) const;
    DomNode *append(const QString &tag, const QString &text = QString());
};

using DomPtr = std::shared_ptr<DomNode>;

// A deep copy of the element and everything below it.
DomPtr cloneNode(const DomNode &node);

// Reads a .ui document into a tree rooted at <ui>. Returns null and sets *error ("line 3: ...") if the document is not
// well-formed or its root is not <ui>.
DomPtr readUi(QIODevice *device, QString *error);
// Writes the tree as Designer writes a file: an XML declaration, one-space indentation, no blanks inside text.
bool writeUi(const DomNode &root, QIODevice *device);
QByteArray writeUi(const DomNode &root);

// Typed readers of the values of <property> elements, as the .ui format spells them. All return false (leaving the
// result alone) if the element is not of that kind.
struct DomValue {
    enum Kind {
        None,
        String,
        Bool,
        Number,
        Double,
        Enum,
        Set,
        Rect,
        Size,
        Point,
        SizePolicy,
        Color,
        Other
    } kind = None;
    QString text;                      // string, enum, set (as written)
    bool notr = false;                 // string: not to be translated
    QString comment;                   // string: the disambiguation
    QString extraComment;              // string: the comment for translators
    QString id;                        // string: the id of the translation
    double number = 0;                 // bool (0 or 1), number, double
    double x = 0, y = 0, w = 0, h = 0; // rect, size (w, h), point (x, y)
    int hsizetype = 0, vsizetype = 0;  // size policy, as the value of QSizePolicy::Policy
    int horstretch = 0, verstretch = 0;
    int r = 0, g = 0, b = 0, a = 255; // color
    const DomNode *node = nullptr;    // the element that was read, for the kinds the tree keeps whole
};

// The value of a <property>: the first element child of it.
DomValue readValue(const DomNode &property);

} // namespace QtUiPrivate
