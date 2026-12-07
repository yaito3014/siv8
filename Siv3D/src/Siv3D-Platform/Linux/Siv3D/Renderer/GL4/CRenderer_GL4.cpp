//-----------------------------------------------
//
//	This file is part of the Siv3D Engine.
//
//	Copyright (c) 2016-2026 OpenSiv3D Project
//
//	Licensed under the MIT License.
//
//-----------------------------------------------

# include "CRenderer_GL4.hpp"
# include <algorithm>
# include <cmath>
# include <Siv3D/Error/InternalEngineError.hpp>
# include <Siv3D/Window/IWindow.hpp>
# include <Siv3D/WindowState.hpp>
# include <Siv3D/Renderer2D/IRenderer2D.hpp>
# include <Siv3D/Shader/IShader.hpp>
# include <Siv3D/Texture/ITexture.hpp>
# include <Siv3D/EngineShader/IEngineShader.hpp>
# include <Siv3D/Engine/Siv3DEngine.hpp>
# include <Siv3D/EngineLog.hpp>
# include <Siv3D/Scene/SceneUtility.hpp>
# include <Siv3D/Cursor/ICursor.hpp>
# include <Siv3D/Window.hpp>
# include <Siv3D/Error.hpp>

namespace s3d
{
	namespace
	{
		static void ClearBoundFramebuffer(const Size& size, const ColorF& color)
		{
			::glViewport(0, 0, size.x, size.y);
			::glClearColor(static_cast<float>(color.r), static_cast<float>(color.g), static_cast<float>(color.b), static_cast<float>(color.a));
			::glClear(GL_COLOR_BUFFER_BIT);
		}

		static void CheckFramebuffer(const char* name)
		{
			if (::glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			{
				throw InternalEngineError{ fmt::format("CRenderer_GL4: the {} framebuffer is incomplete", name) };
			}
		}
	}

	CRenderer_GL4::~CRenderer_GL4()
	{
		LOG_SCOPED_DEBUG("CRenderer_GL4::~CRenderer_GL4()");

		DestroySceneBuffers(m_scene, SceneBuffers{});
	}

	StringView CRenderer_GL4::getName() const
	{
		static constexpr StringView name{ U"OpenGL" };
		return name;
	}

	void CRenderer_GL4::init()
	{
		LOG_SCOPED_DEBUG("CRenderer_GL4::init()");

		m_window = static_cast<GLFWwindow*>(SIV3D_ENGINE(Window)->getHandle());

		::glfwMakeContextCurrent(m_window);

		if (not ::gladLoadGLLoader(reinterpret_cast<GLADloadproc>(::glfwGetProcAddress)))
		{
			throw InternalEngineError{ "gladLoadGLLoader() failed" };
		}

		::glfwSwapInterval(m_vSyncEnabled ? 1 : 0);

		::glEnable(GL_MULTISAMPLE);

		LOG_INFO(fmt::format("ℹ️ OpenGL {}.{} renderer", GLVersion.major, GLVersion.minor));

		// Device strings make software rendering (e.g. GL_RENDERER "llvmpipe", from a
		// Mesa EGL/driver fallback) vs real hardware acceleration obvious in the log.
		if (const char* glVendor = reinterpret_cast<const char*>(::glGetString(GL_VENDOR)))
		{
			LOG_INFO(fmt::format("ℹ️ GL_VENDOR: {}", glVendor));
		}

		if (const char* glRenderer = reinterpret_cast<const char*>(::glGetString(GL_RENDERER)))
		{
			LOG_INFO(fmt::format("ℹ️ GL_RENDERER: {}", glRenderer));
		}

		if (const char* glVersion = reinterpret_cast<const char*>(::glGetString(GL_VERSION)))
		{
			LOG_INFO(fmt::format("ℹ️ GL_VERSION: {}", glVersion));
		}

		// The GL context is now current; bring up the texture and shader subsystems
		// (mirrors CRenderer_Metal). CShader_GL4 sets up the program pipeline;
		// CEngineShader_GL4 compiles the built-in 2D GLSL shaders that CRenderer2D_GL4 binds.
		SIV3D_ENGINE(Texture)->init();
		SIV3D_ENGINE(Shader)->init();
		SIV3D_ENGINE(EngineShader)->init();

		::glGetIntegerv(GL_MAX_SAMPLES, &m_maxSamples);
		LOG_INFO(fmt::format("ℹ️ Scene MSAA: x{}", m_scene.sampleCount));

		m_backBufferSize = SIV3D_ENGINE(Window)->getState().frameBufferSize;
		m_sceneState.configure(SceneConfig{}, Window::GetState());
		m_scene = createSceneBuffers(m_sceneState.renderResolution(), m_scene.sampleCount);
		clearScene();
		clearBackBuffer();
	}

