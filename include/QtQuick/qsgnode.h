// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qrect.h>
#include <QtGui/qmatrix4x4.h>

class QSGGeometry;
class QSGMaterial;
class QSGClipNode;
class QSGRootNode;

namespace QtQuickPrivate {
struct NodeAccess;
}

class QSGNode {
public:
    enum NodeType {
        BasicNodeType,
        GeometryNodeType,
        TransformNodeType,
        ClipNodeType,
        OpacityNodeType,
        RootNodeType,
        RenderNodeType
    };

    enum Flag {
        OwnedByParent = 0x0001,
        UsePreprocess = 0x0002,
        OwnsGeometry = 0x00010000,
        OwnsMaterial = 0x00020000,
        OwnsOpaqueMaterial = 0x00040000,
        IsVisitableNode = 0x01000000
    };
    Q_DECLARE_FLAGS(Flags, Flag)

    enum DirtyStateBit {
        DirtySubtreeBlocked = 0x0080,
        DirtyMatrix = 0x0100,
        DirtyNodeAdded = 0x0400,
        DirtyNodeRemoved = 0x0800,
        DirtyGeometry = 0x1000,
        DirtyMaterial = 0x2000,
        DirtyOpacity = 0x4000,
        DirtyForceUpdate = 0x8000,
        DirtyUsePreprocess = UsePreprocess,
        DirtyPropagationMask = DirtyMatrix | DirtyNodeAdded | DirtyOpacity | DirtyForceUpdate
    };
    Q_DECLARE_FLAGS(DirtyState, DirtyStateBit)

    QSGNode();
    virtual ~QSGNode();
    Q_DISABLE_COPY(QSGNode)

    QSGNode *parent() const { return m_parent; }

    void removeChildNode(QSGNode *node);
    void removeAllChildNodes();
    void prependChildNode(QSGNode *node);
    void appendChildNode(QSGNode *node);
    void insertChildNodeBefore(QSGNode *node, QSGNode *before);
    void insertChildNodeAfter(QSGNode *node, QSGNode *after);
    void reparentChildNodesTo(QSGNode *newParent);

    int childCount() const;
    QSGNode *childAtIndex(int i) const;
    QSGNode *firstChild() const { return m_firstChild; }
    QSGNode *lastChild() const { return m_lastChild; }
    QSGNode *nextSibling() const { return m_nextSibling; }
    QSGNode *previousSibling() const { return m_previousSibling; }

    NodeType type() const { return m_type; }

    void markDirty(DirtyState bits);
    virtual bool isSubtreeBlocked() const;

    Flags flags() const { return m_flags; }
    void setFlag(Flag flag, bool enabled = true);
    void setFlags(Flags flags, bool enabled = true);

    virtual void preprocess();

protected:
    explicit QSGNode(NodeType type);

private:
    friend struct QtQuickPrivate::NodeAccess;
    void destroy();

    QSGNode *m_parent = nullptr;
    NodeType m_type = BasicNodeType;
    QSGNode *m_firstChild = nullptr;
    QSGNode *m_lastChild = nullptr;
    QSGNode *m_nextSibling = nullptr;
    QSGNode *m_previousSibling = nullptr;
    int m_subtreeRenderableCount = 0;
    Flags m_flags = OwnedByParent;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QSGNode::Flags)
Q_DECLARE_OPERATORS_FOR_FLAGS(QSGNode::DirtyState)

class QSGBasicGeometryNode : public QSGNode {
public:
    ~QSGBasicGeometryNode() override;

    void setGeometry(QSGGeometry *geometry);
    const QSGGeometry *geometry() const { return m_geometry; }
    QSGGeometry *geometry() { return m_geometry; }

    const QMatrix4x4 *matrix() const { return m_matrix; }
    const QSGClipNode *clipList() const { return m_clipList; }

    void setRendererMatrix(const QMatrix4x4 *m) { m_matrix = m; }
    void setRendererClipList(const QSGClipNode *c) { m_clipList = c; }

protected:
    explicit QSGBasicGeometryNode(NodeType type);

private:
    QSGGeometry *m_geometry = nullptr;
    const QMatrix4x4 *m_matrix = nullptr;
    const QSGClipNode *m_clipList = nullptr;
};

class QSGGeometryNode : public QSGBasicGeometryNode {
public:
    QSGGeometryNode();
    ~QSGGeometryNode() override;

    void setMaterial(QSGMaterial *material);
    QSGMaterial *material() const { return m_material; }

    void setOpaqueMaterial(QSGMaterial *material);
    QSGMaterial *opaqueMaterial() const { return m_opaqueMaterial; }

    QSGMaterial *activeMaterial() const;

    void setRenderOrder(int order) { m_renderOrder = order; }
    int renderOrder() const { return m_renderOrder; }

    void setInheritedOpacity(qreal opacity) { m_opacity = opacity; }
    qreal inheritedOpacity() const { return m_opacity; }

private:
    QSGMaterial *m_material = nullptr;
    QSGMaterial *m_opaqueMaterial = nullptr;
    int m_renderOrder = 0;
    qreal m_opacity = 1.0;
};

class QSGClipNode : public QSGBasicGeometryNode {
public:
    QSGClipNode();
    ~QSGClipNode() override;

    void setIsRectangular(bool rectHint);
    bool isRectangular() const { return m_rectangular; }

    void setClipRect(const QRectF &rect);
    QRectF clipRect() const { return m_clipRect; }

private:
    bool m_rectangular = false;
    QRectF m_clipRect;
};

class QSGTransformNode : public QSGNode {
public:
    QSGTransformNode();
    ~QSGTransformNode() override;

    void setMatrix(const QMatrix4x4 &matrix);
    const QMatrix4x4 &matrix() const { return m_matrix; }

    void setCombinedMatrix(const QMatrix4x4 &matrix) { m_combinedMatrix = matrix; }
    const QMatrix4x4 &combinedMatrix() const { return m_combinedMatrix; }

private:
    QMatrix4x4 m_matrix;
    QMatrix4x4 m_combinedMatrix;
};

class QSGRootNode : public QSGNode {
public:
    QSGRootNode();
    ~QSGRootNode() override;
};

class QSGOpacityNode : public QSGNode {
public:
    QSGOpacityNode();
    ~QSGOpacityNode() override;

    void setOpacity(qreal opacity);
    qreal opacity() const { return m_opacity; }

    void setCombinedOpacity(qreal opacity) { m_combinedOpacity = opacity; }
    qreal combinedOpacity() const { return m_combinedOpacity; }

    bool isSubtreeBlocked() const override;

private:
    qreal m_opacity = 1.0;
    qreal m_combinedOpacity = 1.0;
};
