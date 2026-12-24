// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtSql/qsqldriver.h>

// The interface identifier of SQL driver plugins, given to Q_PLUGIN_METADATA.
#define QSqlDriverFactoryInterface_iid "org.qt-project.Qt.QSqlDriverFactoryInterface"

class QSqlDriverPlugin : public QObject {
    Q_OBJECT
public:
    explicit QSqlDriverPlugin(QObject *parent = nullptr);
    ~QSqlDriverPlugin() override;

    /*!
        Makes a driver for the kind of database \a key, one of the keys in the
        plugin's metadata, and returns it, or returns \c nullptr. The caller
        takes ownership of the driver.
    */
    virtual QSqlDriver *create(const QString &key) = 0;
};
