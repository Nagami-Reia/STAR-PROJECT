#include "HabitatRotorMesh.h"

#include "InstanceUniformShaderParameters.h"
#include "RenderTransform.h"
#include "RenderUtils.h"

FMatrix UHabitatRotorMesh::GetRenderMatrix() const
{
    FMatrix Matrix = Super::GetRenderMatrix();
    if (!LocalViewAnchor.IsZero() && UseGPUScene(GMaxRHIShaderPlatform) &&
        FInstanceSceneShaderData::SupportsCompressedTransforms())
    {
        // GPU Scene packs the three rotating axes. At a 1,948 m lever arm
        // the rounding moves the visible deck several cm relative to collision.
        // Preserve the exact position at the viewer; only the short distance
        // from the viewer to a nearby vertex is then subject to packing error.
        const FRenderTransform Packed = FCompressedTransform(FRenderTransform(Matrix)).ToRenderTransform();
        FVector Offset = FVector::ZeroVector;
        for (int Axis = 0; Axis < 3; ++Axis)
        {
            const FVector RenderAxis(Packed.TransformRows[Axis]);
            Offset += LocalViewAnchor[Axis] * (Matrix.GetScaledAxis(static_cast<EAxis::Type>(Axis + 1)) - RenderAxis);
            // The velocity pass uses the primitive's previous matrix. Give it
            // the same axes that were used to rasterize the previous frame.
            Matrix.SetAxis(Axis, RenderAxis);
        }
        Matrix.SetOrigin(Matrix.GetOrigin() + Offset);
    }
    return Matrix;
}
