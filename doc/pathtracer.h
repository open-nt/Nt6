// MIT License - see LICENSE
//
// Page about the Path Tracer example for the NDoc documentation. This file holds only a documentation comment and is
// not part of the library.

/*!
    \page example-pathtracer.html
    \title Path Tracer
    \ingroup examples
    \brief A real-time path tracer on the Vulkan ray tracing pipeline, with a denoiser and optional DLSS.

    \image examples/pathtracer.jpg The path tracer: spheres of glass, metal and colour on a checkered floor

    \c raytracing/ renders a scene of spheres and boxes with a progressive path tracer on the Vulkan ray
    tracing pipeline (\c VK_KHR_ray_tracing_pipeline) in a QVulkanWindow; see \l{nt-vulkan.html}{Using Nt
    Vulkan}. It is built the way an RTX game pipeline is: a few paths per pixel per frame, up to 16 bounces,
    direct light chosen by resampled importance sampling, per-pixel history reprojected through the motion of
    the camera and the objects, and an à-trous wavelet denoiser, so the picture stays smooth while everything
    moves and converges exactly when it rests. It is an Nt-only example, with no Qt 6 counterpart.

    On an RTX GPU it also uses shader execution reordering
    (\c VK_NV_ray_tracing_invocation_reorder; press R to compare frame rates), ray tracing position fetch,
    and, in a build against NVIDIA's separately licensed DLSS SDK, DLSS Ray Reconstruction (\c{--dlss} or the N
    key). It needs a GPU with ray tracing (NVIDIA RTX, AMD RDNA 2 or later, Intel Arc), or Mesa's \c lavapipe
    for a slow software run, and an Nt built with the Vulkan headers.

    Run \c{build/pathtracer}, or \c{build/pathtracer --fly} to let the camera circle the scene. Drag with the
    left button to orbit, use the wheel to zoom, Space to pause the motion and let the image converge, D to
    switch the denoiser, + and - to change the bounces, S to save a screenshot and Q to quit. The
    \l{https://github.com/open-nt/nt6-examples#path-tracer}{repository's README} lists every option.

    \sa {Nt Examples}, {Using Nt Vulkan}, {Using Nt glTF Viewer}
*/
