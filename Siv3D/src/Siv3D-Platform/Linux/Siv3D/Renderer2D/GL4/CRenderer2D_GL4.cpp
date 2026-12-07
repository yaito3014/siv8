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

# include "CRenderer2D_GL4.hpp"
# include <bit>
# include <cstddef>
# include <limits>
# include <Siv3D/ScopeExit.hpp>
# include <Siv3D/Mat3x2.hpp>
# include <Siv3D/Vertex2D.hpp>
# include <Siv3D/LineStyle.hpp>
# include <Siv3D/FloatQuad.hpp>
# include <Siv3D/Pattern/PatternParameters.hpp>
# include <Siv3D/Renderer2D/Vertex2DBuilder.hpp>
# include <Siv3D/Renderer2D/Renderer2DDrawSubmission.hpp>
# include <Siv3D/Error/InternalEngineError.hpp>
# include <Siv3D/EngineShader/IEngineShader.hpp>
# include <Siv3D/Renderer/GL4/CRenderer_GL4.hpp>
# include <Siv3D/Shader/GL4/CShader_GL4.hpp>
# include <Siv3D/Texture/GL4/CTexture_GL4.hpp>
# include <Siv3D/Profiler/IProfiler.hpp>
# include <Siv3D/Engine/Siv3DEngine.hpp>
# include <Siv3D/EngineLog.hpp>

namespace s3d
{
	namespace
	{
		// GL shares texture image units between stages: PS slots use units [0, 8), VS slots [8, 16).
		inline constexpr uint32 VSTextureUnitBase = Graphics::TextureSlotCount;

		[[nodiscard]]
		static GLenum ToGLBlendFactor(const BlendFactor f)
		{
			switch (f)
			{
			case BlendFactor::Zero:						return GL_ZERO;
			case BlendFactor::One:						return GL_ONE;
			case BlendFactor::SourceColor:				return GL_SRC_COLOR;
			case BlendFactor::OneMinusSourceColor:		return GL_ONE_MINUS_SRC_COLOR;
			case BlendFactor::SourceAlpha:				return GL_SRC_ALPHA;
			case BlendFactor::OneMinusSourceAlpha:		return GL_ONE_MINUS_SRC_ALPHA;
			case BlendFactor::DestinationAlpha:			return GL_DST_ALPHA;
			case BlendFactor::OneMinusDestinationAlpha:	return GL_ONE_MINUS_DST_ALPHA;
			case BlendFactor::DestinationColor:			return GL_DST_COLOR;
			case BlendFactor::OneMinusDestinationColor:	return GL_ONE_MINUS_DST_COLOR;
			case BlendFactor::SourceAlphaSaturated:		return GL_SRC_ALPHA_SATURATE;
			case BlendFactor::BlendColor:				return GL_CONSTANT_COLOR;
			case BlendFactor::OneMinusBlendColor:		return GL_ONE_MINUS_CONSTANT_COLOR;
			case BlendFactor::Source1Color:				return GL_SRC1_COLOR;
			case BlendFactor::OneMinusSource1Color:		return GL_ONE_MINUS_SRC1_COLOR;
			case BlendFactor::Source1Alpha:				return GL_SRC1_ALPHA;
			case BlendFactor::OneMinusSource1Alpha:		return GL_ONE_MINUS_SRC1_ALPHA;
			default:									return GL_ONE;
			}
		}

		[[nodiscard]]
		static GLenum ToGLBlendOp(const BlendOperation op)
		{
			switch (op)
			{
			case BlendOperation::Add:				return GL_FUNC_ADD;
			case BlendOperation::Subtract:			return GL_FUNC_SUBTRACT;
			case BlendOperation::ReverseSubtract:	return GL_FUNC_REVERSE_SUBTRACT;
			case BlendOperation::Min:				return GL_MIN;
			case BlendOperation::Max:				return GL_MAX;
			default:								return GL_FUNC_ADD;
			}
		}

		[[nodiscard]]
		static GLint ToGLWrap(const TextureAddressMode m)
		{
			switch (m)
			{
			case TextureAddressMode::Repeat:		return GL_REPEAT;
			case TextureAddressMode::Mirror:		return GL_MIRRORED_REPEAT;
			case TextureAddressMode::Clamp:			return GL_CLAMP_TO_EDGE;
			case TextureAddressMode::BorderColor:	return GL_CLAMP_TO_BORDER;
			case TextureAddressMode::MirrorClamp:	return GL_CLAMP_TO_EDGE; // GL_MIRROR_CLAMP_TO_EDGE is 4.4+
			default:								return GL_CLAMP_TO_EDGE;
			}
		}

		[[nodiscard]]
		static GLint ToGLMagFilter(const TextureFilter f)
		{
			return ((f == TextureFilter::Nearest) ? GL_NEAREST : GL_LINEAR);
		}

		// Textures cap GL_TEXTURE_MAX_LEVEL at their real mip count, so a mipmapped
		// min filter is valid for single-level textures too.
		[[nodiscard]]
		static GLint ToGLMinFilter(const TextureFilter minFilter, const TextureFilter mipFilter)
		{
			if (minFilter == TextureFilter::Nearest)
			{
				return ((mipFilter == TextureFilter::Nearest) ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_LINEAR);
			}
			else
			{
				return ((mipFilter == TextureFilter::Nearest) ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR);
			}
		}

		[[nodiscard]]
		static std::array<GLfloat, 4> ToGLBorderColor(const SamplerBorderColor borderColor) noexcept
		{
			switch (borderColor)
			{
			case SamplerBorderColor::OpaqueBlack:	return{ 0.0f, 0.0f, 0.0f, 1.0f };
			case SamplerBorderColor::OpaqueWhite:	return{ 1.0f, 1.0f, 1.0f, 1.0f };
			default:								return{ 0.0f, 0.0f, 0.0f, 0.0f };
			}
		}

		// Offscreen targets store row 0 at the top, like D3D11/Metal, so scene y maps to window y unflipped.
		[[nodiscard]]
		static constexpr Mat3x2 ScreenTopDown(const float width, const float height) noexcept
		{
			return{ (2.0f / width), 0.0f,
					0.0f, (2.0f / height),
					-1.0f, -1.0f };
		}

		static void ApplyBlendState(const BlendState& state, const uint32 colorCount, const uint8 colorWriteMask)
		{
			if (state.enabled)
			{
				::glEnable(GL_BLEND);
			}
			else
			{
				::glDisable(GL_BLEND);
			}

			::glBlendFuncSeparate(ToGLBlendFactor(state.sourceRGB), ToGLBlendFactor(state.destinationRGB),
				ToGLBlendFactor(state.sourceAlpha), ToGLBlendFactor(state.destinationAlpha));
			::glBlendEquationSeparate(ToGLBlendOp(state.rgbOperation), ToGLBlendOp(state.alphaOperation));

			for (uint32 i = 0; i < colorCount; ++i)
			{
				const bool write = ((colorWriteMask >> i) & 1);
				::glColorMaski(i, (write && state.writeR), (write && state.writeG), (write && state.writeB), (write && state.writeA));
			}

			if (state.alphaToCoverageEnabled)
			{
				::glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
			}
			else
			{
				::glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
			}
		}

		static void ApplyRasterizerState(const RasterizerState& state)
		{
			switch (state.cullMode)
			{
			case CullMode::None:
				::glDisable(GL_CULL_FACE);
				break;
			case CullMode::Front:
				::glEnable(GL_CULL_FACE);
				::glCullFace(GL_FRONT);
				break;
			case CullMode::Back:
				::glEnable(GL_CULL_FACE);
				::glCullFace(GL_BACK);
				break;
			}

			::glPolygonMode(GL_FRONT_AND_BACK, ((state.triangleFillMode == TriangleFillMode::Wireframe) ? GL_LINE : GL_FILL));
		}

