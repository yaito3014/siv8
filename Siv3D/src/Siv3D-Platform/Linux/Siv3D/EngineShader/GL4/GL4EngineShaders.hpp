//-----------------------------------------------
//
//	This file is part of the Siv3D Engine.
//
//	Copyright (c) 2016-2026 OpenSiv3D Project
//
//	Licensed under the MIT License.
//
//-----------------------------------------------

# pragma once
# include <string>
# include <string_view>

//	GLSL 4.1 ports of the engine's built-in 2D shaders (faithful to
//	App/app/engine/shader/d3d11/2d.hlsl). Each shader is assembled from a shared
//	prefix + a per-shader main(). std140 uniform blocks mirror the engine
//	constant structs; binding points are assigned via glUniformBlockBinding in
//	CShader_GL4 (VSConstants2D@0, PSConstants2D@14, PSEffectConstants2D@15).
//
//	Conventions matching the GL4 renderer:
//	- vertex attribute locations 0=position, 1=uv, 2=color (the VAO layout).
//	- varyings carry explicit locations so separable VS/PS pair in the pipeline.
//	- render targets store their top row at window y = 0, so gl_FragCoord
//	  matches D3D11 SV_Position without a flip.
//	- textures are sampled with v_uv directly (CTexture_GL4 uploads un-flipped).

namespace s3d::detail
{
	//
	//	Vertex shaders
	//
	constexpr std::string_view GLSL_VSPrefix =
R"glsl(#version 410 core
out gl_PerVertex { vec4 gl_Position; };
layout(location = 0) in vec2 i_position;
layout(location = 1) in vec2 i_uv;
layout(location = 2) in vec4 i_color;
layout(location = 0) out vec4 v_colorPMA;
layout(location = 1) out vec2 v_uv;
layout(std140) uniform VSConstants2D
{
	vec4 g_transform[3];
	vec4 g_colorMul;
};
vec4 s3d_positionTransform(vec2 pos)
{
	vec4 clip = ((pos.x * g_transform[0]) + (pos.y * g_transform[1]) + g_transform[2]);
	return vec4(clip.xy, 0.0, clip.w);
}
vec4 s3d_premultiplyAlpha(vec4 c) { return vec4((c.rgb * c.a), c.a); }
)glsl";

	constexpr std::string_view GLSL_VS_Shape =
R"glsl(void main()
{
	gl_Position = s3d_positionTransform(i_position);
	v_colorPMA = s3d_premultiplyAlpha(i_color * g_colorMul);
	v_uv = i_uv;
}
)glsl";

	// Passes the drawing-space position for the pattern shaders.
	constexpr std::string_view GLSL_VS_Pattern =
R"glsl(void main()
{
	gl_Position = s3d_positionTransform(i_position);
	v_colorPMA = s3d_premultiplyAlpha(i_color * g_colorMul);
	v_uv = i_position;
}
)glsl";

	// Fullscreen triangle: no vertex inputs, generated from gl_VertexID.
	constexpr std::string_view GLSL_VS_FullScreenTriangle =
R"glsl(#version 410 core
out gl_PerVertex { vec4 gl_Position; };
layout(location = 0) out vec2 v_uv;
void main()
{
	gl_Position = vec4((gl_VertexID == 2 ? 3.0 : -1.0), (gl_VertexID == 1 ? 3.0 : -1.0), 0.0, 1.0);
	v_uv = vec2((gl_VertexID == 2 ? 2.0 : 0.0), (gl_VertexID == 1 ? -1.0 : 1.0));
}
)glsl";

	//
	//	Pixel shaders
	//
	constexpr std::string_view GLSL_PSPrefix =
