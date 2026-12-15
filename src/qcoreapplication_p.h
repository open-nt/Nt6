// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qstring.h>

#include <initializer_list>

namespace QtPrivate {

// An option of the command line that an application class reads, as Qt's: "-name" or "--name".
struct ApplicationOption {
    const char *name;       // without the dash, such as "platform"
    bool value;             // "-name value": the next argument is its value
    bool equals;            // "-name=value" too; with neither, it is a flag ("-reverse")
    bool takenWithoutValue; // "-name" at the end, with no value after it, is taken anyway
};

// Takes the options out of argc and argv, and out of QCoreApplication::arguments(), as Qt's application classes do
// with the options they read, and returns them by name with their values (the last one wins; a flag's is empty).
// Nothing after "--" is taken.
QHash<QString, QString> takeApplicationOptions(int &argc, char **argv,
                                               std::initializer_list<ApplicationOption> options);

} // namespace QtPrivate
