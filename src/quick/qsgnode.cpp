// MIT License - see LICENSE
#include <QtQuick/qsgflatcolormaterial.h>
#include <QtQuick/qsggeometry.h>
#include <QtQuick/qsgimagenode.h>
#include <QtQuick/qsgmaterial.h>
#include <QtQuick/qsgnode.h>
#include <QtQuick/qsgrectanglenode.h>
#include <QtQuick/qsgrendererinterface.h>
#include <QtQuick/qsgsimplerectnode.h>
#include <QtQuick/qsgsimpletexturenode.h>
#include <QtQuick/qsgtexture.h>

#include <QtCore/qalgorithms.h>
#include <QtCore/qlist.h>

#include <cstring>

/*!
    \class QSGNode
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGNode class is the base class of the nodes of the Qt Quick scene graph.

    Items describe what they draw by returning a tree of nodes from QQuickItem::updatePaintNode(). A node
    holds its children in a list; QSGTransformNode, QSGOpacityNode and QSGClipNode change the coordinates,
    opacity and clip of their subtree, and QSGGeometryNode draws a geometry with a material.

    \differences
    Nt renders the scene graph with QPainter, onto the backing store of the window or onto OpenGL through
    QOpenGLPaintDevice, so nodes are not batched and there are no render nodes of your own.
    \enddifferences

    \sa QQuickItem::updatePaintNode()
*/

/*!
    \enum QSGNode::NodeType
    The kind of a node.
    \value BasicNodeType A QSGNode.
    \value GeometryNodeType A QSGGeometryNode.
    \value TransformNodeType A QSGTransformNode.
    \value ClipNodeType A QSGClipNode.
    \value OpacityNodeType A QSGOpacityNode.
    \value RootNodeType A QSGRootNode.
    \value RenderNodeType A node that paints itself.
*/

/*!
    \enum QSGNode::Flag
    Flags of a node.
    \value OwnedByParent The parent deletes the node when it is deleted.
    \value UsePreprocess preprocess() is called before the node is rendered.
    \value OwnsGeometry The node deletes its geometry.
    \value OwnsMaterial The node deletes its material.
    \value OwnsOpaqueMaterial The node deletes its opaque material.
    \value IsVisitableNode The node is visited by the renderer.
*/

/*!
    \enum QSGNode::DirtyStateBit
    What changed in a node, passed to markDirty().
    \value DirtySubtreeBlocked The subtree became blocked or unblocked.
    \value DirtyMatrix The matrix changed.
    \value DirtyNodeAdded A child was added.
    \value DirtyNodeRemoved A child was removed.
    \value DirtyGeometry The geometry changed.
    \value DirtyMaterial The material changed.
    \value DirtyOpacity The opacity changed.
    \value DirtyForceUpdate The node must be updated.
    \value DirtyUsePreprocess The UsePreprocess flag changed.
    \value DirtyPropagationMask The changes that propagate to the subtree.
*/

/*!
    Constructs a node of type BasicNodeType.
*/
QSGNode::QSGNode() = default;

/*!
    Constructs a node of the given \a type.
*/
QSGNode::QSGNode(NodeType type) : m_type(type) {}

/*!
    Destroys the node, and the children that have the OwnedByParent flag. Other children are removed.
*/
QSGNode::~QSGNode() { destroy(); }

void QSGNode::destroy() {
    if (m_parent)
        m_parent->removeChildNode(this);
    QList<QSGNode *> owned;
    while (QSGNode *child = m_firstChild) {
        removeChildNode(child);
        if (child->flags() & OwnedByParent)
            owned.append(child);
    }
    qDeleteAll(owned);
}

/*!
    \fn QSGNode *QSGNode::parent() const
    Returns the parent node, or \c nullptr.
*/

/*!
    \fn QSGNode *QSGNode::firstChild() const
    Returns the first child, or \c nullptr.
*/

/*!
    \fn QSGNode *QSGNode::lastChild() const
    Returns the last child, or \c nullptr.
*/

/*!
    \fn QSGNode *QSGNode::nextSibling() const
    Returns the next sibling, or \c nullptr.
*/

/*!
    \fn QSGNode *QSGNode::previousSibling() const
    Returns the previous sibling, or \c nullptr.
*/

/*!
    \fn QSGNode::NodeType QSGNode::type() const
    Returns the type of the node.
*/

/*!
    \fn QSGNode::Flags QSGNode::flags() const
    Returns the flags of the node.
*/

/*!
    Removes \a node from the children of this node, without deleting it.
*/
void QSGNode::removeChildNode(QSGNode *node) {
    if (!node || node->m_parent != this)
        return;
    if (node->m_previousSibling)
        node->m_previousSibling->m_nextSibling = node->m_nextSibling;
    else
        m_firstChild = node->m_nextSibling;
    if (node->m_nextSibling)
        node->m_nextSibling->m_previousSibling = node->m_previousSibling;
    else
        m_lastChild = node->m_previousSibling;
    node->m_parent = nullptr;
    node->m_nextSibling = nullptr;
    node->m_previousSibling = nullptr;
    markDirty(DirtyNodeRemoved);
}

/*!
    Removes all children, without deleting them.
*/
void QSGNode::removeAllChildNodes() {
    while (m_firstChild)
        removeChildNode(m_firstChild);
}

/*!
    Makes \a node the first child of this node. The node must not have a parent.
*/
void QSGNode::prependChildNode(QSGNode *node) {
    if (!node || node->m_parent)
        return;
    node->m_parent = this;
    node->m_nextSibling = m_firstChild;
    if (m_firstChild)
        m_firstChild->m_previousSibling = node;
    else
        m_lastChild = node;
    m_firstChild = node;
    markDirty(DirtyNodeAdded);
}

/*!
    Makes \a node the last child of this node. The node must not have a parent.
*/
void QSGNode::appendChildNode(QSGNode *node) {
    if (!node || node->m_parent)
        return;
    node->m_parent = this;
    node->m_previousSibling = m_lastChild;
    if (m_lastChild)
        m_lastChild->m_nextSibling = node;
    else
        m_firstChild = node;
    m_lastChild = node;
    markDirty(DirtyNodeAdded);
}

/*!
    Inserts \a node before the child \a before.
*/
void QSGNode::insertChildNodeBefore(QSGNode *node, QSGNode *before) {
    if (!node || node->m_parent || !before || before->m_parent != this)
        return;
    node->m_parent = this;
    node->m_nextSibling = before;
    node->m_previousSibling = before->m_previousSibling;
    if (before->m_previousSibling)
        before->m_previousSibling->m_nextSibling = node;
    else
        m_firstChild = node;
    before->m_previousSibling = node;
    markDirty(DirtyNodeAdded);
}

/*!
    Inserts \a node after the child \a after.
*/
void QSGNode::insertChildNodeAfter(QSGNode *node, QSGNode *after) {
    if (!node || node->m_parent || !after || after->m_parent != this)
        return;
    node->m_parent = this;
    node->m_previousSibling = after;
    node->m_nextSibling = after->m_nextSibling;
    if (after->m_nextSibling)
        after->m_nextSibling->m_previousSibling = node;
    else
        m_lastChild = node;
    after->m_nextSibling = node;
    markDirty(DirtyNodeAdded);
}

