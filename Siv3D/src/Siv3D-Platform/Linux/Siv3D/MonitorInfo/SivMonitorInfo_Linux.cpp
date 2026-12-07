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

# include <Siv3D/MonitorInfo.hpp>
# include <Siv3D/Error.hpp>
# include <Siv3D/Window/IWindow.hpp>
# include <Siv3D/Engine/Siv3DEngine.hpp>
# include <Siv3D/GLFW/GLFW.hpp>

namespace s3d
{
	namespace
	{
		[[nodiscard]]
		static Rect GetDisplayRect(GLFWmonitor* monitor)
		{
			Rect rect = Rect::Empty();
			::glfwGetMonitorPos(monitor, &rect.x, &rect.y);

			if (const GLFWvidmode* vidMode = ::glfwGetVideoMode(monitor))
			{
				rect.size.set(vidMode->width, vidMode->height);
			}

			return rect;
		}
	}

	namespace System
	{
		////////////////////////////////////////////////////////////////
		//
		//	EnumerateMonitors
		//
		////////////////////////////////////////////////////////////////

		Array<MonitorInfo> EnumerateMonitors()
		{
			Array<MonitorInfo> results;

			int32 numMonitors = 0;
			GLFWmonitor** monitors = ::glfwGetMonitors(&numMonitors);
			GLFWmonitor* primary = ::glfwGetPrimaryMonitor();

			for (int32 i = 0; i < numMonitors; ++i)
			{
				GLFWmonitor* monitor = monitors[i];

				Rect workArea = Rect::Empty();
				::glfwGetMonitorWorkarea(monitor, &workArea.x, &workArea.y, &workArea.w, &workArea.h);

				Optional<Size> sizeMillimeter;
				{
					int32 pw = 0, ph = 0;
					::glfwGetMonitorPhysicalSize(monitor, &pw, &ph);
					if ((0 < pw) && (0 < ph))
					{
						sizeMillimeter = Size{ pw, ph };
					}
				}

				Optional<double> scaling;
				{
					float xscale = 1.0f, yscale = 1.0f;
					::glfwGetMonitorContentScale(monitor, &xscale, &yscale);

					if (const double scale = Max(xscale, yscale); 0.0 < scale)
					{
						scaling = scale;
					}
				}

				Optional<double> refreshRate;
				{
					if (const GLFWvidmode* vidMode = ::glfwGetVideoMode(monitor))
					{
						if (0 < vidMode->refreshRate)
						{
							refreshRate = vidMode->refreshRate;
						}
					}
				}

				const Rect displayRect = GetDisplayRect(monitor);

				// GLFW names a monitor after its output (e.g. RandR's "DP-1"), which is also the system's name for it.
				const char* monitorName = ::glfwGetMonitorName(monitor);
				const String name = (monitorName ? Unicode::FromUTF8(monitorName) : String{});

				const MonitorInfo info =
				{
					.name					= name,
					.displayDeviceName		= name,
					.displayRect			= displayRect,
					.workArea				= workArea,
					// Fullscreen switches the monitor to its current video mode.
					.fullscreenResolution	= displayRect.size,
					.sizeMillimeter			= sizeMillimeter,
					.isPrimary				= (monitor == primary),
					.scaling				= scaling,
					.refreshRate			= refreshRate,
				};

				results.push_back(info);
			}

			return results;
		}

		////////////////////////////////////////////////////////////////
		//
		//	GetCurrentMonitor
		//
		////////////////////////////////////////////////////////////////

		MonitorInfo GetCurrentMonitor()
		{
			const Array<MonitorInfo> monitors = EnumerateMonitors();

			if (not monitors)
			{
				throw Error{ "System::GetCurrentMonitor(): No monitor found" };
			}

			const size_t monitorIndex = GetCurrentMonitorIndex();

			if (monitors.size() <= monitorIndex)
			{
				throw Error{ "System::GetCurrentMonitor(): Monitor index out of range" };
			}

			return monitors[monitorIndex];
		}

		////////////////////////////////////////////////////////////////
		//
		//	GetCurrentMonitorIndex
		//
		////////////////////////////////////////////////////////////////

		size_t GetCurrentMonitorIndex()
		{
			GLFWwindow* window = static_cast<GLFWwindow*>(SIV3D_ENGINE(Window)->getHandle());

			int32 numMonitors = 0;
			GLFWmonitor** monitors = ::glfwGetMonitors(&numMonitors);

			if (GLFWmonitor* fullscreenMonitor = ::glfwGetWindowMonitor(window))
			{
				for (int32 i = 0; i < numMonitors; ++i)
				{
					if (monitors[i] == fullscreenMonitor)
					{
						return i;
					}
				}
			}

			// Like MonitorFromWindow() on Windows: the monitor with the largest intersection,
			// and the primary monitor (GLFW lists it first) when the window is on none of them.
			Rect bounds = Rect::Empty();
			::glfwGetWindowPos(window, &bounds.x, &bounds.y);
			::glfwGetWindowSize(window, &bounds.w, &bounds.h);

			size_t result = 0;
			int64 largestArea = 0;

			for (int32 i = 0; i < numMonitors; ++i)
			{
				const Rect displayRect = GetDisplayRect(monitors[i]);
				const int64 w = (Min(bounds.rightX(), displayRect.rightX()) - Max(bounds.x, displayRect.x));
				const int64 h = (Min(bounds.bottomY(), displayRect.bottomY()) - Max(bounds.y, displayRect.y));

				if ((0 < w) && (0 < h) && (largestArea < (w * h)))
				{
					largestArea = (w * h);
					result = i;
				}
			}

			return result;
		}
	}
}
