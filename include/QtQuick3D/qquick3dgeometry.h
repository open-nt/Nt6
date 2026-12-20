// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtGui/qvectornd.h>
#include <QtQuick3D/qquick3dobject.h>

class QQuick3DGeometryPrivate;

class QQuick3DGeometry : public QQuick3DObject {
    Q_OBJECT

public:
    enum class PrimitiveType { Points, LineStrip, Lines, TriangleStrip, TriangleFan, Triangles };

    struct Attribute {
        enum Semantic {
            IndexSemantic,
            PositionSemantic,
            NormalSemantic,
            TexCoord0Semantic,
            TexCoordSemantic = TexCoord0Semantic,
            TangentSemantic,
            BinormalSemantic,
            JointSemantic,
            WeightSemantic,
            ColorSemantic,
            TargetPositionSemantic,
            TargetNormalSemantic,
            TargetTangentSemantic,
            TargetBinormalSemantic,
            TexCoord1Semantic
        };
        enum ComponentType { U16Type, U32Type, I32Type, F32Type };

        Semantic semantic = PositionSemantic;
        int offset = -1;
        ComponentType componentType = F32Type;
    };

    explicit QQuick3DGeometry(QQuick3DObject *parent = nullptr);
    ~QQuick3DGeometry() override;

    QByteArray vertexData() const;
    QByteArray indexData() const;
    int attributeCount() const;
    Attribute attribute(int index) const;
    PrimitiveType primitiveType() const;
    QVector3D boundsMin() const;
    QVector3D boundsMax() const;
    int stride() const;

    void setVertexData(const QByteArray &data);
    void setVertexData(int offset, const QByteArray &data);
    void setIndexData(const QByteArray &data);
    void setIndexData(int offset, const QByteArray &data);
    void setStride(int stride);
    void setBounds(const QVector3D &min, const QVector3D &max);
    void setPrimitiveType(PrimitiveType type);

    void addAttribute(Attribute::Semantic semantic, int offset, Attribute::ComponentType componentType);
    void addAttribute(const Attribute &attribute);

    void clear();

signals:
    /*!
        This signal is emitted when the geometry changes in a way that a model must draw again.
    */
    void geometryNodeDirty() { emitSignal(&QQuick3DGeometry::geometryNodeDirty); }

private:
    QQuick3DGeometryPrivate *d;
    friend class QQuick3DGeometryPrivate;
};
