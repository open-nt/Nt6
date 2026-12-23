// MIT License - see LICENSE
#pragma once

#include <QtSql/qsqldriver.h>
#include <QtSql/qsqldriverplugin.h>

namespace NtTest {

// A driver that opens anything and runs nothing, so that the tests can see which plugin made it.
class FakeSqlDriver : public QSqlDriver {
public:
    bool hasFeature(DriverFeature) const override { return false; }
    bool open(const QString &, const QString &, const QString &, const QString &, int, const QString &) override {
        setOpen(true);
        setOpenError(false);
        return true;
    }
    void close() override { setOpen(false); }
    QSqlResult *createResult() const override { return nullptr; }
};

// A static SQL driver plugin that offers the driver NTFAKEDB.
class FakeSqlDriverPlugin : public QSqlDriverPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QSqlDriverFactoryInterface_iid FILE "sqldriverplugin.json")
public:
    QSqlDriver *create(const QString &key) override {
        return key == QStringLiteral("NTFAKEDB") ? new FakeSqlDriver : nullptr;
    }
};

} // namespace NtTest
