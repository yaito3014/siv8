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
# include "IntToString.hpp"

namespace s3d
{
	////////////////////////////////////////////////////////////////
	//
	//	JSONParseErrorReason
	//
	////////////////////////////////////////////////////////////////

	/// @brief JSON の読み込みエラーの詳細 | Details of a JSON read error
	struct JSONParseErrorReason
	{
		/// @brief エラーの内容 | Error message
		String message;

		/// @brief 行番号（1 始まり）。入力の位置に対応しないエラーでは 0 | Line number, starting at 1. 0 if the error has no input position
		size_t line = 0;

		/// @brief 行内の文字位置（1 始まり）。入力の位置に対応しないエラーでは 0 | Character position in the line, starting at 1. 0 if the error has no input position
		size_t character = 0;

		/// @brief エラー情報を文字列に整形します。 | Formats the error details as a string.
		/// @return 整形された文字列 | Formatted string
		[[nodiscard]]
		String format() const
		{
			if (line == 0)
			{
				return message;
			}

			String result = U"line ";
			result.append(ToString(line));
			result.append(U", character ");
			result.append(ToString(character));
			result.append(U": ");
			result.append(message);
			return result;
		}
	};
}
