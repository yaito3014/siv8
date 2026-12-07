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
# include "String.hpp"

namespace s3d
{
	class VertexShader;
	class PixelShader;
	class ShaderGroup;
	class HLSL;
	class MSL;

	////////////////////////////////////////////////////////////////
	//
	//	GLSL
	//
	////////////////////////////////////////////////////////////////

	/// @brief GLSL シェーダ
	/// @remark GLSL はエントリーポイントを持たず、各シェーダの main() を使用します。uniform ブロックの指定は `VertexShader::GLSL()` / `PixelShader::GLSL()` に従います。
	class GLSL
	{
	public:

		////////////////////////////////////////////////////////////////
		//
		//	(constructor)
		//
		////////////////////////////////////////////////////////////////

		/// @brief デフォルトコンストラクタ
		[[nodiscard]]
		GLSL() = default;

		/// @brief ファイルパスで GLSL を指定します。
		/// @param path GLSL ファイルのパス
		[[nodiscard]]
		explicit GLSL(FilePath path);

		////////////////////////////////////////////////////////////////
		//
		//	operator |
		//
		////////////////////////////////////////////////////////////////

		[[nodiscard]]
		ShaderGroup operator |(const HLSL& hlsl) const;

		[[nodiscard]]
		ShaderGroup operator |(const MSL& msl) const;

		////////////////////////////////////////////////////////////////
		//
		//	operator VertexShader
		//
		////////////////////////////////////////////////////////////////

		/// @brief GLSL から頂点シェーダを作成します。
		[[nodiscard]]
		operator VertexShader() const;

		////////////////////////////////////////////////////////////////
		//
		//	operator PixelShader
		//
		////////////////////////////////////////////////////////////////

		/// @brief GLSL からピクセルシェーダを作成します。
		[[nodiscard]]
		operator PixelShader() const;

		////////////////////////////////////////////////////////////////
		//
		//	FromSource
		//
		////////////////////////////////////////////////////////////////

		/// @brief GLSL ソースコードで GLSL を指定します。
		/// @param source GLSL ソースコード
		/// @return GLSL
		[[nodiscard]]
		static GLSL FromSource(std::string source);

		/// @brief GLSL ソースコードで GLSL を指定します。
		/// @param source GLSL ソースコード
		/// @return GLSL
		[[nodiscard]]
		static GLSL FromSource(StringView source);

	private:

		/// @brief GLSL ファイルのパス
		FilePath m_path;

		/// @brief GLSL ソースコード
		std::string m_source;
	};
}