	void CRenderer_GL4::waitForFrame()
	{
		// no-op
	}

	void CRenderer_GL4::beginFrame()
	{
		m_sceneStyle.beginFrame();
		clearScene();

		if (const Size frameBufferSize = SIV3D_ENGINE(Window)->getState().frameBufferSize;
			(frameBufferSize != m_backBufferSize) && (0 < frameBufferSize.x) && (0 < frameBufferSize.y))
		{
			LOG_DEBUG(fmt::format("CRenderer_GL4: back buffer resized to {}", frameBufferSize));
			m_backBufferSize = frameBufferSize;
		}

		clearBackBuffer();
		updateSceneBufferSize();
	}

	void CRenderer_GL4::flush()
	{
		SIV3D_ENGINE(Renderer2D)->flush();

		renderSceneToBackBuffer();

		::glFlush();
	}

	bool CRenderer_GL4::present()
	{
		::glfwSwapBuffers(m_window);
		return true;
	}

	SceneStyle& CRenderer_GL4::getSceneStyle() noexcept
	{
		return m_sceneStyle;
	}

	void CRenderer_GL4::configureScene(const SceneConfig& config)
	{
		auto state = m_sceneState;
		state.configure(config, Window::GetState());
		applySceneState(state, m_scene.sampleCount);
	}

	SceneConfig CRenderer_GL4::getSceneConfig() const noexcept
	{
		return m_sceneState.config;
	}

	void CRenderer_GL4::setSceneSampleCount(const uint32 sampleCount)
	{
		applySceneState(m_sceneState, sampleCount);
	}

	uint32 CRenderer_GL4::getSceneSampleCount() const noexcept
	{
		return m_scene.sampleCount;
	}

	const Size& CRenderer_GL4::getSceneSize() const noexcept
	{
		return m_sceneState.sceneSize;
	}

	const Size& CRenderer_GL4::getSceneBufferSize() const noexcept
	{
		return m_scene.size;
	}

	std::pair<double, RectF> CRenderer_GL4::getLetterboxComposition() const noexcept
	{
		return m_sceneState.composition();
	}

	void CRenderer_GL4::updateSceneSize()
	{
		updateSceneBufferSize();
	}

	void CRenderer_GL4::setVSyncEnabled(const bool enabled)
	{
		m_vSyncEnabled = enabled;
		::glfwSwapInterval(m_vSyncEnabled ? 1 : 0);
	}

	bool CRenderer_GL4::isVSyncEnabled() const
	{
		return m_vSyncEnabled;
	}

	bool CRenderer_GL4::captureScreenshot()
	{
		resolveScene();

		const Size size = m_scene.size;
		m_screenCapture.resize(size);

		::glBindFramebuffer(GL_READ_FRAMEBUFFER, m_scene.framebuffer);
		::glReadBuffer(GL_COLOR_ATTACHMENT0);
		::glPixelStorei(GL_PACK_ALIGNMENT, 4);
		::glReadPixels(0, 0, size.x, size.y, GL_RGBA, GL_UNSIGNED_BYTE, m_screenCapture.data());
		::glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

		// The capture is opaque like the window it shows.
		for (Color& pixel : m_screenCapture)
		{
			pixel.a = 255;
		}

		return true;
	}

	const Image& CRenderer_GL4::getScreenCapture() const
	{
		return m_screenCapture;
	}

	void CRenderer_GL4::bindSceneFramebuffer()
	{
		m_scene.resolved = false;
		::glBindFramebuffer(GL_FRAMEBUFFER, ((1 < m_scene.sampleCount) ? m_scene.msaaFramebuffer : m_scene.framebuffer));
	}

