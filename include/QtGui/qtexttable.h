// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtGui/qtextobject.h>

class QTextCursor;
class QTextTable;
class QTextTableCell;

class QTextTable : public QTextFrame {
    Q_OBJECT
public:
    explicit QTextTable(QTextDocument *doc);
    ~QTextTable() override;

    int rows() const { return m_rows; }
    int columns() const { return m_columns; }
    void setFormat(const QTextTableFormat &format);
    QTextTableFormat format() const { return QTextObject::format().toTableFormat(); }

    QTextTableCell cellAt(int row, int column) const;
    QTextTableCell cellAt(int position) const;
    QTextTableCell cellAt(const QTextCursor &cursor) const;
    QTextCursor rowStart(const QTextCursor &cursor) const;
    QTextCursor rowEnd(const QTextCursor &cursor) const;

    void resize(int rows, int columns);
    void insertRows(int index, int rows);
    void insertColumns(int index, int columns);
    void appendRows(int count);
    void appendColumns(int count);
    void removeRows(int index, int rows);
    void removeColumns(int index, int columns);

private:
    friend class QTextDocumentPrivate;
    friend class QTextTableCell;
    int m_rows = 0;
    int m_columns = 0;
};

class QTextTableCell {
public:
    QTextTableCell() = default;

    bool isValid() const;
    int row() const { return isValid() ? m_row : -1; }
    int column() const { return isValid() ? m_column : -1; }
    int rowSpan() const { return 1; }
    int columnSpan() const { return 1; }
    QTextCharFormat format() const;
    void setFormat(const QTextCharFormat &format);
    int firstPosition() const;
    int lastPosition() const;
    QTextCursor firstCursorPosition() const;
    QTextCursor lastCursorPosition() const;
    int tableCellFormatIndex() const { return -1; }

    bool operator==(const QTextTableCell &other) const {
        return m_table == other.m_table && m_row == other.m_row && m_column == other.m_column;
    }
    bool operator!=(const QTextTableCell &other) const { return !(*this == other); }

private:
    friend class QTextTable;
    QTextTableCell(const QTextTable *table, int row, int column)
        : m_table(const_cast<QTextTable *>(table)), m_row(row), m_column(column) {}
    QPointer<QTextTable> m_table;
    int m_row = -1;
    int m_column = -1;
};
