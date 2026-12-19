// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>

class QScxmlError {
public:
    QScxmlError();
    QScxmlError(const QString &fileName, int line, int column, const QString &description);
    QScxmlError(const QScxmlError &other);
    QScxmlError &operator=(const QScxmlError &other);
    ~QScxmlError();

    bool isValid() const;
    QString fileName() const;
    int line() const;
    int column() const;
    QString description() const;
    QString toString() const;

private:
    QString m_fileName;
    int m_line = -1;
    int m_column = -1;
    QString m_description;
    bool m_valid = false;
};

Q_DECLARE_METATYPE(QScxmlError)