/*!
    Moves the children of this node to the end of the children of \a newParent.
*/
void QSGNode::reparentChildNodesTo(QSGNode *newParent) {
    while (QSGNode *c = m_firstChild) {
        removeChildNode(c);
        newParent->appendChildNode(c);
    }
}

/*!
    Returns the number of children.
*/
int QSGNode::childCount() const {
    int n = 0;
    for (QSGNode *c = m_firstChild; c; c = c->m_nextSibling)
        ++n;
    return n;
}

/*!
    Returns the child at index \a i, or \c nullptr.
*/
QSGNode *QSGNode::childAtIndex(int i) const {
    QSGNode *c = m_firstChild;
    while (c && i-- > 0)
        c = c->m_nextSibling;
    return c;
}

/*!
    Tells the renderer that \a bits of the node changed. The Nt renderer repaints the whole scene, so this
    only records nothing.
*/
void QSGNode::markDirty(DirtyState bits) { (void)bits; }

/*!
    Returns \c true if the subtree of this node is not rendered. The default returns \c false.
*/
bool QSGNode::isSubtreeBlocked() const { return false; }

/*!
    Sets \a flag on, or off when \a enabled is \c false.
*/
void QSGNode::setFlag(Flag flag, bool enabled) {
    if (enabled)
        m_flags |= flag;
    else
        m_flags &= ~Flags(flag);
}

/*!
    Sets the \a flags on, or off when \a enabled is \c false.
*/
void QSGNode::setFlags(Flags flags, bool enabled) {
    if (enabled)
        m_flags |= flags;
    else
        m_flags &= ~flags;
}

/*!
    Called before rendering for nodes with the UsePreprocess flag. The default does nothing.
*/
void QSGNode::preprocess() {}

/*!
    \class QSGBasicGeometryNode
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGBasicGeometryNode class is the base of the nodes that have a geometry.
*/

/*!
    Constructs a node of the given \a type.
*/
QSGBasicGeometryNode::QSGBasicGeometryNode(NodeType type) : QSGNode(type) {}

/*!
    Destroys the node, and its geometry if it has the OwnsGeometry flag.
*/
QSGBasicGeometryNode::~QSGBasicGeometryNode() {
    if (flags() & OwnsGeometry)
        delete m_geometry;
}

/*!
    Sets the \a geometry of the node; the old one is deleted if the node owns it.
*/
void QSGBasicGeometryNode::setGeometry(QSGGeometry *geometry) {
    if (m_geometry == geometry)
        return;
    if (flags() & OwnsGeometry)
        delete m_geometry;
    m_geometry = geometry;
    markDirty(DirtyGeometry);
}

/*!
    \fn const QSGGeometry *QSGBasicGeometryNode::geometry() const
    Returns the geometry of the node.
*/

/*!
    \fn QSGGeometry *QSGBasicGeometryNode::geometry()
    Returns the geometry of the node.
*/

/*!
    \fn const QMatrix4x4 *QSGBasicGeometryNode::matrix() const
    Returns the matrix the renderer last drew the node with, or \c nullptr.
*/

/*!
    \fn const QSGClipNode *QSGBasicGeometryNode::clipList() const
    Returns the clip the renderer last drew the node with, or \c nullptr.
*/

/*!
    \fn void QSGBasicGeometryNode::setRendererMatrix(const QMatrix4x4 *m)
    Sets the matrix \a m of the renderer. Used by renderers.
*/

/*!
    \fn void QSGBasicGeometryNode::setRendererClipList(const QSGClipNode *c)
    Sets the clip \a c of the renderer. Used by renderers.
*/

/*!
    \class QSGGeometryNode
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGGeometryNode class draws a geometry with a material.

    The renderer fills the triangles of the geometry with the material: QSGFlatColorMaterial fills them
    with a color, QSGVertexColorMaterial with the colors of their vertices, and QSGTextureMaterial with a
    texture.

    \differences
    A texture is drawn only on geometries that are rectangles, as those that
    QSGGeometry::updateTexturedRectGeometry() makes. Vertex colors are drawn flat per triangle.
    \enddifferences
*/

/*!
    Constructs a geometry node.
*/
QSGGeometryNode::QSGGeometryNode() : QSGBasicGeometryNode(GeometryNodeType) {}

/*!
    Destroys the node, and its materials if it owns them.
*/
QSGGeometryNode::~QSGGeometryNode() {
    if (flags() & OwnsMaterial)
        delete m_material;
    if (flags() & OwnsOpaqueMaterial)
        delete m_opaqueMaterial;
}

/*!
    Sets the \a material; the old one is deleted if the node owns it.
*/
void QSGGeometryNode::setMaterial(QSGMaterial *material) {
    if (m_material == material)
        return;
    if (flags() & OwnsMaterial)
        delete m_material;
    m_material = material;
    markDirty(DirtyMaterial);
}

/*!
    Sets the \a material used when the node is drawn opaque; the old one is deleted if the node owns it.
*/
void QSGGeometryNode::setOpaqueMaterial(QSGMaterial *material) {
    if (m_opaqueMaterial == material)
        return;
    if (flags() & OwnsOpaqueMaterial)
        delete m_opaqueMaterial;
    m_opaqueMaterial = material;
    markDirty(DirtyMaterial);
}

/*!
    Returns the material the node is drawn with: the opaque one when there is one and the node is opaque.
*/
QSGMaterial *QSGGeometryNode::activeMaterial() const {
    if (m_opaqueMaterial && m_opacity > 0.999)
        return m_opaqueMaterial;
    return m_material;
}

/*!
    \fn QSGMaterial *QSGGeometryNode::material() const
    Returns the material.
*/

/*!
    \fn QSGMaterial *QSGGeometryNode::opaqueMaterial() const
    Returns the opaque material, or \c nullptr.
*/

/*!
    \fn void QSGGeometryNode::setRenderOrder(int order)
    Sets the render \a order. The Nt renderer draws nodes in the order of the tree.
*/

/*!
    \fn int QSGGeometryNode::renderOrder() const
    Returns the render order.
*/

/*!
    \fn void QSGGeometryNode::setInheritedOpacity(qreal opacity)
    Sets the \a opacity the node is drawn with. Used by renderers.
*/

/*!
    \fn qreal QSGGeometryNode::inheritedOpacity() const
    Returns the opacity the node was last drawn with.
*/

/*!
    \class QSGClipNode
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGClipNode class clips its subtree.

    The subtree is clipped to the clip rectangle when the node is rectangular, and to the triangles of its
    geometry otherwise.
*/

/*!
    Constructs a clip node.
*/
QSGClipNode::QSGClipNode() : QSGBasicGeometryNode(ClipNodeType) {}

/*!
    Destroys the node.
*/
QSGClipNode::~QSGClipNode() = default;

/*!
    Sets whether the clip is the rectangle clipRect(), \a rectHint.
*/
void QSGClipNode::setIsRectangular(bool rectHint) { m_rectangular = rectHint; }

/*!
    Sets the clip rectangle to \a rect.
*/
void QSGClipNode::setClipRect(const QRectF &rect) { m_clipRect = rect; }