R"glsl(#version 410 core
layout(location = 0) in vec4 v_colorPMA;
layout(location = 1) in vec2 v_uv;
out vec4 o_color;
uniform sampler2D g_texture0;
layout(std140) uniform PSConstants2D
{
	vec4 g_patternBackgroundColorMul;
	vec4 g_colorAdd;
	vec4 g_sdfParam;
	vec4 g_sdfOutlineColorPMA;
	vec4 g_sdfShadowColorPMA;
};
vec4 s3d_premultiplyAlpha(vec4 c) { return vec4((c.rgb * c.a), c.a); }
vec4 s3d_shapeColor(vec4 c) { return (c + (g_colorAdd * c.a)); }
vec4 s3d_textureColor(vec4 v, vec4 t) { v *= t; return (v + (g_colorAdd * v.a)); }
)glsl";

	// Pattern prefix: adds the effect block + pattern helpers.
	constexpr std::string_view GLSL_PSPatternPrefix =
R"glsl(layout(std140) uniform PSEffectConstants2D
{
	vec4 g_patternUVTransform[2];
	vec4 g_patternBackgroundColor;
	vec4 g_patternExtraParams;
};
vec4 Pattern_BackgroundColor()
{
	vec4 colorPMA = s3d_premultiplyAlpha(g_patternBackgroundColor * g_patternBackgroundColorMul);
	return (colorPMA + (g_colorAdd * colorPMA.a));
}
vec2 Pattern_UVTransform(vec2 uv)
{
	return (vec2(g_patternUVTransform[0].z, g_patternUVTransform[0].w)
		+ (uv.x * vec2(g_patternUVTransform[0].x, g_patternUVTransform[0].y))
		+ (uv.y * vec2(g_patternUVTransform[1].x, g_patternUVTransform[1].y)));
}
vec2 Pattern_Integral(vec2 v)
{
	v /= 2.0;
	return (floor(v) + max((2.0 * fract(v) - 1.0), 0.0));
}
float Pattern_CheckersFiltered(vec2 p, vec2 hv)
{
	vec2 fw = fwidth(p);
	float w = max(fw.x, fw.y);
	vec2 i = (Pattern_Integral(p + 0.5 * w) - Pattern_Integral(p - 0.5 * w));
	i *= hv;
	i /= w;
	return (i.x + i.y - 2.0 * i.x * i.y);
}
vec2 Pattern_Skew(vec2 v)
{
	return vec2((v.x + (v.y * 0.57735027)), (v.y * 1.15470054));
}
float Pattern_Hex(vec2 p)
{
	vec2 HEX = vec2(1.0, 1.73205081);
	vec4 t = (floor(vec4(p, p - vec2(0.5, 1.0)) / HEX.xyxy) + vec4(0.5));
	vec4 h = vec4((p - t.xy * HEX), (p - (t.zw + vec2(0.5)) * HEX));
	vec2 hx = abs((dot(h.xy, h.xy) < dot(h.zw, h.zw)) ? h.xy : h.zw);
	return max(dot(hx, (HEX * 0.5)), hx.x);
}
)glsl";

	constexpr std::string_view GLSL_PS_Shape =
R"glsl(void main()
{
	o_color = s3d_shapeColor(v_colorPMA);
}
)glsl";

	constexpr std::string_view GLSL_PS_Texture =
R"glsl(void main()
{
	o_color = s3d_textureColor(v_colorPMA, texture(g_texture0, v_uv));
}
)glsl";

	//
	//	Line patterns (uv.x is the distance along the line)
	//
	constexpr std::string_view GLSL_PS_LineDot =
R"glsl(void main()
{
	vec4 result = v_colorPMA;
	float u = (0.5 * (v_uv.x - 0.5));
	float w = fwidth(u);
	float value = abs(2.0 * fract(u) - 1.0);
	result *= smoothstep((0.5 - w), (0.5 + w), value);
	o_color = s3d_shapeColor(result);
}
)glsl";

	constexpr std::string_view GLSL_PS_LineDash =
R"glsl(void main()
{
	vec4 result = v_colorPMA;
	float u = (0.25 * (v_uv.x - 1.0));
	float w = fwidth(u);
	float dist = abs(2.0 * fract(u) - 1.0);
	result *= smoothstep((0.4 - w), (0.4 + w), dist);
	o_color = s3d_shapeColor(result);
}
)glsl";

	constexpr std::string_view GLSL_PS_LineLongDash =
