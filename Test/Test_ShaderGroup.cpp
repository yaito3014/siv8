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

# include "Siv3DTest.hpp"

namespace
{
	constexpr StringView HLSLSource = UR"(
		float4 VS(uint id : SV_VertexID) : SV_POSITION
		{
			return float4(float(id), 0.0, 0.0, 1.0);
		}
		float4 PS() : SV_TARGET
		{
			return float4(1.0, 0.0, 0.0, 1.0);
		}
	)";

	constexpr StringView MSLSource = UR"(
		#include <metal_stdlib>
		using namespace metal;
		vertex float4 VS(uint id [[vertex_id]])
		{
			return float4(float(id), 0.0, 0.0, 1.0);
		}
		fragment float4 PS()
		{
			return float4(1.0, 0.0, 0.0, 1.0);
		}
	)";

	constexpr StringView GLSLVertexSource = UR"(#version 410 core
		out gl_PerVertex { vec4 gl_Position; };
		void main()
		{
			gl_Position = vec4(float(gl_VertexID), 0.0, 0.0, 1.0);
		}
	)";

	constexpr StringView GLSLPixelSource = UR"(#version 410 core
		layout(location = 0) out vec4 o_color;
		void main()
		{
			o_color = vec4(1.0, 0.0, 0.0, 1.0);
		}
	)";
}

TEMPLATE_TEST_CASE("ShaderGroup.platform_selection", "", VertexShader, PixelShader)
{
	constexpr bool IsVertexShader = std::is_same_v<TestType, VertexShader>;
	constexpr StringView entryPoint = (IsVertexShader ? U"VS" : U"PS");
	const HLSL hlsl = HLSL::FromSource(HLSLSource, entryPoint);
	const MSL msl = MSL::FromSource(MSLSource, entryPoint);
	const GLSL glsl = GLSL::FromSource(IsVertexShader ? GLSLVertexSource : GLSLPixelSource);
	const HLSL invalidHLSL = HLSL::FromSource(U"invalid shader", entryPoint);
	const MSL invalidMSL = MSL::FromSource(U"invalid shader", entryPoint);
	const GLSL invalidGLSL = GLSL::FromSource(U"invalid shader");

	SECTION("HLSL first")
	{
		CHECK(TestType{ hlsl | msl | glsl });
	}

	SECTION("MSL first")
	{
		CHECK(TestType{ msl | glsl | hlsl });
	}

	SECTION("GLSL first")
	{
		CHECK(TestType{ glsl | hlsl | msl });
	}

	SECTION("Unused platform shader can be absent")
	{
	# if SIV3D_PLATFORM(WINDOWS)
		const ShaderGroup group{ hlsl, none };
	# elif SIV3D_PLATFORM(MACOS)
		const ShaderGroup group{ none, msl };
	# elif SIV3D_PLATFORM(LINUX)
		const ShaderGroup group{ none, none, glsl };
	# endif
		CHECK(TestType{ group });
	}

	SECTION("Unused platform shader is not compiled")
	{
	# if SIV3D_PLATFORM(WINDOWS)
		const ShaderGroup group{ hlsl, invalidMSL, invalidGLSL };
	# elif SIV3D_PLATFORM(MACOS)
		const ShaderGroup group{ invalidHLSL, msl, invalidGLSL };
	# elif SIV3D_PLATFORM(LINUX)
		const ShaderGroup group{ invalidHLSL, invalidMSL, glsl };
	# endif
		CHECK(TestType{ group });
	}

	SECTION("Selected shader creation failure returns an empty shader")
	{
	# if SIV3D_PLATFORM(WINDOWS)
		const ShaderGroup group{ HLSL::FromSource(HLSLSource, U"MissingEntryPoint"), msl, glsl };
	# elif SIV3D_PLATFORM(MACOS)
		const ShaderGroup group{ hlsl, MSL::FromSource(MSLSource, U"MissingEntryPoint"), glsl };
	# elif SIV3D_PLATFORM(LINUX)
		const ShaderGroup group{ hlsl, msl, invalidGLSL };
	# endif
		CHECK_FALSE(TestType{ group });
	}

	SECTION("A later shader replaces one of the same language")
	{
		CHECK(TestType{ ShaderGroup{ invalidHLSL, invalidMSL, invalidGLSL } | hlsl | msl | glsl });
		CHECK_FALSE(TestType{ ShaderGroup{ hlsl, msl, glsl } | invalidHLSL | invalidMSL | invalidGLSL });
	}
}
