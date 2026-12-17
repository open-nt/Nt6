// MIT License - see LICENSE
#include "guidewindow.h"

#include <QtCore/qfileinfo.h>
#include <QtCore/qurl.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qsplitter.h>
#include <QtWidgets/qtextbrowser.h>

namespace NtTsnPlannerApp {

namespace {

const QString GuideRoot = QStringLiteral("qrc:/nttsnplanner/guide/");

} // namespace

QList<GuideWindow::Chapter> GuideWindow::chapters() {
    return {
        {QStringLiteral("index.html"), QStringLiteral("Introduction")},
        {QStringLiteral("timing.html"), QStringLiteral("1. Time and synchronisation")},
        {QStringLiteral("classes.html"), QStringLiteral("2. Priorities, classes and queues")},
        {QStringLiteral("gates.html"), QStringLiteral("3. Gates and the gate control list")},
        {QStringLiteral("frames.html"), QStringLiteral("4. Frame times and guard bands")},
        {QStringLiteral("streams.html"), QStringLiteral("5. Streams, latency and sizing")},
        {QStringLiteral("linux.html"), QStringLiteral("6. TSN on Linux")},
        {QStringLiteral("tutorial.html"), QStringLiteral("7. Tutorial: planning a schedule")},
        {QStringLiteral("diagnostics.html"), QStringLiteral("8. Diagnostics")},
        {QStringLiteral("glossary.html"), QStringLiteral("Glossary")},
    };
}

GuideWindow::GuideWindow(QWidget *parent) : QWidget(parent, Qt::Window) {
    setWindowTitle(QStringLiteral("TSN Guide — nttsnplanner"));
    m_list = new QListWidget;
    for (const Chapter &c : chapters())
        m_list->addItem(c.title);
    m_browser = new QTextBrowser;
    m_browser->setOpenExternalLinks(true);

    auto *back = new QPushButton(QStringLiteral("◀ Back"));
    auto *forward = new QPushButton(QStringLiteral("Forward ▶"));
    back->setEnabled(false);
    forward->setEnabled(false);
    connect(back, &QPushButton::clicked, m_browser, &QTextBrowser::backward);
    connect(forward, &QPushButton::clicked, m_browser, &QTextBrowser::forward);
    connect(m_browser, &QTextBrowser::backwardAvailable, back, &QWidget::setEnabled);
    connect(m_browser, &QTextBrowser::forwardAvailable, forward, &QWidget::setEnabled);
    connect(m_browser, &QTextBrowser::sourceChanged, this, &GuideWindow::sourceChanged);
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        if (!m_syncing && row >= 0 && row < chapters().size())
            showChapter(chapters().at(row).file);
    });

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(back);
    buttons->addWidget(forward);
    buttons->addStretch(1);
    auto *right = new QWidget;
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addLayout(buttons);
    rightLayout->addWidget(m_browser, 1);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->addWidget(m_list);
    splitter->addWidget(right);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({240, 660});
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(splitter);
    resize(920, 680);

    showChapter(chapters().first().file);
}

void GuideWindow::showChapter(const QString &file) {
    if (currentChapter() == file)
        return;
    m_browser->setSource(QUrl(GuideRoot + file));
}

QString GuideWindow::currentChapter() const { return QFileInfo(m_browser->source().path()).fileName(); }

void GuideWindow::sourceChanged(const QUrl &source) {
    // Links between chapters, Back and Forward move the selection in the list with them.
    const QString file = QFileInfo(source.path()).fileName();
    const QList<Chapter> list = chapters();
    for (qsizetype i = 0; i < list.size(); ++i) {
        if (list.at(i).file == file) {
            m_syncing = true;
            m_list->setCurrentRow(static_cast<int>(i));
            m_syncing = false;
            setWindowTitle(list.at(i).title + QStringLiteral(" — TSN Guide"));
        }
    }
}

} // namespace NtTsnPlannerApp
