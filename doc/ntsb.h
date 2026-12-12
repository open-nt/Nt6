// MIT License - see LICENSE
//
// Page about the ntsb tool for the NDoc documentation. This file holds only a documentation comment and is not part
// of the library.

/*!
    \page ntsb.html
    \title ntsb
    \ingroup tools
    \brief The shader baker of Nt: GLSL or SPIR-V to the .nsb files that QShader reads.

    \c ntsb is Nt's replacement for Qt's \c qsb. It compiles a GLSL shader to SPIR-V (for Vulkan 1.0) with
    \c glslc, from shaderc (in the Vulkan SDK, or the \c glslc package of the distribution), and packs the SPIR-V
    as the standard variant of a QShader, written as a \c .nsb file. A \c .spv input is packed as it is, without
    \c glslc. It is installed with the other tools (\c nt6-tools).

    \badcode
    ntsb -o color.vert.nsb color.vert
    ntsb -o color.frag.nsb color.frag
    \endcode

    Put the \c .nsb files in the resources of the program and read them with QShader::fromSerialized():

    \code
    QFile file(":/shaders/color.vert.nsb");
    file.open(QIODevice::ReadOnly);
    const QShader vertex = QShader::fromSerialized(file.readAll());
    \endcode

    \section1 Command Line

    \badcode
    ntsb [-s vert|frag|comp] [-o output.nsb] [--glslc path] input.{vert,frag,comp,glsl,spv}
    \endcode

    \table
    \header \li Option \li Meaning
    \row \li \c{-s <stage>} \li The stage: \c vert, \c frag or \c comp (also \c vertex, \c fragment,
         \c compute). Without it the stage comes from the extension of the input
    \row \li \c{-o <file>} \li The \c .nsb file to write
    \row \li \c{--glslc <path>} \li The \c glslc program to run (default: the one on the \c PATH)
    \endtable

    \section1 Differences from qsb

    Only SPIR-V is written: there are no HLSL, MSL or GLSL variants, because Nt's QRhi has the Vulkan backend
    and the Null backend, and neither needs them.

    \sa {Nt Tools}, {Using Nt QRhi}, {Using Nt Vulkan}
*/