/*!
    \fn bool QSGClipNode::isRectangular() const
    Returns \c true if the clip is the rectangle clipRect().
*/

/*!
    \fn QRectF QSGClipNode::clipRect() const
    Returns the clip rectangle.
*/

/*!
    \class QSGTransformNode
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGTransformNode class transforms its subtree with a matrix.
*/

/*!
    Constructs a transform node with the identity matrix.
*/
QSGTransformNode::QSGTransformNode() : QSGNode(TransformNodeType) {}

/*!
    Destroys the node.
*/
QSGTransformNode::~QSGTransformNode() = default;

/*!
    Sets the \a matrix of the node.
*/
void QSGTransformNode::setMatrix(const QMatrix4x4 &matrix) {
    m_matrix = matrix;
    markDirty(DirtyMatrix);
}

/*!
    \fn const QMatrix4x4 &QSGTransformNode::matrix() const
    Returns the matrix of the node.
*/

/*!
    \fn void QSGTransformNode::setCombinedMatrix(const QMatrix4x4 &matrix)
    Sets the \a matrix of the node combined with those above it. Used by renderers.
*/

/*!
    \fn const QMatrix4x4 &QSGTransformNode::combinedMatrix() const
    Returns the matrix of the node combined with those above it.
*/

/*!
    \class QSGRootNode
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGRootNode class is the root of a scene graph.
*/

/*!
    Constructs a root node.
*/
QSGRootNode::QSGRootNode() : QSGNode(RootNodeType) {}

/*!
    Destroys the node.
*/
QSGRootNode::~QSGRootNode() = default;

/*!
    \class QSGOpacityNode
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGOpacityNode class changes the opacity of its subtree.
*/

/*!
    Constructs an opacity node with the opacity 1.
*/
QSGOpacityNode::QSGOpacityNode() : QSGNode(OpacityNodeType) {}

/*!
    Destroys the node.
*/
QSGOpacityNode::~QSGOpacityNode() = default;

/*!
    Sets the \a opacity, from 0 to 1, of the subtree.
*/
void QSGOpacityNode::setOpacity(qreal opacity) {
    m_opacity = qBound(0.0, opacity, 1.0);
    markDirty(DirtyOpacity);
}

/*!
    \fn qreal QSGOpacityNode::opacity() const
    Returns the opacity of the node.
*/

/*!
    \fn void QSGOpacityNode::setCombinedOpacity(qreal opacity)
    Sets the \a opacity combined with those above. Used by renderers.
*/

/*!
    \fn qreal QSGOpacityNode::combinedOpacity() const
    Returns the opacity combined with those above.
*/

/*!
    \reimp
    The subtree is blocked when the opacity is 0.
*/
bool QSGOpacityNode::isSubtreeBlocked() const { return m_opacity < 0.001; }

// ---- QSGGeometry

/*!
    \class QSGGeometry
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGGeometry class holds the vertices and indexes of what a QSGGeometryNode draws.

    The vertices are laid out as the attribute set says; the three default sets are Point2D, for flat
    colors, TexturedPoint2D, for textures, and ColoredPoint2D, for vertex colors. The drawing mode says how
    the vertices make triangles or lines.

    \differences
    The data patterns are kept but not used, as the Nt renderer draws from the vertices each frame.
    \enddifferences
*/

/*!
    \enum QSGGeometry::AttributeType
    What a vertex attribute holds.
    \value UnknownAttribute Something else.
    \value PositionAttribute The position.
    \value ColorAttribute The color.
    \value TexCoordAttribute The texture coordinates.
    \value TexCoord1Attribute Second texture coordinates.
    \value TexCoord2Attribute Third texture coordinates.
*/

/*!
    \enum QSGGeometry::DataPattern
    How often the data changes.
    \value AlwaysUploadPattern Uploaded each frame.
    \value StreamPattern Changes each frame.
    \value DynamicPattern Changes often.
    \value StaticPattern Rarely changes.
*/

/*!
    \enum QSGGeometry::DrawingMode
    How vertices are drawn.
    \value DrawPoints Points.
    \value DrawLines Pairs of vertices make lines.
    \value DrawLineLoop A closed line.
    \value DrawLineStrip An open line.
    \value DrawTriangles Triples of vertices make triangles.
    \value DrawTriangleStrip Each vertex after the second makes a triangle with the two before it.
    \value DrawTriangleFan Each vertex after the second makes a triangle with the one before it and the first.
*/

/*!
    \enum QSGGeometry::Type
    The type of the components of an attribute or of the indexes.
    \value ByteType \c char.
    \value UnsignedByteType \c{unsigned char}.
    \value ShortType \c short.
    \value UnsignedShortType \c{unsigned short}.
    \value IntType \c int.
    \value UnsignedIntType \c{unsigned int}.
    \value FloatType \c float.
    \value Bytes2Type Two bytes.
    \value Bytes3Type Three bytes.
    \value Bytes4Type Four bytes.
    \value DoubleType \c double.
*/

/*!
    \class QSGGeometry::Attribute
    \inmodule NtQuick
    \brief The QSGGeometry::Attribute struct describes one attribute of a vertex.
*/

/*!
    \variable QSGGeometry::Attribute::position
    The location of the attribute in the shader.
*/

/*!
    \variable QSGGeometry::Attribute::tupleSize
    The number of components.
*/

/*!
    \variable QSGGeometry::Attribute::type
    The type of the components.
*/

/*!
    \variable QSGGeometry::Attribute::isVertexCoordinate
    Whether the attribute is the position.
*/

/*!
    \variable QSGGeometry::Attribute::attributeType
    What the attribute holds.
*/

/*!
    Returns an attribute at \a pos with \a tupleSize components of \a primitiveType, the position when
    \a isPosition is \c true.
*/
QSGGeometry::Attribute QSGGeometry::Attribute::create(int pos, int tupleSize, int primitiveType, bool isPosition) {
    return Attribute{pos, tupleSize, primitiveType, isPosition ? 1u : 0u,
                     isPosition ? PositionAttribute : UnknownAttribute};
}

/*!
    Returns an attribute at \a pos with \a tupleSize components of \a primitiveType holding \a attributeType.
*/
QSGGeometry::Attribute QSGGeometry::Attribute::createWithAttributeType(int pos, int tupleSize, int primitiveType,
                                                                       AttributeType attributeType) {
    return Attribute{pos, tupleSize, primitiveType, attributeType == PositionAttribute ? 1u : 0u, attributeType};
}

/*!
    \class QSGGeometry::AttributeSet
    \inmodule NtQuick
    \brief The QSGGeometry::AttributeSet struct describes the attributes of a vertex.
*/

/*!
    \variable QSGGeometry::AttributeSet::count
    The number of attributes.
*/

/*!
    \variable QSGGeometry::AttributeSet::stride
    The size of a vertex in bytes.
*/

/*!
    \variable QSGGeometry::AttributeSet::attributes
    The attributes.
*/

/*!
    \class QSGGeometry::Point2D
    \inmodule NtQuick
    \brief The QSGGeometry::Point2D struct is a vertex with a position.
*/

/*!
    \variable QSGGeometry::Point2D::x
    The x coordinate.
*/

