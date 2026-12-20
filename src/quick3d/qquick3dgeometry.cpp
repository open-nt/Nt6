// MIT License - see LICENSE
#include "qquick3dobject_p.h"

#include <QtQuick3D/qquick3dgeometry.h>
#include <QtQuick3D/qquick3dtexturedata.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

class QQuick3DGeometryPrivate {
public:
    QByteArray vertexData;
    QByteArray indexData;
    QList<QQuick3DGeometry::Attribute> attributes;
    QQuick3DGeometry::PrimitiveType primitiveType = QQuick3DGeometry::PrimitiveType::Triangles;
    QVector3D boundsMin;
    QVector3D boundsMax;
    int stride = 0;
    QtQuick3DPrivate::MeshPtr mesh;
    bool meshValid = false;

    static QQuick3DGeometryPrivate *get(const QQuick3DGeometry *geometry) { return geometry->d; }
};

/*!
    \class QQuick3DGeometry
    \inmodule NtQuick3D
    \since 6.0
    \brief The QQuick3DGeometry class is a mesh that a C++ program makes, for a Model to draw.

    A subclass fills the vertex data, and optionally the index data, describes their layout with addAttribute() and
    setStride(), and registers itself with QML (\c QML_NAMED_ELEMENT, or qmlRegisterType()). A Model then shows it
    through its \c geometry property:

    \code
    class Grid : public QQuick3DGeometry {
        Q_OBJECT
    public:
        Grid() {
            QByteArray vertices;   // x, y, z floats, two per line
            // ... fill vertices
            setVertexData(vertices);
            setStride(3 * sizeof(float));
            setPrimitiveType(PrimitiveType::Lines);
            addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
        }
    };
    \endcode

    Call update() after changing the data of a geometry that is already shown.

    \differences
    Nt reads positions (three floats), normals (three floats), the first texture coordinates (two floats) and
    colors (four floats); it ignores tangents, binormals, joints, weights, morph targets and the second texture
    coordinates. Triangles without normals get smooth normals. Strips and fans become lists of lines and
    triangles. Lines and points are drawn one pixel wide, unlit, in the color of the material.
    \enddifferences

    \sa {Using Nt Quick 3D}
*/

/*!
    \enum QQuick3DGeometry::PrimitiveType
    How the vertices make primitives.
    \value Points Each vertex is a point.
    \value LineStrip Each vertex after the first ends a line that starts at the vertex before it.
    \value Lines Each pair of vertices is a line.
    \value TriangleStrip Each vertex after the second ends a triangle with the two before it.
    \value TriangleFan Each vertex after the second makes a triangle with the vertex before it and the first vertex.
    \value Triangles Each three vertices are a triangle, counter-clockwise when seen from its front.
*/

/*!
    \class QQuick3DGeometry::Attribute
    \inmodule NtQuick3D
    \brief The Attribute struct describes one value of each vertex, or the indices.
*/

/*!
    \enum QQuick3DGeometry::Attribute::Semantic
    What a value is.
    \value IndexSemantic The indices, in the index data.
    \value PositionSemantic The position.
    \value NormalSemantic The normal.
    \value TexCoord0Semantic The first texture coordinates.
    \value TexCoordSemantic The same as TexCoord0Semantic.
    \value TangentSemantic The tangent.
    \value BinormalSemantic The binormal.
    \value JointSemantic The joints that skin the vertex.
    \value WeightSemantic The weights of the joints.
    \value ColorSemantic The color.
    \value TargetPositionSemantic The position of a morph target.
    \value TargetNormalSemantic The normal of a morph target.
    \value TargetTangentSemantic The tangent of a morph target.
    \value TargetBinormalSemantic The binormal of a morph target.
    \value TexCoord1Semantic The second texture coordinates.
*/

/*!
    \enum QQuick3DGeometry::Attribute::ComponentType
    The type of each component of a value.
    \value U16Type A 16-bit unsigned integer (indices only).
    \value U32Type A 32-bit unsigned integer (indices only).
    \value I32Type A 32-bit signed integer.
    \value F32Type A 32-bit float.
*/

/*!
    \variable QQuick3DGeometry::Attribute::semantic
    What the value is.
*/

/*!
    \variable QQuick3DGeometry::Attribute::offset
    Where the value starts in each vertex, in bytes.
*/

/*!
    \variable QQuick3DGeometry::Attribute::componentType
    The type of each component of the value.
*/

/*!
    Constructs an empty geometry whose parent in the scene is \a parent.
*/
QQuick3DGeometry::QQuick3DGeometry(QQuick3DObject *parent) : QQuick3DObject(parent), d(new QQuick3DGeometryPrivate) {}

