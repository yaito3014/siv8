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

# pragma once
# include "Common.hpp"
# include "Optional.hpp"
# include "HLSL.hpp"
# include "MSL.hpp"
# include "GLSL.hpp"

namespace s3d
{
	////////////////////////////////////////////////////////////////
	//
	//	ShaderGroup
	//
	////////////////////////////////////////////////////////////////

	/// @brief プラットフォームごとのシェーダをまとめます。
	/// @remark Windows では HLSL、macOS では MSL、Linux では GLSL を使用します。
	/// @remark VertexShader または PixelShader への変換には、対象プラットフォーム用のシェーダが設定されている必要があります。作成に失敗した場合は空のシェーダを返します。
	class ShaderGroup
	{
	public:

		////////////////////////////////////////////////////////////////
		//
		//	(constructor)
		//
		////////////////////////////////////////////////////////////////

		[[nodiscard]]
		ShaderGroup() = default;

		[[nodiscard]]
		ShaderGroup(const Optional<HLSL>& hlsl, const Optional<MSL>& msl, const Optional<GLSL>& glsl = none);

		////////////////////////////////////////////////////////////////
		//
		//	operator |
		//
		////////////////////////////////////////////////////////////////

		/// @brief 指定したシェーダを加えた ShaderGroup を返します。
		/// @param hlsl HLSL
		/// @return 新しい ShaderGroup。同じ言語のシェーダが既にある場合は置き換えます。
		[[nodiscard]]
		ShaderGroup operator |(const HLSL& hlsl) const;

		/// @brief 指定したシェーダを加えた ShaderGroup を返します。
		/// @param msl MSL
		/// @return 新しい ShaderGroup。同じ言語のシェーダが既にある場合は置き換えます。
		[[nodiscard]]
		ShaderGroup operator |(const MSL& msl) const;

		/// @brief 指定したシェーダを加えた ShaderGroup を返します。
		/// @param glsl GLSL
		/// @return 新しい ShaderGroup。同じ言語のシェーダが既にある場合は置き換えます。
		[[nodiscard]]
		ShaderGroup operator |(const GLSL& glsl) const;

		////////////////////////////////////////////////////////////////
		//
		//	operator VertexShader
		//
		////////////////////////////////////////////////////////////////

		[[nodiscard]]
		operator VertexShader() const;

		////////////////////////////////////////////////////////////////
		//
		//	operator PixelShader
		//
		////////////////////////////////////////////////////////////////

		[[nodiscard]]
		operator PixelShader() const;

	private:

		Optional<HLSL> m_hlsl;

		Optional<MSL>  m_msl;

		Optional<GLSL> m_glsl;
	};
}