/*!
    \variable QSGGeometry::Point2D::y
    The y coordinate.
*/

/*!
    \fn void QSGGeometry::Point2D::set(float nx, float ny)
    Sets the position to \a nx, \a ny.
*/

/*!
    \class QSGGeometry::TexturedPoint2D
    \inmodule NtQuick
    \brief The QSGGeometry::TexturedPoint2D struct is a vertex with a position and texture coordinates.
*/

/*!
    \variable QSGGeometry::TexturedPoint2D::x
    The x coordinate.
*/

/*!
    \variable QSGGeometry::TexturedPoint2D::y
    The y coordinate.
*/

/*!
    \variable QSGGeometry::TexturedPoint2D::tx
    The x texture coordinate.
*/

/*!
    \variable QSGGeometry::TexturedPoint2D::ty
    The y texture coordinate.
*/

/*!
    \fn void QSGGeometry::TexturedPoint2D::set(float nx, float ny, float ntx, float nty)
    Sets the position to \a nx, \a ny and the texture coordinates to \a ntx, \a nty.
*/

/*!
    \class QSGGeometry::ColoredPoint2D
    \inmodule NtQuick
    \brief The QSGGeometry::ColoredPoint2D struct is a vertex with a position and a color.
*/

/*!
    \variable QSGGeometry::ColoredPoint2D::x
    The x coordinate.
*/

/*!
    \variable QSGGeometry::ColoredPoint2D::y
    The y coordinate.
*/

/*!
    \variable QSGGeometry::ColoredPoint2D::r
    The red component.
*/

/*!
    \variable QSGGeometry::ColoredPoint2D::g
    The green component.
*/

/*!
    \variable QSGGeometry::ColoredPoint2D::b
    The blue component.
*/

/*!
    \variable QSGGeometry::ColoredPoint2D::a
    The alpha component.
*/

/*!
    \fn void QSGGeometry::ColoredPoint2D::set(float nx, float ny, uchar nr, uchar ng, uchar nb, uchar na)
    Sets the position to \a nx, \a ny and the color to \a nr, \a ng, \a nb, \a na.
*/

/*!
    Returns the attributes of Point2D.
*/
const QSGGeometry::AttributeSet &QSGGeometry::defaultAttributes_Point2D() {
    static const Attribute attributes[] = {Attribute::createWithAttributeType(0, 2, FloatType, PositionAttribute)};
    static const AttributeSet set = {1, 2 * static_cast<int>(sizeof(float)), attributes};
    return set;
}

/*!
    Returns the attributes of TexturedPoint2D.
*/
const QSGGeometry::AttributeSet &QSGGeometry::defaultAttributes_TexturedPoint2D() {
    static const Attribute attributes[] = {Attribute::createWithAttributeType(0, 2, FloatType, PositionAttribute),
                                           Attribute::createWithAttributeType(1, 2, FloatType, TexCoordAttribute)};
    static const AttributeSet set = {2, 4 * static_cast<int>(sizeof(float)), attributes};
    return set;
}

/*!
    Returns the attributes of ColoredPoint2D.
*/
const QSGGeometry::AttributeSet &QSGGeometry::defaultAttributes_ColoredPoint2D() {
    static const Attribute attributes[] = {Attribute::createWithAttributeType(0, 2, FloatType, PositionAttribute),
                                           Attribute::createWithAttributeType(1, 4, UnsignedByteType, ColorAttribute)};
    static const AttributeSet set = {2, 2 * static_cast<int>(sizeof(float)) + 4, attributes};
    return set;
}

/*!
    Constructs a geometry with the attributes \a attribs, \a vertexCount vertices and \a indexCount indexes
    of \a indexType.
*/
QSGGeometry::QSGGeometry(const AttributeSet &attribs, int vertexCount, int indexCount, int indexType)
    : m_attributes(attribs), m_indexType(indexType) {
    allocate(vertexCount, indexCount);
}

/*!
    Destroys the geometry.
*/
QSGGeometry::~QSGGeometry() = default;

/*!
    Makes room for \a vertexCount vertices and \a indexCount indexes. The data is zeroed.
*/
void QSGGeometry::allocate(int vertexCount, int indexCount) {
    m_vertexCount = qMax(0, vertexCount);
    m_indexCount = qMax(0, indexCount);
    m_vertexData.assign(static_cast<size_t>(m_vertexCount) * static_cast<size_t>(qMax(0, m_attributes.stride)), 0);
    m_indexData.assign(static_cast<size_t>(m_indexCount) * static_cast<size_t>(sizeOfIndex()), 0);
}

/*!
    Returns the size of an index in bytes.
*/
int QSGGeometry::sizeOfIndex() const {
    switch (m_indexType) {
    case UnsignedByteType:
        return 1;
    case UnsignedIntType:
        return 4;
    default:
        return 2;
    }
}

/*!
    Sets the four Point2D vertices of \a g to the corners of \a rect, as a triangle strip.
*/
void QSGGeometry::updateRectGeometry(QSGGeometry *g, const QRectF &rect) {
    Point2D *v = g->vertexDataAsPoint2D();
    if (g->vertexCount() < 4 || !v)
        return;
    const auto l = static_cast<float>(rect.left()), t = static_cast<float>(rect.top());
    const auto r = static_cast<float>(rect.right()), b = static_cast<float>(rect.bottom());
    v[0].set(l, t);
    v[1].set(l, b);
    v[2].set(r, t);
    v[3].set(r, b);
}

/*!
    Sets the four TexturedPoint2D vertices of \a g to the corners of \a rect, with the texture coordinates
    of \a sourceRect, as a triangle strip.
*/
void QSGGeometry::updateTexturedRectGeometry(QSGGeometry *g, const QRectF &rect, const QRectF &sourceRect) {
    TexturedPoint2D *v = g->vertexDataAsTexturedPoint2D();
    if (g->vertexCount() < 4 || !v)
        return;
    const auto l = static_cast<float>(rect.left()), t = static_cast<float>(rect.top());
    const auto r = static_cast<float>(rect.right()), b = static_cast<float>(rect.bottom());
    const auto tl = static_cast<float>(sourceRect.left()), tt = static_cast<float>(sourceRect.top());
    const auto tr = static_cast<float>(sourceRect.right()), tb = static_cast<float>(sourceRect.bottom());
    v[0].set(l, t, tl, tt);
    v[1].set(l, b, tl, tb);
    v[2].set(r, t, tr, tt);
    v[3].set(r, b, tr, tb);
}

/*!
    Sets the four ColoredPoint2D vertices of \a g to the corners of \a rect, as a triangle strip. The
    colors are kept.
*/
void QSGGeometry::updateColoredRectGeometry(QSGGeometry *g, const QRectF &rect) {
    ColoredPoint2D *v = g->vertexDataAsColoredPoint2D();
    if (g->vertexCount() < 4 || !v)
        return;
    const auto l = static_cast<float>(rect.left()), t = static_cast<float>(rect.top());
    const auto r = static_cast<float>(rect.right()), b = static_cast<float>(rect.bottom());
    v[0].x = l;
    v[0].y = t;
    v[1].x = l;
    v[1].y = b;
    v[2].x = r;
    v[2].y = t;
    v[3].x = r;
    v[3].y = b;
}

