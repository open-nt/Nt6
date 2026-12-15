// MIT License - see LICENSE
#include "statisticsdialog.h"

#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qpushbutton.h>

namespace NtLinguistApp {

namespace {

QLabel *label(QWidget *parent, const char *name, const char *text) {
    auto *l = new QLabel(QString::fromUtf8(text), parent);
    l->setObjectName(QString::fromLatin1(name));
    return l;
}

QFrame *frame(QWidget *parent, const char *name) {
    auto *f = new QFrame(parent);
    f->setObjectName(QString::fromLatin1(name));
    f->setFrameShape(QFrame::StyledPanel);
    f->setFrameShadow(QFrame::Raised);
    return f;
}

} // namespace

StatisticsDialog::StatisticsDialog(QWidget *parent) : QDialog(parent) {
    setObjectName(QStringLiteral("Statistics"));
    setWindowTitle(QStringLiteral("Statistics"));

    QFrame *counts = frame(this, "frame4");
    auto *grid = new QGridLayout(counts);
    grid->addWidget(label(counts, "textLabel5", "Source"), 0, 1);
    grid->addWidget(label(counts, "textLabel4", "Translation"), 0, 2);
    grid->addWidget(label(counts, "textLabel7", "Unfinished"), 0, 3);
    grid->addWidget(label(counts, "textLabel3", "Characters:"), 1, 0);
    grid->addWidget(label(counts, "textLabel6", "Characters (with spaces):"), 2, 0);
    grid->addWidget(label(counts, "textLabel1", "Words:"), 3, 0);
    const char *const names[3][3] = {
        {"charsSourceTextbox", "charsFinishedTextbox", "charsUnfinishedTextbox"},
        {"charsSpacesSourceTextbox", "charsSpacesFinishedTextbox", "charsSpacesUnfinishedTextbox"},
        {"wordsSourceTextbox", "wordsFinishedTextbox", "wordsUnfinishedTextbox"}};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) {
            QLabel *v = label(counts, names[r][c], "0");
            grid->addWidget(v, r + 1, c + 1);
        }
    // Qt Linguist's sizes: figure columns of 73 pixels, rows of 21.
    for (int c = 1; c <= 3; ++c) {
        grid->setColumnStretch(c, 1);
        grid->setColumnMinimumWidth(c, 73);
    }
    for (int row = 0; row <= 3; ++row)
        grid->setRowMinimumHeight(row, 21);

    QFrame *messages = frame(this, "frame5");
    auto *list = new QGridLayout(messages);
    // The rows, indented under the one they belong to as in Qt Linguist.
    struct Row {
        const char *labelName;
        const char *text;
        int indent;
        const char *valueName;
    };
    static const Row rows[] = {
        {"textLabelTot", "Total translatable messages:", 0, "totalMessagesTextbox"},
        {"textLabelTotFinished", "Total finished:", 1, "totalFinishedTextbox"},
        {"textLabelFinishedNoWarn", "Without warnings:", 2, "finishedWithoutWarningsTextbox"},
        {"textLabelFinishedWarn", "With warnings:", 2, "finishedWithWarningsTextbox"},
        {"textLabelUnfinished", "Unfinished:", 1, "unfinishedNoObsTextbox"},
        {"textLabelUnfinishedNoWarn", "Without warnings:", 2, "unfinishedNoWarningsTextbox"},
        {"textLabelUnfinishedWarn", "With warnings:", 2, "unfinishedWithWarningsTextbox"},
        {"textLabelTotWithObs", "Total messages including obsolete:", 0, "totalWithObsoleteTextbox"},
    };
    int r = 0;
    for (const Row &row : rows) {
        QLabel *l = label(messages, row.labelName, row.text);
        l->setIndent(row.indent * 15);
        list->addWidget(l, r, 0);
        list->addWidget(label(messages, row.valueName, "0"), r, 1);
        ++r;
    }
    list->setColumnStretch(1, 1);

    auto *close = new QPushButton(QStringLiteral("Close"), this);
    close->setObjectName(QStringLiteral("closeBtn"));
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(counts);
    layout->addWidget(messages);
    layout->addWidget(close, 0, Qt::AlignHCenter);
}

QLabel *StatisticsDialog::value(const char *name) { return findChild<QLabel *>(QString::fromLatin1(name)); }

QString StatisticsDialog::figure(const QString &name) const {
    const QLabel *l = findChild<QLabel *>(name);
    return l ? l->text() : QString();
}

void StatisticsDialog::setStatistics(const MultiDataModel::Statistics &s) {
    const auto set = [this](const char *name, int n) {
        if (QLabel *l = value(name))
            l->setText(QString::number(n));
    };
    set("charsSourceTextbox", s.sourceChars);
    set("charsSpacesSourceTextbox", s.sourceCharsWithSpaces);
    set("wordsSourceTextbox", s.sourceWords);
    set("charsFinishedTextbox", s.finishedChars);
    set("charsSpacesFinishedTextbox", s.finishedCharsWithSpaces);
    set("wordsFinishedTextbox", s.finishedWords);
    set("charsUnfinishedTextbox", s.unfinishedChars);
    set("charsSpacesUnfinishedTextbox", s.unfinishedCharsWithSpaces);
    set("wordsUnfinishedTextbox", s.unfinishedWords);
    set("totalMessagesTextbox", s.messages);
    set("totalFinishedTextbox", s.finished);
    set("finishedWithoutWarningsTextbox", s.finished - s.finishedWithWarnings);
    set("finishedWithWarningsTextbox", s.finishedWithWarnings);
    set("unfinishedNoObsTextbox", s.unfinished);
    set("unfinishedNoWarningsTextbox", s.unfinished - s.unfinishedWithWarnings);
    set("unfinishedWithWarningsTextbox", s.unfinishedWithWarnings);
    set("totalWithObsoleteTextbox", s.messagesWithObsolete);
}

} // namespace NtLinguistApp
