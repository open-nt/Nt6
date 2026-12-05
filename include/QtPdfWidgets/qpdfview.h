// MIT License - see LICENSE
#pragma once

#include <QtCore/qmargins.h>
#include <QtWidgets/qabstractscrollarea.h>

#include <memory>

class QPdfDocument;
class QPdfPageNavigator;
class QPdfSearchModel;

class QPdfView : public QAbstractScrollArea {
    Q_OBJECT
    Q_PROPERTY(QPdfDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(PageMode pageMode READ pageMode WRITE setPageMode NOTIFY pageModeChanged)
    Q_PROPERTY(ZoomMode zoomMode READ zoomMode WRITE setZoomMode NOTIFY zoomModeChanged)
    Q_PROPERTY(qreal zoomFactor READ zoomFactor WRITE setZoomFactor NOTIFY zoomFactorChanged)
    Q_PROPERTY(int pageSpacing READ pageSpacing WRITE setPageSpacing NOTIFY pageSpacingChanged)
    Q_PROPERTY(QMargins documentMargins READ documentMargins WRITE setDocumentMargins NOTIFY documentMarginsChanged)
    Q_PROPERTY(QPdfSearchModel *searchModel READ searchModel WRITE setSearchModel NOTIFY searchModelChanged)
    Q_PROPERTY(int currentSearchResultIndex READ currentSearchResultIndex WRITE setCurrentSearchResultIndex NOTIFY
                   currentSearchResultIndexChanged)

public:
    enum class PageMode { SinglePage, MultiPage };
    Q_ENUM(PageMode)

    enum class ZoomMode { Custom, FitToWidth, FitInView };
    Q_ENUM(ZoomMode)

    QPdfView() : QPdfView(nullptr) {}
    explicit QPdfView(QWidget *parent);
    ~QPdfView() override;

    void setDocument(QPdfDocument *document);
    QPdfDocument *document() const;

    QPdfSearchModel *searchModel() const;
    void setSearchModel(QPdfSearchModel *searchModel);
    int currentSearchResultIndex() const;

    QPdfPageNavigator *pageNavigator() const;

    PageMode pageMode() const;
    ZoomMode zoomMode() const;
    qreal zoomFactor() const;

    int pageSpacing() const;
    void setPageSpacing(int spacing);

    QMargins documentMargins() const;
    void setDocumentMargins(QMargins margins);

public slots:
    void setPageMode(QPdfView::PageMode mode);
    void setZoomMode(QPdfView::ZoomMode mode);
    void setZoomFactor(qreal factor);
    void setCurrentSearchResultIndex(int currentResult);

signals:
    void documentChanged(QPdfDocument *document);
    void pageModeChanged(QPdfView::PageMode pageMode);
    void zoomModeChanged(QPdfView::ZoomMode zoomMode);
    void zoomFactorChanged(qreal zoomFactor);
    void pageSpacingChanged(int pageSpacing);
    void documentMarginsChanged(QMargins documentMargins);
    void searchModelChanged(QPdfSearchModel *searchModel);
    void currentSearchResultIndexChanged(int currentResult);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    void relayout();
    void scrollToCurrent();
    void currentPageFromScroll();
    struct Data;
    std::unique_ptr<Data> d;
};
