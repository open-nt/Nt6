// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>

class QQuickWindow;

class QSGRendererInterface {
public:
    enum GraphicsApi {
        Unknown,
        Software,
        OpenVG,
        OpenGL,
        Direct3D11,
        Vulkan,
        Metal,
        Null,
        Direct3D12,
        OpenGLRhi = OpenGL,
        Direct3D11Rhi = Direct3D11,
        VulkanRhi = Vulkan,
        MetalRhi = Metal,
        NullRhi = Null
    };

    enum Resource {
        DeviceResource,
        CommandQueueResource,
        CommandListResource,
        PainterResource,
        RhiResource,
        RhiSwapchainResource,
        RhiRedirectCommandBuffer,
        RhiRedirectRenderTarget,
        PhysicalDeviceResource,
        OpenGLContextResource,
        DeviceContextResource,
        CommandEncoderResource,
        VulkanInstanceResource,
        RenderPassResource,
        RedirectPaintDevice,
        GraphicsQueueFamilyIndexResource,
        GraphicsQueueIndexResource
    };

    enum ShaderType { UnknownShadingLanguage, GLSL, HLSL, RhiShader };
    enum ShaderCompilationType { RuntimeCompilation = 0x01, OfflineCompilation = 0x02 };
    enum ShaderSourceType { ShaderSourceString = 0x01, ShaderSourceFile = 0x02, ShaderByteCode = 0x04 };
    enum RenderMode { RenderMode2D, RenderMode2DNoDepthBuffer, RenderMode3D };

    virtual ~QSGRendererInterface();

    virtual GraphicsApi graphicsApi() const = 0;
    virtual void *getResource(QQuickWindow *window, Resource resource) const;
    virtual ShaderType shaderType() const;

    static bool isApiRhiBased(GraphicsApi api);
};
