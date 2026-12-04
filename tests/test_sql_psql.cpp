// MIT License - see LICENSE
// Tests the QPSQL driver against a PostgreSQL server. The server is named by the environment variable NT_TEST_PSQL,
// as a libpq connection string such as "host=localhost dbname=nttest user=nt password=secret". Without it, or if Nt
// was built without the driver, the test prints that it is skipped and succeeds. It only creates temporary tables.
#include <QtCore>
#include <QtSql>

#include <cstdio>
#include <cstdlib>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static QString s(const char *text) { return QString::fromUtf8(text); }

// The connection string as the arguments of QSqlDatabase and the options, which are what is left over.
static void configure(QSqlDatabase &db, const QString &conninfo, const QString &extraOptions = QString()) {
    QStringList options;
    for (const QString &part : conninfo.split(QChar(' '), Qt::SkipEmptyParts)) {
        const qsizetype eq = part.indexOf(QChar('='));
        if (eq < 0)
            continue;
        const QString key = part.left(eq);
        const QString value = part.mid(eq + 1);
        if (key == s("host"))
            db.setHostName(value);
        else if (key == s("dbname"))
            db.setDatabaseName(value);
        else if (key == s("user"))
            db.setUserName(value);
        else if (key == s("password"))
            db.setPassword(value);
        else if (key == s("port"))
            db.setPort(value.toInt());
        else
            options.append(part);
    }
    if (!extraOptions.isEmpty())
        options.append(extraOptions);
    db.setConnectOptions(options.join(QChar(';')));
}

static void testConnecting(const QString &conninfo) {
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(s("QPSQL"), s("bad-option"));
        configure(db, conninfo, s("no_such_option=1"));
        CHECK(!db.open());
        CHECK(db.lastError().type() == QSqlError::ConnectionError);
        CHECK(db.lastError().text().contains(s("no_such_option")));
    }
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(s("QPSQL"), s("bad-ssl"));
        configure(db, conninfo, s("sslmode=bogus"));
        CHECK(!db.open());
        CHECK(db.lastError().type() == QSqlError::ConnectionError);
    }
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(s("QPSQL"), s("bad-db"));
        configure(db, conninfo);
        db.setDatabaseName(s("nt_no_such_database_here"));
        CHECK(!db.open());
        CHECK(db.lastError().type() == QSqlError::ConnectionError);
        CHECK(!db.lastError().text().isEmpty());
        CHECK(!db.isOpen());
    }
    {
        // sslmode=disable is accepted, and the old requiressl=0 spelling is ignored.
        QSqlDatabase db = QSqlDatabase::addDatabase(s("QPSQL"), s("options"));
        configure(db, conninfo, s("sslmode=disable;connect_timeout=5;application_name=nt-test;requiressl=0"));
        CHECK(db.open());
        QSqlQuery q(db);
        CHECK(q.exec(s("SHOW application_name")) && q.next() && q.value(0).toString() == s("nt-test"));
        CHECK(q.exec(s("SHOW client_encoding")) && q.next() && q.value(0).toString() == s("UTF8"));
        CHECK(q.exec(s("SHOW DateStyle")) && q.next() && q.value(0).toString().startsWith(s("ISO")));
        CHECK(q.exec(s("SELECT 1")) && q.next() && q.value(0).toInt() == 1);
        db.close();
        CHECK(!db.isOpen());
        CHECK(!q.exec(s("SELECT 1")));
    }
    QSqlDatabase::removeDatabase(s("bad-option"));
    QSqlDatabase::removeDatabase(s("bad-ssl"));
    QSqlDatabase::removeDatabase(s("bad-db"));
    QSqlDatabase::removeDatabase(s("options"));
}

