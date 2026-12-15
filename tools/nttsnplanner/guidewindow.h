// MIT License - see LICENSE
//
// The TSN guide of nttsnplanner (Help > TSN Guide, F1): chapters that teach the basics of Time-Sensitive Networking and
// how each idea appears in the planner, compiled in from tools/nttsnplanner/guide and shown in a text browser with a
// list of the chapters beside it.
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtWidgets/qwidget.h>

class QListWidget;
class QTextBrowser;
class QUrl;

namespace NtTsnPlannerApp {

class GuideWindow : public QWidget {
    Q_OBJECT
public:
    struct Chapter {
        QString file; // in :/nttsnplanner/guide, such as "gates.html"
        QString title;
    };

    explicit GuideWindow(QWidget *parent = nullptr);

    static QList<Chapter> chapters();

    // Shows the chapter in `file` ("gates.html"), and selects it in the list.
    void showChapter(const QString &file);
    QString currentChapter() const;

    QTextBrowser *browser() const { return m_browser; }
    QListWidget *chapterList() const { return m_list; }

private:
    void sourceChanged(const QUrl &source);

    QListWidget *m_list = nullptr;
    QTextBrowser *m_browser = nullptr;
    bool m_syncing = false;
};

} // namespace NtTsnPlannerApp
