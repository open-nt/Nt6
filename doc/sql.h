// MIT License - see LICENSE
//
// Overview page about Nt SQL for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-sql.html
    \title Using Nt SQL
    \ingroup guides
    \brief How to connect to an SQL database, run statements with bound values, and show tables in models.

    Nt SQL gives access to SQL databases: QSqlDatabase stands for a connection, QSqlQuery runs
    statements and reads their rows, and QSqlQueryModel and QSqlTableModel show them as item models. The
    library is \c Nt::Sql and needs only Nt Core:

    \code
    find_package(Nt6 REQUIRED)
    add_executable(contacts main.cpp)
    target_link_libraries(contacts PRIVATE Nt::Sql)
    \endcode

    \section1 Drivers

    A driver connects Nt SQL to one kind of database. Nt comes with two. \c QSQLITE is for SQLite: a database
    in a single file, or in memory, with nothing to install or to run. It uses the SQLite library of the
    system, or the SQLite that comes with Nt (public domain, in \c third_party/sqlite) when the system has none,
    and always on Android, whose NDK has no SQLite. The CMake option \c NT_USE_SQLITE (on by default) builds the
    driver; \c NT_BUNDLED_SQLITE is \c AUTO, \c ON to always use the bundled SQLite or \c OFF to never use it.
    \c QPSQL is for PostgreSQL, on libpq; it is built when libpq is found (the option \c NT_USE_PSQL, on by
    default), and is not built for Android. QSqlDatabase::drivers() tells at run time which are there.

    There are no driver plugins. A driver for another database is a subclass of QSqlDriver and QSqlResult
    in the application, made known with QSqlDatabase::registerSqlDriver().

    \section1 Connecting

    A connection is added once and then found by name from anywhere; the one without a name is the default
    connection, which queries and models use when they are given none:

    \code
    static bool openDatabase(const QString &file) {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE");
        db.setDatabaseName(file);
        if (!db.open()) {
            std::fprintf(stderr, "cannot open %s: %s\n", qPrintable(file), qPrintable(db.lastError().text()));
            return false;
        }
        QSqlQuery query;
        return query.exec("CREATE TABLE IF NOT EXISTS contacts ("
                          "id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE, email TEXT)");
    }
    \endcode

    For \c QSQLITE the database name is the path of the file, which is created if it does not exist,
    \c{:memory:} for a database that lives in memory and is gone when the connection is closed, or an empty
    name for a temporary one. QSqlDatabase::setConnectOptions() takes these options:

    \list
    \li \c QSQLITE_BUSY_TIMEOUT: how long, in milliseconds, to wait for a lock of another connection;
        5000 by default.
    \li \c QSQLITE_OPEN_READONLY: open the file for reading only; it has to exist.
    \li \c QSQLITE_OPEN_URI: the database name is a \c{file:} URI.
    \li \c QSQLITE_OPEN_NOFOLLOW: refuse a database name that is a symbolic link.
    \li \c QSQLITE_ENABLE_SHARED_CACHE: share the cache with the other connections of the process.
    \li \c QSQLITE_ENABLE_REGEXP: make the SQL operator \c REGEXP work, with the patterns of
        QRegularExpression. A number after it, as in \c{QSQLITE_ENABLE_REGEXP=50}, is how many compiled
        patterns are kept; 25 by default.
    \li \c QSQLITE_NO_USE_EXTENDED_RESULT_CODES: report the plain result codes of SQLite in
        QSqlError::nativeErrorCode(), 19 for any constraint and not 2067 for a unique one.
    \li \c QSQLITE_PASSPHRASE: the passphrase of an encrypted database, as in
        \c{QSQLITE_PASSPHRASE=my secret} (it cannot contain a semicolon). QSqlDatabase::setPassword() does the
        same, and the option wins if both are given. It is applied (\c{PRAGMA key}) straight after the file is
        opened and checked with a read of the schema, so open() fails, with the reason in lastError(), if the
        passphrase is wrong or the file is not encrypted. A new file is encrypted with it. The scheme is the
        SQLCipher 4 compatible one, so the \c sqlcipher tools open the file. A passphrase needs the build with
        SQLite3 Multiple Ciphers (CMake option \c NT_SQLITE_CIPHER, on by default); without it open() fails.
        To change the passphrase of an open database, run \c{PRAGMA rekey = 'new passphrase'} through
        QSqlQuery::exec(); \c{PRAGMA rekey = ''} removes the encryption. To encrypt an existing plain database,
        run \c{PRAGMA rekey = 'passphrase'} on the open plain database; every page is rewritten, so keep a copy
        of the file until it has been checked. Temporary files of SQLite are not encrypted.
    \endlist

    For \c QPSQL the database name, the user name, the password, the host name and the port are those of the
    connection; what is left out is taken from the environment and the service file of libpq as usual. The
    connect options are the keywords of libpq, separated by semicolons: \c{sslmode=require},
    \c{sslrootcert=/path/ca.crt}, \c{connect_timeout=5}, \c{application_name=myapp}, \c{options=-c statement_timeout=5000},
    \c{service=name}, \c{target_session_attrs=read-write} and so on. A keyword that libpq does not know fails the
    connection. \c{requiressl=1} is read as \c{sslmode=require}. The connection uses the \c UTF8 encoding and the
    \c ISO date style:

    \code
    QSqlDatabase db = QSqlDatabase::addDatabase("QPSQL");
    db.setHostName("db.example.org");
    db.setDatabaseName("fleet");
    db.setUserName("tracker");
    db.setPassword(password);
    db.setConnectOptions("sslmode=verify-full;sslrootcert=/etc/ssl/fleet-ca.crt;connect_timeout=5");
    if (!db.open())
        std::fprintf(stderr, "%s\n", qPrintable(db.lastError().text()));
    \endcode

    A connection, with its queries, is for one thread at a time. A thread that needs the database gets its
    own connection, with QSqlDatabase::cloneDatabase() for example.

    \section1 Running Statements

    QSqlQuery::exec() runs a statement. A statement that takes values is prepared with placeholders, and
    the values are bound to them:

    \code
    static bool addContact(const QString &name, const QString &email) {
        QSqlQuery query;
        query.prepare("INSERT INTO contacts (name, email) VALUES (:name, :email)");
        query.bindValue(":name", name);
        query.bindValue(":email", email);
        if (!query.exec()) {
            std::fprintf(stderr, "cannot add %s: %s\n", qPrintable(name), qPrintable(query.lastError().text()));
            return false;
        }
        return true;
    }
    \endcode

    Bind values, do not paste them into the text of the statement: a bound value is data whatever
    characters it has, so a name with a quote in it, or one written to break the statement, does no harm.
    Placeholders have names, as above, or are written \c{?} and bound in order:

    \code
    static void listContacts(const QString &filter) {
        QSqlQuery query;
        query.prepare("SELECT name, email FROM contacts WHERE name LIKE ? ORDER BY name");
        query.addBindValue("%" + filter + "%");
        query.exec();
        while (query.next())
            std::printf("%-20s %s\n", qPrintable(query.value(0).toString()), qPrintable(query.value(1).toString()));
    }
    \endcode

    After exec() a \c SELECT is positioned before its first row. QSqlQuery::next() moves through the rows
    and QSqlQuery::value() reads a field of the current one, as a QVariant of the type that the database
    stored: with SQLite a 64-bit integer, a \c double, a QString or a QByteArray, or a null QVariant. A date
    is stored as ISO 8601 text, which QVariant::toDate() and QVariant::toDateTime() read back.

    With \c QPSQL a value has the type of its column: \c boolean is a \c bool, \c smallint and \c integer an
    \c int, \c bigint a \c qlonglong, \c oid an \c uint, \c real and \c{double precision} a \c double, \c bytea a
    QByteArray, \c date a QDate, \c time and \c timetz a QTime (to milliseconds; the zone of \c timetz is
    dropped), \c timestamp a QDateTime in local time, \c timestamptz a QDateTime in UTC, and every other type
    (\c text, \c varchar, \c uuid, \c json, \c jsonb, arrays, \c interval and so on) a QString of its text.
    \c numeric is a \c double, and follows QSqlDatabase::setNumericalPrecisionPolicy(): QSql::HighPrecision
    gives the digits as a QString, and the low precision policies an \c int or a \c qlonglong. Infinite
    dates and dates before the year 1 are read as null. Values are sent as text for the server to read as the
    type that the statement wants, so a placeholder needs a type that the server can find from its place
    (\c{WHERE id = ?}) or a cast (\c{SELECT ?::int}). A QDateTime in local time is sent without a zone, which a
    \c timestamptz column reads in the time zone of the session. The rows of a result are all read from the
    server when the statement runs, so size() is known and large results take memory.

    \c QSqlQuery::lastInsertId() is the first column of the first row that \c{INSERT ... RETURNING id} gave
    back; an insert without \c RETURNING has no id (the \c oid of the row is used where the table has one).
    QSqlQuery::numRowsAffected() is the count of the command tag. Errors have the \c SQLSTATE as their
    QSqlError::nativeErrorCode(), such as \c 23505 for a unique violation, and are
    QSqlError::ConnectionError, QSqlError::StatementError or QSqlError::TransactionError. A statement that fails
    in a transaction leaves the transaction aborted (\c 25P02) until QSqlDatabase::rollback().

    When something fails, the function returns \c false and QSqlQuery::lastError(), or
    QSqlDatabase::lastError() for the connection, tells why.

    \section1 Transactions

    Several statements become one change, which is written completely or not at all, between
    QSqlDatabase::transaction() and QSqlDatabase::commit(); QSqlDatabase::rollback() gives it up. With
    SQLite a transaction also makes many inserts much faster, as the file is synchronized once and not for
    each row:

    \code
    QSqlDatabase db = QSqlDatabase::database();
    db.transaction();
    QSqlQuery query;
    query.prepare("INSERT INTO samples (at, value) VALUES (?, ?)");
    for (const Sample &sample : samples) {
        query.addBindValue(sample.at);
        query.addBindValue(sample.value);
        query.exec();
    }
    db.commit();
    \endcode

    \section1 Models

    QSqlQueryModel shows the rows of any \c SELECT, read-only. QSqlTableModel works on one table and writes
    changes back: items that are set, rows that are inserted and rows that are removed, at once or when
    QSqlTableModel::submitAll() is called, as its edit strategy says:

    \code
    static bool removeContact(const QString &name) {
        QSqlTableModel model;
        model.setTable("contacts");
        model.setEditStrategy(QSqlTableModel::OnManualSubmit);
        model.select();
        const int nameColumn = model.fieldIndex("name");
        for (int row = 0; row < model.rowCount(); ++row) {
            if (model.data(model.index(row, nameColumn)).toString() == name) {
                model.removeRows(row, 1);
                return model.submitAll();
            }
        }
        return false;
    }
    \endcode

    Both are item models like any other, so they fit the views of Nt Widgets and the proxy models of Nt
    Core, such as QSortFilterProxyModel. With SQLite they read their rows in steps of 255, as a view asks
    for them; see QSqlQueryModel::fetchMore().

    QSqlRelationalTableModel adds foreign keys to that: a column that holds the key of a row in another
    table shows a value from that row, and is changed by giving it another key:

    \code
    QSqlRelationalTableModel model;
    model.setTable("employee");
    model.setRelation(model.fieldIndex("city"), QSqlRelation("city", "id", "name"));
    model.select();
    \endcode

    With the edit strategies that write at once, a row that was written is read again by itself, so the
    model is not reset and a view keeps its selection; QSqlTableModel::selectRow() does the same on
    request.

    \section1 Notifications and Handles

    The \c QPSQL driver delivers the notifications of \c LISTEN and \c NOTIFY: subscribe to a channel with
    QSqlDriver::subscribeToNotification(), and QSqlDriver::notification() is emitted from the event loop with the
    text of \c NOTIFY as its payload, and QSqlDriver::SelfSource or QSqlDriver::OtherSource as its source.
    QSqlDriver::handle() gives the \c{PGconn *}, declared with \c Q_DECLARE_METATYPE like the handles of SQLite.
    QSqlDriver::cancelQuery() asks the server to stop the statement that runs.

    The \c QSQLITE driver tells when a table changes through its own connection. Subscribe to the name of
    the table with QSqlDriver::subscribeToNotification(); QSqlDriver::notification() is then emitted from
    the event loop for each row that is inserted, updated or deleted, with the row id as its payload.
    Changes that another connection or another process makes are not seen.

    QSqlDriver::handle() and QSqlResult::handle() give the \c{sqlite3 *} of a connection and the
    \c{sqlite3_stmt *} of a prepared statement, for code that calls SQLite directly:

    \code
    Q_DECLARE_METATYPE(sqlite3 *)

    sqlite3 *handle = db.driver()->handle().value<sqlite3 *>();
    \endcode

    \section1 What Is Missing

    Drivers for other databases than SQLite and PostgreSQL (MySQL, ODBC and the rest), driver plugins,
    \c QSqlRelationalDelegate, and the deprecated \c QSqlDatabase::exec(). \c QPSQL has no batch operations
    (\c execBatch() runs the statement once for each row), no multiple result sets, no out parameters, no
    \c COPY and no binary transfer of values. The class pages list what differs from Qt in each class.

    \sa QSqlDatabase, QSqlQuery, QSqlTableModel, QSqlRelationalTableModel
*/
