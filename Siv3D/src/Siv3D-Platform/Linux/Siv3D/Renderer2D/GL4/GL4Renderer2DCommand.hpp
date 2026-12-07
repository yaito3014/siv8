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
# include <Siv3D/Common.hpp>
# include <Siv3D/Utility.hpp>

namespace s3d
{
	enum class GL4Renderer2DCommandType : uint32
	{
		Null,

		Draw,

		DrawProcedural,

		ColorMul,

		ColorAdd,

		PatternParameters,

		BlendState,

		RasterizerState,

		VSSamplerState0,

		VSSamplerState1,

		VSSamplerState2,

		VSSamplerState3,

		VSSamplerState4,

		VSSamplerState5,

		VSSamplerState6,

		VSSamplerState7,


		PSSamplerState0,

		PSSamplerState1,

		PSSamplerState2,

		PSSamplerState3,

		PSSamplerState4,

		PSSamplerState5,

		PSSamplerState6,

		PSSamplerState7,

		ScissorRect,

		Viewport,

		SDFParams,

		//InternalPSConstants,

		//SetRT,

		SetVS,

		SetPS,

		Transform,

		SetConstantBuffer,

		VSTexture0,

		VSTexture1,

		VSTexture2,

		VSTexture3,

		VSTexture4,

		VSTexture5,

		VSTexture6,

		VSTexture7,

		PSTexture0,

		PSTexture1,

		PSTexture2,

		PSTexture3,

		PSTexture4,

		PSTexture5,

		PSTexture6,

		PSTexture7,

		SIZE_,
	};
	static_assert(FromEnum(GL4Renderer2DCommandType::SIZE_) < 64);

	struct GL4Renderer2DCommand
	{
		GL4Renderer2DCommandType type	: 8 = GL4Renderer2DCommandType::Null;

		uint32 index					: 24 = 0;

		constexpr GL4Renderer2DCommand() = default;

		constexpr GL4Renderer2DCommand(GL4Renderer2DCommandType _type, uint32 _index)
			: type{ _type }
			, index{ _index } {}
	};

	struct GL4DrawCommand
	{
		uint32 indexCount = 0;

		// 16 ビットの相対インデックスが参照する頂点区間の先頭（頂点単位）
		uint32 baseVertex = 0;
	};
}
