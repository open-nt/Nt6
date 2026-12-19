// MIT License - see LICENSE
#include <QScxmlError>

/*!
    \class QScxmlError
    \inmodule NtScxml
    \since 5.7
    \brief The QScxmlError class describes an error found while reading an SCXML document.

    \code
    for (const QScxmlError &error : machine->parseErrors())
        qWarning("%s", qPrintable(error.toString()));
    \endcode

    \differences
    None.
    \enddifferences

    \sa QScxmlStateMachine::parseErrors()
*/

/*!
    Constructs an invalid error.
*/
QScxmlError::QScxmlError() = default;

/*!
    Constructs an error in \a fileName at \a line and \a column, described by \a description.
*/
QScxmlError::QScxmlError(const QString &fileName, int line, int column, const QString &description)
    : m_fileName(fileName), m_line(line), m_column(column), m_description(description), m_valid(true) {}

/*!
    Constructs a copy of \a other.
*/
QScxmlError::QScxmlError(const QScxmlError &other) = default;

/*!
    Assigns \a other to this error and returns a reference to it.
*/
QScxmlError &QScxmlError::operator=(const QScxmlError &other) = default;

/*!
    Destroys the error.
*/
QScxmlError::~QScxmlError() = default;

/*!
    Returns \c true if the error describes an error.
*/
bool QScxmlError::isValid() const { return m_valid; }

/*!
    Returns the name of the file the error was found in.
*/
QString QScxmlError::fileName() const { return m_fileName; }

/*!
    Returns the line of the error, or -1.
*/
int QScxmlError::line() const { return m_line; }

/*!
    Returns the column of the error, or -1.
*/
int QScxmlError::column() const { return m_column; }

/*!
    Returns the description of the error.
*/
QString QScxmlError::description() const { return m_description; }

/*!
    Returns the error as \c{file:line:column: error: description}.
*/
QString QScxmlError::toString() const {
    QString text;
    if (!m_fileName.isEmpty())
        text = m_fileName + QLatin1Char(':');
    if (m_line != -1) {
        text += QString::number(m_line);
        if (m_column != -1)
            text += QLatin1Char(':') + QString::number(m_column);
        text += QLatin1Char(':');
    }
    return text + QStringLiteral(" error: ") + m_description;
}
