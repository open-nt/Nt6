// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>

// The forms that the New Form dialog offers, as the text of a .ui file.
struct FormTemplate {
    QString name;
    QString contents;
};

QList<FormTemplate> formTemplates();
// The template of a form whose main container is a widget of the class, for the entries of the dialog that are
// one per widget class.
QString templateForClass(const QString &className);