	bool CRenderer_GL4::supportsSceneSampleCount(const uint32 sampleCount) const
	{
		if (sampleCount == 1)
		{
			return true;
		}

		if ((sampleCount == 0) || (static_cast<uint32>(m_maxSamples) < sampleCount))
		{
			return false;
		}

		// GL may allocate more samples than requested.
		GLuint renderbuffer = 0;
		::glGenRenderbuffers(1, &renderbuffer);
		::glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
		::glRenderbufferStorageMultisample(GL_RENDERBUFFER, static_cast<GLsizei>(sampleCount), GL_RGBA8, 1, 1);
		GLint samples = 0;
		::glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &samples);
		::glBindRenderbuffer(GL_RENDERBUFFER, 0);
		::glDeleteRenderbuffers(1, &renderbuffer);
		return (static_cast<uint32>(samples) == sampleCount);
	}

	GLuint CRenderer_GL4::getSceneTexture() const noexcept
	{
		return m_scene.texture;
	}

	GLuint CRenderer_GL4::getSceneMSAARenderbuffer() const noexcept
	{
		return m_scene.msaaRenderbuffer;
	}

	CRenderer_GL4::SceneBuffers CRenderer_GL4::createSceneBuffers(const Size size, const uint32 sampleCount) const
	{
		if (not supportsSceneSampleCount(sampleCount))
		{
			throw Error{ fmt::format("Scene MSAA sample count {} is not supported by the GPU", sampleCount) };
		}

		SceneBuffers buffers{ .sampleCount = sampleCount, .size = size };

		// The presented texture survives a sample count change.
		if (m_scene.texture && (m_scene.size == size))
		{
			buffers.texture = m_scene.texture;
			buffers.framebuffer = m_scene.framebuffer;
		}
		else
		{
			::glGenTextures(1, &buffers.texture);
			::glBindTexture(GL_TEXTURE_2D, buffers.texture);
			::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
			::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.x, size.y, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			::glBindTexture(GL_TEXTURE_2D, 0);

			::glGenFramebuffers(1, &buffers.framebuffer);
			::glBindFramebuffer(GL_FRAMEBUFFER, buffers.framebuffer);
			::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, buffers.texture, 0);
			CheckFramebuffer("scene");
		}

