// MIT License - see LICENSE
#pragma once

#include <QtGui/qpagelayout.h>
#include <QtPrintSupport/qprinter.h>
#include <QtWidgets/qwidget.h>

#include <memory>

class QPrintPreviewWidget : public QWidget {
    Q_OBJECT
public:
    enum ViewMode { SinglePageView, FacingPagesView, AllPagesView };
    Q_ENUM(ViewMode)
    enum ZoomMode { CustomZoom, FitToWidth, FitInView };
    Q_ENUM(ZoomMode)

    explicit QPrintPreviewWidget(QPrinter *printer, QWidget *parent = nullptr,
                                 Qt::WindowFlags flags = Qt::WindowFlags());
    explicit QPrintPreviewWidget(QWidget *parent = nullptr, Qt::WindowFlags flags = Qt::WindowFlags());
    ~QPrintPreviewWidget() override;

    qreal zoomFactor() const;
    QPageLayout::Orientation orientation() const;
    QPrintPreviewWidget::ViewMode viewMode() const;
    QPrintPreviewWidget::ZoomMode zoomMode() const;
    int currentPage() const;
    int pageCount() const;
    void setVisible(bool visible) override;

public slots:
    void print();

    void zoomIn(qreal factor = 1.1);
    void zoomOut(qreal factor = 1.1);
    void setZoomFactor(qreal zoomFactor);
    void setOrientation(QPageLayout::Orientation orientation);
    void setViewMode(QPrintPreviewWidget::ViewMode viewMode);
    void setZoomMode(QPrintPreviewWidget::ZoomMode zoomMode);
    void setCurrentPage(int page);

    void fitToWidth();
    void fitInView();
    void setLandscapeOrientation();
    void setPortraitOrientation();
    void setSinglePageViewMode();
    void setFacingPagesViewMode();
    void setAllPagesViewMode();

    void updatePreview();

signals:
    /*!
        This signal is emitted when the preview needs the document: paint
        it on \a printer, as for printing.
    */
    void paintRequested(QPrinter *printer) { emitSignal(&QPrintPreviewWidget::paintRequested, printer); }
    /*!
        This signal is emitted when the pages, the zoom or the current page
        of the preview change.
    */
    void previewChanged() { emitSignal(&QPrintPreviewWidget::previewChanged); }

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    Q_DISABLE_COPY(QPrintPreviewWidget)
    void init(QPrinter *printer);
    void generate();
    void layoutPages();
    struct Data;
    std::unique_ptr<Data> m_d;
};