static void testStatements(QSqlDatabase db) {
    QSqlQuery q(db);
    CHECK(q.exec(s("CREATE TEMP TABLE items (id serial PRIMARY KEY, name text NOT NULL, flag boolean, big bigint, "
                   "price numeric(10,2), ratio double precision, blob bytea, day date, at time, stamp timestamp, "
                   "zoned timestamptz, uid uuid, note varchar(20) DEFAULT 'none', n2 smallint)")));
    CHECK(!q.isSelect());

    // Positional placeholders, RETURNING and the id of an insert.
    CHECK(q.prepare(s("INSERT INTO items (name, flag, big, price, ratio, blob, day, at, stamp, zoned, uid, n2) "
                      "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) RETURNING id")));
    const QByteArray bytes("\0\x01\xff'\\ \"x", 8);
    const QDateTime stamp(QDate(2026, 12, 2), QTime(10, 11, 12, 345));
    const QDateTime zoned(QDate(2026, 12, 2), QTime(10, 11, 12, 345), Qt::OffsetFromUTC, 3600);
    q.addBindValue(s("it's a \"name\" \xc3\xa9\xe2\x82\xac ?"));
    q.addBindValue(true);
    q.addBindValue(Q_INT64_C(9000000000));
    q.addBindValue(12.5);
    q.addBindValue(0.1);
    q.addBindValue(bytes);
    q.addBindValue(QDate(2026, 12, 2));
    q.addBindValue(QTime(10, 11, 12, 345));
    q.addBindValue(stamp);
    q.addBindValue(zoned);
    q.addBindValue(QUuid::fromString(s("12345678-1234-5678-1234-567812345678")));
    q.addBindValue(7);
    CHECK(q.exec());
    CHECK(q.isActive());
    CHECK(q.lastInsertId().toInt() == 1);
    CHECK(q.numRowsAffected() == 1);
    CHECK(q.next() && q.value(0).toInt() == 1);

    // Nulls, and an insert with no RETURNING, which has no id.
    CHECK(q.prepare(s("INSERT INTO items (name, flag) VALUES (:name, :flag)")));
    q.bindValue(s(":name"), s("second"));
    q.bindValue(s(":flag"), QVariant(QMetaType(QMetaType::Bool)));
    CHECK(q.exec());
    CHECK(q.numRowsAffected() == 1);
    CHECK(!q.lastInsertId().isValid());

    // What came back.
    CHECK(q.exec(s("SELECT * FROM items ORDER BY id")));
    CHECK(q.isSelect() && q.size() == 2);
    const QSqlRecord rec = q.record();
    CHECK(rec.count() == 14 && rec.fieldName(0) == s("id") && rec.field(1).metaType().id() == QMetaType::QString);
    CHECK(rec.field(2).metaType().id() == QMetaType::Bool && rec.field(3).metaType().id() == QMetaType::LongLong);
    CHECK(rec.field(4).metaType().id() == QMetaType::Double && rec.field(6).metaType().id() == QMetaType::QByteArray);
    CHECK(rec.field(7).metaType().id() == QMetaType::QDate && rec.field(8).metaType().id() == QMetaType::QTime);
    CHECK(rec.field(9).metaType().id() == QMetaType::QDateTime && rec.field(0).metaType().id() == QMetaType::Int);
    CHECK(q.next());
    CHECK(q.value(0).toInt() == 1);
    CHECK(q.value(1).toString() == s("it's a \"name\" \xc3\xa9\xe2\x82\xac ?"));
    CHECK(q.value(2).toBool() && q.value(2).typeId() == QMetaType::Bool);
    CHECK(q.value(3).toLongLong() == Q_INT64_C(9000000000));
    CHECK(q.value(4).typeId() == QMetaType::Double && q.value(4).toDouble() == 12.5);
    CHECK(q.value(5).toDouble() == 0.1);
    CHECK(q.value(6).toByteArray() == bytes);
    CHECK(q.value(7).toDate() == QDate(2026, 12, 2));
    CHECK(q.value(8).toTime() == QTime(10, 11, 12, 345));
    CHECK(q.value(9).toDateTime() == stamp);
    CHECK(q.value(10).toDateTime() == zoned); // the same instant, which is read as UTC
    CHECK(q.value(10).toDateTime().timeSpec() == Qt::UTC);
    CHECK(q.value(11).toString() == s("12345678-1234-5678-1234-567812345678"));
    CHECK(q.value(12).toString() == s("none"));
    CHECK(q.value(13).toInt() == 7);
    CHECK(q.next());
    CHECK(q.value(1).toString() == s("second"));
    CHECK(q.isNull(2) && q.isNull(6) && q.isNull(10) && q.isNull(4));
    CHECK(q.value(6).typeId() == QMetaType::QByteArray && q.value(2).typeId() == QMetaType::Bool);
    CHECK(!q.next());
    CHECK(q.first() && q.at() == 0 && q.last() && q.at() == 1 && q.seek(0) && q.previous() == false);

    // An empty byte array is not null.
    CHECK(q.prepare(s("UPDATE items SET blob = ? WHERE id = 2")));
    q.addBindValue(QByteArray("", 0));
    CHECK(q.exec() && q.numRowsAffected() == 1);
    CHECK(q.exec(s("SELECT blob FROM items WHERE id = 2")) && q.next() && !q.isNull(0) &&
          q.value(0).toByteArray().isEmpty());

    // The policy for NUMERIC.
    CHECK(q.exec(s("SELECT price FROM items WHERE id = 1")) && q.next() && q.value(0).typeId() == QMetaType::Double);
    q.setNumericalPrecisionPolicy(QSql::HighPrecision);
    CHECK(q.exec(s("SELECT price, 1.50::numeric FROM items WHERE id = 1")) && q.next());
    CHECK(q.value(0).typeId() == QMetaType::QString && q.value(0).toString() == s("12.50"));
    CHECK(q.value(1).toString() == s("1.50"));
    q.setNumericalPrecisionPolicy(QSql::LowPrecisionInt32);
    CHECK(q.exec(s("SELECT 12::numeric")) && q.next() && q.value(0).typeId() == QMetaType::Int &&
          q.value(0).toInt() == 12);
    q.setNumericalPrecisionPolicy(QSql::LowPrecisionDouble);

    // A question mark in text, in an identifier, in a comment and in dollar quotes is not a placeholder.
    CHECK(q.prepare(s("SELECT '?' AS \"a?b\", $$?$$, $tag$ ? $tag$, E'\\'?' /* ? */ , -- ?\n ?::int")));
    q.addBindValue(5);
    CHECK(q.exec() && q.next());
    CHECK(q.value(0).toString() == s("?") && q.value(1).toString() == s("?") && q.value(2).toString() == s(" ? "));
    CHECK(q.value(3).toString() == s("'?") && q.value(4).toInt() == 5);
    CHECK(q.record().fieldName(0) == s("a?b"));

    // A parameter that is bound twice, by name; a count that does not match.
    CHECK(q.prepare(s("SELECT :v::int + :v::int")));
    q.bindValue(s(":v"), 21);
    CHECK(q.exec() && q.next() && q.value(0).toInt() == 42);
    CHECK(q.prepare(s("SELECT ?::int, ?::int")));
    q.addBindValue(1);
    CHECK(!q.exec());
    CHECK(q.lastError().type() == QSqlError::StatementError);

    // A statement may be run again with other values, and several statements run without preparing.
    CHECK(q.prepare(s("SELECT name FROM items WHERE id = ?")));
    for (int id = 1; id <= 2; ++id) {
        q.addBindValue(id);
        CHECK(q.exec() && q.next() && !q.value(0).toString().isEmpty());
    }
    CHECK(q.exec(s("INSERT INTO items (name) VALUES ('a'); INSERT INTO items (name) VALUES ('b')")));
    CHECK(q.exec(s("SELECT count(*) FROM items")) && q.next() && q.value(0).toInt() == 4);
    CHECK(q.exec(s("DELETE FROM items WHERE name IN ('a', 'b')")) && q.numRowsAffected() == 2);

    // Errors carry the SQLSTATE.
    CHECK(!q.exec(s("INSERT INTO items (id, name) VALUES (1, 'dup')")));
    CHECK(q.lastError().type() == QSqlError::StatementError && q.lastError().nativeErrorCode() == s("23505"));
    CHECK(q.lastError().text().contains(s("duplicate")));
    CHECK(!q.exec(s("SELEKT 1")));
    CHECK(q.lastError().nativeErrorCode() == s("42601"));
    CHECK(!q.prepare(s("SELECT * FROM no_such_table_here WHERE x = ?")));
    CHECK(q.lastError().nativeErrorCode() == s("42P01"));
    CHECK(!q.exec(s("INSERT INTO items (name) VALUES (NULL)")));
    CHECK(q.lastError().nativeErrorCode() == s("23502"));
    CHECK(q.exec(s("SELECT 1")) && q.next()); // and the connection is still good
}