R"glsl(void main()
{
	vec4 result = v_colorPMA;
	float u = (0.1 * (v_uv.x - 1.0));
	float w = fwidth(u);
	float dist = abs(2.0 * fract(u) - 1.0);
	result *= smoothstep((0.3 - w), (0.3 + w), dist);
	o_color = s3d_shapeColor(result);
}
)glsl";

	constexpr std::string_view GLSL_PS_LineDashDot =
R"glsl(void main()
{
	vec4 result = v_colorPMA;
	float u = (0.1 * (v_uv.x - 1.0));
	float u2 = (u + 0.5);
	float w = fwidth(u);
	float dist = abs(2.0 * fract(u) - 1.0);
	float dist2 = abs(2.0 * fract(u2) - 1.0);
	float a1 = smoothstep((0.4 - w), (0.4 + w), dist);
	float a2 = smoothstep((0.9 - w), (0.9 + w), dist2);
	result *= max(a1, a2);
	o_color = s3d_shapeColor(result);
}
)glsl";

	constexpr std::string_view GLSL_PS_LineRoundDot =
R"glsl(void main()
{
	vec4 result = v_colorPMA;
	vec2 uv = ((v_uv + vec2(0.5, 0.0)) * vec2(0.5, 1.0));
	float w = fwidth(uv.y);
	float dist = length(vec2(4.0, 2.0) * fract(uv) - vec2(2.0, 1.0));
	result *= (1.0 - smoothstep((1.0 - w), (1.0 + w), dist));
	o_color = s3d_shapeColor(result);
}
)glsl";

	//
	//	Fill patterns
	//
	constexpr std::string_view GLSL_PS_PatternPolkaDot =
R"glsl(void main()
{
	vec2 uv = Pattern_UVTransform(v_uv);
	vec2 repeat = (2.0 * fract(uv) - 1.0);
	float value = length(repeat);
	float fw = (length(vec2(dFdx(value), dFdy(value))) * 0.70710678118);
	float radiusScale = g_patternUVTransform[1].z;
	float c = smoothstep((radiusScale - fw), (radiusScale + fw), value);
	o_color = mix(s3d_shapeColor(v_colorPMA), Pattern_BackgroundColor(), c);
}
)glsl";

	constexpr std::string_view GLSL_PS_PatternStripe =
R"glsl(void main()
{
	float u = Pattern_UVTransform(v_uv).x;
	float fw = fwidth(u);
	float value = abs(2.0 * fract(u) - 1.0);
	float thicknessScale = (g_patternUVTransform[1].z * (1.0 + 2.0 * fw) - fw);
	float c = smoothstep((thicknessScale - fw), (thicknessScale + fw), value);
	o_color = mix(s3d_shapeColor(v_colorPMA), Pattern_BackgroundColor(), c);
}
)glsl";

	constexpr std::string_view GLSL_PS_PatternGrid =
R"glsl(void main()
{
	vec2 uv = Pattern_UVTransform(v_uv);
	vec2 fw = fwidth(uv);
	vec2 value = abs(2.0 * fract(uv) - 1.0);
	vec2 thicknessScale = (vec2(g_patternUVTransform[1].z) * (1.0 + fw) - fw);
	vec2 c = smoothstep((thicknessScale - fw), (thicknessScale + fw), value);
	o_color = mix(s3d_shapeColor(v_colorPMA), Pattern_BackgroundColor(), min(c.x, c.y));
}
)glsl";

	constexpr std::string_view GLSL_PS_PatternChecker =
R"glsl(void main()
{
	vec2 uv = Pattern_UVTransform(v_uv);
	float c = Pattern_CheckersFiltered(uv, g_patternUVTransform[1].zw);
	o_color = mix(s3d_shapeColor(v_colorPMA), Pattern_BackgroundColor(), c);
}
)glsl";

	constexpr std::string_view GLSL_PS_PatternTriangle =
