//-----------------------------------------------
//
//	This file is part of the Siv3D Engine.
//
//	Copyright (c) 2016-2026 OpenSiv3D Project
//
//	Licensed under the MIT License.
//
//-----------------------------------------------

# include "CTexture_GL4.hpp"
# include <cstring>
# include <Siv3D/Image.hpp>
# include <Siv3D/2DShapes.hpp>
# include <Siv3D/BCnData.hpp>
# include <Siv3D/ImageProcessing.hpp>
# include <Siv3D/ImageFormat/BCnDecoder.hpp>
# include <Siv3D/Texture/TextureUtility.hpp>
# include <Siv3D/Error/InternalEngineError.hpp>
# include <Siv3D/FormatLiteral.hpp>
# include <Siv3D/EngineLog.hpp>
# include <Siv3D/ScopeExit.hpp>
# include <Siv3D/SamplerState.hpp>
# include <Siv3D/Engine/Siv3DEngine.hpp>
# include <Siv3D/Renderer2D/IRenderer2D.hpp>
# include <Siv3D/Shader/IShader.hpp>
# include <Siv3D/Shader/GL4/CShader_GL4.hpp>
# include <Siv3D/EngineShader/IEngineShader.hpp>

namespace s3d
{
	namespace
	{
		[[nodiscard]]
		static Size MipSize(const Size& size, const uint32 level) noexcept
		{
			return{ Max((size.x >> level), 1), Max((size.y >> level), 1) };
		}

		[[nodiscard]]
		static bool IsUncompressedFormat(const TextureFormat& format) noexcept
		{
			return ((not format.isBCn()) && (format.GLInternalFormat() != 0) && (format.pixelSize() != 0));
		}

