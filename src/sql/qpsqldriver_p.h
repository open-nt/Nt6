// MIT License - see LICENSE
#pragma once

#include <QtCore/qsocketnotifier.h>
#include <QtSql/qsqldriver.h>
#include <QtSql/qsqlrecord.h>
#include <QtSql/qsqlresult.h>

#include <libpq-fe.h>

#include <memory>
#include <vector>

class QPSQLResult;
class QPSQLDriver;

// The handle that QSqlDriver::handle() returns. An application that wants it declares the same type, and
// gets the pointer out with QVariant::value().
Q_DECLARE_METATYPE(PGconn *)

// What a driver and its results share: the connection, and the results that have statements on it. A result
// can outlive the driver object, so the connection is what both of them hold on to.
struct QPSQLConnection {
    PGconn *conn = nullptr;
    std::vector<QPSQLResult *> results;
    QPSQLDriver *driver = nullptr; // for the notifications that arrive while a statement runs
    unsigned long nextStatement = 0;
};

// The QPSQL driver, on libpq.
class QPSQLDriver : public QSqlDriver {
public:
    explicit QPSQLDriver(QObject *parent = nullptr);
    ~QPSQLDriver() override;

    bool hasFeature(DriverFeature f) const override;
    bool open(const QString &db, const QString &user, const QString &password, const QString &host, int port,
              const QString &connOpts) override;
    void close() override;
    QSqlResult *createResult() const override;
    bool beginTransaction() override;
    bool commitTransaction() override;
    bool rollbackTransaction() override;
    QStringList tables(QSql::TableType type) const override;
    QSqlRecord record(const QString &tableName) const override;
    QSqlIndex primaryIndex(const QString &tableName) const override;
    QString formatValue(const QSqlField &field, bool trimStrings = false) const override;
    QString escapeIdentifier(const QString &identifier, IdentifierType type) const override;
    bool isIdentifierEscaped(const QString &identifier, IdentifierType type) const override;
    QString stripDelimiters(const QString &identifier, IdentifierType type) const override;
    // The PGconn * of the connection, or an invalid QVariant if it is closed.
    QVariant handle() const override;
    bool cancelQuery() override;
    // A notification has the name of a channel of LISTEN and NOTIFY, and the text of NOTIFY as its payload.
    bool subscribeToNotification(const QString &name) override;
    bool unsubscribeFromNotification(const QString &name) override;
    QStringList subscribedToNotifications() const override;

    // Delivers the notifications that libpq has received, from the event loop. Called after a statement ran.
    void collectNotifications();

private:
    bool run(const char *sql, const QString &what, QSqlError::ErrorType type);
    QSqlIndex columnsOf(const QString &tableName, bool onlyPrimaryKey) const;
    void startListening();

    std::shared_ptr<QPSQLConnection> m_connection;
    QStringList m_notifications;
    std::unique_ptr<QSocketNotifier> m_notifier;
};

class QPSQLResult : public QSqlResult {
public:
    QPSQLResult(const QPSQLDriver *driver, std::shared_ptr<QPSQLConnection> connection);
    ~QPSQLResult() override;

    // Releases the statement and the rows: called when the connection is closed under the result.
    void finalize(bool deallocate);

protected:
    QVariant data(int i) override;
    bool isNull(int i) override;
    bool reset(const QString &query) override;
    bool prepare(const QString &query) override;
    bool exec() override;
    bool fetch(int i) override;
    bool fetchNext() override;
    bool fetchFirst() override;
    bool fetchLast() override;
    int size() override;
    int numRowsAffected() override;
    QSqlRecord record() const override;
    QVariant lastInsertId() const override;
    void detachFromResultSet() override;

private:
    bool take(PGresult *res, const QString &what);
    void fail(PGresult *res, const QString &what);

    std::shared_ptr<QPSQLConnection> m_connection;
    std::string m_statement;      // the name of the prepared statement on the server; empty if there is none
    QByteArray m_sql;             // the statement with $1, $2 ... for its placeholders
    int m_parameters = 0;         // how many placeholders it has
    PGresult *m_result = nullptr; // what the last execution returned
    QSqlRecord m_record;
    int m_changes = -1;
    QVariant m_lastInsertId;
};
