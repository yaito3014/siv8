//-----------------------------------------------
//
//	This file is part of the Siv3D Engine.
//
//	Copyright (c) 2016-2026 OpenSiv3D Project
//
//	Licensed under the MIT License.
//
//-----------------------------------------------

# pragma once
# include <array>
# include <Siv3D/Texture/ITexture.hpp>
# include <Siv3D/PointVector.hpp>
# include <Siv3D/TextureDesc.hpp>
# include <Siv3D/TextureFormat.hpp>
# include <Siv3D/Array.hpp>
# include <Siv3D/AssetHandleManager/AssetHandleManager.hpp>
# include <Siv3D/ConstantBuffer.hpp>
# include <Siv3D/Common/OpenGL.hpp>
# include <Siv3D/2DShapes.hpp>
# include <Siv3D/RenderTextureOps/TextureProcessing.hpp>

namespace s3d
{
	class CTexture_GL4 final : public ISiv3DTexture
	{
	public:

		struct GLTexture
		{
			GLuint texture = 0;

			Size size{ 0, 0 };

			uint32 mipLevels = 1;

			TextureDesc desc{};

			TextureFormat format{};

			bool dynamic = false;

			bool render = false;

			uint32 sampleCount = 1;

			// The drawing target of an MSRenderTexture; `texture` holds its resolved image.
			GLuint multisampleRenderbuffer = 0;

			// Reused by fill/fillRegion of dynamic textures to stage converted rows.
			Array<Byte> staging;

			GLTexture() = default;

			GLTexture(const GLTexture&) = delete;

			GLTexture& operator =(const GLTexture&) = delete;

			~GLTexture();
		};

		~CTexture_GL4() override;

		void init() override;

		Texture::IDType create(std::unique_ptr<IReader> reader, FilePathView pathHint, TextureDesc desc) override;

		Texture::IDType create(const Image& image, std::span<const Image> mipmaps, TextureDesc desc) override;

		Texture::IDType create(const Size& size, std::span<const Byte> data, const TextureFormat& format, TextureDesc desc) override;

		Texture::IDType create(const BCnData& bcnData) override;

		Texture::IDType createDynamic(const Size& size, std::span<const Byte> data, const TextureFormat& format, TextureDesc desc) override;

		Texture::IDType createRender(const Size& size, std::span<const Byte> data, const TextureFormat& format, TextureDesc desc, const ColorF& color) override;

		Texture::IDType createMSRender(const Size& size, const TextureFormat& format, TextureDesc desc, const ColorF& color, uint32 sampleCount) override;

		void processRenderTextures(std::span<const detail::TextureProcessingPass> passes) override;

		void resolveMSRT(Texture::IDType handleID) override;

		uint32 getSampleCount(Texture::IDType handleID) override;

		void clearRT(Texture::IDType handleID, const ColorF& color) override;

		bool readRT(Texture::IDType handleID, std::span<Byte> destination, uint32 mipLevel) override;

		void release(Texture::IDType handleID) override;

		Size getSize(Texture::IDType handleID) override;

		uint32 getMipLevels(Texture::IDType handleID) override;

		TextureDesc getDesc(Texture::IDType handleID) override;

		TextureFormat getFormat(Texture::IDType handleID) override;

		bool hasDepth(Texture::IDType handleID) override;

		bool fill(Texture::IDType handleID, const ColorF& color, bool wait) override;

		bool fill(Texture::IDType handleID, std::span<const Byte> src, uint32 srcBytesPerRow, bool wait) override;

		bool fillRegion(Texture::IDType handleID, const ColorF& color, const Rect& rect, bool wait) override;

		bool fillRegion(Texture::IDType handleID, std::span<const Byte> src, uint32 srcBytesPerRow, const Rect& rect, bool wait) override;

		void generateMips(Texture::IDType handleID) override;

		/// @brief Returns the GL texture name for a handle (the null texture's for an invalid handle).
		[[nodiscard]]
		GLuint getGLTexture(Texture::IDType handleID);

		/// @brief Attaches the image a render texture is drawn into to `attachment` of the bound framebuffer.
		void attachRenderTarget(Texture::IDType handleID, GLenum attachment);

		/// @brief Returns the renderbuffer an MSRenderTexture is drawn into, or 0 for other textures.
		[[nodiscard]]
		GLuint getMultisampleRenderbuffer(Texture::IDType handleID);

		/// @brief Returns whether an MSRenderTexture of the format and sample count can be created.
		[[nodiscard]]
		bool supportsMultisample(const TextureFormat& format, uint32 sampleCount);

	private:

		[[nodiscard]]
		Texture::IDType add(std::unique_ptr<GLTexture> texture);

		[[nodiscard]]
		bool isCompressedFormatSupported(const TextureFormat& format) const noexcept;

		[[nodiscard]]
		std::unique_ptr<GLTexture> createRenderTexture(const Size& size, std::span<const Byte> data,
			const TextureFormat& format, TextureDesc desc, const ColorF& color, uint32 sampleCount);

		void clearRenderTarget(const GLTexture& texture, const ColorF& color);

		void resolve(const GLTexture& texture);

		AssetHandleManager<Texture::IDType, GLTexture> m_textures{ "Texture" };

		static constexpr size_t RenderTextureFormatCount = (FromEnum(TexturePixelFormat::R32G32B32A32_Float) + 1);

		// [format][0: 2x, 1: 4x]
		std::array<std::array<bool, 2>, RenderTextureFormatCount> m_multisampleSupport{};

		// Framebuffers that texture operations attach their images to.
		GLuint m_drawFramebuffer = 0;

		GLuint m_readFramebuffer = 0;

		GLuint m_processingVAO = 0;

		std::array<GLuint, 2> m_processingSamplers{}; // ClampNearest, ClampLinear

		ConstantBuffer<detail::TextureProcessingConstants> m_processingConstants;

		ConstantBuffer<std::array<Float4, detail::MaxGaussianSamples>> m_gaussianSamples;

		bool m_s3tcSupported = false;

		bool m_s3tcSRGBSupported = false;

		bool m_bptcSupported = false;
	};
}
