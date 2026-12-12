// MIT License - see LICENSE
//
// Page about the ntgltfview tool for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page ntgltfview.html
    \title ntgltfview
    \ingroup tools
    \brief A viewer that shows a glTF 2.0 scene with hardware ray tracing, to check what Nt glTF loaded.

    \c ntgltfview loads a \c .gltf or \c .glb file with \l{Using Nt glTF}{Nt glTF} and traces it with the Vulkan
    ray tracing pipeline (\c VK_KHR_ray_tracing_pipeline) in a QVulkanWindow. Each mesh of the default scene becomes
    a bottom-level acceleration structure, and each of its instances an instance of the top-level one. The
    metallic-roughness materials are shaded with their textures under a head light and a key light, with traced
    shadows and reflections; masked materials are cut out. It is an Nt-only tool, with no Qt counterpart.

    \badcode
    ntgltfview Sponza.gltf --view inside
    ntgltfview helmet.glb --environment studio.hdr --sun 120
    \endcode

    It needs a device with \c VK_KHR_acceleration_structure and \c VK_KHR_ray_tracing_pipeline (NVIDIA RTX,
    AMD RDNA 2 or later, Intel Arc, or Mesa's \c lavapipe for a slow software run); without one the window shows
    the background only, and says so. It is built when Nt is built with the Vulkan headers.

    \section1 Moving Around

    \table
    \header \li Action \li Mouse and keyboard \li Gamepad
    \row \li Orbit or look around \li Drag \li Right stick
    \row \li Zoom, or change the flying speed \li Wheel \li Triggers, shoulder buttons
    \row \li Fly \li W A S D Q E or the arrows, Shift for faster \li Left stick, A for faster
    \row \li Switch between orbiting and flying \li F \li Y
    \row \li Stop or start the automatic motion \li Space \li Start
    \row \li Reset the camera \li R \li X
    \row \li Full screen \li F11 or Alt+Return \li
    \row \li Quit \li Escape \li Select
    \endtable

    \section1 Options

    \table
    \header \li Option \li Meaning
    \row \li \c{--view <mode>} \li The camera: \c orbit (default), \c inside (looking along the scene from
         inside) or \c camera (the file's own)
    \row \li \c{--environment <file>} \li An equirectangular panorama (a Radiance \c .hdr or an image) for the
         background and the reflections
    \row \li \c{--sun <degrees>} \li Light the scene from this direction, 0 to 360 degrees round the vertical
    \row \li \c{--raytrace on|off} \li Trace shadows and reflections (default), or show the plain lit surfaces
    \row \li \c --no-auto-rotate \li Start with the camera still
    \row \li \c{--rotate-speed <factor>} \li The speed of the automatic motion, times the default
    \row \li \c{--size <W>x<H>} \li The window size (default 1280x800)
    \row \li \c --devices \li List the physical devices
    \row \li \c{--device <index>} \li Use this physical device (default: the first discrete GPU)
    \row \li \c --no-vsync \li Render as fast as possible
    \row \li \c --validate \li Enable the Vulkan validation layer
    \row \li \c{--frames <n>} \li Quit after \e n frames
    \row \li \c{--grab <file>} \li Save the frame shown after one second to the file
    \row \li \c{--dlss <mode>}, \c{--dlss-path <dir>} \li Upscale with NVIDIA DLSS Super Resolution:
         \c quality, \c balanced, \c performance, \c dlaa or \c off (default). Needs an RTX GPU and a build
         with \c{-DNT_DLSS_SDK_DIR}, NVIDIA's separately licensed SDK
    \endtable

    \sa {Nt Tools}, {Using Nt glTF}, {Using Nt Vulkan}, {Path Tracer}
*/
