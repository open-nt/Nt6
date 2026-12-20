// MIT License - see LICENSE
#pragma once

namespace QtJSPrivate {
class Runtime;
}

namespace QtQuickPrivate {

// Lets QML documents write the fields of vector2d, vector3d, vector4d and quaternion properties.
void registerVectorValueTypeWriters();
// Gives a script runtime the JavaScript form of those types and Qt.vector2d(), Qt.vector3d(), Qt.vector4d() and
// Qt.quaternion().
void installVectorValueTypes(QtJSPrivate::Runtime *rt);

} // namespace QtQuickPrivate