R"glsl(void main()
{
	vec2 uv = Pattern_UVTransform(v_uv);
	vec2 fw = (fwidth(uv) * 0.25);
	vec2 s1 = Pattern_Skew(uv + vec2(-fw.x, -fw.y));
	vec2 s2 = Pattern_Skew(uv + vec2( fw.x,  fw.y));
	vec2 s3 = Pattern_Skew(uv + vec2(-fw.x,  fw.y));
	vec2 s4 = Pattern_Skew(uv + vec2( fw.x, -fw.y));
	vec4 f1 = fract(vec4(s1, s2));
	vec4 f2 = fract(vec4(s3, s4));
	vec4 ss = vec4(step(f1.x, f1.y), step(f1.z, f1.w), step(f2.x, f2.y), step(f2.z, f2.w));
	float c = dot(ss, vec4(0.25));
	o_color = mix(s3d_shapeColor(v_colorPMA), Pattern_BackgroundColor(), c);
}
)glsl";

	constexpr std::string_view GLSL_PS_PatternHexGrid =
R"glsl(void main()
{
	vec2 uv = Pattern_UVTransform(v_uv);
	vec2 fw = fwidth(uv);
	float w = (max(fw.x, fw.y) * 0.5);
	float thicknessScale = (g_patternUVTransform[1].z * (1.0 + 2.0 * w));
	float c = smoothstep((thicknessScale - w), (thicknessScale + w), Pattern_Hex(uv));
	o_color = mix(Pattern_BackgroundColor(), s3d_shapeColor(v_colorPMA), c);
}
)glsl";

	//
	//	MSDF font (median distance + screen-space AA via texture dimensions)
	//
	constexpr std::string_view GLSL_PS_PatternHalftone =
R"glsl(void main()
{
	float normalizedMinRadius = g_patternUVTransform[1].z;
	float normalizedMaxRadius = g_patternUVTransform[1].w;
	vec2 radiusFieldGradient = g_patternExtraParams.xy;
	float radiusFieldBias = g_patternExtraParams.z;
	vec2 uv = Pattern_UVTransform(v_uv);
	vec2 cellCenter = (floor(uv) + 0.5);
	vec2 repeat = (2.0 * (uv - cellCenter));
	float radiusBlend = clamp((dot(cellCenter, radiusFieldGradient) + radiusFieldBias), 0.0, 1.0);
	float normalizedRadius = mix(normalizedMinRadius, normalizedMaxRadius,
		(radiusBlend * radiusBlend * (3.0 - 2.0 * radiusBlend)));
	float fw = length(fwidth(uv));
	float coverage = ((1.0 - smoothstep((normalizedRadius - fw), (normalizedRadius + fw), length(repeat)))
		* clamp((normalizedRadius / fw), 0.0, 1.0));
	o_color = mix(Pattern_BackgroundColor(), s3d_shapeColor(v_colorPMA), coverage);
}
)glsl";

	constexpr std::string_view GLSL_PS_PatternWave =
R"glsl(void main()
{
	float normalizedThickness = g_patternUVTransform[1].z;
	float normalizedAmplitude = g_patternUVTransform[1].w;
	float slopeAmplitude = g_patternExtraParams.x;
	vec2 uv = Pattern_UVTransform(v_uv);
	float phase = (6.28318530718 * uv.x);
	float waveCoord = (uv.y - normalizedAmplitude * sin(phase) + 0.5);
	float slope = (slopeAmplitude * cos(phase));
	float width = clamp((normalizedThickness * sqrt(1.0 + slope * slope)), 0.0, 1.0);
	float fw = fwidth(waveCoord);
	float value = abs(2.0 * fract(waveCoord) - 1.0);
	float thickness = (width * (1.0 + 2.0 * fw) - fw);
	float t = smoothstep((thickness - fw), (thickness + fw), value);
	o_color = mix(s3d_shapeColor(v_colorPMA), Pattern_BackgroundColor(), t);
}
)glsl";

	constexpr std::string_view GLSL_PS_PatternRipple =