static void testTransactions(QSqlDatabase db) {
    QSqlQuery q(db);
    CHECK(db.driver()->hasFeature(QSqlDriver::Transactions));
    CHECK(q.exec(s("SELECT count(*) FROM items")) && q.next());
    const int before = q.value(0).toInt();
    CHECK(db.transaction());
    CHECK(q.exec(s("INSERT INTO items (name) VALUES ('rolled back')")));
    CHECK(db.rollback());
    CHECK(q.exec(s("SELECT count(*) FROM items")) && q.next() && q.value(0).toInt() == before);
    CHECK(db.transaction());
    CHECK(q.exec(s("INSERT INTO items (name) VALUES ('kept')")));
    CHECK(db.commit());
    CHECK(q.exec(s("SELECT count(*) FROM items")) && q.next() && q.value(0).toInt() == before + 1);
    // A failed statement ends the transaction on the server, which the next statement says, and rollback clears.
    CHECK(db.transaction());
    CHECK(!q.exec(s("SELECT 1/0")));
    CHECK(q.lastError().nativeErrorCode() == s("22012"));
    CHECK(!q.exec(s("SELECT 1")));
    CHECK(q.lastError().nativeErrorCode() == s("25P02"));
    CHECK(db.rollback());
    CHECK(q.exec(s("SELECT 1")));
}

