// MIT License - see LICENSE
#pragma once

// Classes for the Nt Quick 3D tests: texture data and a geometry made in C++.
#include <QtQuick3D/qquick3dgeometry.h>
#include <QtQuick3D/qquick3dtexturedata.h>

// Texture data with four colored pixels.
class Checker : public QQuick3DTextureData {
    Q_OBJECT

public:
    Checker() {
        setSize(QSize(2, 2));
        setFormat(RGBA8);
        const uchar pixels[] = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
        setTextureData(QByteArray(reinterpret_cast<const char *>(pixels), sizeof(pixels)));
    }
};

// A triangle across the bottom half of the view, with a color at each corner.
class Triangle : public QQuick3DGeometry {
    Q_OBJECT

public:
    Triangle() {
        const float v[] = {-100, -100, 0, 1, 0, 0, 1, 100, -100, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 1, 1};
        setVertexData(QByteArray(reinterpret_cast<const char *>(v), sizeof(v)));
        setStride(7 * sizeof(float));
        setPrimitiveType(PrimitiveType::Triangles);
        addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
        addAttribute(Attribute::ColorSemantic, 3 * sizeof(float), Attribute::F32Type);
    }
};
