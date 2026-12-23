// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qobject.h>

class QQmlImageProviderBase : public QObject {
    Q_OBJECT
public:
    enum ImageType { Invalid = 0, Image, Pixmap, Texture, ImageResponse };
    Q_ENUM(ImageType)

    enum Flag { ForceAsynchronousImageLoading = 0x01 };
    Q_DECLARE_FLAGS(Flags, Flag)

    ~QQmlImageProviderBase() override;

    virtual ImageType imageType() const = 0;
    virtual Flags flags() const = 0;

protected:
    QQmlImageProviderBase();
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QQmlImageProviderBase::Flags)