		static void BindTexture(const uint32 unit, const GLuint texture)
		{
			::glActiveTexture(GL_TEXTURE0 + unit);
			::glBindTexture(GL_TEXTURE_2D, texture);
		}
	}

	struct CommandState
	{
		Mat3x3 transform = Mat3x3::Identity();

		Mat3x2 screenMat = Mat3x2::Identity();

		uint32 startIndexLocation = 0;
	};

	////////////////////////////////////////////////////////////////
	//
	//	(destructor)
	//
	////////////////////////////////////////////////////////////////

	CRenderer2D_GL4::~CRenderer2D_GL4()
	{
		LOG_SCOPED_DEBUG("CRenderer2D_GL4::~CRenderer2D_GL4()");

		for (auto& [key, sampler] : m_samplerCache)
		{
			::glDeleteSamplers(1, &sampler);
		}

		if (m_renderTargetFramebuffer)
		{
			::glDeleteFramebuffers(1, &m_renderTargetFramebuffer);
		}

		if (m_ibo)
		{
			::glDeleteBuffers(1, &m_ibo);
		}

		if (m_vbo)
		{
			::glDeleteBuffers(1, &m_vbo);
		}

		if (m_emptyVAO)
		{
			::glDeleteVertexArrays(1, &m_emptyVAO);
		}

		if (m_vao)
		{
			::glDeleteVertexArrays(1, &m_vao);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	init
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::init()
	{
		LOG_SCOPED_DEBUG("CRenderer2D_GL4::init()");

		// 各種ポインタを保存
		{
			m_pRenderer	= static_cast<CRenderer_GL4*>(SIV3D_ENGINE(Renderer));
			m_pShader	= static_cast<CShader_GL4*>(SIV3D_ENGINE(Shader));
			m_pTexture	= static_cast<CTexture_GL4*>(SIV3D_ENGINE(Texture));
		}

		m_engineShader.init(*SIV3D_ENGINE(EngineShader));

		::glGenVertexArrays(1, &m_vao);
		::glBindVertexArray(m_vao);

		::glGenBuffers(1, &m_vbo);
		::glBindBuffer(GL_ARRAY_BUFFER, m_vbo);

		::glGenBuffers(1, &m_ibo);
		::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ibo);

		::glEnableVertexAttribArray(0);
		::glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), reinterpret_cast<void*>(offsetof(Vertex2D, pos)));
		::glEnableVertexAttribArray(1);
		::glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), reinterpret_cast<void*>(offsetof(Vertex2D, tex)));
		::glEnableVertexAttribArray(2);
		::glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), reinterpret_cast<void*>(offsetof(Vertex2D, color)));

		::glGenVertexArrays(1, &m_emptyVAO);
		::glBindVertexArray(0);

		::glGenFramebuffers(1, &m_renderTargetFramebuffer);

		if (HasGLExtension("GL_ARB_texture_filter_anisotropic") || HasGLExtension("GL_EXT_texture_filter_anisotropic"))
		{
			::glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &m_maxAnisotropy);
		}

		m_shadowTexture = CreateShadowTexture();
	}

	////////////////////////////////////////////////////////////////
	//
	//	addProceduralVertices
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addProceduralVertices(const uint32 vertexCount)
	{
		Renderer2DDrawSubmission::SubmitProcedural(m_commandManager, m_engineShader, m_currentCustomShader, vertexCount);
	}

	////////////////////////////////////////////////////////////////
	//
	//	addLine
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addLine(const LineCap startCap, const LineCap endCap, const Float2& start, const Float2& end, float thickness, const Float4(&colors)[2])
	{
		if (const auto indexCount = Vertex2DBuilder::BuildLine(std::bind_front(&CRenderer2D_GL4::createBuffer, this), startCap, endCap, start, end, thickness, colors, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addLine(const LineStyle& style, const Float2& start, const Float2& end, float thickness, const Float4(&colors)[2])
	{
		if (const auto indexCount = Vertex2DBuilder::BuildLine(std::bind_front(&CRenderer2D_GL4::createBuffer, this), style, start, end, thickness, colors, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitStyledLine(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, style);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRoundDot
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRoundDot(const Float2& start, const Float2& end, const float thickness, const Float2& uRange, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundDot(std::bind_front(&CRenderer2D_GL4::createBuffer, this), start, end, thickness, uRange, color))
		{
			Renderer2DDrawSubmission::SubmitStyledLine(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, LineStyle::RoundDotFlat);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addArrow
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addArrow(LineCap startCap, const Float2& start, const Float2& end, float thickness, const Float2& headSize, const Float4(&colors)[2])
	{
		if (const auto indexCount = Vertex2DBuilder::BuildArrow(std::bind_front(&CRenderer2D_GL4::createBuffer, this), startCap, start, end, thickness, headSize, colors, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addTriangle
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addTriangle(const Float2(&points)[3], const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildTriangle(std::bind_front(&CRenderer2D_GL4::createBuffer, this), points, color))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addTriangle(const Float2(&points)[3], const Float4(&colors)[3])
	{
		if (const auto indexCount = Vertex2DBuilder::BuildTriangle(std::bind_front(&CRenderer2D_GL4::createBuffer, this), points, colors))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addTriangle(const Float2(&points)[3], const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildTriangle(std::bind_front(&CRenderer2D_GL4::createBuffer, this), points, pattern.primaryColor))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRect
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRect(const FloatRect& rect, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRect(std::bind_front(&CRenderer2D_GL4::createBuffer, this), rect, color))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addRect(const FloatRect& rect, const Float4(&colors)[4])
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRect(std::bind_front(&CRenderer2D_GL4::createBuffer, this), rect, colors))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addRect(const FloatRect& rect, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRect(std::bind_front(&CRenderer2D_GL4::createBuffer, this), rect, pattern.primaryColor))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRectFrame
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRectFrame(const FloatRect& innerRect, const float thickness, const Float4& color0, const Float4& color1, const ColorFillDirection colorType)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRectFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), innerRect, thickness, colorType, color0, color1))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addRectFrame(const FloatRect& innerRect, const float thickness, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRectFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), innerRect, thickness, ColorFillDirection::InOut, pattern.primaryColor, pattern.primaryColor))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRectDashedFrame
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRectDashedFrame(const FloatRect& innerRect, const float offset, const float thickness, const float dashRatio, const uint32 dashCount, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRectDashedFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), innerRect, offset, thickness, dashRatio, dashCount, color))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addQuad
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addQuad(const FloatQuad& quad, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildQuad(std::bind_front(&CRenderer2D_GL4::createBuffer, this), quad, color))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addQuad(const FloatQuad& quad, const Float4(&colors)[4])
	{
		if (const auto indexCount = Vertex2DBuilder::BuildQuad(std::bind_front(&CRenderer2D_GL4::createBuffer, this), quad, colors))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addQuad(const FloatQuad& quad, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildQuad(std::bind_front(&CRenderer2D_GL4::createBuffer, this), quad, pattern.primaryColor))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addCircle
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addCircle(const Float2& center, const float r, const Float4& color0, const Float4& color1, const ColorFillDirection colorType)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircle(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, r, colorType, color0, color1, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addCircle(const Float2& center, const float r, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircle(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, r, ColorFillDirection::InOut, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addCircleFrame
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addCircleFrame(const Float2& center, const float rInner, const float thickness, const Float4& innerColor, const Float4& outerColor)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, rInner, thickness, innerColor, outerColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addCircleFrame(const Float2& center, const float rInner, const float thickness, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, rInner, thickness, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addCircleDashedFrame
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addCircleDashedFrame(const Float2& center, const float rInner, const float startAngle, const float thickness, const float dashRatio, const uint32 dashCount, const Float4& innerColor, const Float4& outerColor)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleDashedFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, rInner, startAngle, thickness, dashRatio, dashCount, innerColor, outerColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addCirclePie
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addCirclePie(const Float2& center, const float r, const float startAngle, const float angle, const Float4& innerColor, const Float4& outerColor)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCirclePie(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, r, startAngle, angle, innerColor, outerColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addCirclePie(const Float2& center, const float r, const float startAngle, const float angle, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCirclePie(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, r, startAngle, angle, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addCircleArc
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addCircleArc(const LineCap lineCap, const Float2& center, const float rInner, const float startAngle, const float angle, const float thickness, const Float4& color0, const Float4& color1, ColorFillDirection colorType)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleArc(std::bind_front(&CRenderer2D_GL4::createBuffer, this), lineCap, center, rInner, startAngle, angle, thickness, colorType, color0, color1, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addCircleArc(const LineCap lineCap, const Float2& center, const float rInner, const float startAngle, const float angle, const float thickness, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleArc(std::bind_front(&CRenderer2D_GL4::createBuffer, this), lineCap, center, rInner, startAngle, angle, thickness, ColorFillDirection::InOut, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	void CRenderer2D_GL4::addCircleArc(const LineCap startCap, const LineCap endCap, const Float2& center, const float rInner, const float startAngle, const float angle, const float thickness, const Float4& color0, const Float4& color1, ColorFillDirection colorType)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleArc(std::bind_front(&CRenderer2D_GL4::createBuffer, this), startCap, endCap, center, rInner, startAngle, angle, thickness, colorType, color0, color1, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addCircleArc(const LineCap startCap, const LineCap endCap, const Float2& center, const float rInner, const float startAngle, const float angle, const float thickness, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleArc(std::bind_front(&CRenderer2D_GL4::createBuffer, this), startCap, endCap, center, rInner, startAngle, angle, thickness, ColorFillDirection::InOut, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addCircleTrimmedArc
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addCircleTrimmedArc(const Float2& center, const float rInner, const float rOuter, const double startAngle, const double angle, const double trim, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleTrimmedArc(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, rInner, rOuter, startAngle, angle, trim, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addCircleSegment
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addCircleSegment(const Float2& center, const float r, const float startAngle, const float angle, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleSegment(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, r, startAngle, angle, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addCircleSegment(const Float2& center, const float r, const float startAngle, const float angle, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleSegment(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, r, startAngle, angle, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addCircleCrescent
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addCircleCrescent(const Circle& circle, const double openingAngle, const double width, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleCrescent(std::bind_front(&CRenderer2D_GL4::createBuffer, this),
			circle, openingAngle, width, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addCircleTeardrop
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addCircleTeardrop(const Circle& circle, const Vec2& tip, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleTeardrop(std::bind_front(&CRenderer2D_GL4::createBuffer, this),
			circle, tip, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addEllipse
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addEllipse(const Float2& center, const float a, const float b, const Float4& color0, const Float4& color1, const ColorFillDirection colorType)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipse(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, colorType, color0, color1, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addEllipse(const Float2& center, const float a, const float b, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipse(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, ColorFillDirection::InOut, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addEllipseFrame
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addEllipseFrame(const Float2& center, const float a, const float b, const float innerThickness, const float outerThickness, const Float4& innerColor, const Float4& outerColor)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipseFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, innerThickness, outerThickness, innerColor, outerColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addEllipseFrame(const Float2& center, const float a, const float b, const float innerThickness, const float outerThickness, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipseFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, innerThickness, outerThickness, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addEllipseDashedFrame
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addEllipseDashedFrame(const Float2& center, const float a, const float b, const float innerThickness, const float outerThickness, const float offset, const float dashRatio, const uint32 dashCount, const Float4& innerColor, const Float4& outerColor)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipseDashedFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, innerThickness, outerThickness, offset, dashRatio, dashCount, innerColor, outerColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addEllipseRotated
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addEllipseRotated(const Float2& center, const float a, const float b, const float rotation, const Float4& color0, const Float4& color1, const ColorFillDirection colorType)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipseRotated(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, rotation, colorType, color0, color1, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addEllipseRotated(const Float2& center, const float a, const float b, const float rotation, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipseRotated(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, rotation, ColorFillDirection::InOut, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addEllipseFrameRotated
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addEllipseFrameRotated(const Float2& center, const float a, const float b, const float rotation, const float innerThickness, const float outerThickness, const Float4& innerColor, const Float4& outerColor)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipseFrameRotated(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, rotation, innerThickness, outerThickness, innerColor, outerColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addEllipseFrameRotated(const Float2& center, const float a, const float b, const float rotation, const float innerThickness, const float outerThickness, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipseFrameRotated(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, rotation, innerThickness, outerThickness, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addEllipsePie
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addEllipsePie(const Float2& center, const float a, const float b, const float startAngle, const float angle, const Float4& innerColor, const Float4& outerColor)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipsePie(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, startAngle, angle, innerColor, outerColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addEllipsePie(const Float2& center, const float a, const float b, const float startAngle, const float angle, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipsePie(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, startAngle, angle, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addEllipseArc
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addEllipseArc(const LineCap startCap, const LineCap endCap, const Float2& center, const float a, const float b, const float startAngle, const float angle, const float innerThickness, const float outerThickness, const Float4& color0, const Float4& color1, const ColorFillDirection colorType)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipseArc(std::bind_front(&CRenderer2D_GL4::createBuffer, this), startCap, endCap, center, a, b, startAngle, angle, innerThickness, outerThickness, colorType, color0, color1, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addEllipseArc(const LineCap startCap, const LineCap endCap, const Float2& center, const float a, const float b, const float startAngle, const float angle, const float innerThickness, const float outerThickness, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildEllipseArc(std::bind_front(&CRenderer2D_GL4::createBuffer, this), startCap, endCap, center, a, b, startAngle, angle, innerThickness, outerThickness, ColorFillDirection::InOut, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addArcStyled
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addArcStyled(const LineStyle& style, const Float2& center, const float a, const float b,
		const float startAngle, const float angle, const float innerThickness, const float outerThickness, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildArcStyled(std::bind_front(&CRenderer2D_GL4::createBuffer, this),
			style, center, a, b, startAngle, angle, innerThickness, outerThickness, color, m_commandManager.getCurrentRasterScaling()))
		{
			if (style.type == LinePattern::RoundDot)
				Renderer2DDrawSubmission::SubmitStyledLine(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, LineStyle::RoundDotFlat);
			else Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addSuperEllipse
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addSuperEllipse(const Float2& center, const float a, const float b, const float n, const Float4& color0, const Float4& color1, const ColorFillDirection colorType)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildSuperEllipse(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, n, colorType, color0, color1, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addSuperEllipse(const Float2& center, const float a, const float b, const float n, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildSuperEllipse(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, a, b, n, ColorFillDirection::InOut, pattern.primaryColor, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRoundRect
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRoundRect(const FloatRect& rect, const float r, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRect(std::bind_front(&CRenderer2D_GL4::createBuffer, this), rect, r, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addRoundRect(const FloatRect& rect, const float r, const Float4& color0, const Float4& color1, const ColorFillDirection colorType)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRect(std::bind_front(&CRenderer2D_GL4::createBuffer, this), rect, r, colorType, color0, color1, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addRoundRect(const FloatRect& rect, const float r, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRect(std::bind_front(&CRenderer2D_GL4::createBuffer, this), rect, r, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	void CRenderer2D_GL4::addRoundRect(const FloatRect& rect, const std::array<float, 4>& radii, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRect(std::bind_front(&CRenderer2D_GL4::createBuffer, this), rect, radii, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRoundRectFrame
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRoundRectFrame(const FloatRect& innerRect, const float innerR, const FloatRect& outerRect, const float outerR, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRectFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this),
			innerRect, innerR, outerRect, outerR, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addRoundRectFrame(const FloatRect& innerRect, const float innerR, const FloatRect& outerRect, const float outerR, const Float4& color0, const Float4& color1, const ColorFillDirection colorType)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRectFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this),
			innerRect, innerR, outerRect, outerR, colorType, color0, color1, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addRoundRectFrame(const FloatRect& innerRect, const float innerR, const FloatRect& outerRect, const float outerR, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRectFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this),
			innerRect, innerR, outerRect, outerR, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	void CRenderer2D_GL4::addRoundRectFrame(const FloatRect& innerRect, const std::array<float, 4>& innerRadii, const FloatRect& outerRect, const std::array<float, 4>& outerRadii, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRectFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this),
			innerRect, innerRadii, outerRect, outerRadii, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRoundRectFrameStyled
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRoundRectFrameStyled(const LineStyle& style, const FloatRect& innerRect, const float innerR,
		const FloatRect& outerRect, const float outerR, const float thickness, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRectFrameStyled(std::bind_front(&CRenderer2D_GL4::createBuffer, this),
			style, innerRect, innerR, outerRect, outerR, thickness, color, m_commandManager.getCurrentRasterScaling()))
		{
			if (style.type == LinePattern::RoundDot)
				Renderer2DDrawSubmission::SubmitStyledLine(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, LineStyle::RoundDotFlat);
			else Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRoundRectDashedFrame
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRoundRectDashedFrame(const FloatRect& innerRect, const float innerR, const FloatRect& outerRect, const float outerR, const float offset, const float dashRatio, const uint32 dashCount, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRectDashedFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this),
			innerRect, innerR, outerRect, outerR, offset, dashRatio, dashCount, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRoundRectBalloon
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRoundRectBalloon(const detail::RoundRectBalloon::Placement& balloon, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRectBalloon(std::bind_front(&CRenderer2D_GL4::createBuffer, this), balloon, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRoundRectBalloonFrame
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRoundRectBalloonFrame(const detail::RoundRectBalloon::Placement& balloon, const float thickness, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRectBalloonFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), balloon, thickness, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addPolygon
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addPolygon(const std::span<const Float2> vertices, const std::span<const TriangleIndex> triangleIndices, const Optional<Float2>& offset, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildPolygon(std::bind_front(&CRenderer2D_GL4::createBuffer, this), vertices, triangleIndices, offset, color))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addPolygon(const std::span<const Float2> vertices, const std::span<const TriangleIndex> triangleIndices, const Optional<Float2>& offset, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildPolygon(std::bind_front(&CRenderer2D_GL4::createBuffer, this), vertices, triangleIndices, offset, pattern.primaryColor))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	void CRenderer2D_GL4::addPolygon(const std::span<const Float2> vertices, const std::span<const Vertex2D::IndexType> indices, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildPolygon(std::bind_front(&CRenderer2D_GL4::createBuffer, this), vertices, indices, color))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addPolygon(const std::span<const Float2> vertices, const std::span<const Vertex2D::IndexType> indices, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildPolygon(std::bind_front(&CRenderer2D_GL4::createBuffer, this), vertices, indices, pattern.primaryColor))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addPolygonTransformed
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addPolygonTransformed(const std::span<const Float2> vertices, const std::span<const TriangleIndex> triangleIndices, const float s, const float c, const Float2& offset, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildPolygonTransformed(std::bind_front(&CRenderer2D_GL4::createBuffer, this), vertices, triangleIndices, s, c, offset, color))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addPolygonTransformed(const std::span<const Float2> vertices, const std::span<const TriangleIndex> triangleIndices, const float s, const float c, const Float2& offset, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildPolygonTransformed(std::bind_front(&CRenderer2D_GL4::createBuffer, this), vertices, triangleIndices, s, c, offset, pattern.primaryColor))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addShape2DFrame
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addShape2DFrame(const std::span<const Float2> vertices, const Optional<Float2>& offset, const float thickness, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildShape2DFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), vertices, offset, thickness, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addShape2DFrame(const std::span<const Float2> vertices, const Optional<Float2>& offset, const float thickness, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildShape2DFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), vertices, offset, thickness, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	tryAddSmallConvexFrame
	//
	////////////////////////////////////////////////////////////////

	bool CRenderer2D_GL4::tryAddSmallConvexFrame(const std::span<const Vec2> points, const JoinStyle joinStyle, const double innerThickness, const double outerThickness, const Float4& color)
	{
		const auto result = Vertex2DBuilder::TryBuildSmallConvexFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), points, joinStyle, innerThickness, outerThickness, color, m_commandManager.getCurrentRasterScaling());
		if (not result) return false;
		if (const auto indexCount = *result)
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
		return true;
	}

	bool CRenderer2D_GL4::tryAddSmallConvexFrame(const std::span<const Vec2> points, const JoinStyle joinStyle, const double innerThickness, const double outerThickness, const PatternParameters& pattern)
	{
		const auto result = Vertex2DBuilder::TryBuildSmallConvexFrame(std::bind_front(&CRenderer2D_GL4::createBuffer, this), points, joinStyle, innerThickness, outerThickness, pattern.primaryColor, m_commandManager.getCurrentRasterScaling());
		if (not result) return false;
		if (const auto indexCount = *result)
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
		return true;
	}

	////////////////////////////////////////////////////////////////
	//
	//	addLineString
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addLineString(const LineCap startCap, const LineCap endCap, const std::span<const Vec2> points, const Optional<Float2>& offset, const float thickness, const bool inner, const CloseRing closeRing, const Float4& color)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildLineString(std::bind_front(&CRenderer2D_GL4::createBuffer, this), startCap, endCap, points, offset, thickness, inner, closeRing, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addLineString(const LineCap startCap, const LineCap endCap, const std::span<const Vec2> points, const Optional<Float2>& offset, const float thickness, const bool inner, const Float4& colorStart, const Float4& colorEnd)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildLineString(std::bind_front(&CRenderer2D_GL4::createBuffer, this), startCap, endCap, points, offset, thickness, inner, colorStart, colorEnd, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addLineString(const LineCap startCap, const LineCap endCap, const std::span<const Vec2> points, const Optional<Float2>& offset, const float thickness, const bool inner, const CloseRing closeRing, const PatternParameters& pattern)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildLineString(std::bind_front(&CRenderer2D_GL4::createBuffer, this), startCap, endCap, points, offset, thickness, inner, closeRing, pattern.primaryColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitPattern(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, pattern);
		}
	}

	void CRenderer2D_GL4::addLineString(const LineCap startCap, const LineCap endCap, const std::span<const Vec2> points, const Optional<Float2>& offset, const float thickness, const bool inner, const CloseRing closeRing, const std::span<const ColorF> colors)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildLineString(std::bind_front(&CRenderer2D_GL4::createBuffer, this), startCap, endCap, points, offset, thickness, inner, closeRing, colors, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addLineStringArrow
	//
	////////////////////////////////////////////////////////////////

	bool CRenderer2D_GL4::addLineStringArrow(const LineCap startCap, const std::span<const Vec2> points,
		const Float2& tip, const float thickness, const float headWidth, const Float4& color)
	{
		const auto count = Vertex2DBuilder::BuildLineStringArrow(std::bind_front(&CRenderer2D_GL4::createBuffer, this),
			startCap, points, tip, thickness, headWidth, color, m_commandManager.getCurrentRasterScaling());
		if (not count) return false;
		if (*count) Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, *count);
		return true;
	}

	////////////////////////////////////////////////////////////////
	//
	//	addLineStringDoubleHeadedArrow
	//
	////////////////////////////////////////////////////////////////

	bool CRenderer2D_GL4::addLineStringDoubleHeadedArrow(const std::span<const Vec2> points, const Float2& startTip,
		const Float2& endTip, const float thickness, const float startHeadWidth, const float endHeadWidth, const Float4& color)
	{
		const auto count = Vertex2DBuilder::BuildLineStringDoubleHeadedArrow(std::bind_front(&CRenderer2D_GL4::createBuffer, this),
			points, startTip, endTip, thickness, startHeadWidth, endHeadWidth, color, m_commandManager.getCurrentRasterScaling());
		if (not count) return false;
		if (*count) Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, *count);
		return true;
	}

	////////////////////////////////////////////////////////////////
	//
	//	addTexturedQuad
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addTexturedQuad(const Texture& texture, const FloatQuad& quad, const FloatRect& uv, const Float4& color)
	{
		checkRenderTargetFeedback(texture);
		if (const auto indexCount = Vertex2DBuilder::BuildTexturedQuad(std::bind_front(&CRenderer2D_GL4::createBuffer, this), quad, uv, color))
		{
			Renderer2DDrawSubmission::SubmitTexture(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, texture);
		}
	}

	void CRenderer2D_GL4::addTexturedQuad(const Texture& texture, const FloatQuad& quad, const FloatRect& uv, const Float4(&colors)[4])
	{
		checkRenderTargetFeedback(texture);
		if (const auto indexCount = Vertex2DBuilder::BuildTexturedQuad(std::bind_front(&CRenderer2D_GL4::createBuffer, this), quad, uv, colors))
		{
			Renderer2DDrawSubmission::SubmitTexture(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, texture);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addTexturedCircle
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addTexturedCircle(const Texture& texture, const Circle& circle, const FloatRect& uv, const Float4& color)
	{
		checkRenderTargetFeedback(texture);
		if (const auto indexCount = Vertex2DBuilder::BuildTexturedCircle(std::bind_front(&CRenderer2D_GL4::createBuffer, this), circle, uv, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitTexture(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, texture);
		}
	}

	void CRenderer2D_GL4::addTexturedCircle(const Texture& texture, const Circle& circle, const FloatRect& uv, const Float4& color0, const Float4& color1, const ColorFillDirection colorType)
	{
		checkRenderTargetFeedback(texture);
		if (const auto indexCount = Vertex2DBuilder::BuildTexturedCircle(std::bind_front(&CRenderer2D_GL4::createBuffer, this), circle, uv, colorType, color0, color1, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitTexture(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, texture);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addTexturedCirclePie
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addTexturedCirclePie(const Texture& texture, const Float2& center, const float r, const float startAngle, const float angle, const FloatRect& uv, const Float4& innerColor, const Float4& outerColor)
	{
		checkRenderTargetFeedback(texture);
		if (const auto indexCount = Vertex2DBuilder::BuildTexturedCirclePie(std::bind_front(&CRenderer2D_GL4::createBuffer, this), center, r, startAngle, angle, uv, innerColor, outerColor, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitTexture(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, texture);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addTexturedRoundRect
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addTexturedRoundRect(const Texture& texture, const FloatRect& rect, const float w, const float h, const float r, const FloatRect& uvRect, const Float4& color)
	{
		checkRenderTargetFeedback(texture);
		if (const auto indexCount = Vertex2DBuilder::BuildTexturedRoundRect(std::bind_front(&CRenderer2D_GL4::createBuffer, this), rect, w, h, r, uvRect, color, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitTexture(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, texture);
		}
	}

	void CRenderer2D_GL4::addTexturedRoundRect(const Texture& texture, const FloatRect& rect, const float w, const float h, const float r, const FloatRect& uvRect, const Float4& color0, const Float4& color1, const ColorFillDirection colorType)
	{
		checkRenderTargetFeedback(texture);
		if (const auto indexCount = Vertex2DBuilder::BuildTexturedRoundRect(std::bind_front(&CRenderer2D_GL4::createBuffer, this), rect, w, h, r, uvRect, colorType, color0, color1, m_commandManager.getCurrentRasterScaling()))
		{
			Renderer2DDrawSubmission::SubmitTexture(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, texture);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRectShadow
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRectShadow(const FloatRect& rect, const float blur, const Float4& color, const bool fill)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRectShadow(std::bind_front(&CRenderer2D_GL4::createBuffer, this), rect, blur, color, fill))
		{
			Renderer2DDrawSubmission::SubmitTextureFrom(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, [this]() -> const Texture& { return getShadowTexture(); });
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addCircleShadow
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addCircleShadow(const Circle& circle, const float blur, const Float4& color, const bool fill)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildCircleShadow(std::bind_front(&CRenderer2D_GL4::createBuffer, this), circle, blur, color, m_commandManager.getCurrentRasterScaling(), fill))
		{
			Renderer2DDrawSubmission::SubmitTextureFrom(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, [this]() -> const Texture& { return getShadowTexture(); });
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addRoundRectShadow
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addRoundRectShadow(const RoundRect& roundRect, const float blur, const Float4& color, const bool fill)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildRoundRectShadow(std::bind_front(&CRenderer2D_GL4::createBuffer, this), roundRect, blur, color, m_commandManager.getCurrentRasterScaling(), fill))
		{
			Renderer2DDrawSubmission::SubmitTextureFrom(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, [this]() -> const Texture& { return getShadowTexture(); });
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	addMesh2D
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::addMesh2D(const std::span<const Vertex2D> vertices, const std::span<const TriangleIndex> indices, const Optional<Float2>& offset)
	{
		if (const auto indexCount = Vertex2DBuilder::BuildMesh2D(std::bind_front(&CRenderer2D_GL4::createBuffer, this), vertices, indices, offset))
		{
			Renderer2DDrawSubmission::SubmitShape(m_commandManager, m_engineShader, m_currentCustomShader, indexCount);
		}
	}

	void CRenderer2D_GL4::addMesh2D(const Texture& texture, const std::span<const Vertex2D> vertices, const std::span<const TriangleIndex> indices, const Optional<Float2>& offset)
	{
		checkRenderTargetFeedback(texture);
		if (const auto indexCount = Vertex2DBuilder::BuildMesh2D(std::bind_front(&CRenderer2D_GL4::createBuffer, this), vertices, indices, offset))
		{
			Renderer2DDrawSubmission::SubmitTexture(m_commandManager, m_engineShader, m_currentCustomShader, indexCount, texture);
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	setConstantBuffer
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::setConstantBuffer(const ShaderStage stage, const uint32 slot, const void* data, const size_t size)
	{
		m_commandManager.pushConstantBuffer(stage, slot, data, size);
	}

	////////////////////////////////////////////////////////////////
	//
	//	beginConstantBufferScope, endConstantBufferScope
	//
	////////////////////////////////////////////////////////////////

	uint32 CRenderer2D_GL4::beginConstantBufferScope(const ShaderStage stage, const uint32 slot, const void* data, const size_t size, const size_t capacity)
	{
		return m_commandManager.beginConstantBufferScope(stage, slot, data, size, capacity);
	}

	void CRenderer2D_GL4::endConstantBufferScope(const ShaderStage stage, const uint32 slot, const uint32 previous)
	{
		m_commandManager.endConstantBufferScope(stage, slot, previous);
	}

	////////////////////////////////////////////////////////////////
	//
	//	flush
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::flush()
	{
		ScopeExit cleanUp = [this]()
		{
			m_vertices.clear();
			m_indices.clear();
			m_batchBaseVertex = 0;
			m_commandManager.reset();
			// 次の実行でもカスタムシェーダを適用する。論理設定は変更しない。
			if (m_currentCustomShader.vs)
			{
				m_commandManager.pushCustomVS(*m_currentCustomShader.vs);
			}
			if (m_currentCustomShader.ps)
			{
				m_commandManager.pushCustomPS(*m_currentCustomShader.ps);
			}
		};

		struct Stat
		{
			uint32 drawCalls = 0;
			uint32 triangleCount = 0;
		} stat;

		m_commandManager.flush();

		if (not m_commandManager.hasDraws())
		{
			return;
		}

		::glBindVertexArray(m_vao);
		::glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
		::glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_vertices.size_bytes()), m_vertices.data(), GL_STREAM_DRAW);
		::glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_indices.size_bytes()), m_indices.data(), GL_STREAM_DRAW);

		const Size currentRenderTargetSize = m_renderTargets ? m_renderTargets.size() : m_pRenderer->getSceneBufferSize();
		const uint32 colorCount = m_renderTargets ? m_renderTargets.count : 1;
		const Float2 sceneScale = m_commandManager.getSceneScale();

		if (m_renderTargets)
		{
			bindRenderTargets();
		}
		else
		{
			m_pRenderer->bindSceneFramebuffer();
		}

		// Other GL users (texture operations, scene presentation) leave arbitrary state behind.
		::glUseProgram(0);
		::glBindProgramPipeline(m_pShader->getPipeline());
		m_pShader->setConstantBufferVS(0, m_vsConstants._base());
		m_pShader->setConstantBufferPS(0, m_psConstants._base());
		m_pShader->setConstantBufferPS(1, m_psEffectConstants._base());
		::glEnable(GL_SCISSOR_TEST);
		::glEnable(GL_FRAMEBUFFER_SRGB);
		::glViewport(0, 0, currentRenderTargetSize.x, currentRenderTargetSize.y);

		CommandState commandState;
		commandState.screenMat = ScreenTopDown(static_cast<float>(currentRenderTargetSize.x), static_cast<float>(currentRenderTargetSize.y));
		BlendState currentBlend = BlendState::Default2D;
		uint8 colorWriteMask = 1;

		for (const auto& command : m_commandManager.getCommands())
		{
			switch (command.type)
			{
			case GL4Renderer2DCommandType::Null:
				{
					break;
				}
			case GL4Renderer2DCommandType::Draw:
				{
					m_vsConstants._update_if_dirty();
					m_psConstants._update_if_dirty();
					m_psEffectConstants._update_if_dirty();

					const GL4DrawCommand& draw = m_commandManager.getDraw(command.index);
					const uint32 indexCount = draw.indexCount;

					::glDrawElementsBaseVertex(GL_TRIANGLES, static_cast<GLsizei>(indexCount), GL_UNSIGNED_SHORT,
						reinterpret_cast<void*>(static_cast<uintptr_t>(commandState.startIndexLocation) * sizeof(Vertex2D::IndexType)),
						static_cast<GLint>(draw.baseVertex));
					commandState.startIndexLocation += indexCount;

					++stat.drawCalls;
					stat.triangleCount += (indexCount / 3);
					break;
				}
			case GL4Renderer2DCommandType::DrawProcedural:
				{
					m_vsConstants._update_if_dirty();
					m_psConstants._update_if_dirty();
					m_psEffectConstants._update_if_dirty();

					const uint32 vertexCount = m_commandManager.getProceduralDraw(command.index);
					::glBindVertexArray(m_emptyVAO);
					::glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertexCount));
					::glBindVertexArray(m_vao);

					++stat.drawCalls;
					stat.triangleCount += (vertexCount / 3);
					break;
				}
			case GL4Renderer2DCommandType::SetConstantBuffer:
				{
					const auto& buffers = m_commandManager.getConstantBuffers();
					const auto& cb = buffers.get(command.index);
					applyConstantBuffer(cb, buffers.data(cb));
					break;
				}
			case GL4Renderer2DCommandType::ColorMul:
				{
					const Float4 colorMul = m_commandManager.getColorMul(command.index);
					m_vsConstants->colorMul = colorMul;
					m_psConstants->patternBackgroundColorMul = colorMul;
					break;
				}
			case GL4Renderer2DCommandType::ColorAdd:
				{
					const Float3 colorAdd = m_commandManager.getColorAdd(command.index);
					m_psConstants->colorAdd.set(colorAdd, 0.0f);
					break;
				}
			case GL4Renderer2DCommandType::PatternParameters:
				{
					m_psEffectConstants->setPattern(m_commandManager.getPatternParameter(command.index));
					break;
				}
			case GL4Renderer2DCommandType::BlendState:
				{
					currentBlend = m_commandManager.getBlendState(command.index);
					ApplyBlendState(currentBlend, colorCount, colorWriteMask);
					break;
				}
			case GL4Renderer2DCommandType::RasterizerState:
				{
					ApplyRasterizerState(m_commandManager.getRasterizerState(command.index));
					break;
				}
			case GL4Renderer2DCommandType::VSSamplerState0:
			case GL4Renderer2DCommandType::VSSamplerState1:
			case GL4Renderer2DCommandType::VSSamplerState2:
			case GL4Renderer2DCommandType::VSSamplerState3:
			case GL4Renderer2DCommandType::VSSamplerState4:
			case GL4Renderer2DCommandType::VSSamplerState5:
			case GL4Renderer2DCommandType::VSSamplerState6:
			case GL4Renderer2DCommandType::VSSamplerState7:
				{
					const uint32 slot = (FromEnum(command.type) - FromEnum(GL4Renderer2DCommandType::VSSamplerState0));
					::glBindSampler((VSTextureUnitBase + slot), getSampler(m_commandManager.getVSSamplerState(slot, command.index)));
					break;
				}
			case GL4Renderer2DCommandType::PSSamplerState0:
			case GL4Renderer2DCommandType::PSSamplerState1:
			case GL4Renderer2DCommandType::PSSamplerState2:
			case GL4Renderer2DCommandType::PSSamplerState3:
			case GL4Renderer2DCommandType::PSSamplerState4:
			case GL4Renderer2DCommandType::PSSamplerState5:
			case GL4Renderer2DCommandType::PSSamplerState6:
			case GL4Renderer2DCommandType::PSSamplerState7:
				{
					const uint32 slot = (FromEnum(command.type) - FromEnum(GL4Renderer2DCommandType::PSSamplerState0));
					::glBindSampler(slot, getSampler(m_commandManager.getPSSamplerState(slot, command.index)));
					break;
				}
			case GL4Renderer2DCommandType::ScissorRect:
				{
					Rect rect{ currentRenderTargetSize };

					if (const auto& scissorRect = m_commandManager.getScissorRect(command.index))
					{
						const int32 left	= Clamp(scissorRect->x, 0, currentRenderTargetSize.x);
						const int32 top		= Clamp(scissorRect->y, 0, currentRenderTargetSize.y);
						const int32 right	= Clamp((scissorRect->x + scissorRect->w), left, currentRenderTargetSize.x);
						const int32 bottom	= Clamp((scissorRect->y + scissorRect->h), top, currentRenderTargetSize.y);
						rect = Rect{ left, top, (right - left), (bottom - top) };
					}

					::glScissor(rect.x, rect.y, rect.w, rect.h);
					break;
				}
			case GL4Renderer2DCommandType::Viewport:
				{
					const Rect viewport = m_commandManager.getViewport(command.index).value_or(Rect{ currentRenderTargetSize });
					::glViewport(viewport.x, viewport.y, viewport.w, viewport.h);

					commandState.screenMat = ScreenTopDown(static_cast<float>(viewport.w), static_cast<float>(viewport.h));
					m_vsConstants->setTransform(commandState.transform * Mat3x3{ commandState.screenMat });
					break;
				}
			case GL4Renderer2DCommandType::SDFParams:
				{
					m_psConstants->setSDFParameters(m_commandManager.getSDFParameters(command.index));
					break;
				}
			case GL4Renderer2DCommandType::SetVS:
				{
					const auto vsID = m_commandManager.getVS(command.index);

					if (vsID == VertexShader::IDType::Invalid())
					{
						m_pShader->setVSNull();
					}
					else
					{
						m_pShader->setVS(vsID);
					}

					break;
				}
			case GL4Renderer2DCommandType::SetPS:
				{
					const auto psID = m_commandManager.getPS(command.index);

					if (psID == PixelShader::IDType::Invalid())
					{
						m_pShader->setPSNull();
					}
					else
					{
						m_pShader->setPS(psID);

						if (colorCount > 1)
						{
							colorWriteMask = m_engineShader.isStandardPS(psID) ? uint8{ 1 } : static_cast<uint8>((1u << colorCount) - 1);
							ApplyBlendState(currentBlend, colorCount, colorWriteMask);
						}
					}

					break;
				}
			case GL4Renderer2DCommandType::Transform:
				{
					commandState.transform = m_commandManager.getCombinedTransform(command.index);
					// Resolve scene scaling with the target used by this execution, including pending draws.
					if (sceneScale != Float2{ 1.0f, 1.0f })
					{
						commandState.transform = (commandState.transform * Mat3x3{ Mat3x2::Scale(sceneScale) });
					}
					m_vsConstants->setTransform(commandState.transform * Mat3x3{ commandState.screenMat });
					break;
				}
			case GL4Renderer2DCommandType::VSTexture0:
			case GL4Renderer2DCommandType::VSTexture1:
			case GL4Renderer2DCommandType::VSTexture2:
			case GL4Renderer2DCommandType::VSTexture3:
			case GL4Renderer2DCommandType::VSTexture4:
			case GL4Renderer2DCommandType::VSTexture5:
			case GL4Renderer2DCommandType::VSTexture6:
			case GL4Renderer2DCommandType::VSTexture7:
				{
					const uint32 slot = (FromEnum(command.type) - FromEnum(GL4Renderer2DCommandType::VSTexture0));
					const auto& textureID = m_commandManager.getVSTexture(slot, command.index);
					BindTexture((VSTextureUnitBase + slot), (textureID.isInvalid() ? 0 : m_pTexture->getGLTexture(textureID)));
					break;
				}
			case GL4Renderer2DCommandType::PSTexture0:
			case GL4Renderer2DCommandType::PSTexture1:
			case GL4Renderer2DCommandType::PSTexture2:
			case GL4Renderer2DCommandType::PSTexture3:
			case GL4Renderer2DCommandType::PSTexture4:
			case GL4Renderer2DCommandType::PSTexture5:
			case GL4Renderer2DCommandType::PSTexture6:
			case GL4Renderer2DCommandType::PSTexture7:
				{
					const uint32 slot = (FromEnum(command.type) - FromEnum(GL4Renderer2DCommandType::PSTexture0));
					const auto& textureID = m_commandManager.getPSTexture(slot, command.index);
					BindTexture(slot, (textureID.isInvalid() ? 0 : m_pTexture->getGLTexture(textureID)));
					break;
				}
			default:
				break;
			}
		}

		// Leave the state that clears, blits and readbacks depend on at GL defaults.
		::glBindProgramPipeline(0);
		::glBindVertexArray(0);
		::glDisable(GL_SCISSOR_TEST);
		::glDisable(GL_FRAMEBUFFER_SRGB);
		::glDisable(GL_BLEND);
		::glDisable(GL_CULL_FACE);
		::glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
		::glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
		::glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		::glBindFramebuffer(GL_FRAMEBUFFER, 0);
		::glActiveTexture(GL_TEXTURE0);

		SIV3D_ENGINE(Profiler)->reportStat(ProfilerStat::Renderer2D_DrawCalls, stat.drawCalls);
		SIV3D_ENGINE(Profiler)->reportStat(ProfilerStat::Renderer2D_TriangleCount, stat.triangleCount);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getColorMul, setColorMul
	//
	////////////////////////////////////////////////////////////////

	Float4 CRenderer2D_GL4::getColorMul() const
	{
		return m_commandManager.getCurrentColorMul();
	}

	void CRenderer2D_GL4::setColorMul(const Float4& color)
	{
		m_commandManager.pushColorMul(color);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getColorAdd, setColorAdd
	//
	////////////////////////////////////////////////////////////////

	Float3 CRenderer2D_GL4::getColorAdd() const
	{
		return m_commandManager.getCurrentColorAdd();
	}

	void CRenderer2D_GL4::setColorAdd(const Float3& color)
	{
		m_commandManager.pushColorAdd(color);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getBlendState, setBlendState
	//
	////////////////////////////////////////////////////////////////

	BlendState CRenderer2D_GL4::getBlendState() const
	{
		return m_commandManager.getCurrentBlendState();
	}

	void CRenderer2D_GL4::setBlendState(const BlendState& state)
	{
		m_commandManager.pushBlendState(state);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getRasterizerState, setRasterizerState
	//
	////////////////////////////////////////////////////////////////

	RasterizerState CRenderer2D_GL4::getRasterizerState() const
	{
		return m_commandManager.getCurrentRasterizerState();
	}

	void CRenderer2D_GL4::setRasterizerState(const RasterizerState& state)
	{
		m_commandManager.pushRasterizerState(state);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getVSSamplerState, setVSSamplerState
	//
	////////////////////////////////////////////////////////////////

	SamplerState CRenderer2D_GL4::getVSSamplerState(const uint32 slot) const
	{
		return m_commandManager.getCurrentVSSamplerState(slot);
	}

	void CRenderer2D_GL4::setVSSamplerState(const uint32 slot, const SamplerState& state)
	{
		m_commandManager.pushVSSamplerState(state, slot);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getPSSamplerState, setPSSamplerState
	//
	////////////////////////////////////////////////////////////////

	SamplerState CRenderer2D_GL4::getPSSamplerState(const uint32 slot) const
	{
		return m_commandManager.getCurrentPSSamplerState(slot);
	}

	void CRenderer2D_GL4::setPSSamplerState(const uint32 slot, const SamplerState& state)
	{
		m_commandManager.pushPSSamplerState(state, slot);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getScissorRect, setScissorRect
	//
	////////////////////////////////////////////////////////////////

	Optional<Rect> CRenderer2D_GL4::getScissorRect() const
	{
		return m_commandManager.getCurrentScissorRect();
	}

	void CRenderer2D_GL4::setScissorRect(const Optional<Rect>& rect)
	{
		m_commandManager.pushScissorRect(rect);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getViewport, setViewport
	//
	////////////////////////////////////////////////////////////////

	Optional<Rect> CRenderer2D_GL4::getViewport() const
	{
		return m_commandManager.getCurrentViewport();
	}

	void CRenderer2D_GL4::setViewport(const Optional<Rect>& viewport)
	{
		m_commandManager.pushViewport(viewport);
	}

	////////////////////////////////////////////////////////////////
	//
	//	setSDFParameters
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::setSDFParameters(const std::array<Float4, 3>& params)
	{
		m_commandManager.pushSDFParameters(params);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getCustomVS, setCustomVS
	//
	////////////////////////////////////////////////////////////////

	Optional<VertexShader> CRenderer2D_GL4::getCustomVS() const
	{
		return m_currentCustomShader.vs;
	}

	void CRenderer2D_GL4::setCustomVS(const Optional<VertexShader>& vs)
	{
		if (vs && (not vs->isEmpty()))
		{
			m_currentCustomShader.vs = *vs;
			m_commandManager.pushCustomVS(*vs);
		}
		else
		{
			m_currentCustomShader.vs.reset();
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	getCustomPS, setCustomPS
	//
	////////////////////////////////////////////////////////////////

	Optional<PixelShader> CRenderer2D_GL4::getCustomPS() const
	{
		return m_currentCustomShader.ps;
	}

	void CRenderer2D_GL4::setCustomPS(const Optional<PixelShader>& ps)
	{
		if (ps && (not ps->isEmpty()))
		{
			m_currentCustomShader.ps = *ps;
			m_commandManager.pushCustomPS(*ps);
		}
		else
		{
			m_currentCustomShader.ps.reset();
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	getLocalTransform, setLocalTransform
	//
	////////////////////////////////////////////////////////////////

	const Mat3x2& CRenderer2D_GL4::getLocalTransform() const
	{
		return m_commandManager.getCurrentLocalTransform();
	}

	void CRenderer2D_GL4::setLocalTransform(const Mat3x2& matrix)
	{
		m_commandManager.pushLocalTransform(matrix);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getCameraTransform, setCameraTransform
	//
	////////////////////////////////////////////////////////////////

	const Mat3x2& CRenderer2D_GL4::getCameraTransform() const
	{
		return m_commandManager.getCurrentCameraTransform();
	}

	void CRenderer2D_GL4::setCameraTransform(const Mat3x2& matrix)
	{
		m_commandManager.pushCameraTransform(matrix);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getQuadWarpTransform, setQuadWarpTransform
	//
	////////////////////////////////////////////////////////////////

	const Mat3x3& CRenderer2D_GL4::getQuadWarpTransform() const
	{
		return m_commandManager.getCurrentQuadWarpTransform();
	}

	void CRenderer2D_GL4::setQuadWarpTransform(const Mat3x3& matrix)
	{
		m_commandManager.pushQuadWarpTransform(matrix);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getRMSScaling
	//
	////////////////////////////////////////////////////////////////

	float CRenderer2D_GL4::getRMSScaling() const noexcept
	{
		return m_commandManager.getCurrentRMSScaling();
	}

	////////////////////////////////////////////////////////////////
	//
	//	getShadowTexture
	//
	////////////////////////////////////////////////////////////////

	const Texture& CRenderer2D_GL4::getShadowTexture() const noexcept
	{
		return *m_shadowTexture;
	}

	////////////////////////////////////////////////////////////////
	//
	//	createBuffer
	//
	////////////////////////////////////////////////////////////////

	Vertex2DBufferPointer CRenderer2D_GL4::createBuffer(const uint16 vertexCount, const uint32 indexCount)
	{
		// 16-bit indices address at most 65536 vertices from the base vertex of a draw.
		constexpr size_t MaxVertexCountPerRange = (size_t{ std::numeric_limits<Vertex2D::IndexType>::max() } + 1);

		const size_t vertexOffset = m_vertices.size();

		if (MaxVertexCountPerRange < ((vertexOffset - m_batchBaseVertex) + vertexCount))
		{
			m_batchBaseVertex = static_cast<uint32>(vertexOffset);
		}

		const size_t indexOffset = m_indices.size();
		m_vertices.resize(vertexOffset + vertexCount);
		m_indices.resize(indexOffset + indexCount);
		m_commandManager.pushBaseVertex(m_batchBaseVertex);

		return{
			.pVertex		= (m_vertices.data() + vertexOffset),
			.pIndex			= (m_indices.data() + indexOffset),
			.indexOffset	= static_cast<Vertex2D::IndexType>(vertexOffset - m_batchBaseVertex),
		};
	}

	////////////////////////////////////////////////////////////////
	//
	//	bindRenderTargets
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::bindRenderTargets()
	{
		static constexpr std::array<GLenum, detail::RenderTargetState::MaxCount> DrawBuffers = []
		{
			std::array<GLenum, detail::RenderTargetState::MaxCount> buffers{};
			for (uint32 i = 0; i < buffers.size(); ++i)
			{
				buffers[i] = (GL_COLOR_ATTACHMENT0 + i);
			}
			return buffers;
		}();

		::glBindFramebuffer(GL_FRAMEBUFFER, m_renderTargetFramebuffer);

		// An MSRenderTexture attaches its multisample image; sampling reads the resolved texture.
		for (uint32 i = 0; i < m_renderTargets.count; ++i)
		{
			m_pTexture->attachRenderTarget(m_renderTargets.colors[i]->id(), DrawBuffers[i]);
		}

		for (uint32 i = m_renderTargets.count; i < m_attachedTargetCount; ++i)
		{
			::glFramebufferRenderbuffer(GL_FRAMEBUFFER, DrawBuffers[i], GL_RENDERBUFFER, 0);
		}

		m_attachedTargetCount = m_renderTargets.count;
		::glDrawBuffers(static_cast<GLsizei>(m_renderTargets.count), DrawBuffers.data());
	}

	////////////////////////////////////////////////////////////////
	//
	//	getSampler
	//
	////////////////////////////////////////////////////////////////

	GLuint CRenderer2D_GL4::getSampler(const SamplerState& state)
	{
		const uint64 key = state.asValue();

		if (const auto it = m_samplerCache.find(key); it != m_samplerCache.end())
		{
			return it->second;
		}

		GLuint sampler = 0;
		::glGenSamplers(1, &sampler);
		::glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, ToGLMinFilter(state.minFilter, state.mipFilter));
		::glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, ToGLMagFilter(state.magFilter));
		::glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, ToGLWrap(state.uAddressMode));
		::glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, ToGLWrap(state.vAddressMode));
		::glSamplerParameteri(sampler, GL_TEXTURE_WRAP_R, ToGLWrap(state.wAddressMode));
		::glSamplerParameterf(sampler, GL_TEXTURE_MIN_LOD, state.minLOD);

		const std::array<GLfloat, 4> borderColor = ToGLBorderColor(state.borderColor);
		::glSamplerParameterfv(sampler, GL_TEXTURE_BORDER_COLOR, borderColor.data());

		// Like D3D11, anisotropy applies only to an all-linear filter.
		if ((1 < state.maxAnisotropy) && (0.0f < m_maxAnisotropy)
			&& (state.minFilter == TextureFilter::Linear) && (state.magFilter == TextureFilter::Linear) && (state.mipFilter == TextureFilter::Linear))
		{
			::glSamplerParameterf(sampler, GL_TEXTURE_MAX_ANISOTROPY, Min(static_cast<float>(state.maxAnisotropy), m_maxAnisotropy));
		}

		m_samplerCache.emplace(key, sampler);
		return sampler;
	}

	////////////////////////////////////////////////////////////////
	//
	//	applyConstantBuffer
	//
	////////////////////////////////////////////////////////////////

	void CRenderer2D_GL4::applyConstantBuffer(const ConstantBuffer2DCommand& command, const void* data)
	{
		IConstantBuffer* buffer = nullptr;

		if (command.size != 0)
		{
			auto& destination = m_customConstantBuffers[FromEnum(command.stage)][command.slot];

			// A uniform block reads its whole declared size, so the buffer covers the requested capacity.
			if (destination.capacity < command.capacity)
			{
				const size_t capacity = std::bit_ceil(command.capacity);
				destination.buffer = IConstantBuffer::Create(capacity);
				destination.capacity = capacity;
			}

			if (not destination.buffer->_internal_update(data, command.size))
			{
				throw InternalEngineError{ "Failed to upload a custom 2D constant buffer" };
			}

			buffer = destination.buffer.get();
		}

		if (command.stage == ShaderStage::Vertex)
		{
			m_pShader->setConstantBufferVS(command.slot, buffer);
		}
		else
		{
			m_pShader->setConstantBufferPS(command.slot, buffer);
		}
	}
}
