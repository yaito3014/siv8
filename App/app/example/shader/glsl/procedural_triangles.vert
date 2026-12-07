//-----------------------------------------------
//
//	This file is part of the Siv3D Engine.
//
//	Copyright (c) 2008-2026 Ryo Suzuki
//	Copyright (c) 2016-2026 OpenSiv3D Project
//
//	Licensed under the MIT License.
//
//-----------------------------------------------

#version 410 core
#extension GL_ARB_shading_language_420pack : require

// DrawTriangles: generate three vertices per triangle from the vertex ID.
// User VS slot 2: origin/size, step/rotation (cos, sin), straight RGBA color.
// GLSL counterpart of VS_Procedural in hlsl/procedural_triangles.hlsl.

out gl_PerVertex { vec4 gl_Position; };

layout(location = 0) out vec4 v_colorPMA;
layout(location = 1) out vec2 v_uv;

layout(std140) uniform VSConstants2D
{
	vec4 g_transform[3];
	vec4 g_colorMul;
};

layout(std140, binding = 2) uniform Triangles
{
	vec4 g_originSize;
	vec4 g_stepRotation;
	vec4 g_color;
};

void main()
{
	const vec2 corners[3] = vec2[3](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0));
	const vec2 corner = (corners[gl_VertexID % 3] * g_originSize.zw);
	const float cosine = g_stepRotation.z;
	const float sine = g_stepRotation.w;
	const vec2 rotated = vec2(((corner.x * cosine) - (corner.y * sine)), ((corner.x * sine) + (corner.y * cosine)));
	const vec2 position = (g_originSize.xy + rotated + (float(gl_VertexID / 3) * g_stepRotation.xy));
	const vec4 clip = ((position.x * g_transform[0]) + (position.y * g_transform[1]) + g_transform[2]);
	gl_Position = vec4(clip.xy, 0.0, clip.w);

	const vec4 color = (g_color * g_colorMul);
	v_colorPMA = vec4((color.rgb * color.a), color.a);
	v_uv = corners[gl_VertexID % 3];
}
