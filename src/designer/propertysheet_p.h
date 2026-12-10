// MIT License - see LICENSE
#pragma once

// The properties of an object as the editor shows and saves them: which are listed, in which group, what the default
// is (the value of a fresh object of the class) and how a value is written as a <property> element of a .ui file.

#include "ui_dom_p.h"

#include <QtCore/qmetaobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>

class QObject;

namespace QtDesignerPrivate {

struct PropertyInfo {
    QString name;
    QString group;        // the class that declares the property
    QMetaProperty meta;   // invalid for none
    bool editable = true; // the editor has an editor for the type, and a value of it can be written to a form
};

// The properties of `object`, in the order of the editor: the base classes first, and each in the order of its
// declaration. Only the designable, writable ones; objectName is first.
QList<PropertyInfo> propertiesOf(const QObject *object);

// Whether a value of the property's type can be edited and written by the editor.
bool isEditableType(const QMetaProperty &property);

// The value that a new object of the class has, for the class that the form builder can make. Invalid for none.
QVariant defaultValue(const QString &className, const QString &name);

// The <property> element for a value, as Designer writes it. `previous` is the element that was there, if any, whose
// translation settings (notr, comment) are kept for a string.
QtUiPrivate::DomPtr propertyElement(const QMetaProperty &property, const QVariant &value,
                                    const QtUiPrivate::DomNode *previous = nullptr);

// The value to write to an object: a path that the editor gives for a pixmap or an icon becomes the pixmap or icon.
QVariant propertyValueFor(const QMetaProperty &property, const QVariant &value);

// The text of an enumeration or flags value as the form writes it ("Qt::AlignmentFlag::AlignLeft|...").
QString enumText(const QMetaProperty &property, const QVariant &value);

// Makes a unique object name for a new widget of the class from the names in use: pushButton, pushButton_2, ...
QString uniqueName(const QString &className, const QSet<QString> &used);

} // namespace QtDesignerPrivate
