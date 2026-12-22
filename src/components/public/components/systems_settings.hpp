#pragma once

namespace Prism::Components
{
    struct MeshDrawingSystemSettings
    {
        enum class MeshDrawingMode
        {
            RASTERIZATION,
            CPU_CUSTOM_RAYTRACING,
            GPU_CUSTOM_RAYTRACING,
            API_RAYTRACING // It is optional, so it must be at the very end!
        } drawingMode = MeshDrawingMode::RASTERIZATION;

        struct CustomRaytracedGeometryDrawingSystemSettings
        {
            enum class Builder
            {
                MORTON,
                SAH
            } builder = Builder::MORTON;

            int raytracingWidth           = 512;
            int raytracingHeight          = 256;            
        };
        
        CustomRaytracedGeometryDrawingSystemSettings customRaytracedGeometryDrawingSystemSettings;
    };

    struct AABBDrawingSystemSettings
    {
        bool disable = false;
    };
} // namespace Prism::Components