// MIT License - see LICENSE
#pragma once

// What the OpenGLES2 backend of QRhi does to GLSL, here so that it can be tested without OpenGL.

#include <QtCore/qbytearray.h>

#include <vector>

namespace QtPrivate::RhiGles2 {

// A binding point that a layout(binding = N) qualifier gave a uniform block or a sampler.
struct ShaderBinding {
    QByteArray name;
    int binding = 0;
    bool block = false; // a uniform block; otherwise a sampler
};

// Removes the binding qualifiers of the uniform blocks and samplers of `source`, which GLSL ES 3.00 and GLSL 3.30 lack,
// and appends what they were to `bindings`. A layout() that is left empty goes too.
QByteArray stripBindings(const QByteArray &source, std::vector<ShaderBinding> *bindings);

} // namespace QtPrivate::RhiGles2
