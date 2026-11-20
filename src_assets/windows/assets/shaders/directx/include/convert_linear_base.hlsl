#include "include/common.hlsl"

#if defined(TONEMAP_HDR_TO_SDR)
#include "include/convert_tone_mapped_base.hlsl"
#endif

float3 CONVERT_FUNCTION(float3 input)
{
#if defined(TONEMAP_HDR_TO_SDR)
    return ApplySRGBCurve(ToneMapHDRToSDR(input));
#else
    return ApplySRGBCurve(saturate(input));
#endif
}
