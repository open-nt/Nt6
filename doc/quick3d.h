// MIT License - see LICENSE
//
// Overview page about Nt Quick 3D for the NDoc documentation. This file holds only a documentation comment and is
// not part of the library.

/*!
    \page nt-quick3d.html
    \title Using Nt Quick 3D
    \ingroup guides
    \brief 3D scenes in QML: View3D, nodes, models, cameras, lights, materials, textures, picking and glTF files.

    Nt Quick 3D is Qt Quick 3D for Nt. A QML document declares a scene of nodes inside a \c View3D: models with
    materials, a camera and lights. The view draws the scene where it stands among the other items, and a tap on
    the view can be turned into the model under the finger. glTF 2.0 files are shown with \c RuntimeLoader.

    \code
    find_package(Nt6 REQUIRED COMPONENTS Quick3D)   # or find_package(Qt6 COMPONENTS Quick3D)
    add_executable(app main.cpp)
    target_link_libraries(app PRIVATE Qt6::Quick3D)
    \endcode

    \section1 A Scene

    \code
    import QtQuick
    import QtQuick3D

    View3D {
        width: 800; height: 480

        environment: SceneEnvironment {
            backgroundMode: SceneEnvironment.Color
            clearColor: "#101820"
            antialiasingMode: SceneEnvironment.SSAA
        }

        PerspectiveCamera { position: Qt.vector3d(0, 200, 600); eulerRotation.x: -15 }
        DirectionalLight { eulerRotation.x: -45; ambientColor: "#303840" }

        Model {
            source: "#Cube"
            scale: Qt.vector3d(4, 1, 2)
            eulerRotation.y: 30
            materials: PrincipledMaterial { baseColor: "#6b7a4f"; roughness: 0.6 }
        }
    }
    \endcode

    Scenes are measured as in Qt Quick 3D: the built-in meshes are 100 units across, the y axis points up and
    the camera looks down its negative z axis. \c position, \c scale, \c pivot and \c eulerRotation are
    \c vector3d values, and \c rotation is a \c quaternion; each can be written whole (\c{Qt.vector3d(0, 1, 0)}
    or \c{"0, 1, 0"}) or field by field (\c{eulerRotation.y: 30}). \c Qt.vector2d(), \c Qt.vector3d(),
    \c Qt.vector4d() and \c Qt.quaternion() come with Nt Quick, with the methods of Qt's value types
    (\c plus(), \c minus(), \c times(), \c dotProduct(), \c crossProduct(), \c length(), \c normalized(),
    \c fuzzyEquals()).

    \section1 The Types

    \table
    \header \li Type \li What it does
    \row \li \c View3D \li Draws the scene of its children, or an \c importScene, through \c camera (or the first
        camera of the scene) with an \c environment; \c pick(), \c pickAll(), \c rayPick(), \c rayPickAll(),
        \c mapFrom3DScene() and \c mapTo3DScene()
    \row \li \c SceneEnvironment \li The background (\c Transparent or \c Color with \c clearColor), antialiasing
        (\c SSAA, also used for \c MSAA and \c ProgressiveAA, at \c Medium, \c High or \c VeryHigh quality)
        and tone mapping (\c TonemapModeLinear, \c TonemapModeNone and \c TonemapModeAces)
    \row \li \c Node \li A place in the scene: \c position, \c rotation, \c eulerRotation, \c scale, \c pivot,
        \c opacity and \c visible, the read-only \c forward, \c up, \c right, \c scenePosition,
        \c sceneRotation, \c sceneScale and \c sceneTransform, \c rotate(), and the \c map...To... and
        \c map...From... functions between nodes and the scene
    \row \li \c Model \li A mesh with materials: \c source names a built-in mesh (\c "#Cube", \c "#Sphere",
        \c "#Cylinder", \c "#Cone", \c "#Rectangle"), or \c geometry gives one made in C++
        (QQuick3DGeometry); \c pickable lets \c View3D.pick() find it
    \row \li \c PerspectiveCamera, \c OrthographicCamera, \c CustomCamera \li Cameras with \c clipNear and
        \c clipFar, \c fieldOfView and \c fieldOfViewOrientation, magnifications, or a projection matrix of
        your own; \c lookAt(), \c mapToViewport() and \c mapFromViewport()
    \row \li \c DirectionalLight, \c PointLight, \c SpotLight \li \c color, \c ambientColor and \c brightness;
        fades with distance (\c constantFade, \c linearFade, \c quadraticFade) and cones (\c coneAngle,
        \c innerConeAngle)
    \row \li \c PrincipledMaterial \li Metallic-roughness shading: \c baseColor and \c baseColorMap,
        \c metalness, \c roughness, \c specularAmount, \c emissiveFactor and \c emissiveMap, \c opacity,
        \c alphaMode and \c alphaCutoff, \c lighting, \c cullMode and \c vertexColorsEnabled
    \row \li \c DefaultMaterial \li \c diffuseColor and \c diffuseMap, \c specularAmount and
        \c specularRoughness, emission, \c opacity, \c lighting, \c cullMode and \c vertexColorsEnabled
    \row \li \c Texture \li An image file (\c source) or texture data made in C++ (\c textureData,
        QQuick3DTextureData), with \c scaleU, \c scaleV, \c positionU, \c positionV, \c rotationUV,
        \c pivotU, \c pivotV, \c flipU, \c flipV, the tiling modes and \c magFilter
    \row \li \c RuntimeLoader (\c{import QtQuick3D.AssetUtils}) \li Shows a glTF 2.0 file (\c .gltf or
        \c .glb), read with Nt glTF: its meshes, metallic-roughness materials with their base color and
        emissive textures, alpha modes, double-sided and unlit materials, and vertex colors; \c status and
        \c errorString
    \endtable

    \section1 Picking

    \c View3D.pick() returns what is under a point of the view: the model (\c objectHit), the distance from the
    camera, the point in the scene and in the model, the normal there and the texture coordinates. Only models
    with \c pickable set are found.

    \code
    MouseArea {
        anchors.fill: view
        onClicked: (mouse) => {
            const result = view.pick(mouse.x, mouse.y)
            selected = result.objectHit ? result.objectHit.objectName : ""
        }
    }
    \endcode

    \section1 Geometry and Texture Data from C++

    A subclass of QQuick3DGeometry fills vertex and index data and describes them with addAttribute();
    a subclass of QQuick3DTextureData fills pixels. Register them with QML and set them as a model's
    \c geometry or a texture's \c textureData. Call \c update() after changing them.

    \section1 How Nt Draws

    Nt draws Qt Quick 3D scenes with a renderer of its own, in software: it clips in homogeneous space, keeps a
    depth buffer, interpolates in perspective and shades each pixel with a metallic-roughness model (GGX
    specular and Lambert diffuse) for every light, then draws transparent models after opaque ones, farthest
    first. The picture becomes part of the item tree as an image, so a view works the same in every window,
    with OpenGL or without, and in tests on the offscreen platform. An 800 by 480 view of a few thousand
    triangles takes tens of milliseconds a frame on a desktop processor.

    \section1 Differences from Qt

    \list
    \li No shadows, image-based lighting, light probes or sky boxes; \c castsShadow and the shadow properties
        are kept but draw nothing.
    \li No post-processing effects (\c ExtendedSceneEnvironment), \c CustomMaterial, \c SpecularGlossyMaterial,
        instancing, skinning or morphing, \c Repeater3D, \c Loader3D, 2D items in the scene, particles,
        physics or the \c QtQuick3D.Helpers types.
    \li Lights light the whole scene; \c scope is kept but not applied.
    \li \c Model.source reads only the built-in meshes, not \c .mesh files; there is no \c balsam. glTF files
        are shown with \c RuntimeLoader, without their cameras, lights or animations.
    \li Lines and points of custom geometry are drawn unlit, in the color of the material, one pixel wide.
    \li A model draws with its first material only.
    \li No renderer on the GPU yet; \c renderMode is kept, and every view draws in software.
    \li Lights and materials follow Qt's properties, but the pictures are Nt's own and are not the same as
        Qt's pixel for pixel.
    \endlist

    \sa {Using Nt Quick}, {Using Nt glTF}, QQuick3DGeometry, QQuick3DTextureData
*/
