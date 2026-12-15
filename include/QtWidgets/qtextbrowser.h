// MIT License - see LICENSE
#pragma once

#include <QtCore/qstringlist.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtWidgets/qtextedit.h>

#include <vector>

class QTextBrowser : public QTextEdit {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource)
    Q_PROPERTY(QTextDocument::ResourceType sourceType READ sourceType)
    Q_PROPERTY(QStringList searchPaths READ searchPaths WRITE setSearchPaths)
    Q_PROPERTY(bool openExternalLinks READ openExternalLinks WRITE setOpenExternalLinks)
    Q_PROPERTY(bool openLinks READ openLinks WRITE setOpenLinks)
public:
    explicit QTextBrowser(QWidget *parent = nullptr);
    ~QTextBrowser() override;

    QUrl source() const;
    QTextDocument::ResourceType sourceType() const { return m_sourceType; }
    QStringList searchPaths() const { return m_searchPaths; }
    void setSearchPaths(const QStringList &paths) { m_searchPaths = paths; }
    Q_INVOKABLE QVariant loadResource(int type, const QUrl &name) override;
    bool isBackwardAvailable() const { return m_position > 0; }
    bool isForwardAvailable() const { return m_position + 1 < static_cast<int>(m_history.size()); }
    void clearHistory();
    QString historyTitle(int i) const;
    QUrl historyUrl(int i) const;
    int backwardHistoryCount() const { return std::max(0, m_position); }
    int forwardHistoryCount() const;
    bool openExternalLinks() const { return m_openExternal; }
    void setOpenExternalLinks(bool open) { m_openExternal = open; }
    bool openLinks() const { return m_openLinks; }
    void setOpenLinks(bool open) { m_openLinks = open; }

public slots:
    virtual void setSource(const QUrl &name);
    virtual void backward();
    virtual void forward();
    virtual void home();
    virtual void reload();

signals:
    /*!
        This signal is emitted when going backward becomes possible or not; \a available says which.
    */
    void backwardAvailable(bool available) { emitSignal(&QTextBrowser::backwardAvailable, available); }
    /*!
        This signal is emitted when going forward becomes possible or not; \a available says which.
    */
    void forwardAvailable(bool available) { emitSignal(&QTextBrowser::forwardAvailable, available); }
    /*!
        This signal is emitted when the history changes.
    */
    void historyChanged() { emitSignal(&QTextBrowser::historyChanged); }
    /*!
        This signal is emitted when the source changes to \a src.
    */
    void sourceChanged(const QUrl &src) { emitSignal(&QTextBrowser::sourceChanged, src); }
    /*!
        This signal is emitted when the user clicks a link; \a link is its target, as it is written in the
        document. With openLinks() the browser then shows it.
    */
    void anchorClicked(const QUrl &link) { emitSignal(&QTextBrowser::anchorClicked, link); }
    /*!
        This signal is emitted when the mouse comes over a link, with its target as \a link, and when it
        leaves the link, with an empty URL.
    */
    void highlighted(const QUrl &link) { emitSignal(&QTextBrowser::highlighted, link); }

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void showSource(const QUrl &url);
    void notifyHistory(bool back, bool fwd);

    std::vector<QUrl> m_history;
    int m_position = -1;
    QStringList m_searchPaths;
    bool m_openExternal = false;
    bool m_openLinks = true;
    QTextDocument::ResourceType m_sourceType = QTextDocument::UnknownResource;
    QString m_pressedLink;
    QString m_highlighted;
};