/*!
    \fn void QSGGeometry::setDrawingMode(unsigned int mode)
    Sets the drawing \a mode, one of DrawingMode.
*/

/*!
    \fn unsigned int QSGGeometry::drawingMode() const
    Returns the drawing mode.
*/

/*!
    \fn int QSGGeometry::vertexCount() const
    Returns the number of vertices.
*/

/*!
    \fn void *QSGGeometry::vertexData()
    Returns the vertex data.
*/

/*!
    \fn const void *QSGGeometry::vertexData() const
    Returns the vertex data.
*/

/*!
    \fn QSGGeometry::Point2D *QSGGeometry::vertexDataAsPoint2D()
    Returns the vertex data as Point2D.
*/

/*!
    \fn const QSGGeometry::Point2D *QSGGeometry::vertexDataAsPoint2D() const
    Returns the vertex data as Point2D.
*/

/*!
    \fn QSGGeometry::TexturedPoint2D *QSGGeometry::vertexDataAsTexturedPoint2D()
    Returns the vertex data as TexturedPoint2D.
*/

/*!
    \fn const QSGGeometry::TexturedPoint2D *QSGGeometry::vertexDataAsTexturedPoint2D() const
    Returns the vertex data as TexturedPoint2D.
*/

/*!
    \fn QSGGeometry::ColoredPoint2D *QSGGeometry::vertexDataAsColoredPoint2D()
    Returns the vertex data as ColoredPoint2D.
*/

/*!
    \fn const QSGGeometry::ColoredPoint2D *QSGGeometry::vertexDataAsColoredPoint2D() const
    Returns the vertex data as ColoredPoint2D.
*/

/*!
    \fn int QSGGeometry::indexType() const
    Returns the type of the indexes.
*/

/*!
    \fn int QSGGeometry::indexCount() const
    Returns the number of indexes.
*/

/*!
    \fn void *QSGGeometry::indexData()
    Returns the index data.
*/

/*!
    \fn const void *QSGGeometry::indexData() const
    Returns the index data.
*/

/*!
    \fn uint *QSGGeometry::indexDataAsUInt()
    Returns the index data as \c uint.
*/

/*!
    \fn const uint *QSGGeometry::indexDataAsUInt() const
    Returns the index data as \c uint.
*/

/*!
    \fn quint16 *QSGGeometry::indexDataAsUShort()
    Returns the index data as \c quint16.
*/

/*!
    \fn const quint16 *QSGGeometry::indexDataAsUShort() const
    Returns the index data as \c quint16.
*/

/*!
    \fn int QSGGeometry::attributeCount() const
    Returns the number of attributes of a vertex.
*/

/*!
    \fn const QSGGeometry::Attribute *QSGGeometry::attributes() const
    Returns the attributes of a vertex.
*/

/*!
    \fn int QSGGeometry::sizeOfVertex() const
    Returns the size of a vertex in bytes.
*/

/*!
    \fn void QSGGeometry::setIndexDataPattern(DataPattern p)
    Sets the pattern \a p of the indexes.
*/

/*!
    \fn QSGGeometry::DataPattern QSGGeometry::indexDataPattern() const
    Returns the pattern of the indexes.
*/

/*!
    \fn void QSGGeometry::setVertexDataPattern(DataPattern p)
    Sets the pattern \a p of the vertices.
*/

/*!
    \fn QSGGeometry::DataPattern QSGGeometry::vertexDataPattern() const
    Returns the pattern of the vertices.
*/

/*!
    \fn void QSGGeometry::markIndexDataDirty()
    Tells the renderer that the indexes changed.
*/

/*!
    \fn void QSGGeometry::markVertexDataDirty()
    Tells the renderer that the vertices changed.
*/

/*!
    \fn float QSGGeometry::lineWidth() const
    Returns the width of lines.
*/

/*!
    \fn void QSGGeometry::setLineWidth(float w)
    Sets the width \a w of lines.
*/

// ---- materials

/*!
    \class QSGMaterialType
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGMaterialType class identifies a kind of material by its address.
*/

/*!
    \class QSGMaterial
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGMaterial class is the base of what fills a QSGGeometryNode.

    \differences
    Nt draws the materials of Nt Quick with QPainter and has no QSGMaterialShader, so a material of your
    own is drawn as nothing.
    \enddifferences
*/

/*!
    \enum QSGMaterial::Flag
    \value Blending The material blends with what is under it.
    \value RequiresDeterminant The shader needs the determinant of the matrix.
    \value RequiresFullMatrixExceptTranslate The shader needs the matrix without the translation.
    \value RequiresFullMatrix The shader needs the whole matrix.
    \value NoBatching The material is not batched.
    \value CustomCompileStep The same as NoBatching.
*/

/*!
    Constructs a material.
*/
QSGMaterial::QSGMaterial() = default;

/*!
    Destroys the material.
*/
QSGMaterial::~QSGMaterial() = default;

/*!
    \fn QSGMaterialType *QSGMaterial::type() const
    Returns the type of the material.
*/

/*!
    Returns a shader for \a renderMode. Nt has no shaders, so this returns \c nullptr.
*/
QSGMaterialShader *QSGMaterial::createShader(QSGRendererInterface::RenderMode renderMode) const {
    (void)renderMode;
    return nullptr;
}

/*!
    Compares this material with \a other, of the same type: 0 when equal. The default compares addresses.
*/
int QSGMaterial::compare(const QSGMaterial *other) const { return this == other ? 0 : (this < other ? -1 : 1); }

/*!
    \fn QSGMaterial::Flags QSGMaterial::flags() const
    Returns the flags of the material.
*/

/*!
    Sets the \a flags on, or off when \a on is \c false.
*/
void QSGMaterial::setFlag(Flags flags, bool on) {
    if (on)
        m_flags |= flags;
    else
        m_flags &= ~flags;
}

/*!
    \class QSGFlatColorMaterial
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGFlatColorMaterial class fills with a color.
*/

/*!
    Constructs a material of opaque black.
*/
QSGFlatColorMaterial::QSGFlatColorMaterial() : m_color(0, 0, 0) {}

/*!
    \reimp
*/
QSGMaterialType *QSGFlatColorMaterial::type() const {
    static QSGMaterialType t;
    return &t;
}

/*!
    \reimp
*/
int QSGFlatColorMaterial::compare(const QSGMaterial *other) const {
    const auto *o = static_cast<const QSGFlatColorMaterial *>(other);
    return m_color.rgba() == o->m_color.rgba() ? 0 : (m_color.rgba() < o->m_color.rgba() ? -1 : 1);
}

/*!
    Sets the \a color.
*/
void QSGFlatColorMaterial::setColor(const QColor &color) {
    m_color = color;
    setFlag(Blending, color.alpha() != 255);
}

/*!
    \fn const QColor &QSGFlatColorMaterial::color() const
    Returns the color.
*/

/*!
    \class QSGVertexColorMaterial
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGVertexColorMaterial class fills with the colors of the vertices.
*/

/*!
    Constructs the material.
*/
QSGVertexColorMaterial::QSGVertexColorMaterial() { setFlag(Blending, true); }

