cbuffer tone_map_cbuffer : register(b1) {
    float inverse_paper_white;
    float output_rec2020;
};

/**
 * @brief Compress scRGB highlights into the SDR output gamut, relative to the desktop's SDR white.
 * @param rgb Linear scRGB sample, where 1.0 represents 80 nits.
 * @return Linear SDR color ready for the output transfer curve.
 */
float3 ToneMapHDRToSDR(float3 rgb)
{
    float3 luma_weights = float3(0.2126, 0.7152, 0.0722);
    if (output_rec2020 != 0) {
        rgb = Rec709toRec2020(rgb);
        luma_weights = float3(0.2627, 0.6780, 0.0593);
    }
    rgb *= inverse_paper_white;

    const float y = max(dot(rgb, luma_weights), 0);
    const float knee = 0.60;
    const float headroom = 1 - knee;
    const float above_knee = max(y - knee, 0);
    // Unit slope at the knee, then a smooth approach to SDR peak white.
    const float mapped_y = min(y, knee) + headroom * above_knee / (headroom + above_knee);
    const float3 chroma = (rgb - y) * (mapped_y / max(y, 1e-6));

    // Compress only out-of-gamut colors toward gray in linear light. A
    // single scale preserves channel ordering and the mapped luminance.
    const float lower = -min(chroma.r, min(chroma.g, chroma.b));
    const float upper = max(chroma.r, max(chroma.g, chroma.b));
    const float chroma_scale = min(1, min(mapped_y / max(lower, 1e-6), (1 - mapped_y) / max(upper, 1e-6)));
    return saturate(mapped_y + chroma * chroma_scale);
}
