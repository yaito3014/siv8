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
# include <Siv3D/Renderer/IRenderer.hpp>
# include <Siv3D/Image.hpp>
# include <Siv3D/Scene.hpp>
# include <Siv3D/Scene/SceneStyle.hpp>
# include <Siv3D/Scene/SceneUtility.hpp>
# include <Siv3D/Common/OpenGL.hpp>

namespace s3d
{
	class CRenderer_GL4 final : public ISiv3DRenderer
	{
	public:

		~CRenderer_GL4() override;

		StringView getName() const override;

		void init() override;

		void waitForFrame() override;

		void beginFrame() override;

		void flush() override;

		bool present() override;

		SceneStyle& getSceneStyle() noexcept override;

		void configureScene(const SceneConfig& config) override;

		SceneConfig getSceneConfig() const noexcept override;

		void setSceneSampleCount(uint32 sampleCount) override;

		uint32 getSceneSampleCount() const noexcept override;

		const Size& getSceneSize() const noexcept override;

		const Size& getSceneBufferSize() const noexcept override;

		std::pair<double, RectF> getLetterboxComposition() const noexcept override;

		void updateSceneSize() override;

		void setVSyncEnabled(bool enabled) override;

		bool isVSyncEnabled() const override;

		bool captureScreenshot() override;

		const Image& getScreenCapture() const override;

		/// @brief Binds the framebuffer the 2D renderer draws the scene into.
		void bindSceneFramebuffer();

		/// @brief Returns whether a scene with exactly `sampleCount` samples per pixel can be created.
		[[nodiscard]]
		bool supportsSceneSampleCount(uint32 sampleCount) const;

		/// @brief Returns the single-sample scene texture that is presented and captured.
		[[nodiscard]]
		GLuint getSceneTexture() const noexcept;

		/// @brief Returns the multisample renderbuffer the scene is drawn into, or 0 without MSAA.
		[[nodiscard]]
		GLuint getSceneMSAARenderbuffer() const noexcept;

		void renderSceneToBackBuffer();

	private:

		// The scene is drawn into `msaaFramebuffer` (or `framebuffer` without MSAA), then
		// resolved into `texture` / `framebuffer`, which is letterboxed onto the window
		// and read for screenshots. Row 0 of every scene image is its top row.
		struct SceneBuffers
		{
			uint32 sampleCount = FromEnum(Scene::DefaultMSAASampleCount);

			Size size{ 0, 0 };

			GLuint msaaFramebuffer = 0;

			GLuint msaaRenderbuffer = 0;

			GLuint framebuffer = 0;

			GLuint texture = 0;

			// Whether `texture` holds the current frame of a multisampled scene.
			bool resolved = false;
		};

		[[nodiscard]]
		SceneBuffers createSceneBuffers(Size size, uint32 sampleCount) const;

		// Deletes the objects of `buffers` that `next` does not take over.
		static void DestroySceneBuffers(SceneBuffers& buffers, const SceneBuffers& next);

		void clearScene();

		void clearBackBuffer();

		void resolveScene();

		void updateSceneBufferSize();

		void applySceneState(const SceneMisc::RenderState& state, uint32 sampleCount);

		GLFWwindow* m_window = nullptr;

		SceneStyle m_sceneStyle;

		SceneMisc::RenderState m_sceneState;

		SceneBuffers m_scene;

		Size m_backBufferSize{ 0, 0 };

		GLint m_maxSamples = 1;

		bool m_vSyncEnabled = true;

		Image m_screenCapture;
	};
}