		// Creates a bound texture object whose sampling covers exactly `mipLevels` levels, so a
		// mipmapped sampler never reads an unspecified level.
		[[nodiscard]]
		static GLuint CreateTextureObject(const uint32 mipLevels)
		{
			GLuint texture = 0;
			::glGenTextures(1, &texture);
			::glBindTexture(GL_TEXTURE_2D, texture);
			::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
			::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mipLevels - 1));
			::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, ((1 < mipLevels) ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR));
			::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			return texture;
		}

		// Rows of uncompressed sources are TextureFormat::bytesPerRow(), i.e. padded to 4 bytes.
		static void SpecifyLevel(const TextureFormat& format, const uint32 level, const Size& size, const void* data)
		{
			::glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
			::glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
			::glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(level), format.GLInternalFormat(), size.x, size.y, 0,
				static_cast<GLenum>(format.GLFormat()), static_cast<GLenum>(format.GLType()), data);
		}

		[[nodiscard]]
		static std::unique_ptr<CTexture_GL4::GLTexture> MakeTexture(const Size& size, const uint32 mipLevels,
			const TextureFormat& format, const TextureDesc desc, const bool dynamic)
		{
			auto texture		= std::make_unique<CTexture_GL4::GLTexture>();
			texture->texture	= CreateTextureObject(mipLevels);
			texture->size		= size;
			texture->mipLevels	= mipLevels;
			texture->desc		= desc;
			texture->format		= format;
			texture->dynamic	= dynamic;
			return texture;
		}

		[[nodiscard]]
		static std::unique_ptr<CTexture_GL4::GLTexture> CreateFromImage(const Image& image, const std::span<const Image> mipmaps, const TextureDesc desc)
		{
			const TextureFormat format = (desc.sRGB ? TextureFormat::R8G8B8A8_Unorm_SRGB : TextureFormat::R8G8B8A8_Unorm);
			const uint32 mipLevels = static_cast<uint32>(mipmaps.size() + 1);

			auto texture = MakeTexture(image.size(), mipLevels, format, desc, false);
			SpecifyLevel(format, 0, image.size(), image.data());

			for (uint32 i = 0; i < mipmaps.size(); ++i)
			{
				SpecifyLevel(format, (i + 1), mipmaps[i].size(), mipmaps[i].data());
			}

			::glBindTexture(GL_TEXTURE_2D, 0);
			return texture;
		}

		[[nodiscard]]
		static std::unique_ptr<CTexture_GL4::GLTexture> CreateFromData(const Size& size, const std::span<const Byte> data,
			const TextureFormat& format, const TextureDesc desc, const bool dynamic)
		{
			const bool generateMipmaps = (desc.hasMipmap && (size != Size{ 1, 1 }));
			const uint32 mipLevels = (generateMipmaps ? ImageProcessing::CalculateMipmapLevel(size.x, size.y) : 1);

			auto texture = MakeTexture(size, mipLevels, format, desc, dynamic);
			SpecifyLevel(format, 0, size, (data.empty() ? nullptr : data.data()));

			for (uint32 level = 1; level < mipLevels; ++level)
			{
				SpecifyLevel(format, level, MipSize(size, level), nullptr);
			}

			if (generateMipmaps && (not data.empty()))
			{
				::glGenerateMipmap(GL_TEXTURE_2D);
			}

			::glBindTexture(GL_TEXTURE_2D, 0);
			return texture;
		}

		[[nodiscard]]
		static bool IsValidRegion(const CTexture_GL4::GLTexture& texture, const Rect& rect) noexcept
		{
			return (texture.dynamic
				&& (0 <= rect.x)
				&& (0 <= rect.y)
				&& (0 < rect.w)
				&& (0 < rect.h)
				&& (rect.w <= texture.size.x)
				&& (rect.h <= texture.size.y)
				&& (rect.x <= (texture.size.x - rect.w))
				&& (rect.y <= (texture.size.y - rect.h)));
		}

		static void UploadRegion(const CTexture_GL4::GLTexture& texture, const Rect& rect, const GLint alignment, const GLint rowLength, const void* data)
		{
			::glBindTexture(GL_TEXTURE_2D, texture.texture);
			::glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
			::glPixelStorei(GL_UNPACK_ROW_LENGTH, rowLength);
			::glTexSubImage2D(GL_TEXTURE_2D, 0, rect.x, rect.y, rect.w, rect.h,
				static_cast<GLenum>(texture.format.GLFormat()), static_cast<GLenum>(texture.format.GLType()), data);
			::glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
			::glBindTexture(GL_TEXTURE_2D, 0);
		}

		// Uploads rows that are `srcBytesPerRow` apart. GL can stride over whole pixels itself;
		// any other pitch is repacked into the texture's staging buffer first.
		[[nodiscard]]
		static bool UploadRows(CTexture_GL4::GLTexture& texture, const Rect& rect, const std::span<const Byte> src, const uint32 srcBytesPerRow)
		{
			const uint32 pixelSize = texture.format.pixelSize();
			const size_t copyBytesPerRow = GetTextureUploadRowBytes(rect.size, texture.format, src, srcBytesPerRow);

			if (copyBytesPerRow == 0)
			{
				return false;
			}

			if ((srcBytesPerRow % pixelSize) == 0)
			{
				UploadRegion(texture, rect, 1, static_cast<GLint>(srcBytesPerRow / pixelSize), src.data());
				return true;
			}

			const uint32 bytesPerRow = texture.format.bytesPerRow(rect.w);
			texture.staging.resize(static_cast<size_t>(bytesPerRow) * rect.h);

			Byte* pDst = texture.staging.data();
			const Byte* pSrc = src.data();

			for (int32 y = 0; y < rect.h; ++y)
			{
				std::memcpy(pDst, pSrc, copyBytesPerRow);
				pDst += bytesPerRow;
				pSrc += srcBytesPerRow;
			}

			UploadRegion(texture, rect, 4, 0, texture.staging.data());
			return true;
		}

		static void FillRegionWithColor(CTexture_GL4::GLTexture& texture, const Rect& rect, const ColorF& color)
		{
			const uint32 bytesPerRow = texture.format.bytesPerRow(rect.w);
			texture.staging.resize(static_cast<size_t>(bytesPerRow) * rect.h);
			FillWithColor(texture.staging.data(), rect.size, bytesPerRow, color, texture.format);
			UploadRegion(texture, rect, 4, 0, texture.staging.data());
		}

		// The image a render texture is drawn into: the multisample renderbuffer of an MSRenderTexture.
		static void AttachImage(const GLenum target, const GLenum attachment, const CTexture_GL4::GLTexture& texture)
		{
			if (texture.multisampleRenderbuffer)
			{
				::glFramebufferRenderbuffer(target, attachment, GL_RENDERBUFFER, texture.multisampleRenderbuffer);
			}
			else
			{
				::glFramebufferTexture2D(target, attachment, GL_TEXTURE_2D, texture.texture, 0);
			}
		}

		static void Detach(const GLenum target)
		{
			::glFramebufferRenderbuffer(target, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, 0);
		}

		[[nodiscard]]
		static GLuint CreateSampler(const GLint filter)
		{
			GLuint sampler = 0;
			::glGenSamplers(1, &sampler);
			::glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, filter);
			::glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, filter);
			::glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			::glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			return sampler;
		}

		[[nodiscard]]
		static uint32 GetRenderbufferSamples(const TextureFormat& format, const uint32 sampleCount, const Size& size, const GLuint renderbuffer)
		{
			::glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
			::glRenderbufferStorageMultisample(GL_RENDERBUFFER, static_cast<GLsizei>(sampleCount), format.GLInternalFormat(), size.x, size.y);
			GLint samples = 0;
			::glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &samples);
			::glBindRenderbuffer(GL_RENDERBUFFER, 0);
			return static_cast<uint32>(Max(samples, 0));
		}
	}

	CTexture_GL4::GLTexture::~GLTexture()
	{
		if (multisampleRenderbuffer)
		{
			::glDeleteRenderbuffers(1, &multisampleRenderbuffer);
		}

		if (texture)
		{
			::glDeleteTextures(1, &texture);
		}
	}

	CTexture_GL4::~CTexture_GL4()
	{
		LOG_SCOPED_DEBUG("CTexture_GL4::~CTexture_GL4()");

		m_textures.destroy();

		for (GLuint& sampler : m_processingSamplers)
		{
			if (sampler)
			{
				::glDeleteSamplers(1, &sampler);
			}
		}

		if (m_processingVAO)
		{
			::glDeleteVertexArrays(1, &m_processingVAO);
		}

		if (m_readFramebuffer)
		{
			::glDeleteFramebuffers(1, &m_readFramebuffer);
		}

		if (m_drawFramebuffer)
		{
			::glDeleteFramebuffers(1, &m_drawFramebuffer);
		}
	}

	void CTexture_GL4::init()
	{
		LOG_SCOPED_DEBUG("CTexture_GL4::init()");

		m_s3tcSupported		= HasGLExtension("GL_EXT_texture_compression_s3tc");
		m_s3tcSRGBSupported	= (m_s3tcSupported
			&& (HasGLExtension("GL_EXT_texture_sRGB") || HasGLExtension("GL_EXT_texture_compression_s3tc_srgb")));
		m_bptcSupported		= (((4 < GLVersion.major) || ((GLVersion.major == 4) && (2 <= GLVersion.minor)))
			|| HasGLExtension("GL_ARB_texture_compression_bptc"));

		LOG_INFO(fmt::format("ℹ️ GL BCn support: S3TC {}, S3TC sRGB {}, BPTC {}", m_s3tcSupported, m_s3tcSRGBSupported, m_bptcSupported));

		::glGenFramebuffers(1, &m_drawFramebuffer);
		::glGenFramebuffers(1, &m_readFramebuffer);
		::glGenVertexArrays(1, &m_processingVAO);
		m_processingSamplers = { CreateSampler(GL_NEAREST), CreateSampler(GL_LINEAR) };

		// GL may allocate more samples than requested; an MSRenderTexture needs the exact count.
		{
			GLuint renderbuffer = 0;
			::glGenRenderbuffers(1, &renderbuffer);
			std::string logText = "MSRenderTexture support (2x, 4x):\n";

			for (size_t i = FromEnum(TexturePixelFormat::R8_Unorm); i < m_multisampleSupport.size(); ++i)
			{
				const TextureFormat format{ static_cast<TexturePixelFormat>(i) };

				for (const uint32 sampleCount : { 2u, 4u })
				{
					m_multisampleSupport[i][sampleCount / 4] = (GetRenderbufferSamples(format, sampleCount, Size{ 1, 1 }, renderbuffer) == sampleCount);
				}

				logText += fmt::format("{} {} {}\n", format.name().toUTF8(), (m_multisampleSupport[i][0] ? "✔" : "✘"), (m_multisampleSupport[i][1] ? "✔" : "✘"));
			}

			::glDeleteRenderbuffers(1, &renderbuffer);
			logText.pop_back();
			LOG_INFO(logText);
		}

		const Image image{ 16, Palette::Yellow };
		const Array<Image> mipmaps = {
			Image{ 8, Palette::Yellow }, Image{ 4, Palette::Yellow },
			Image{ 2, Palette::Yellow }, Image{ 1, Palette::Yellow }
		};

		auto nullTexture = CreateFromImage(image, mipmaps, TextureDesc::Mipmap);

		if (not nullTexture->texture)
		{
			throw InternalEngineError{ "Failed to create a null texture" };
		}

		m_textures.setNullData(std::move(nullTexture));
	}

	Texture::IDType CTexture_GL4::create(std::unique_ptr<IReader> reader, const FilePathView pathHint, const TextureDesc desc)
	{
		if ((not reader) || (not reader->isOpen()))
		{
			return Texture::IDType::Null();
		}

		const BCnDecoder bcnDecoder{};

		if (bcnDecoder.getImageInfo(*reader).has_value())
		{
			return create(bcnDecoder.decodeNative(std::move(reader), desc.sRGB, pathHint));
		}

		const Image image{ std::move(reader) };

		if (not image)
		{
			return Texture::IDType::Null();
		}

		return create(image.size(), std::as_bytes(std::span{ image }), (desc.sRGB ? TextureFormat::R8G8B8A8_Unorm_SRGB : TextureFormat::R8G8B8A8_Unorm), desc);
	}

	Texture::IDType CTexture_GL4::create(const Image& image, const std::span<const Image> mipmaps, const TextureDesc desc)
	{
		if (not image)
		{
			return Texture::IDType::Null();
		}

		return add(CreateFromImage(image, mipmaps, desc));
	}

	Texture::IDType CTexture_GL4::create(const Size& size, const std::span<const Byte> data, const TextureFormat& format, const TextureDesc desc)
	{
		if ((size.x <= 0) || (size.y <= 0) || (not IsUncompressedFormat(format))
			|| ((not data.empty()) && (data.size_bytes() < (static_cast<size_t>(format.bytesPerRow(size.x)) * size.y))))
		{
			return Texture::IDType::Null();
		}

		return add(CreateFromData(size, data, format, desc, false));
	}

	Texture::IDType CTexture_GL4::create(const BCnData& bcnData)
	{
		const auto mipmaps = GetValidBCnMipmaps(bcnData);

		if (mipmaps.empty())
		{
			return Texture::IDType::Null();
		}

		const TextureFormat& format = bcnData.format;

		if (not isCompressedFormatSupported(format))
		{
			LOG_FAIL(U"❌ CTexture_GL4::create(): the GL context cannot sample {}"_fmt(format.name()));
			return Texture::IDType::Null();
		}

		const uint32 mipLevels = static_cast<uint32>(mipmaps.size());
		auto texture = MakeTexture(bcnData.size, mipLevels, format,
			((1 < mipLevels) ? TextureDesc{ TextureDesc::Mipmap } : TextureDesc{ TextureDesc::NoMipmap }), false);

		for (uint32 level = 0; level < mipLevels; ++level)
		{
			const Size mipSize = MipSize(bcnData.size, level);
			const Blob& blob = mipmaps[level];
			::glCompressedTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(level), static_cast<GLenum>(format.GLInternalFormat()),
				mipSize.x, mipSize.y, 0, static_cast<GLsizei>(blob.size()), blob.data());
		}

		::glBindTexture(GL_TEXTURE_2D, 0);
		return add(std::move(texture));
	}

	Texture::IDType CTexture_GL4::createDynamic(const Size& size, const std::span<const Byte> data, const TextureFormat& format, const TextureDesc desc)
	{
		if ((size.x <= 0) || (size.y <= 0) || (not IsUncompressedFormat(format))
			|| ((not data.empty()) && (data.size_bytes() < (static_cast<size_t>(format.bytesPerRow(size.x)) * size.y))))
		{
			return Texture::IDType::Null();
		}

		return add(CreateFromData(size, data, format, desc, true));
	}

	Texture::IDType CTexture_GL4::createRender(const Size& size, const std::span<const Byte> data,
		const TextureFormat& format, const TextureDesc desc, const ColorF& color)
	{
		if (not IsValidRenderTexture(size, data, format))
		{
			return Texture::IDType::Null();
		}

		auto texture = createRenderTexture(size, data, format, desc, color, 1);

		if (not texture)
		{
			return Texture::IDType::Null();
		}

		return add(std::move(texture));
	}

	Texture::IDType CTexture_GL4::createMSRender(const Size& size, const TextureFormat& format,
		const TextureDesc desc, const ColorF& color, const uint32 sampleCount)
	{
		if (((sampleCount != 2) && (sampleCount != 4)) || not IsValidRenderTexture(size, {}, format))
		{
			LOG_FAIL("MSRenderTexture: Invalid size, format, or sample count");
			return Texture::IDType::Null();
		}

		auto texture = (supportsMultisample(format, sampleCount) ? createRenderTexture(size, {}, format, desc, color, sampleCount) : nullptr);

		if (not texture)
		{
			LOG_FAIL(fmt::format("MSRenderTexture: Unsupported settings or allocation failure (size = {}x{}, format = {}, samples = {}, mipmaps = {})",
				size.x, size.y, format.name().toUTF8(), sampleCount, desc.hasMipmap));
			return Texture::IDType::Null();
		}

		return add(std::move(texture));
	}

	void CTexture_GL4::processRenderTextures(const std::span<const detail::TextureProcessingPass> passes)
	{
		using Kernel = detail::TextureProcessingKernel;
		std::array<detail::TextureProcessingBinding, detail::MaxProcessingPasses> bindings;
		bool draws = false;
		bool usesGaussian = false;

		for (size_t i = 0; i < passes.size(); ++i)
		{
			const auto& pass = passes[i];

			if (pass.kernel == Kernel::Copy)
			{
				continue;
			}

			draws = true;
			usesGaussian |= (pass.kernel == Kernel::Gaussian);
			bindings[i] = detail::MakeTextureProcessingBinding(pass, getSize(pass.source),
				(pass.secondary == Texture::IDType::Null()) ? Size{ 1, 1 } : getSize(pass.secondary));
		}

		auto* constants = (draws ? m_processingConstants._base() : nullptr);
		auto* samples = (usesGaussian ? m_gaussianSamples._base() : nullptr);

		if ((draws && not constants) || (usesGaussian && not samples))
		{
			throw InternalEngineError{ "RenderTextureOps: constant buffer creation failed" };
		}

		// Pending draws into the sources must land first; logical Renderer2D settings stay untouched.
		SIV3D_ENGINE(Renderer2D)->flush();

		auto* shaders = SIV3D_ENGINE(EngineShader);
		auto* shader = static_cast<CShader_GL4*>(SIV3D_ENGINE(Shader));

		const ScopeExit restore{ [&]
		{
			::glBindProgramPipeline(0);
			::glBindVertexArray(0);
			::glDisable(GL_SCISSOR_TEST);
			::glDisable(GL_FRAMEBUFFER_SRGB);
			::glBindSampler(0, 0);
			::glBindSampler(1, 0);
			::glActiveTexture(GL_TEXTURE1);
			::glBindTexture(GL_TEXTURE_2D, 0);
			::glActiveTexture(GL_TEXTURE0);
			::glBindTexture(GL_TEXTURE_2D, 0);
			Detach(GL_READ_FRAMEBUFFER);
			Detach(GL_DRAW_FRAMEBUFFER);
			::glBindFramebuffer(GL_FRAMEBUFFER, 0);
		} };

		if (draws)
		{
			::glUseProgram(0);
			::glBindProgramPipeline(shader->getPipeline());
			::glBindVertexArray(m_processingVAO);
			::glDisable(GL_BLEND);
			::glDisable(GL_CULL_FACE);
			::glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
			::glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
			shader->setVS(shaders->getVS(EngineVS::TextureProcessing).id());
		}

		::glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFramebuffer);
		::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_drawFramebuffer);

		for (size_t i = 0; i < passes.size(); ++i)
		{
			const auto& pass = passes[i];
			const GLTexture& destination = *m_textures[pass.destination];
			::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, destination.texture, 0);

			if (pass.kernel == Kernel::Copy)
			{
				const Rect& src = pass.sourceRect;
				const Rect& dst = pass.destinationRect;
				::glDisable(GL_SCISSOR_TEST);
				::glDisable(GL_FRAMEBUFFER_SRGB);
				::glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, getGLTexture(pass.source), 0);
				::glBlitFramebuffer(src.x, src.y, (src.x + src.w), (src.y + src.h),
					dst.x, dst.y, (dst.x + src.w), (dst.y + src.h), GL_COLOR_BUFFER_BIT, GL_NEAREST);
				continue;
			}

			const Rect& viewport = pass.destinationRect;
			::glViewport(viewport.x, viewport.y, viewport.w, viewport.h);
			::glEnable(GL_SCISSOR_TEST);
			::glScissor(viewport.x, viewport.y, viewport.w, viewport.h);
			::glEnable(GL_FRAMEBUFFER_SRGB);

			m_processingConstants = bindings[i].constants;

			if (pass.kernel == Kernel::Gaussian)
			{
				std::copy(pass.samples.begin(), pass.samples.end(), m_gaussianSamples->begin());
				m_gaussianSamples.setActiveSize(pass.samples.size_bytes());
			}

			if (not m_processingConstants._update_if_dirty()
				|| ((pass.kernel == Kernel::Gaussian) && not m_gaussianSamples._update_if_dirty()))
			{
				throw InternalEngineError{ "RenderTextureOps: constant buffer update failed" };
			}

			shader->setConstantBufferVS(0, constants);
			shader->setConstantBufferPS(0, constants);

			if (usesGaussian)
			{
				shader->setConstantBufferPS(1, samples);
			}

			shader->setPS(shaders->getPS(bindings[i].shader).id());

			const GLuint sampler = m_processingSamplers[(pass.filter == TextureFilter::Nearest) ? 0 : 1];
			::glActiveTexture(GL_TEXTURE0);
			::glBindTexture(GL_TEXTURE_2D, getGLTexture(pass.source));
			::glBindSampler(0, sampler);
			::glActiveTexture(GL_TEXTURE1);
			::glBindTexture(GL_TEXTURE_2D, ((pass.secondary == Texture::IDType::Null()) ? 0 : getGLTexture(pass.secondary)));
			::glBindSampler(1, sampler);
			::glDrawArrays(GL_TRIANGLES, 0, 3);
		}
	}

	void CTexture_GL4::resolveMSRT(const Texture::IDType handleID)
	{
		const GLTexture& texture = *m_textures[handleID];

		if (texture.multisampleRenderbuffer)
		{
			resolve(texture);
		}
	}

	uint32 CTexture_GL4::getSampleCount(const Texture::IDType handleID)
	{
		return m_textures[handleID]->sampleCount;
	}

	void CTexture_GL4::clearRT(const Texture::IDType handleID, const ColorF& color)
	{
		SIV3D_ENGINE(Renderer2D)->flush();

		const GLTexture& texture = *m_textures[handleID];

		if (texture.render)
		{
			clearRenderTarget(texture, color);
		}
	}

	bool CTexture_GL4::readRT(const Texture::IDType handleID, const std::span<Byte> destination, const uint32 mipLevel)
	{
		SIV3D_ENGINE(Renderer2D)->flush();

		const GLTexture& texture = *m_textures[handleID];

		if ((not texture.render) || (texture.mipLevels <= mipLevel))
		{
			return false;
		}

		const Size levelSize = MipSize(texture.size, mipLevel);

		if (destination.size_bytes() != texture.format.packedDataSize(levelSize))
		{
			return false;
		}

		::glBindTexture(GL_TEXTURE_2D, texture.texture);
		::glPixelStorei(GL_PACK_ALIGNMENT, 1);
		::glGetTexImage(GL_TEXTURE_2D, static_cast<GLint>(mipLevel),
			static_cast<GLenum>(texture.format.GLFormat()), static_cast<GLenum>(texture.format.GLType()), destination.data());
		::glPixelStorei(GL_PACK_ALIGNMENT, 4);
		::glBindTexture(GL_TEXTURE_2D, 0);
		return true;
	}

	void CTexture_GL4::release(const Texture::IDType handleID)
	{
		m_textures.erase(handleID);
	}

	Size CTexture_GL4::getSize(const Texture::IDType handleID)
	{
		return m_textures[handleID]->size;
	}

	uint32 CTexture_GL4::getMipLevels(const Texture::IDType handleID)
	{
		return m_textures[handleID]->mipLevels;
	}

	TextureDesc CTexture_GL4::getDesc(const Texture::IDType handleID)
	{
		return m_textures[handleID]->desc;
	}

	TextureFormat CTexture_GL4::getFormat(const Texture::IDType handleID)
	{
		return m_textures[handleID]->format;
	}

	bool CTexture_GL4::hasDepth(const Texture::IDType)
	{
		return false;
	}

	bool CTexture_GL4::fill(const Texture::IDType handleID, const ColorF& color, const bool)
	{
		GLTexture& texture = *m_textures[handleID];

		if (not texture.dynamic)
		{
			return false;
		}

		FillRegionWithColor(texture, Rect{ texture.size }, color);
		return true;
	}

	bool CTexture_GL4::fill(const Texture::IDType handleID, const std::span<const Byte> src, const uint32 srcBytesPerRow, const bool)
	{
		GLTexture& texture = *m_textures[handleID];

		if (not texture.dynamic)
		{
			return false;
		}

		return UploadRows(texture, Rect{ texture.size }, src, srcBytesPerRow);
	}

	bool CTexture_GL4::fillRegion(const Texture::IDType handleID, const ColorF& color, const Rect& rect, const bool)
	{
		GLTexture& texture = *m_textures[handleID];

		if (not IsValidRegion(texture, rect))
		{
			return false;
		}

		FillRegionWithColor(texture, rect, color);
		return true;
	}

	bool CTexture_GL4::fillRegion(const Texture::IDType handleID, const std::span<const Byte> src, const uint32 srcBytesPerRow, const Rect& rect, const bool)
	{
		GLTexture& texture = *m_textures[handleID];

		if (not IsValidRegion(texture, rect))
		{
			return false;
		}

		return UploadRows(texture, rect, src, srcBytesPerRow);
	}

	void CTexture_GL4::generateMips(const Texture::IDType handleID)
	{
		const GLTexture& texture = *m_textures[handleID];

		if (texture.mipLevels <= 1)
		{
			return;
		}

		if (texture.render)
		{
			SIV3D_ENGINE(Renderer2D)->flush();
		}

		::glBindTexture(GL_TEXTURE_2D, texture.texture);
		::glGenerateMipmap(GL_TEXTURE_2D);
		::glBindTexture(GL_TEXTURE_2D, 0);
	}

	GLuint CTexture_GL4::getGLTexture(const Texture::IDType handleID)
	{
		return m_textures[handleID]->texture;
	}

	void CTexture_GL4::attachRenderTarget(const Texture::IDType handleID, const GLenum attachment)
	{
		AttachImage(GL_FRAMEBUFFER, attachment, *m_textures[handleID]);
	}

	GLuint CTexture_GL4::getMultisampleRenderbuffer(const Texture::IDType handleID)
	{
		return m_textures[handleID]->multisampleRenderbuffer;
	}

	bool CTexture_GL4::supportsMultisample(const TextureFormat& format, const uint32 sampleCount)
	{
		const size_t index = FromEnum(format.value());
		return (((sampleCount == 2) || (sampleCount == 4))
			&& InRange<size_t>(index, FromEnum(TexturePixelFormat::R8_Unorm), (RenderTextureFormatCount - 1))
			&& m_multisampleSupport[index][sampleCount / 4]);
	}

	Texture::IDType CTexture_GL4::add(std::unique_ptr<GLTexture> texture)
	{
		const StringView type = (texture->multisampleRenderbuffer ? U"MSRender"
			: texture->render ? U"Render" : texture->dynamic ? U"Dynamic" : U"Default");
		const String info = U"(type: {}, size: {}, mipLevels: {}, format: {})"_fmt(type, texture->size, texture->mipLevels, texture->format.name());
		return m_textures.add(std::move(texture), info);
	}

	std::unique_ptr<CTexture_GL4::GLTexture> CTexture_GL4::createRenderTexture(const Size& size, const std::span<const Byte> data,
		const TextureFormat& format, TextureDesc desc, const ColorF& color, const uint32 sampleCount)
	{
		desc.sRGB = format.isSRGB();
		const uint32 mipLevels = (desc.hasMipmap ? ImageProcessing::CalculateMipmapLevel(size.x, size.y) : 1);

		auto texture = MakeTexture(size, mipLevels, format, desc, false);
		texture->render = true;
		texture->sampleCount = sampleCount;

		for (uint32 level = 0; level < mipLevels; ++level)
		{
			SpecifyLevel(format, level, MipSize(size, level), nullptr);
		}

		// Render texture data has packed rows.
		if (not data.empty())
		{
			::glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
			::glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size.x, size.y,
				static_cast<GLenum>(format.GLFormat()), static_cast<GLenum>(format.GLType()), data.data());
			::glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		}

		::glBindTexture(GL_TEXTURE_2D, 0);

		if (1 < sampleCount)
		{
			::glGenRenderbuffers(1, &texture->multisampleRenderbuffer);

			if (GetRenderbufferSamples(format, sampleCount, size, texture->multisampleRenderbuffer) != sampleCount)
			{
				return nullptr;
			}
		}

		::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_drawFramebuffer);
		::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture->texture, 0);
		bool complete = (::glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);

		if (complete && texture->multisampleRenderbuffer)
		{
			AttachImage(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, *texture);
			complete = (::glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
		}

		Detach(GL_DRAW_FRAMEBUFFER);
		::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

		if (not complete)
		{
			return nullptr;
		}

		if (data.empty())
		{
			clearRenderTarget(*texture, color);

			if (texture->multisampleRenderbuffer)
			{
				resolve(*texture);
			}
		}

		if (1 < mipLevels)
		{
			::glBindTexture(GL_TEXTURE_2D, texture->texture);
			::glGenerateMipmap(GL_TEXTURE_2D);
			::glBindTexture(GL_TEXTURE_2D, 0);
		}

		return texture;
	}

	void CTexture_GL4::clearRenderTarget(const GLTexture& texture, const ColorF& color)
	{
		// Like a D3D11 clear of an sRGB view, the color is linear and encoded on write.
		const Float4 clearColor = color.toFloat4();
		::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_drawFramebuffer);
		AttachImage(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, texture);
		::glEnable(GL_FRAMEBUFFER_SRGB);
		::glClearBufferfv(GL_COLOR, 0, clearColor.getPointer());
		::glDisable(GL_FRAMEBUFFER_SRGB);
		Detach(GL_DRAW_FRAMEBUFFER);
		::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	}

	void CTexture_GL4::resolve(const GLTexture& texture)
	{
		const Size size = texture.size;
		::glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFramebuffer);
		::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_drawFramebuffer);
		AttachImage(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, texture);
		::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture.texture, 0);
		::glBlitFramebuffer(0, 0, size.x, size.y, 0, 0, size.x, size.y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		Detach(GL_READ_FRAMEBUFFER);
		Detach(GL_DRAW_FRAMEBUFFER);
		::glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}

	bool CTexture_GL4::isCompressedFormatSupported(const TextureFormat& format) const noexcept
	{
		switch (format.value())
		{
		case TexturePixelFormat::BC1_RGBA_Unorm:
		case TexturePixelFormat::BC3_RGBA_Unorm:
			return m_s3tcSupported;
		case TexturePixelFormat::BC1_RGBA_Unorm_SRGB:
		case TexturePixelFormat::BC3_RGBA_Unorm_SRGB:
			return m_s3tcSRGBSupported;
		case TexturePixelFormat::BC4_R_Unorm:
		case TexturePixelFormat::BC5_RG_Unorm:
			return true;
		case TexturePixelFormat::BC7_RGBA_Unorm:
		case TexturePixelFormat::BC7_RGBA_Unorm_SRGB:
			return m_bptcSupported;
		default:
			return false;
		}
	}
}