/*!
    Destroys the geometry.
*/
QQuick3DGeometry::~QQuick3DGeometry() { delete d; }

/*!
    Returns the vertex data.
*/
QByteArray QQuick3DGeometry::vertexData() const { return d->vertexData; }

/*!
    Returns the index data.
*/
QByteArray QQuick3DGeometry::indexData() const { return d->indexData; }

/*!
    Returns the number of attributes.
*/
int QQuick3DGeometry::attributeCount() const { return static_cast<int>(d->attributes.size()); }

/*!
    Returns the attribute at \a index.
*/
QQuick3DGeometry::Attribute QQuick3DGeometry::attribute(int index) const { return d->attributes.value(index); }

/*!
    Returns how the vertices make primitives.
*/
QQuick3DGeometry::PrimitiveType QQuick3DGeometry::primitiveType() const { return d->primitiveType; }

/*!
    Returns the lower corner of the bounds set with setBounds().
*/
QVector3D QQuick3DGeometry::boundsMin() const { return d->boundsMin; }

/*!
    Returns the upper corner of the bounds set with setBounds().
*/
QVector3D QQuick3DGeometry::boundsMax() const { return d->boundsMax; }

/*!
    Returns the size of a vertex, in bytes.
*/
int QQuick3DGeometry::stride() const { return d->stride; }

/*!
    Sets the vertex data to \a data.
*/
void QQuick3DGeometry::setVertexData(const QByteArray &data) {
    d->vertexData = data;
    d->meshValid = false;
    emit geometryNodeDirty();
    update();
}

/*!
    Replaces the vertex data from \a offset with \a data, as far as the data goes.
*/
void QQuick3DGeometry::setVertexData(int offset, const QByteArray &data) {
    if (offset < 0 || offset >= d->vertexData.size())
        return;
    const qsizetype n = std::min(data.size(), d->vertexData.size() - offset);
    std::memcpy(d->vertexData.data() + offset, data.constData(), static_cast<std::size_t>(n));
    d->meshValid = false;
    emit geometryNodeDirty();
    update();
}

/*!
    Sets the index data to \a data.
*/
void QQuick3DGeometry::setIndexData(const QByteArray &data) {
    d->indexData = data;
    d->meshValid = false;
    emit geometryNodeDirty();
    update();
}

/*!
    Replaces the index data from \a offset with \a data, as far as the data goes.
*/
void QQuick3DGeometry::setIndexData(int offset, const QByteArray &data) {
    if (offset < 0 || offset >= d->indexData.size())
        return;
    const qsizetype n = std::min(data.size(), d->indexData.size() - offset);
    std::memcpy(d->indexData.data() + offset, data.constData(), static_cast<std::size_t>(n));
    d->meshValid = false;
    emit geometryNodeDirty();
    update();
}

/*!
    Sets the size of a vertex to \a stride bytes.
*/
void QQuick3DGeometry::setStride(int stride) {
    d->stride = stride;
    d->meshValid = false;
    emit geometryNodeDirty();
    update();
}

/*!
    Sets the bounds to the box from \a min to \a max. Without bounds, Nt computes them from the positions.
*/
void QQuick3DGeometry::setBounds(const QVector3D &min, const QVector3D &max) {
    d->boundsMin = min;
    d->boundsMax = max;
    d->meshValid = false;
    emit geometryNodeDirty();
    update();
}

/*!
    Sets how the vertices make primitives to \a type.
*/
void QQuick3DGeometry::setPrimitiveType(PrimitiveType type) {
    d->primitiveType = type;
    d->meshValid = false;
    emit geometryNodeDirty();
    update();
}

/*!
    Adds an attribute: values of \a semantic at \a offset in each vertex (or in the index data, for indices), with
    components of \a componentType.
*/
void QQuick3DGeometry::addAttribute(Attribute::Semantic semantic, int offset, Attribute::ComponentType componentType) {
    Attribute a;
    a.semantic = semantic;
    a.offset = offset;
    a.componentType = componentType;
    addAttribute(a);
}

/*!
    Adds the attribute \a attribute.
*/
void QQuick3DGeometry::addAttribute(const Attribute &attribute) {
    d->attributes.append(attribute);
    d->meshValid = false;
    emit geometryNodeDirty();
    update();
}