/*!
    \reimp
*/
QSGMaterialType *QSGVertexColorMaterial::type() const {
    static QSGMaterialType t;
    return &t;
}

/*!
    \reimp
*/
int QSGVertexColorMaterial::compare(const QSGMaterial *other) const {
    (void)other;
    return 0;
}

/*!
    \class QSGOpaqueTextureMaterial
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGOpaqueTextureMaterial class fills with a texture, ignoring its alpha.
*/

/*!
    Constructs the material without a texture.
*/
QSGOpaqueTextureMaterial::QSGOpaqueTextureMaterial() = default;

/*!
    \variable QSGOpaqueTextureMaterial::m_texture
    The texture the material draws; not owned.
*/

/*!
    \variable QSGOpaqueTextureMaterial::m_mipmapFiltering
    The filtering between mipmap levels.
*/

/*!
    \variable QSGOpaqueTextureMaterial::m_filtering
    The filtering of the texture's pixels.
*/

/*!
    \variable QSGOpaqueTextureMaterial::m_horizontalWrap
    How the texture repeats across.
*/

/*!
    \variable QSGOpaqueTextureMaterial::m_verticalWrap
    How the texture repeats down.
*/

/*!
    \reimp
*/
QSGMaterialType *QSGOpaqueTextureMaterial::type() const {
    static QSGMaterialType t;
    return &t;
}

/*!
    \reimp
*/
int QSGOpaqueTextureMaterial::compare(const QSGMaterial *other) const {
    const auto *o = static_cast<const QSGOpaqueTextureMaterial *>(other);
    if (m_texture == o->m_texture)
        return 0;
    return m_texture < o->m_texture ? -1 : 1;
}

/*!
    Sets the \a texture; the material does not own it.
*/
void QSGOpaqueTextureMaterial::setTexture(QSGTexture *texture) { m_texture = texture; }

/*!
    \fn QSGTexture *QSGOpaqueTextureMaterial::texture() const
    Returns the texture.
*/

/*!
    \fn void QSGOpaqueTextureMaterial::setMipmapFiltering(QSGTexture::Filtering filteringType)
    Sets the mipmap filtering to \a filteringType.
*/

/*!
    \fn QSGTexture::Filtering QSGOpaqueTextureMaterial::mipmapFiltering() const
    Returns the mipmap filtering.
*/

/*!
    \fn void QSGOpaqueTextureMaterial::setFiltering(QSGTexture::Filtering filteringType)
    Sets the filtering to \a filteringType.
*/

/*!
    \fn QSGTexture::Filtering QSGOpaqueTextureMaterial::filtering() const
    Returns the filtering.
*/

/*!
    \fn void QSGOpaqueTextureMaterial::setHorizontalWrapMode(QSGTexture::WrapMode mode)
    Sets the horizontal wrap \a mode.
*/

/*!
    \fn QSGTexture::WrapMode QSGOpaqueTextureMaterial::horizontalWrapMode() const
    Returns the horizontal wrap mode.
*/

/*!
    \fn void QSGOpaqueTextureMaterial::setVerticalWrapMode(QSGTexture::WrapMode mode)
    Sets the vertical wrap \a mode.
*/

/*!
    \fn QSGTexture::WrapMode QSGOpaqueTextureMaterial::verticalWrapMode() const
    Returns the vertical wrap mode.
*/

/*!
    \class QSGTextureMaterial
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGTextureMaterial class fills with a texture, blending with its alpha.
*/

/*!
    Constructs the material without a texture.
*/
QSGTextureMaterial::QSGTextureMaterial() { setFlag(Blending, true); }

/*!
    \reimp
*/
QSGMaterialType *QSGTextureMaterial::type() const {
    static QSGMaterialType t;
    return &t;
}

// ---- textures

/*!
    \class QSGTexture
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGTexture class is an image that the scene graph draws.

    Make textures with QQuickWindow::createTextureFromImage().

    \differences
    Textures hold a QImage and are drawn with QPainter, even on OpenGL; there is no native texture to get.
    \enddifferences
*/

/*!
    \enum QSGTexture::WrapMode
    \value Repeat The texture repeats.
    \value ClampToEdge The edge pixels extend.
    \value MirroredRepeat The texture repeats, mirrored.
*/

/*!
    \enum QSGTexture::Filtering
    \value None No filtering.
    \value Nearest The nearest pixel.
    \value Linear Linear interpolation.
*/

/*!
    \enum QSGTexture::AnisotropyLevel
    \value AnisotropyNone None.
    \value Anisotropy2x 2x.
    \value Anisotropy4x 4x.
    \value Anisotropy8x 8x.
    \value Anisotropy16x 16x.
*/

/*!
    Constructs a texture.
*/
QSGTexture::QSGTexture() = default;

/*!
    Destroys the texture.
*/
QSGTexture::~QSGTexture() = default;

/*!
    \fn qint64 QSGTexture::comparisonKey() const
    Returns a key that is the same for textures that draw the same.
*/

/*!
    \fn QSize QSGTexture::textureSize() const
    Returns the size of the texture in pixels.
*/

/*!
    \fn bool QSGTexture::hasAlphaChannel() const
    Returns \c true if the texture has an alpha channel.
*/

/*!
    \fn bool QSGTexture::hasMipmaps() const
    Returns \c true if the texture has mipmaps.
*/

/*!
    Returns the part of the texture this texture uses, normalized: the whole, (0, 0, 1, 1), by default.
*/
QRectF QSGTexture::normalizedTextureSubRect() const { return QRectF(0, 0, 1, 1); }

/*!
    Returns \c true if the texture is a part of an atlas. Nt has no atlases, so this is \c false.
*/
bool QSGTexture::isAtlasTexture() const { return false; }

/*!
    Returns \a rect, in pixels of the texture, normalized to the texture.
*/
QRectF QSGTexture::convertToNormalizedSourceRect(const QRectF &rect) const {
    const QSize s = textureSize();
    const QRectF r = normalizedTextureSubRect();
    if (s.isEmpty())
        return QRectF();
    const qreal sx = r.width() / s.width();
    const qreal sy = r.height() / s.height();
    return QRectF(r.x() + rect.x() * sx, r.y() + rect.y() * sy, rect.width() * sx, rect.height() * sy);
}

/*!
    \fn void QSGTexture::setMipmapFiltering(Filtering filter)
    Sets the mipmap \a filter.
*/

/*!
    \fn QSGTexture::Filtering QSGTexture::mipmapFiltering() const
    Returns the mipmap filtering.
*/

/*!
    \fn void QSGTexture::setFiltering(Filtering filter)
    Sets the \a filter.
*/

/*!
    \fn QSGTexture::Filtering QSGTexture::filtering() const
    Returns the filtering.
*/

/*!
    \fn void QSGTexture::setAnisotropyLevel(AnisotropyLevel level)
    Sets the anisotropy \a level.
*/

/*!
    \fn QSGTexture::AnisotropyLevel QSGTexture::anisotropyLevel() const
    Returns the anisotropy level.
*/

/*!
    \fn void QSGTexture::setHorizontalWrapMode(WrapMode hwrap)
    Sets the horizontal wrap mode \a hwrap.
*/