R"glsl(void main()
{
	float normalizedThickness = g_patternUVTransform[1].z;
	float normalizedRadiusOffset = g_patternUVTransform[1].w;
	vec2 uv = Pattern_UVTransform(v_uv);
	float ringCoord = (length(uv) - normalizedRadiusOffset + 0.5);
	float fw = length(fwidth(uv));
	float value = abs(2.0 * fract(ringCoord) - 1.0);
	float thickness = (normalizedThickness * (1.0 + 2.0 * fw) - fw);
	float t = smoothstep((thickness - fw), (thickness + fw), value);
	o_color = mix(s3d_shapeColor(v_colorPMA), Pattern_BackgroundColor(), t);
}
)glsl";

	constexpr std::string_view GLSL_PS_PatternWeave =
R"glsl(void main()
{
	float normalizedBandWidth = g_patternUVTransform[1].z;
	float normalizedClearanceWidth = g_patternUVTransform[1].w;
	vec2 uv = Pattern_UVTransform(v_uv);
	vec2 fw = fwidth(uv);
	vec2 value = abs(2.0 * fract(uv + 0.5) - 1.0);
	vec2 width = (normalizedBandWidth * (1.0 + 2.0 * fw) - fw);
	vec2 clearance = (normalizedClearanceWidth * (1.0 + 2.0 * fw) - fw);
	vec2 band = (1.0 - smoothstep((width - fw), (width + fw), value));
	vec2 expanded = (1.0 - smoothstep((clearance - fw), (clearance + fw), value));
	float horizontalOver = Pattern_CheckersFiltered((uv + 0.5), vec2(1.0, 1.0));
	float verticalCut = ((expanded.x - band.x) * band.y);
	float horizontalCut = ((expanded.y - band.y) * band.x);
	float coverage = (max(band.x, band.y) - mix(verticalCut, horizontalCut, horizontalOver));
	o_color = mix(Pattern_BackgroundColor(), s3d_shapeColor(v_colorPMA), coverage);
}
)glsl";

	// Pattern::Truchet::Layout: Random 0, Uniform 1, Alternating 2.
	constexpr std::string_view GLSL_PS_PatternTruchet =
R"glsl(uint Pattern_DecodeTruchetSeed(vec2 seedHalves)
{
	uint seedLow = uint(seedHalves.x);
	uint seedHigh = uint(seedHalves.y);
	return (seedLow | (seedHigh << 16));
}
uint Pattern_TruchetHash(vec2 cell, uint seed)
{
	uvec2 key = floatBitsToUint(cell + 0.5);
	uint h = ((key.x * 0x9E3779B9u) ^ (key.y * 0x85EBCA6Bu) ^ seed);
	h ^= (h >> 16);
	h *= 0x7FEB352Du;
	h ^= (h >> 15);
	h *= 0x846CA68Bu;
	h ^= (h >> 16);
	return h;
}
void main()
{
	float normalizedThickness = g_patternUVTransform[1].z;
	vec2 uv = Pattern_UVTransform(v_uv);
	vec2 cell = floor(uv);
	vec2 tilePosition = (uv - cell);
	uint truchetLayout = uint(g_patternExtraParams.z);
	bool flip = false;
	if (truchetLayout == 0u)
	{
		uint seed = Pattern_DecodeTruchetSeed(g_patternExtraParams.xy);
		flip = ((Pattern_TruchetHash(cell, seed) & 1u) != 0u);
	}
	else if (truchetLayout == 2u)
	{
		flip = (fract(dot(cell, vec2(0.5, 0.5))) > 0.25);
	}
	tilePosition.x = (flip ? (1.0 - tilePosition.x) : tilePosition.x);
	vec2 oppositeCornerOffset = (tilePosition - 1.0);
	float dist = abs(sqrt(min(dot(tilePosition, tilePosition),
		dot(oppositeCornerOffset, oppositeCornerOffset))) - 0.5);
	float fw = length(fwidth(uv));
	float width = (normalizedThickness * (1.0 + 2.0 * fw) - fw);
	float coverage = (1.0 - smoothstep((width - fw), (width + fw), (2.0 * dist)));
	o_color = mix(Pattern_BackgroundColor(), s3d_shapeColor(v_colorPMA), coverage);
}
)glsl";

	constexpr std::string_view GLSL_PSMSDFPrefix =