/*!
    Removes the data, the attributes and the bounds.
*/
void QQuick3DGeometry::clear() {
    d->vertexData.clear();
    d->indexData.clear();
    d->attributes.clear();
    d->boundsMin = d->boundsMax = QVector3D();
    d->stride = 0;
    d->primitiveType = PrimitiveType::Triangles;
    d->meshValid = false;
    emit geometryNodeDirty();
    update();
}

class QQuick3DTextureDataPrivate {
public:
    QByteArray data;
    QSize size;
    int depth = 0;
    QQuick3DTextureData::Format format = QQuick3DTextureData::RGBA8;
    bool hasTransparency = false;
    quint64 generation = 1;

    static QQuick3DTextureDataPrivate *get(const QQuick3DTextureData *data) { return data->d; }
};

/*!
    \class QQuick3DTextureData
    \inmodule NtQuick3D
    \since 6.0
    \brief The QQuick3DTextureData class is the pixels of a texture, made by a C++ program.

    A subclass fills the data and sets its size and format; a Texture shows it through its \c textureData property.
    Call update() after changing the data of texture data that is already shown.

    \differences
    Nt reads the formats RGBA8, RGBA16F, RGBA32F and R8, and two-dimensional data only. It shows nothing for the
    compressed formats and for depth greater than 0.
    \enddifferences

    \sa {Using Nt Quick 3D}
*/

/*!
    \enum QQuick3DTextureData::Format
    The layout of each pixel.
    \value None No format.
    \value RGBA8 Red, green, blue and alpha bytes; the colors are sRGB.
    \value RGBA16F Red, green, blue and alpha half floats, linear.
    \value RGBA32F Red, green, blue and alpha floats, linear.
    \value RGBE8 Red, green and blue bytes with a shared exponent.
    \value R8 One byte.
    \value R16 One 16-bit integer.
    \value R16F One half float.
    \value R32F One float.
    \value BC1 A compressed format.
    \value BC2 A compressed format.
    \value BC3 A compressed format.
    \value BC4 A compressed format.
    \value BC5 A compressed format.
    \value BC6H A compressed format.
    \value BC7 A compressed format.
    \value DXT1_RGBA A compressed format.
    \value DXT1_RGB A compressed format.
    \value DXT3_RGBA A compressed format.
    \value DXT5_RGBA A compressed format.
    \value ETC2_RGB8 A compressed format.
    \value ETC2_RGB8A1 A compressed format.
    \value ETC2_RGBA8 A compressed format.
    \value ASTC_4x4 A compressed format.
    \value ASTC_5x4 A compressed format.
    \value ASTC_5x5 A compressed format.
    \value ASTC_6x5 A compressed format.
    \value ASTC_6x6 A compressed format.
    \value ASTC_8x5 A compressed format.
    \value ASTC_8x6 A compressed format.
    \value ASTC_8x8 A compressed format.
    \value ASTC_10x5 A compressed format.
    \value ASTC_10x6 A compressed format.
    \value ASTC_10x8 A compressed format.
    \value ASTC_10x10 A compressed format.
    \value ASTC_12x10 A compressed format.
    \value ASTC_12x12 A compressed format.
*/

/*!
    Constructs empty texture data whose parent in the scene is \a parent.
*/
QQuick3DTextureData::QQuick3DTextureData(QQuick3DObject *parent)
    : QQuick3DObject(parent), d(new QQuick3DTextureDataPrivate) {}

/*!
    Destroys the texture data.
*/
QQuick3DTextureData::~QQuick3DTextureData() { delete d; }

/*!
    Returns the pixels.
*/
QByteArray QQuick3DTextureData::textureData() const { return d->data; }

/*!
    Sets the pixels to \a data, row after row from the top, with no padding.
*/
void QQuick3DTextureData::setTextureData(const QByteArray &data) {
    d->data = data;
    ++d->generation;
    update();
}

/*!
    Returns the size in pixels.
*/
QSize QQuick3DTextureData::size() const { return d->size; }

/*!
    Sets the size in pixels to \a size.
*/
void QQuick3DTextureData::setSize(const QSize &size) {
    d->size = size;
    ++d->generation;
    update();
}

/*!
    Returns the depth of three-dimensional data, or 0.
*/
int QQuick3DTextureData::depth() const { return d->depth; }

/*!
    Sets the depth of three-dimensional data to \a depth.
*/
void QQuick3DTextureData::setDepth(int depth) {
    d->depth = depth;
    ++d->generation;
    update();
}

/*!
    Returns the format of the pixels.
*/
QQuick3DTextureData::Format QQuick3DTextureData::format() const { return d->format; }