/*!
    \fn QSGTexture::WrapMode QSGTexture::horizontalWrapMode() const
    Returns the horizontal wrap mode.
*/

/*!
    \fn void QSGTexture::setVerticalWrapMode(WrapMode vwrap)
    Sets the vertical wrap mode \a vwrap.
*/

/*!
    \fn QSGTexture::WrapMode QSGTexture::verticalWrapMode() const
    Returns the vertical wrap mode.
*/

// ---- convenience nodes

/*!
    \class QSGSimpleRectNode
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGSimpleRectNode class fills a rectangle with a color.
*/

/*!
    Constructs a node that fills \a rect with \a color.
*/
QSGSimpleRectNode::QSGSimpleRectNode(const QRectF &rect, const QColor &color)
    : m_geometry(QSGGeometry::defaultAttributes_Point2D(), 4) {
    QSGGeometry::updateRectGeometry(&m_geometry, rect);
    m_material.setColor(color);
    setMaterial(&m_material);
    setGeometry(&m_geometry);
}

/*!
    Constructs a node that fills an empty rectangle with white.
*/
QSGSimpleRectNode::QSGSimpleRectNode() : QSGSimpleRectNode(QRectF(), Qt::white) {}

/*!
    Sets the rectangle to \a rect.
*/
void QSGSimpleRectNode::setRect(const QRectF &rect) {
    QSGGeometry::updateRectGeometry(&m_geometry, rect);
    markDirty(DirtyGeometry);
}

/*!
    \fn void QSGSimpleRectNode::setRect(qreal x, qreal y, qreal w, qreal h)
    Sets the rectangle to \a x, \a y, \a w, \a h.
*/

/*!
    Returns the rectangle.
*/
QRectF QSGSimpleRectNode::rect() const {
    const QSGGeometry::Point2D *v = m_geometry.vertexDataAsPoint2D();
    return QRectF(QPointF(static_cast<qreal>(v[0].x), static_cast<qreal>(v[0].y)),
                  QPointF(static_cast<qreal>(v[3].x), static_cast<qreal>(v[3].y)));
}

/*!
    Sets the \a color.
*/
void QSGSimpleRectNode::setColor(const QColor &color) {
    m_material.setColor(color);
    markDirty(DirtyMaterial);
}

/*!
    Returns the color.
*/
QColor QSGSimpleRectNode::color() const { return m_material.color(); }

/*!
    \class QSGSimpleTextureNode
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGSimpleTextureNode class draws a texture in a rectangle.
*/

/*!
    \enum QSGSimpleTextureNode::TextureCoordinatesTransformFlag
    \value NoTransform The texture is drawn as it is.
    \value MirrorHorizontally The texture is mirrored left to right.
    \value MirrorVertically The texture is mirrored top to bottom.
*/

/*!
    Constructs a node without a texture.
*/
QSGSimpleTextureNode::QSGSimpleTextureNode() : m_geometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4) {
    setGeometry(&m_geometry);
    setMaterial(&m_material);
    setOpaqueMaterial(&m_opaqueMaterial);
}

/*!
    Destroys the node, and the texture if the node owns it.
*/
QSGSimpleTextureNode::~QSGSimpleTextureNode() {
    if (m_ownsTexture)
        delete m_material.texture();
}

/*!
    Sets the rectangle the texture is drawn in to \a rect.
*/
void QSGSimpleTextureNode::setRect(const QRectF &rect) {
    m_rect = rect;
    updateGeometry();
}

/*!
    \fn void QSGSimpleTextureNode::setRect(qreal x, qreal y, qreal w, qreal h)
    Sets the rectangle to \a x, \a y, \a w, \a h.
*/

/*!
    \fn QRectF QSGSimpleTextureNode::rect() const
    Returns the rectangle the texture is drawn in.
*/

/*!
    Sets the part \a r of the texture to draw, in pixels; an empty one draws the whole.
*/
void QSGSimpleTextureNode::setSourceRect(const QRectF &r) {
    m_sourceRect = r;
    updateGeometry();
}

/*!
    \fn void QSGSimpleTextureNode::setSourceRect(qreal x, qreal y, qreal w, qreal h)
    Sets the source rectangle to \a x, \a y, \a w, \a h.
*/

/*!
    \fn QRectF QSGSimpleTextureNode::sourceRect() const
    Returns the part of the texture drawn.
*/

/*!
    Sets the \a texture.
*/
void QSGSimpleTextureNode::setTexture(QSGTexture *texture) {
    if (m_ownsTexture && m_material.texture() != texture)
        delete m_material.texture();
    m_material.setTexture(texture);
    m_opaqueMaterial.setTexture(texture);
    updateGeometry();
}

/*!
    Returns the texture.
*/
QSGTexture *QSGSimpleTextureNode::texture() const { return m_material.texture(); }

/*!
    Sets the \a filtering.
*/
void QSGSimpleTextureNode::setFiltering(QSGTexture::Filtering filtering) {
    m_material.setFiltering(filtering);
    m_opaqueMaterial.setFiltering(filtering);
}

/*!
    Returns the filtering.
*/
QSGTexture::Filtering QSGSimpleTextureNode::filtering() const { return m_material.filtering(); }

/*!
    Sets the \a mode that mirrors the texture.
*/
void QSGSimpleTextureNode::setTextureCoordinatesTransform(TextureCoordinatesTransformMode mode) {
    m_transform = mode;
    updateGeometry();
}

/*!
    \fn QSGSimpleTextureNode::TextureCoordinatesTransformMode QSGSimpleTextureNode::textureCoordinatesTransform() const
    Returns how the texture is mirrored.
*/

/*!
    \fn void QSGSimpleTextureNode::setOwnsTexture(bool owns)
    Sets whether the node deletes its texture, \a owns.
*/

/*!
    \fn bool QSGSimpleTextureNode::ownsTexture() const
    Returns \c true if the node deletes its texture.
*/

void QSGSimpleTextureNode::updateGeometry() {
    QSGTexture *t = m_material.texture();
    QRectF source(0, 0, 1, 1);
    if (t) {
        source =
            m_sourceRect.isEmpty() ? t->normalizedTextureSubRect() : t->convertToNormalizedSourceRect(m_sourceRect);
    }
    if (m_transform & MirrorHorizontally)
        source = QRectF(source.right(), source.top(), -source.width(), source.height());
    if (m_transform & MirrorVertically)
        source = QRectF(source.left(), source.bottom(), source.width(), -source.height());
    QSGGeometry::updateTexturedRectGeometry(&m_geometry, m_rect, source);
    markDirty(DirtyGeometry);
}

/*!
    \class QSGRectangleNode
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGRectangleNode class fills a rectangle with a color.

    Make one with QQuickWindow::createRectangleNode().
*/

/*!
    Destroys the node.
*/
QSGRectangleNode::~QSGRectangleNode() = default;

/*!
    \fn void QSGRectangleNode::setRect(const QRectF &rect)
    Sets the \a rect.
*/

/*!
    \fn void QSGRectangleNode::setRect(qreal x, qreal y, qreal w, qreal h)
    Sets the rectangle to \a x, \a y, \a w, \a h.
*/

