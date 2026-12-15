// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qsize.h>
#include <QtGui/qimage.h>
#include <QtPdf/qpdfdocumentrenderoptions.h>
#include <QtPdf/qtpdfglobal.h>

#include <memory>

class QPdfDocument;

class QPdfPageRenderer : public QObject {
    Q_OBJECT
    Q_PROPERTY(QPdfDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(RenderMode renderMode READ renderMode WRITE setRenderMode NOTIFY renderModeChanged)

public:
    enum class RenderMode { MultiThreaded, SingleThreaded };
    Q_ENUM(RenderMode)

    QPdfPageRenderer() : QPdfPageRenderer(nullptr) {}
    explicit QPdfPageRenderer(QObject *parent);
    ~QPdfPageRenderer() override;

    RenderMode renderMode() const;
    void setRenderMode(RenderMode mode);

    QPdfDocument *document() const;
    void setDocument(QPdfDocument *document);

    quint64 requestPage(int pageNumber, QSize imageSize,
                        QPdfDocumentRenderOptions options = QPdfDocumentRenderOptions());

signals:
    void documentChanged(QPdfDocument *document);
    void renderModeChanged(QPdfPageRenderer::RenderMode renderMode);
    void pageRendered(int pageNumber, QSize imageSize, const QImage &image, QPdfDocumentRenderOptions options,
                      quint64 requestId);

private:
    struct Data;
    std::unique_ptr<Data> d;
};