R"glsl(const float MSDF_PixelRange = 16.0;
const float MSDF_TextThreshold = 0.5;
float MSDF_Median(vec3 c) { return max(min(c.r, c.g), min(max(c.r, c.g), c.b)); }
float MSDF_SampleDistance(vec2 uv) { return MSDF_Median(texture(g_texture0, uv).rgb); }
float MSDF_Coverage(float d, float threshold, float scale) { return clamp((d - threshold) * scale + 0.5, 0.0, 1.0); }
vec2 MSDF_InvTextureSize() { return (1.0 / vec2(textureSize(g_texture0, 0))); }
float MSDF_Scale()
{
	vec2 invTexSize = MSDF_InvTextureSize();
	vec2 msdfUnit = (MSDF_PixelRange * invTexSize);
	vec2 screenPixelRange = (0.5 / fwidth(v_uv));
	return dot(msdfUnit, screenPixelRange);
}
vec4 MSDF_PremulAdd(vec4 c) { return (c + (g_colorAdd * c.a)); }
)glsl";

	constexpr std::string_view GLSL_PS_FontMSDF =
R"glsl(void main()
{
	float textAlpha = MSDF_Coverage(MSDF_SampleDistance(v_uv), MSDF_TextThreshold, MSDF_Scale());
	o_color = MSDF_PremulAdd(v_colorPMA * textAlpha);
}
)glsl";

	constexpr std::string_view GLSL_PS_FontMSDF_Outline =
R"glsl(void main()
{
	float scale = MSDF_Scale();
	float d = MSDF_SampleDistance(v_uv);
	float outlineAlpha = MSDF_Coverage(d, g_sdfParam.y, scale);
	float textAlpha = MSDF_Coverage(d, g_sdfParam.x, scale);
	vec4 colorPMA = mix(g_sdfOutlineColorPMA, v_colorPMA, textAlpha);
	colorPMA *= outlineAlpha;
	o_color = MSDF_PremulAdd(colorPMA);
}
)glsl";

	constexpr std::string_view GLSL_PS_FontMSDF_Shadow =
R"glsl(void main()
{
	float scale = MSDF_Scale();
	float textAlpha = MSDF_Coverage(MSDF_SampleDistance(v_uv), MSDF_TextThreshold, scale);
	vec2 shadowOffset = (g_sdfParam.zw * MSDF_InvTextureSize());
	float shadowAlpha = MSDF_Coverage(MSDF_SampleDistance(v_uv - shadowOffset), MSDF_TextThreshold, scale);
	float sBase = (shadowAlpha * (1.0 - textAlpha));
	vec4 finalPMA = ((v_colorPMA * textAlpha) + (g_sdfShadowColorPMA * sBase));
	o_color = MSDF_PremulAdd(finalPMA);
}
)glsl";

	constexpr std::string_view GLSL_PS_FontMSDF_OutlineShadow =
R"glsl(void main()
{
	float scale = MSDF_Scale();
	float d = MSDF_SampleDistance(v_uv);
	float outlineAlpha = MSDF_Coverage(d, g_sdfParam.y, scale);
	float textAlpha = MSDF_Coverage(d, g_sdfParam.x, scale);
	vec2 shadowOffset = (g_sdfParam.zw * MSDF_InvTextureSize());
	float shadowAlpha = MSDF_Coverage(MSDF_SampleDistance(v_uv - shadowOffset), g_sdfParam.y, scale);
	vec4 textPMA = (v_colorPMA * textAlpha);
	float outlineCoverage = clamp(outlineAlpha - textAlpha, 0.0, 1.0);
	vec4 outlinePMA = (g_sdfOutlineColorPMA * outlineCoverage);
	float shadowCoverage = clamp(shadowAlpha * (1.0 - outlineAlpha), 0.0, 1.0);
	vec4 shadowPMA = (g_sdfShadowColorPMA * shadowCoverage);
	o_color = MSDF_PremulAdd(textPMA + outlinePMA + shadowPMA);
}
)glsl";

	constexpr std::string_view GLSL_PS_FontMSDF_Glow =