		if (1 < sampleCount)
		{
			::glGenRenderbuffers(1, &buffers.msaaRenderbuffer);
			::glBindRenderbuffer(GL_RENDERBUFFER, buffers.msaaRenderbuffer);
			::glRenderbufferStorageMultisample(GL_RENDERBUFFER, static_cast<GLsizei>(sampleCount), GL_RGBA8, size.x, size.y);
			::glBindRenderbuffer(GL_RENDERBUFFER, 0);

			::glGenFramebuffers(1, &buffers.msaaFramebuffer);
			::glBindFramebuffer(GL_FRAMEBUFFER, buffers.msaaFramebuffer);
			::glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, buffers.msaaRenderbuffer);
			CheckFramebuffer("MSAA scene");
		}

		::glBindFramebuffer(GL_FRAMEBUFFER, 0);
		return buffers;
	}

	void CRenderer_GL4::DestroySceneBuffers(SceneBuffers& buffers, const SceneBuffers& next)
	{
		if (buffers.msaaFramebuffer)
		{
			::glDeleteFramebuffers(1, &buffers.msaaFramebuffer);
		}

		if (buffers.msaaRenderbuffer)
		{
			::glDeleteRenderbuffers(1, &buffers.msaaRenderbuffer);
		}

		if (buffers.framebuffer && (buffers.framebuffer != next.framebuffer))
		{
			::glDeleteFramebuffers(1, &buffers.framebuffer);
		}

		if (buffers.texture && (buffers.texture != next.texture))
		{
			::glDeleteTextures(1, &buffers.texture);
		}

		buffers = SceneBuffers{ .sampleCount = buffers.sampleCount };
	}

	void CRenderer_GL4::clearScene()
	{
		bindSceneFramebuffer();
		ClearBoundFramebuffer(m_scene.size, m_sceneStyle.getFrameBackgroundColor());
		::glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}

	void CRenderer_GL4::clearBackBuffer()
	{
		::glBindFramebuffer(GL_FRAMEBUFFER, 0);
		const ColorF& letterbox = m_sceneStyle.letterboxColor;
		ClearBoundFramebuffer(m_backBufferSize, ColorF{ letterbox.r, letterbox.g, letterbox.b, 1.0 });
	}

	void CRenderer_GL4::resolveScene()
	{
		if ((m_scene.sampleCount <= 1) || m_scene.resolved)
		{
			return;
		}

		const Size size = m_scene.size;
		::glBindFramebuffer(GL_READ_FRAMEBUFFER, m_scene.msaaFramebuffer);
		::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_scene.framebuffer);
		::glBlitFramebuffer(0, 0, size.x, size.y, 0, 0, size.x, size.y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		::glBindFramebuffer(GL_FRAMEBUFFER, 0);
		m_scene.resolved = true;
	}

	void CRenderer_GL4::renderSceneToBackBuffer()
	{
		if ((m_backBufferSize.x <= 0) || (m_backBufferSize.y <= 0))
		{
			return;
		}

		const Size sceneSize = m_scene.size;

		// Always resolve into the scene texture first: a blit from a multisampled
		// framebuffer requires identical read and draw formats, and the window's
		// format is not ours to choose.
		resolveScene();

		// The window's row 0 is its bottom row, so the destination rectangle is flipped.
		const auto [s, viewRect] = getLetterboxComposition();
		const GLint x0 = static_cast<GLint>(std::lround(viewRect.x));
		const GLint x1 = static_cast<GLint>(std::lround(viewRect.x + viewRect.w));
		const GLint top = static_cast<GLint>(std::lround(m_backBufferSize.y - viewRect.y));
		const GLint bottom = static_cast<GLint>(std::lround(m_backBufferSize.y - (viewRect.y + viewRect.h)));
		const GLenum filter = ((m_sceneState.config.scalingFilter == TextureFilter::Linear) ? GL_LINEAR : GL_NEAREST);

		::glBindFramebuffer(GL_READ_FRAMEBUFFER, m_scene.framebuffer);
		::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
		::glBlitFramebuffer(0, 0, sceneSize.x, sceneSize.y, x0, top, x1, bottom, GL_COLOR_BUFFER_BIT, filter);
		::glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}

	void CRenderer_GL4::updateSceneBufferSize()
	{
		auto state = m_sceneState;
		state.updateWindow(Window::GetState());
		applySceneState(state, m_scene.sampleCount);
	}

	void CRenderer_GL4::applySceneState(const SceneMisc::RenderState& state, const uint32 sampleCount)
	{
		const bool stateChanged = (state != m_sceneState);
		const bool samplesChanged = (sampleCount != m_scene.sampleCount);

		if (not stateChanged && not samplesChanged)
		{
			return;
		}

		SceneMisc::ValidateSceneSize(state.sceneSize);
		const Size renderResolution = state.renderResolution();
		SceneMisc::ValidateSceneSize(renderResolution);
		const bool dimensionsChanged = ((renderResolution != getSceneBufferSize()) || (state.sceneSize != m_sceneState.sceneSize));
		const bool replaceBuffer = ((renderResolution != getSceneBufferSize()) || samplesChanged);

		if (replaceBuffer)
		{
			const SceneBuffers buffers = createSceneBuffers(renderResolution, sampleCount);
			DestroySceneBuffers(m_scene, buffers);
			m_scene = buffers;
		}

		if (dimensionsChanged || samplesChanged)
		{
			clearScene();
			clearBackBuffer();
		}

		if (dimensionsChanged)
		{
			SIV3D_ENGINE(Renderer2D)->setSceneScale(Float2{ (float(renderResolution.x) / state.sceneSize.x), (float(renderResolution.y) / state.sceneSize.y) });
		}

		if (stateChanged)
		{
			m_sceneState = state;
			SIV3D_ENGINE(Cursor)->updateBaseWindowTransform();
		}
	}
}
