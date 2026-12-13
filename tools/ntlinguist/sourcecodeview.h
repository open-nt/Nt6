// MIT License - see LICENSE
//
// The source view of ntlinguist's Sources and Forms dock, as Qt Linguist's: the file of the message's first location,
// read only, its line highlighted and in the middle of the view; "Source code not available" in italics for a message
// without a location, "File <path> not available" for a file that cannot be read.
#pragma once

#include <QtWidgets/qplaintextedit.h>

namespace NtLinguistApp {

class SourceCodeView : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit SourceCodeView(QWidget *parent = nullptr);

    // Shows `fileName` (absolute, empty for none) with line `line` (from 1) highlighted. A line past the end
    // highlights the first one.
    void setSourceContext(const QString &fileName, int line);

    QString fileName() const { return m_fileName; }
    // The line highlighted, from 1; 0 when no file is shown.
    int highlightedLine() const { return m_line; }

private:
    void showNote(const QString &text);

    QString m_fileName;
    QString m_loaded; // the file whose text is shown
    int m_line = 0;
};

} // namespace NtLinguistApp