/*!
    Sets the format of the pixels to \a format.
*/
void QQuick3DTextureData::setFormat(Format format) {
    d->format = format;
    ++d->generation;
    update();
}

/*!
    Returns \c true if the pixels have alpha below 1.
*/
bool QQuick3DTextureData::hasTransparency() const { return d->hasTransparency; }

/*!
    Sets whether the pixels have alpha below 1 to \a hasTransparency, which makes materials that show them blend.
*/
void QQuick3DTextureData::setHasTransparency(bool hasTransparency) {
    d->hasTransparency = hasTransparency;
    ++d->generation;
    update();
}

namespace QtQuick3DPrivate {

namespace {

float readFloat(const QByteArray &data, qsizetype offset) {
    float f = 0;
    if (offset >= 0 && offset + 4 <= data.size())
        std::memcpy(&f, data.constData() + offset, 4);
    return f;
}

quint32 readIndex(const QByteArray &data, qsizetype index, bool u16) {
    if (u16) {
        quint16 v = 0;
        std::memcpy(&v, data.constData() + index * 2, 2);
        return v;
    }
    quint32 v = 0;
    std::memcpy(&v, data.constData() + index * 4, 4);
    return v;
}

float halfToFloat(quint16 h) {
    const int sign = (h >> 15) & 1;
    const int exponent = (h >> 10) & 0x1f;
    const int mantissa = h & 0x3ff;
    float value = 0;
    if (exponent == 0)
        value = std::ldexp(static_cast<float>(mantissa), -24);
    else if (exponent == 31)
        value = mantissa ? 0.0f : std::numeric_limits<float>::infinity();
    else
        value = std::ldexp(static_cast<float>(mantissa + 1024), exponent - 25);
    return sign ? -value : value;
}

} // namespace

MeshPtr geometryMesh(const QQuick3DGeometry *geometry) {
    if (!geometry)
        return MeshPtr();
    QQuick3DGeometryPrivate *d = QQuick3DGeometryPrivate::get(geometry);
    if (d->meshValid)
        return d->mesh;
    d->meshValid = true;
    d->mesh.reset();
    const int stride = d->stride;
    if (stride <= 0 || d->vertexData.size() < stride)
        return d->mesh;
    const qsizetype count = d->vertexData.size() / stride;
    int position = -1;
    int normal = -1;
    int uv = -1;
    int color = -1;
    bool hasIndex = false;
    bool u16 = false;
    for (const QQuick3DGeometry::Attribute &a : std::as_const(d->attributes)) {
        const bool f32 = a.componentType == QQuick3DGeometry::Attribute::F32Type;
        switch (a.semantic) {
        case QQuick3DGeometry::Attribute::IndexSemantic:
            hasIndex = true;
            u16 = a.componentType == QQuick3DGeometry::Attribute::U16Type;
            break;
        case QQuick3DGeometry::Attribute::PositionSemantic:
            position = f32 ? a.offset : -1;
            break;
        case QQuick3DGeometry::Attribute::NormalSemantic:
            normal = f32 ? a.offset : -1;
            break;
        case QQuick3DGeometry::Attribute::TexCoord0Semantic:
            uv = f32 ? a.offset : -1;
            break;
        case QQuick3DGeometry::Attribute::ColorSemantic:
            color = f32 ? a.offset : -1;
            break;
        default:
            break;
        }
    }
    if (position < 0)
        return d->mesh;
    Mesh mesh;
    mesh.positions.reserve(static_cast<std::size_t>(count));
    for (qsizetype i = 0; i < count; ++i) {
        const qsizetype base = i * stride;
        const auto f = [&](int offset, int component) {
            return readFloat(d->vertexData, base + offset + 4 * component);
        };
        mesh.positions.emplace_back(f(position, 0), f(position, 1), f(position, 2));
        if (normal >= 0)
            mesh.normals.emplace_back(f(normal, 0), f(normal, 1), f(normal, 2));
        if (uv >= 0)
            mesh.texCoords.emplace_back(f(uv, 0), f(uv, 1));
        if (color >= 0)
            mesh.colors.emplace_back(f(color, 0), f(color, 1), f(color, 2), f(color, 3));
    }
    std::vector<quint32> order;
    if (hasIndex) {
        const qsizetype n = d->indexData.size() / (u16 ? 2 : 4);
        order.reserve(static_cast<std::size_t>(n));
        for (qsizetype i = 0; i < n; ++i)
            order.push_back(readIndex(d->indexData, i, u16));
    } else {
        order.reserve(static_cast<std::size_t>(count));
        for (qsizetype i = 0; i < count; ++i)
            order.push_back(static_cast<quint32>(i));
    }
    using Type = QQuick3DGeometry::PrimitiveType;
    switch (d->primitiveType) {
    case Type::Points:
        mesh.primitive = Mesh::Points;
        mesh.indices = std::move(order);
        break;
    case Type::Lines:
        mesh.primitive = Mesh::Lines;
        mesh.indices = std::move(order);
        break;
    case Type::LineStrip:
        mesh.primitive = Mesh::Lines;
        for (std::size_t i = 1; i < order.size(); ++i)
            mesh.indices.insert(mesh.indices.end(), {order[i - 1], order[i]});
        break;
    case Type::Triangles:
        mesh.indices = std::move(order);
        break;
    case Type::TriangleStrip:
        for (std::size_t i = 2; i < order.size(); ++i) {
            if (i % 2 == 0)
                mesh.indices.insert(mesh.indices.end(), {order[i - 2], order[i - 1], order[i]});
            else
                mesh.indices.insert(mesh.indices.end(), {order[i - 1], order[i - 2], order[i]});
        }
        break;
    case Type::TriangleFan:
        for (std::size_t i = 2; i < order.size(); ++i)
            mesh.indices.insert(mesh.indices.end(), {order[0], order[i - 1], order[i]});
        break;
    }
    if (mesh.primitive == Mesh::Triangles && mesh.normals.empty())
        mesh.generateNormals();
    if (d->boundsMin != d->boundsMax) {
        mesh.boundsMin = d->boundsMin;
        mesh.boundsMax = d->boundsMax;
    } else {
        mesh.updateBounds();
    }
    d->mesh = MeshPtr(new Mesh(std::move(mesh)));
    return d->mesh;
}

QImage textureDataImage(const QQuick3DTextureData *data, bool *srgb, quint64 *generation) {
    QQuick3DTextureDataPrivate *d = QQuick3DTextureDataPrivate::get(data);
    *generation = d->generation;
    *srgb = d->format == QQuick3DTextureData::RGBA8;
    const QSize size = d->size;
    if (size.isEmpty() || d->depth > 0)
        return QImage();
    int bytesPerPixel = 0;
    switch (d->format) {
    case QQuick3DTextureData::RGBA8:
        bytesPerPixel = 4;
        break;
    case QQuick3DTextureData::RGBA16F:
        bytesPerPixel = 8;
        break;
    case QQuick3DTextureData::RGBA32F:
        bytesPerPixel = 16;
        break;
    case QQuick3DTextureData::R8:
        bytesPerPixel = 1;
        break;
    default:
        return QImage();
    }
    const qsizetype needed = static_cast<qsizetype>(size.width()) * size.height() * bytesPerPixel;
    if (d->data.size() < needed)
        return QImage();
    QImage image(size, QImage::Format_RGBA8888);
    const auto *src = reinterpret_cast<const uchar *>(d->data.constData());
    const auto toByte = [](float v) {
        return static_cast<uchar>(std::lround(std::min(1.0f, std::max(0.0f, v)) * 255.0f));
    };
    for (int y = 0; y < size.height(); ++y) {
        uchar *line = image.scanLine(y);
        for (int x = 0; x < size.width(); ++x) {
            const std::size_t pixel =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(size.width()) + static_cast<std::size_t>(x);
            const uchar *p = src + pixel * static_cast<std::size_t>(bytesPerPixel);
            uchar *out = line + 4 * x;
            switch (d->format) {
            case QQuick3DTextureData::RGBA8:
                std::memcpy(out, p, 4);
                break;
            case QQuick3DTextureData::R8:
                out[0] = p[0];
                out[1] = out[2] = 0;
                out[3] = 255;
                break;
            case QQuick3DTextureData::RGBA16F:
                for (int c = 0; c < 4; ++c) {
                    quint16 h = 0;
                    std::memcpy(&h, p + 2 * c, 2);
                    out[c] = toByte(halfToFloat(h));
                }
                break;
            default:
                for (int c = 0; c < 4; ++c) {
                    float f = 0;
                    std::memcpy(&f, p + 4 * c, 4);
                    out[c] = toByte(f);
                }
                break;
            }
        }
    }
    if (!d->hasTransparency) {
        for (int y = 0; y < size.height(); ++y) {
            uchar *line = image.scanLine(y);
            for (int x = 0; x < size.width(); ++x)
                line[4 * x + 3] = 255;
        }
    }
    return image;
}

} // namespace QtQuick3DPrivate

#include "moc_qquick3dgeometry.cpp"    // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qquick3dtexturedata.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