static void testMetadata(QSqlDatabase db) {
    CHECK(db.tables(QSql::Tables).contains(s("items")));
    CHECK(!db.tables(QSql::Views).contains(s("items")));
    QSqlQuery(db).exec(s("CREATE TEMP VIEW item_names AS SELECT name FROM items"));
    CHECK(db.tables(QSql::Views).contains(s("item_names")) && !db.tables(QSql::Tables).contains(s("item_names")));
    CHECK(db.tables(QSql::SystemTables).contains(s("pg_class")));

    const QSqlRecord rec = db.record(s("items"));
    CHECK(rec.count() == 14 && rec.fieldName(1) == s("name"));
    CHECK(rec.field(0).isAutoValue() && rec.field(0).requiredStatus() == QSqlField::Required);
    CHECK(rec.field(1).requiredStatus() == QSqlField::Required && rec.field(2).requiredStatus() == QSqlField::Optional);
    CHECK(rec.field(4).length() == 10 && rec.field(4).precision() == 2);
    CHECK(rec.field(12).length() == 20 && rec.field(12).defaultValue().toString().contains(s("none")));
    CHECK(rec.field(6).metaType().id() == QMetaType::QByteArray && rec.field(0).tableName() == s("items"));
    CHECK(db.record(s("no_such_table_here")).isEmpty());
    // A failed lookup must not end a transaction.
    CHECK(db.transaction());
    CHECK(db.record(s("no_such_table_here")).isEmpty());
    CHECK(QSqlQuery(db).exec(s("SELECT 1")));
    CHECK(db.rollback());

    const QSqlIndex key = db.primaryIndex(s("items"));
    CHECK(key.count() == 1 && key.fieldName(0) == s("id"));
    QSqlQuery(db).exec(s("CREATE TEMP TABLE pair (b int, a int, PRIMARY KEY (a, b))"));
    const QSqlIndex pair = db.primaryIndex(s("pair"));
    CHECK(pair.count() == 2 && pair.fieldName(0) == s("a") && pair.fieldName(1) == s("b"));

    QSqlDriver *driver = db.driver();
    CHECK(driver->escapeIdentifier(s("a\"b"), QSqlDriver::FieldName) == s("\"a\"\"b\""));
    CHECK(driver->escapeIdentifier(s("public.items"), QSqlDriver::TableName) == s("\"public\".\"items\""));
    CHECK(driver->isIdentifierEscaped(s("\"x\""), QSqlDriver::FieldName));
    CHECK(driver->stripDelimiters(s("\"a\"\"b\""), QSqlDriver::FieldName) == s("a\"b"));
    QSqlField flag(s("f"), QMetaType::fromType<bool>());
    flag.setValue(true);
    CHECK(driver->formatValue(flag) == s("TRUE"));
    QSqlField blob(s("b"), QMetaType::fromType<QByteArray>());
    blob.setValue(QByteArray("\x01\xab"));
    CHECK(driver->formatValue(blob) == s("'\\x01ab'"));
    // A schema-qualified name finds the table too.
    CHECK(db.record(s("pg_catalog.pg_class")).count() > 10);
    CHECK(db.driver()->handle().isValid());
}