/*!
    \fn QRectF QSGRectangleNode::rect() const
    Returns the rectangle.
*/

/*!
    \fn void QSGRectangleNode::setColor(const QColor &color)
    Sets the \a color.
*/

/*!
    \fn QColor QSGRectangleNode::color() const
    Returns the color.
*/

/*!
    \class QSGImageNode
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGImageNode class draws a texture in a rectangle.

    Make one with QQuickWindow::createImageNode().
*/

/*!
    \enum QSGImageNode::TextureCoordinatesTransformFlag
    \value NoTransform The texture is drawn as it is.
    \value MirrorHorizontally The texture is mirrored left to right.
    \value MirrorVertically The texture is mirrored top to bottom.
*/

/*!
    Destroys the node.
*/
QSGImageNode::~QSGImageNode() = default;

/*!
    \fn void QSGImageNode::setRect(const QRectF &rect)
    Sets the target \a rect.
*/

/*!
    \fn void QSGImageNode::setRect(qreal x, qreal y, qreal w, qreal h)
    Sets the target rectangle to \a x, \a y, \a w, \a h.
*/

/*!
    \fn QRectF QSGImageNode::rect() const
    Returns the target rectangle.
*/

/*!
    \fn void QSGImageNode::setSourceRect(const QRectF &r)
    Sets the part \a r of the texture to draw, in pixels.
*/

/*!
    \fn void QSGImageNode::setSourceRect(qreal x, qreal y, qreal w, qreal h)
    Sets the source rectangle to \a x, \a y, \a w, \a h.
*/

/*!
    \fn QRectF QSGImageNode::sourceRect() const
    Returns the source rectangle.
*/

/*!
    \fn void QSGImageNode::setTexture(QSGTexture *texture)
    Sets the \a texture.
*/

/*!
    \fn QSGTexture *QSGImageNode::texture() const
    Returns the texture.
*/

/*!
    \fn void QSGImageNode::setFiltering(QSGTexture::Filtering filtering)
    Sets the \a filtering.
*/

/*!
    \fn QSGTexture::Filtering QSGImageNode::filtering() const
    Returns the filtering.
*/

/*!
    \fn void QSGImageNode::setMipmapFiltering(QSGTexture::Filtering filtering)
    Sets the mipmap \a filtering.
*/

/*!
    \fn QSGTexture::Filtering QSGImageNode::mipmapFiltering() const
    Returns the mipmap filtering.
*/

/*!
    \fn void QSGImageNode::setAnisotropyLevel(QSGTexture::AnisotropyLevel level)
    Sets the anisotropy \a level.
*/

/*!
    \fn QSGTexture::AnisotropyLevel QSGImageNode::anisotropyLevel() const
    Returns the anisotropy level.
*/

/*!
    \fn void QSGImageNode::setTextureCoordinatesTransform(TextureCoordinatesTransformMode mode)
    Sets the \a mode that mirrors the texture.
*/

/*!
    \fn QSGImageNode::TextureCoordinatesTransformMode QSGImageNode::textureCoordinatesTransform() const
    Returns how the texture is mirrored.
*/

/*!
    \fn void QSGImageNode::setOwnsTexture(bool owns)
    Sets whether the node deletes its texture, \a owns.
*/

/*!
    \fn bool QSGImageNode::ownsTexture() const
    Returns \c true if the node deletes its texture.
*/

// ---- renderer interface

/*!
    \class QSGRendererInterface
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QSGRendererInterface class tells which graphics API renders a QQuickWindow.

    \differences
    graphicsApi() is Software when the window paints with QPainter on its backing store, and OpenGL when it draws
    with QRhi on OpenGL. getResource() gives the QRhi for RhiResource, the QRhiSwapChain for RhiSwapchainResource, the
    QOpenGLContext of the QRhi for OpenGLContextResource, and, while a node paints with QPainter, that QPainter for
    PainterResource; it gives \c nullptr for the other resources.
    \enddifferences
*/

/*!
    \enum QSGRendererInterface::GraphicsApi
    \value Unknown Not known.
    \value Software QPainter on the backing store.
    \value OpenVG OpenVG.
    \value OpenGL OpenGL.
    \value Direct3D11 Direct3D 11.
    \value Vulkan Vulkan.
    \value Metal Metal.
    \value Null Nothing.
    \value Direct3D12 Direct3D 12.
    \value OpenGLRhi The same as OpenGL.
    \value Direct3D11Rhi The same as Direct3D11.
    \value VulkanRhi The same as Vulkan.
    \value MetalRhi The same as Metal.
    \value NullRhi The same as Null.
*/

/*!
    \enum QSGRendererInterface::Resource
    \value DeviceResource The device.
    \value CommandQueueResource The command queue.
    \value CommandListResource The command list.
    \value PainterResource The QPainter of the frame.
    \value RhiResource The QRhi.
    \value RhiSwapchainResource The swap chain.
    \value RhiRedirectCommandBuffer A command buffer.
    \value RhiRedirectRenderTarget A render target.
    \value PhysicalDeviceResource The physical device.
    \value OpenGLContextResource The QOpenGLContext.
    \value DeviceContextResource The device context.
    \value CommandEncoderResource The command encoder.
    \value VulkanInstanceResource The Vulkan instance.
    \value RenderPassResource The render pass.
    \value RedirectPaintDevice A paint device.
    \value GraphicsQueueFamilyIndexResource The queue family index.
    \value GraphicsQueueIndexResource The queue index.
*/

/*!
    \enum QSGRendererInterface::ShaderType
    \value UnknownShadingLanguage Not known.
    \value GLSL GLSL.
    \value HLSL HLSL.
    \value RhiShader QShader.
*/

/*!
    \enum QSGRendererInterface::ShaderCompilationType
    \value RuntimeCompilation At run time.
    \value OfflineCompilation Ahead of time.
*/

/*!
    \enum QSGRendererInterface::ShaderSourceType
    \value ShaderSourceString A string.
    \value ShaderSourceFile A file.
    \value ShaderByteCode Byte code.
*/

/*!
    \enum QSGRendererInterface::RenderMode
    \value RenderMode2D 2D with a depth buffer.
    \value RenderMode2DNoDepthBuffer 2D.
    \value RenderMode3D 3D.
*/

/*!
    Destroys the interface.
*/
QSGRendererInterface::~QSGRendererInterface() = default;

/*!
    \fn QSGRendererInterface::GraphicsApi QSGRendererInterface::graphicsApi() const
    Returns the graphics API.
*/

/*!
    Returns the \a resource of \a window, or \c nullptr. The default returns \c nullptr.
*/
void *QSGRendererInterface::getResource(QQuickWindow *window, Resource resource) const {
    (void)window;
    (void)resource;
    return nullptr;
}

/*!
    Returns the shading language. Nt has none, so the default is UnknownShadingLanguage.
*/
QSGRendererInterface::ShaderType QSGRendererInterface::shaderType() const { return UnknownShadingLanguage; }

/*!
    Returns \c true if \a api renders through QRhi in Qt: all but Software and OpenVG.
*/
bool QSGRendererInterface::isApiRhiBased(GraphicsApi api) { return api != Software && api != OpenVG && api != Unknown; }

#include "moc_qsgtexture.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