R"glsl(void main()
{
	float d = clamp(texture(g_texture0, v_uv).a * 2.0, 0.0, 1.0);
	float pd = pow(abs(d), g_sdfParam.x);
	vec4 finalPMA = vec4((v_colorPMA.rgb * pd), (v_colorPMA.a * pd));
	o_color = MSDF_PremulAdd(finalPMA);
}
)glsl";

	constexpr std::string_view GLSL_PS_FontPrint =
R"glsl(void main()
{
	float scale = MSDF_Scale();
	float d = MSDF_SampleDistance(v_uv);
	float outlineThreshold = (MSDF_TextThreshold - 0.04);
	float textAlpha = sqrt(clamp((d - 0.5) * scale + 0.5, 0.0, 1.0));
	float outlineAlpha = sqrt(clamp((d - outlineThreshold) * scale + 0.5, 0.0, 1.0));
	vec2 shadowOffset = (vec2(0.625) * MSDF_InvTextureSize());
	float d2 = MSDF_SampleDistance(v_uv - shadowOffset);
	float shadowAlpha = sqrt(clamp((d2 - outlineThreshold) * scale + 0.5, 0.0, 1.0));
	vec3 color = mix(vec3(0.0), vec3(1.0), textAlpha);
	float hollowShadowAlpha = clamp(shadowAlpha * (1.0 - outlineAlpha), 0.0, 1.0);
	color = mix(color, vec3(0.0), hollowShadowAlpha);
	float finalAlpha = clamp(outlineAlpha + hollowShadowAlpha, 0.0, 1.0);
	o_color = vec4(color, finalAlpha);
}
)glsl";

	constexpr std::string_view GLSL_PS_FullScreenTriangle =
R"glsl(#version 410 core
layout(location = 0) in vec2 v_uv;
out vec4 o_color;
uniform sampler2D g_texture0;
void main()
{
	o_color = vec4(texture(g_texture0, v_uv).rgb, 1.0);
}
)glsl";

	//
	//	Texture processing (texture_processing.hlsl)
	//
	constexpr std::string_view GLSL_TextureProcessingPrefix =
R"glsl(#version 410 core
#extension GL_ARB_shading_language_420pack : require
layout(std140, binding = 0) uniform TextureProcessingConstants
{
	vec4 g_sourceUV;
	vec4 g_sourceBounds;
	vec4 g_secondaryUV;
	vec4 g_secondaryBounds;
	vec4 g_parameters;
};
)glsl";

	// Row 0 of a target is its top row, so uv.y grows with clip y.
	constexpr std::string_view GLSL_VS_TextureProcessing =
R"glsl(out gl_PerVertex { vec4 gl_Position; };
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec2 v_secondaryUV;
void main()
{
	gl_Position = vec4(((gl_VertexID == 2) ? 3.0 : -1.0), ((gl_VertexID == 1) ? 3.0 : -1.0), 0.0, 1.0);
	vec2 uv = vec2(((gl_VertexID == 2) ? 2.0 : 0.0), ((gl_VertexID == 1) ? 2.0 : 0.0));
	v_uv = (g_sourceUV.xy + uv * g_sourceUV.zw);
	v_secondaryUV = (g_secondaryUV.xy + uv * g_secondaryUV.zw);
}
)glsl";

	constexpr std::string_view GLSL_PSTextureProcessingPrefix =
