// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>
#include <QtCore/qrect.h>

#include <vector>

class QSGGeometry {
public:
    enum AttributeType {
        UnknownAttribute,
        PositionAttribute,
        ColorAttribute,
        TexCoordAttribute,
        TexCoord1Attribute,
        TexCoord2Attribute
    };

    enum DataPattern { AlwaysUploadPattern = 0, StreamPattern = 1, DynamicPattern = 2, StaticPattern = 3 };

    enum DrawingMode : unsigned int {
        DrawPoints = 0x0000,
        DrawLines = 0x0001,
        DrawLineLoop = 0x0002,
        DrawLineStrip = 0x0003,
        DrawTriangles = 0x0004,
        DrawTriangleStrip = 0x0005,
        DrawTriangleFan = 0x0006
    };

    enum Type {
        ByteType = 0x1400,
        UnsignedByteType = 0x1401,
        ShortType = 0x1402,
        UnsignedShortType = 0x1403,
        IntType = 0x1404,
        UnsignedIntType = 0x1405,
        FloatType = 0x1406,
        Bytes2Type = 0x1407,
        Bytes3Type = 0x1408,
        Bytes4Type = 0x1409,
        DoubleType = 0x140A
    };

    struct Attribute {
        static Attribute create(int pos, int tupleSize, int primitiveType, bool isPosition = false);
        static Attribute createWithAttributeType(int pos, int tupleSize, int primitiveType,
                                                 AttributeType attributeType);

        int position;
        int tupleSize;
        int type;
        uint isVertexCoordinate;
        AttributeType attributeType;
    };

    struct AttributeSet {
        int count;
        int stride;
        const Attribute *attributes;
    };

    struct Point2D {
        float x;
        float y;
        void set(float nx, float ny) {
            x = nx;
            y = ny;
        }
    };
    struct TexturedPoint2D {
        float x;
        float y;
        float tx;
        float ty;
        void set(float nx, float ny, float ntx, float nty) {
            x = nx;
            y = ny;
            tx = ntx;
            ty = nty;
        }
    };
    struct ColoredPoint2D {
        float x;
        float y;
        unsigned char r;
        unsigned char g;
        unsigned char b;
        unsigned char a;
        void set(float nx, float ny, uchar nr, uchar ng, uchar nb, uchar na) {
            x = nx;
            y = ny;
            r = nr;
            g = ng;
            b = nb;
            a = na;
        }
    };

    static const AttributeSet &defaultAttributes_Point2D();
    static const AttributeSet &defaultAttributes_TexturedPoint2D();
    static const AttributeSet &defaultAttributes_ColoredPoint2D();

    QSGGeometry(const QSGGeometry::AttributeSet &attribs, int vertexCount, int indexCount = 0,
                int indexType = UnsignedShortType);
    virtual ~QSGGeometry();
    Q_DISABLE_COPY(QSGGeometry)

    void setDrawingMode(unsigned int mode) { m_drawingMode = mode; }
    unsigned int drawingMode() const { return m_drawingMode; }

    void allocate(int vertexCount, int indexCount = 0);

    int vertexCount() const { return m_vertexCount; }
    void *vertexData() { return m_vertexData.data(); }
    const void *vertexData() const { return m_vertexData.data(); }
    Point2D *vertexDataAsPoint2D() { return static_cast<Point2D *>(vertexData()); }
    const Point2D *vertexDataAsPoint2D() const { return static_cast<const Point2D *>(vertexData()); }
    TexturedPoint2D *vertexDataAsTexturedPoint2D() { return static_cast<TexturedPoint2D *>(vertexData()); }
    const TexturedPoint2D *vertexDataAsTexturedPoint2D() const {
        return static_cast<const TexturedPoint2D *>(vertexData());
    }
    ColoredPoint2D *vertexDataAsColoredPoint2D() { return static_cast<ColoredPoint2D *>(vertexData()); }
    const ColoredPoint2D *vertexDataAsColoredPoint2D() const {
        return static_cast<const ColoredPoint2D *>(vertexData());
    }

    int indexType() const { return m_indexType; }
    int indexCount() const { return m_indexCount; }
    void *indexData() { return m_indexData.data(); }
    const void *indexData() const { return m_indexData.data(); }
    uint *indexDataAsUInt() { return static_cast<uint *>(indexData()); }
    const uint *indexDataAsUInt() const { return static_cast<const uint *>(indexData()); }
    quint16 *indexDataAsUShort() { return static_cast<quint16 *>(indexData()); }
    const quint16 *indexDataAsUShort() const { return static_cast<const quint16 *>(indexData()); }
    int sizeOfIndex() const;

    int attributeCount() const { return m_attributes.count; }
    const Attribute *attributes() const { return m_attributes.attributes; }
    int sizeOfVertex() const { return m_attributes.stride; }

    static void updateRectGeometry(QSGGeometry *g, const QRectF &rect);
    static void updateTexturedRectGeometry(QSGGeometry *g, const QRectF &rect, const QRectF &sourceRect);
    static void updateColoredRectGeometry(QSGGeometry *g, const QRectF &rect);

    void setIndexDataPattern(DataPattern p) { m_indexPattern = p; }
    DataPattern indexDataPattern() const { return m_indexPattern; }
    void setVertexDataPattern(DataPattern p) { m_vertexPattern = p; }
    DataPattern vertexDataPattern() const { return m_vertexPattern; }
    void markIndexDataDirty() {}
    void markVertexDataDirty() {}

    float lineWidth() const { return m_lineWidth; }
    void setLineWidth(float w) { m_lineWidth = w; }

private:
    AttributeSet m_attributes;
    int m_vertexCount = 0;
    int m_indexCount = 0;
    int m_indexType = UnsignedShortType;
    unsigned int m_drawingMode = DrawTriangleStrip;
    DataPattern m_indexPattern = StaticPattern;
    DataPattern m_vertexPattern = StaticPattern;
    float m_lineWidth = 1.0f;
    std::vector<unsigned char> m_vertexData;
    std::vector<unsigned char> m_indexData;
};
