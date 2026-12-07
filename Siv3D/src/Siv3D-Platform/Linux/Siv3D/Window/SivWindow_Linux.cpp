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

# include <Siv3D/WindowState.hpp>
# include <Siv3D/Rect.hpp>
# include <Siv3D/Window/IWindow.hpp>
# include <Siv3D/Window/WindowUtility.hpp>
# include <Siv3D/Engine/Siv3DEngine.hpp>
# include <Siv3D/GLFW/GLFW.hpp>

namespace s3d
{
	namespace
	{
		[[nodiscard]]
		static Rect GetWorkArea(GLFWmonitor* monitor)
		{
			Rect workArea{ 0, 0, 0, 0 };
			::glfwGetMonitorWorkarea(monitor, &workArea.x, &workArea.y, &workArea.w, &workArea.h);
			return workArea;
		}

		static void CenterToWorkArea(const Rect& workArea)
		{
			const Rect windowBounds = SIV3D_ENGINE(Window)->getState().bounds;
			const Point pos = (workArea.pos + (workArea.size - windowBounds.size) / 2);
			SIV3D_ENGINE(Window)->setPos(pos);
		}
	}

	namespace WindowMisc
	{
		bool CenterWindowOnCurrentScreen()
		{
			SIV3D_ENGINE(Window)->show();
			if (SIV3D_ENGINE(Window)->getState().fullscreen) { return false; }

			int32 monitorCount = 0;
			GLFWmonitor** monitors = ::glfwGetMonitors(&monitorCount);

			if (monitorCount <= 0)
			{
				return false;
			}

			// The current monitor is the one whose work area contains the window center.
			const Point windowCenter = SIV3D_ENGINE(Window)->getState().bounds.center().asPoint();
			Rect workArea = GetWorkArea(monitors[0]);

			for (int32 i = 0; i < monitorCount; ++i)
			{
				if (const Rect area = GetWorkArea(monitors[i]);
					area.contains(windowCenter))
				{
					workArea = area;
					break;
				}
			}

			CenterToWorkArea(workArea);
			return true;
		}

		bool CenterWindowOnScreen(const size_t monitorIndex)
		{
			SIV3D_ENGINE(Window)->show();
			if (SIV3D_ENGINE(Window)->getState().fullscreen) { return false; }

			int32 monitorCount = 0;
			GLFWmonitor** monitors = ::glfwGetMonitors(&monitorCount);

			if (static_cast<size_t>(Max(monitorCount, 0)) <= monitorIndex)
			{
				return false;
			}

			CenterToWorkArea(GetWorkArea(monitors[monitorIndex]));
			return true;
		}
	}
}
