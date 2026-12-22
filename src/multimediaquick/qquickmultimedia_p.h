// MIT License - see LICENSE
#pragma once

#include <QtCore/qurl.h>
#include <QtGui/qimage.h>
#include <QtMultimedia/qimagecapture.h>
#include <QtMultimedia/qmediaplayer.h>
#include <QtQml/qqmlparserstatus.h>

// The MediaPlayer type of the QtMultimedia QML module: QMediaPlayer with autoPlay, which starts playing a source
// as soon as it is set, once the document has set every property.
class QQuickMediaPlayer : public QMediaPlayer, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(bool autoPlay READ autoPlay WRITE setAutoPlay NOTIFY autoPlayChanged)
public:
    explicit QQuickMediaPlayer(QObject *parent = nullptr);

    bool autoPlay() const { return m_autoPlay; }
    void setAutoPlay(bool autoPlay);

    void classBegin() override;
    void componentComplete() override;

signals:
    void autoPlayChanged(bool autoPlay) { emitSignal(&QQuickMediaPlayer::autoPlayChanged, autoPlay); }

private:
    void playIfAsked();

    bool m_autoPlay = false;
    bool m_complete = true;
};

// The ImageCapture type of the QtMultimedia QML module: QImageCapture with the preview of the last capture, as a
// URL that an Image can show, and saveToFile().
class QQuickImageCapture : public QImageCapture {
    Q_OBJECT
    Q_PROPERTY(QString preview READ preview NOTIFY previewChanged)
public:
    explicit QQuickImageCapture(QObject *parent = nullptr);

    QString preview() const { return m_preview; }
    Q_INVOKABLE bool saveToFile(const QUrl &location) const;

signals:
    void previewChanged() { emitSignal(&QQuickImageCapture::previewChanged); }

private:
    void captured(const QImage &image);

    QImage m_image;
    QString m_preview;
};