R"glsl(layout(std140, binding = 1) uniform TextureProcessingGaussianSamples
{
	vec4 g_gaussianSamples[49];
};
layout(binding = 0) uniform sampler2D g_texture0;
layout(binding = 1) uniform sampler2D g_texture1;
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_secondaryUV;
layout(location = 0) out vec4 o_color;
vec4 s3d_processingSample(vec2 uv, bool bounded)
{
	return textureLod(g_texture0, (bounded ? clamp(uv, g_sourceBounds.xy, g_sourceBounds.zw) : uv), 0.0);
}
vec4 s3d_processingDownsample(vec2 uv, bool bounded)
{
	vec2 offset = g_parameters.xy;
	return (s3d_processingSample(uv + vec2(-offset.x, -offset.y), bounded)
		+ s3d_processingSample(uv + vec2(offset.x, -offset.y), bounded)
		+ s3d_processingSample(uv + vec2(-offset.x, offset.y), bounded)
		+ s3d_processingSample(uv + offset, bounded)) * 0.25;
}
vec4 s3d_processingGaussian(vec2 uv, bool bounded)
{
	vec4 result = s3d_processingSample(uv, bounded) * g_gaussianSamples[0].x;
	for (uint i = 1u; i < uint(g_parameters.w); ++i)
	{
		vec2 offset = g_parameters.xy * g_gaussianSamples[i].y;
		result += (s3d_processingSample(uv - offset, bounded)
			+ s3d_processingSample(uv + offset, bounded)) * g_gaussianSamples[i].x;
	}
	return result;
}
vec4 s3d_processingDualUp(vec2 uv, bool bounded)
{
	vec2 offset = g_parameters.xy;
	return (s3d_processingSample(uv + vec2(-2.0 * offset.x, 0.0), bounded)
		+ s3d_processingSample(uv + vec2(2.0 * offset.x, 0.0), bounded)
		+ s3d_processingSample(uv + vec2(0.0, -2.0 * offset.y), bounded)
		+ s3d_processingSample(uv + vec2(0.0, 2.0 * offset.y), bounded)
		+ 2.0 * (s3d_processingSample(uv + vec2(-offset.x, -offset.y), bounded)
			+ s3d_processingSample(uv + vec2(offset.x, -offset.y), bounded)
			+ s3d_processingSample(uv + vec2(-offset.x, offset.y), bounded)
			+ s3d_processingSample(uv + offset, bounded))) / 12.0;
}
)glsl";

	constexpr std::string_view GLSL_PS_ProcessingResample = R"glsl(void main() { o_color = s3d_processingSample(v_uv, false); }
)glsl";

	constexpr std::string_view GLSL_PS_ProcessingResampleRegion = R"glsl(void main() { o_color = s3d_processingSample(v_uv, true); }
)glsl";

	constexpr std::string_view GLSL_PS_ProcessingDownsample = R"glsl(void main() { o_color = s3d_processingDownsample(v_uv, false); }
)glsl";

	constexpr std::string_view GLSL_PS_ProcessingDownsampleRegion = R"glsl(void main() { o_color = s3d_processingDownsample(v_uv, true); }
)glsl";

	constexpr std::string_view GLSL_PS_ProcessingGaussian = R"glsl(void main() { o_color = s3d_processingGaussian(v_uv, false); }
)glsl";

	constexpr std::string_view GLSL_PS_ProcessingGaussianRegion = R"glsl(void main() { o_color = s3d_processingGaussian(v_uv, true); }
)glsl";

	constexpr std::string_view GLSL_PS_ProcessingDualUp = R"glsl(void main() { o_color = s3d_processingDualUp(v_uv, false); }
)glsl";

	constexpr std::string_view GLSL_PS_ProcessingDualUpRegion = R"glsl(void main() { o_color = s3d_processingDualUp(v_uv, true); }
)glsl";

	constexpr std::string_view GLSL_PS_ProcessingDualBlend =
R"glsl(void main()
{
	o_color = mix(textureLod(g_texture1, v_secondaryUV, 0.0), s3d_processingDualUp(v_uv, false), g_parameters.z);
}
)glsl";

	constexpr std::string_view GLSL_PS_ProcessingDualBlendRegion =
R"glsl(void main()
{
	o_color = mix(textureLod(g_texture1, clamp(v_secondaryUV, g_secondaryBounds.xy, g_secondaryBounds.zw), 0.0),
		s3d_processingDualUp(v_uv, true), g_parameters.z);
}
)glsl";
}
