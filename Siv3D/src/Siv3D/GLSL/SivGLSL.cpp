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

# include <Siv3D/GLSL.hpp>
# include <Siv3D/VertexShader.hpp>
# include <Siv3D/PixelShader.hpp>
# include <Siv3D/ShaderGroup.hpp>

namespace s3d
{
	namespace
	{
		constexpr StringView EntryPoint = U"main";
	}

	////////////////////////////////////////////////////////////////
	//
	//	(constructor)
	//
	////////////////////////////////////////////////////////////////

	GLSL::GLSL(FilePath path)
		: m_path{ std::move(path) } {}

	////////////////////////////////////////////////////////////////
	//
	//	operator |
	//
	////////////////////////////////////////////////////////////////

	ShaderGroup GLSL::operator |(const HLSL& hlsl) const
	{
		return{ hlsl, none, *this };
	}

	ShaderGroup GLSL::operator |(const MSL& msl) const
	{
		return{ none, msl, *this };
	}

	////////////////////////////////////////////////////////////////
	//
	//	operator VertexShader
	//
	////////////////////////////////////////////////////////////////

	GLSL::operator VertexShader() const
	{
		if (not m_source.empty())
		{
			return VertexShader::GLSL(m_source, EntryPoint);
		}

		return VertexShader::GLSL(m_path, EntryPoint);
	}

	////////////////////////////////////////////////////////////////
	//
	//	operator PixelShader
	//
	////////////////////////////////////////////////////////////////

	GLSL::operator PixelShader() const
	{
		if (not m_source.empty())
		{
			return PixelShader::GLSL(m_source, EntryPoint);
		}

		return PixelShader::GLSL(m_path, EntryPoint);
	}

	////////////////////////////////////////////////////////////////
	//
	//	FromSource
	//
	////////////////////////////////////////////////////////////////

	GLSL GLSL::FromSource(std::string source)
	{
		GLSL glsl{};
		glsl.m_source = std::move(source);
		return glsl;
	}

	GLSL GLSL::FromSource(const StringView source)
	{
		return FromSource(source.toUTF8());
	}
}