static void testModel(QSqlDatabase db) {
    QSqlQuery(db).exec(s("CREATE TEMP TABLE people (id serial PRIMARY KEY, name text, active boolean, photo bytea)"));
    QSqlTableModel model(nullptr, db);
    model.setTable(s("people"));
    model.setEditStrategy(QSqlTableModel::OnManualSubmit);
    CHECK(model.select());
    CHECK(model.insertRows(0, 1));
    model.setData(model.index(0, 1), s("Ada"));
    model.setData(model.index(0, 2), true);
    model.setData(model.index(0, 3), QByteArray("\x01\x02"));
    CHECK(model.submitAll());
    CHECK(model.select() && model.rowCount() == 1);
    CHECK(model.data(model.index(0, 1)).toString() == s("Ada") && model.data(model.index(0, 2)).toBool());
    CHECK(model.data(model.index(0, 3)).toByteArray() == QByteArray("\x01\x02"));
    model.setData(model.index(0, 2), false);
    CHECK(model.submitAll() && model.select());
    CHECK(!model.data(model.index(0, 2)).toBool());
    CHECK(model.removeRows(0, 1) && model.submitAll() && model.select() && model.rowCount() == 0);
}

static void testNotifications(QSqlDatabase db, const QString &conninfo) {
    QSqlDriver *driver = db.driver();
    CHECK(driver->hasFeature(QSqlDriver::EventNotifications));
    CHECK(!driver->subscribeToNotification(QString()));
    CHECK(driver->subscribeToNotification(s("nt_test_channel")));
    CHECK(!driver->subscribeToNotification(s("nt_test_channel")));
    CHECK(driver->subscribedToNotifications() == QStringList({s("nt_test_channel")}));
    struct Seen {
        QString name;
        QSqlDriver::NotificationSource source = QSqlDriver::UnknownSource;
        QString payload;
    };
    QList<Seen> seen;
    QObject::connect(driver, &QSqlDriver::notification, driver,
                     [&seen](const QString &name, QSqlDriver::NotificationSource source, const QVariant &payload) {
                         seen.append({name, source, payload.toString()});
                     });
    QSqlDatabase other = QSqlDatabase::addDatabase(s("QPSQL"), s("notifier"));
    configure(other, conninfo);
    CHECK(other.open());
    CHECK(QSqlQuery(other).exec(s("NOTIFY nt_test_channel, 'from other'")));
    CHECK(QSqlQuery(other).exec(s("NOTIFY nt_unwatched_channel, 'ignored'")));
    QElapsedTimer timer;
    timer.start();
    while (seen.isEmpty() && timer.elapsed() < 5000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    CHECK(seen.size() == 1);
    if (!seen.isEmpty()) {
        CHECK(seen.first().name == s("nt_test_channel") && seen.first().payload == s("from other"));
        CHECK(seen.first().source == QSqlDriver::OtherSource);
    }
    seen.clear();
    CHECK(QSqlQuery(db).exec(s("NOTIFY nt_test_channel, 'from self'")));
    timer.restart();
    while (seen.isEmpty() && timer.elapsed() < 5000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    CHECK(seen.size() == 1 && seen.first().source == QSqlDriver::SelfSource && seen.first().payload == s("from self"));
    CHECK(driver->unsubscribeFromNotification(s("nt_test_channel")));
    CHECK(!driver->unsubscribeFromNotification(s("nt_test_channel")));
    seen.clear();
    CHECK(QSqlQuery(other).exec(s("NOTIFY nt_test_channel, 'late'")));
    timer.restart();
    while (timer.elapsed() < 300)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    CHECK(seen.isEmpty());
    other.close();
    other = QSqlDatabase();
    QSqlDatabase::removeDatabase(s("notifier"));
}

static void testLifetimes(const QString &conninfo) {
    // A query that outlives its connection is inactive and does no harm.
    {
        QSqlQuery q;
        QSqlDatabase db = QSqlDatabase::addDatabase(s("QPSQL"), s("short"));
        configure(db, conninfo);
        CHECK(db.open());
        q = QSqlQuery(db);
        CHECK(q.prepare(s("SELECT ?::int")));
        q.addBindValue(1);
        CHECK(q.exec() && q.next());
        db.close();
        CHECK(!q.isActive() || !q.exec());
    }
    QSqlDatabase::removeDatabase(s("short"));
    // Many prepared statements on one connection each have a name of their own.
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(s("QPSQL"), s("many"));
        configure(db, conninfo);
        CHECK(db.open());
        {
            QList<QSqlQuery> queries;
            for (int i = 0; i < 20; ++i) {
                QSqlQuery query(db);
                CHECK(query.prepare(s("SELECT ?::int + ") + QString::number(i)));
                queries.append(std::move(query));
            }
            for (int i = 0; i < queries.size(); ++i) {
                queries[i].addBindValue(100);
                CHECK(queries[i].exec() && queries[i].next() && queries[i].value(0).toInt() == 100 + i);
            }
        }
        // Finished queries have released their statements on the server.
        QSqlQuery count(db);
        CHECK(count.exec(s("SELECT count(*) FROM pg_prepared_statements")) && count.next() &&
              count.value(0).toInt() == 0);
        count.finish();
        count.clear();
        db.close();
    }
    QSqlDatabase::removeDatabase(s("many"));
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QString conninfo = QString::fromLocal8Bit(qgetenv("NT_TEST_PSQL"));
    if (conninfo.isEmpty()) {
        std::puts("NT_TEST_PSQL is not set: the QPSQL tests are skipped");
        return 0;
    }
    if (!QSqlDatabase::isDriverAvailable(s("QPSQL"))) {
        std::puts("Nt was built without libpq: the QPSQL tests are skipped");
        return 0;
    }
    testConnecting(conninfo);
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(s("QPSQL"), s("main"));
        configure(db, conninfo);
        if (!db.open()) {
            std::printf("FAIL cannot connect to the server named by NT_TEST_PSQL: %s\n",
                        qPrintable(db.lastError().text()));
            return 1;
        }
        CHECK(db.driverName() == s("QPSQL"));
        CHECK(db.driver()->dbmsType() == QSqlDriver::PostgreSQL);
        testStatements(db);
        testTransactions(db);
        testMetadata(db);
        testModel(db);
        testNotifications(db, conninfo);
        db.close();
    }
    QSqlDatabase::removeDatabase(s("main"));
    testLifetimes(conninfo);
    if (g_failures) {
        std::printf("%d QPSQL check(s) failed\n", g_failures);
        return 1;
    }
    std::puts("all QPSQL tests passed");
    return 0;
}
