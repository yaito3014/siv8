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

// GLSL counterpart of PS_Procedural in hlsl/procedural_triangles.hlsl.

layout(location = 0) in vec4 v_colorPMA;
layout(location = 1) in vec2 v_uv;

layout(location = 0) out vec4 o_color;

layout(std140) uniform PSConstants2D
{
	vec4 g_patternBackgroundColorMul;
	vec4 g_colorAdd;
	vec4 g_sdfParam;
	vec4 g_sdfOutlineColorPMA;
	vec4 g_sdfShadowColorPMA;
};

void main()
{
	o_color = (v_colorPMA + (g_colorAdd * v_colorPMA.a));
}
