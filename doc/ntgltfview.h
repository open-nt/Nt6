// MIT License - see LICENSE
//
// Page about the ntgltfview tool for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page ntgltfview.html
    \title Using Nt glTF Viewer
    \ingroup tools
    \brief A viewer that shows a glTF 2.0 scene with hardware ray tracing, to check what Nt glTF loaded.

    \image tools/ntgltfview.svg The ntgltfview icon: the Nt logo

    \c ntgltfview loads a \c .gltf or \c .glb file with \l{Using Nt glTF}{Nt glTF} and traces it with the Vulkan
    ray tracing pipeline (\c VK_KHR_ray_tracing_pipeline) in a QVulkanWindow. Each mesh of the default scene becomes
    a bottom-level acceleration structure, and each of its instances an instance of the top-level one. The
    metallic-roughness materials are shaded with their textures under a head light and a key light, with traced
    shadows and reflections; masked materials are cut out. Animations of node transforms play, and the top-level
    structure follows them. It is an Nt-only tool, with no Qt counterpart.

    \badcode
    ntgltfview Sponza.gltf --view inside
    ntgltfview helmet.glb --environment studio.hdr --sun 120
    ntgltfview helmet.glb --headless --snapshot helmet.png --orbit 30,15,1.2 --size 1920x1080
    \endcode

    It needs a device with \c VK_KHR_acceleration_structure and \c VK_KHR_ray_tracing_pipeline (NVIDIA RTX,
    AMD RDNA 2 or later, Intel Arc, or Mesa's \c lavapipe for a slow software run); without one the window shows
    the background only, and says so. It is built when Nt is built with the Vulkan headers.

    \section1 The Window

    \image tools/ntgltfview-redback.png The ntgltfview window: an AS21 Redback in the view, and the sidebar with its turret and sight joints and the drive that turns its tracks

    Started with no file, from the command line or the applications menu, \c ntgltfview reopens the model opened
    last. The first time, or when that file is gone, it shows three turning gears, as the old \c glxgears demo drew
    them; the sidebar's slider and play button turn them. \b{File > Open} (Ctrl+O) opens a \c .gltf or \c .glb file, and \b{File > Open Recent}
    lists the last ten files opened, newest first; the new scene takes the place of the old one in the same window.
    The command line's pose, \c{--time}, \c{--rig} and \c{--joint} apply to the file given on it; a file opened from
    the menu starts with the default view and its own rig, if one is next to it.

    The view sits in a main window. The \b File menu also saves a screenshot (Ctrl+S asks where; F12 saves to the
    Pictures folder) and copies the camera pose as command line options (Ctrl+Shift+C). The \b View menu turns
    the ray traced shadows and reflections and DLSS on and off, turns the sun, switches between orbiting and
    flying, picks the start view, resets the camera, stops the automatic motion and sets its speed, sets the
    field of view, shows the sidebar and goes full screen; it follows what the keys and the gamepad change.

    The \b Animations sidebar lists the file's animations, with the nodes each one moves. Each has a button
    that plays and pauses it and a slider that moves it to a time; dragging the slider pauses it. Above them,
    \b{Play All}, \b{Pause All} and the speed apply to all of them. The animations play when the file opens.
    Skins and morph targets are not animated.

    Parts that turn but are not animated in the file, such as a turret and its gun, come from a rig file: \c
    <model>.rig.json next to the model, or the one \c{--rig} names. Its \c joints object maps a name to the node
    that turns, the pivot and the axis in model space at rest, and what a positive angle does:

    \badcode
    {"joints": {"turretYaw": {"node": "turret", "pivot": [0, 2.235, -0.598], "axis": [0, 1, 0],
                              "positive": "traverse left"}}}
    \endcode

    Each joint gets a slider in the sidebar, in degrees: all the way round for an axis near the vertical, 60
    degrees each way for another. \b{Rest Pose} puts them back. The joints turn on top of the animations, and
    \c{--joint NAME=DEGREES} poses them from the command line.

    While a menu or another popup is open, a still of the last frame stands in for the view: the view is a
    native window, and Nt draws popups inside their window, so they would not show over it.

    \section1 Snapshots

    \c{--snapshot <file>} renders one picture and quits: the view alone, at \c --size, with the camera still and
    the animations held at \c --time (0 by default) and the joints at \c --joint. Put the camera with \c{--orbit} or \c{--eye} and
    \c{--look-at}; P in the view, or \b{File > Copy Camera Pose}, prints the options that give the pose shown.
    With \c --headless no display is needed: the \c offscreen platform renders the frames into images of the
    window's own on any device, the GPU of \c --device included.

    \badcode
    ntgltfview InterpolationTest.glb --headless --snapshot t08.png --time 0.8 --orbit 0,10,0.9 --size 640x400
    \endcode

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
    \row \li Save a screenshot to Pictures \li F12 \li
    \row \li Print the camera pose as options \li P \li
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
    \row \li \c{--size <W>x<H>} \li The size of the view (default 1280x800)
    \row \li \c{--snapshot <file>} \li Render the pose, save the frame to the file and quit
    \row \li \c{--snapshot-frames <n>} \li The frames to render before the snapshot, for DLSS and the ocean to
         settle (default 30)
    \row \li \c --headless \li Render without a display, on the \c offscreen platform, with \c --snapshot or
         \c --grab
    \row \li \c{--orbit <az>,<el>,<dist>} \li Orbit pose: azimuth and elevation in degrees, distance as a factor
         of the one that fits the scene
    \row \li \c{--eye <x>,<y>,<z>}, \c{--look-at <x>,<y>,<z>} \li Fly pose: where the camera is and what it looks at
    \row \li \c{--fov <degrees>} \li The vertical field of view
    \row \li \c{--rig <file>} \li A rig file whose joints get sliders (default: \c <model>.rig.json next to
         the model, if there is one)
    \row \li \c{--joint <name>=<degrees>} \li Turn a joint of the rig; can be repeated
    \row \li \c{--time <seconds>} \li Hold the animations at this time, or at one time per animation separated
         by commas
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
