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

# include <cerrno>
# include <cstring>
# include <filesystem>
# include <poll.h>
# include <sys/eventfd.h>
# include <sys/inotify.h>
# include <unistd.h>
# include <Siv3D/EngineLog.hpp>
# include <Siv3D/RangeFormatter.hpp>
# include <Siv3D/FileSystem.hpp>
# include <Siv3D/Unicode.hpp>
# include "DirectoryWatcherDetail.hpp"

namespace s3d
{
	namespace
	{
		static constexpr uint32 WatchMask = (IN_CREATE | IN_DELETE | IN_MODIFY | IN_CLOSE_WRITE
			| IN_MOVED_FROM | IN_MOVED_TO | IN_ONLYDIR | IN_EXCL_UNLINK);

		static void CloseIfOpen(int& fd) noexcept
		{
			if (fd != -1)
			{
				::close(fd);
				fd = -1;
			}
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	(destructor)
	//
	////////////////////////////////////////////////////////////////

	DirectoryWatcher::DirectoryWatcherDetail::~DirectoryWatcherDetail()
	{
		if (m_thread.joinable())
		{
			const uint64 stop = 1;
			[[maybe_unused]] const ssize_t written = ::write(m_stopEvent, &stop, sizeof(stop));
			m_thread.join();
		}

		const bool started = (m_inotify != -1);
		CloseIfOpen(m_inotify);
		CloseIfOpen(m_stopEvent);

		if (started)
		{
			LOG_INFO(fmt::format("ℹ️ DirectoryWatcher: Stopped watching `{}`", m_directory.toUTF8()));
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	start
	//
	////////////////////////////////////////////////////////////////

	bool DirectoryWatcher::DirectoryWatcherDetail::start(const FilePathView directory, const Array<String>& applicableExtensions)
	{
		if (directory.isEmpty()
			|| (not FileSystem::IsDirectory(directory)))
		{
			LOG_FAIL(fmt::format("❌ DirectoryWatcherDetail::start(): `{}` is not a directory", directory.toUTF8()));
			return false;
		}

		m_directory = FileSystem::FullPath(directory);
		m_extensionFilter.set(applicableExtensions);

		m_inotify = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
		m_stopEvent = ::eventfd(0, (EFD_NONBLOCK | EFD_CLOEXEC));

		if ((m_inotify == -1) || (m_stopEvent == -1))
		{
			LOG_FAIL(fmt::format("❌ DirectoryWatcherDetail::start(): Failed to create an inotify instance ({})", std::strerror(errno)));
			CloseIfOpen(m_inotify);
			CloseIfOpen(m_stopEvent);
			return false;
		}

		std::string root = m_directory.toUTF8();

		if (not root.ends_with('/'))
		{
			root.push_back('/');
		}

		// The watched directory itself may be a symbolic link; the subdirectories found inside are not followed.
		Array<FileChange> unused;
		watchTree(root, false, unused);

		if (m_watchedDirectories.empty())
		{
			CloseIfOpen(m_inotify);
			CloseIfOpen(m_stopEvent);
			return false;
		}

		m_thread = std::jthread{ [this] { run(); } };

		if (m_extensionFilter)
		{
			LOG_INFO(fmt::format("ℹ️ DirectoryWatcher: Started to watch `{}`. applicableExtensions = {}", m_directory.toUTF8(), Format(m_extensionFilter.getSortedExtensions()).toUTF8()));
		}
		else
		{
			LOG_INFO(fmt::format("ℹ️ DirectoryWatcher: Started to watch `{}`", m_directory.toUTF8()));
		}

		return true;
	}

	////////////////////////////////////////////////////////////////
	//
	//	isActive
	//
	////////////////////////////////////////////////////////////////

	bool DirectoryWatcher::DirectoryWatcherDetail::isActive() const
	{
		return (m_inotify != -1);
	}

	////////////////////////////////////////////////////////////////
	//
	//	extractChanges
	//
	////////////////////////////////////////////////////////////////

	void DirectoryWatcher::DirectoryWatcherDetail::extractChanges(Array<FileChange>& fileChanges)
	{
		std::lock_guard lock{ m_fileChanges.mutex };

		fileChanges.swap(m_fileChanges.fileChanges);

		m_fileChanges.fileChanges.clear();
	}

	////////////////////////////////////////////////////////////////
	//
	//	clearChanges
	//
	////////////////////////////////////////////////////////////////

	void DirectoryWatcher::DirectoryWatcherDetail::clearChanges()
	{
		std::lock_guard lock{ m_fileChanges.mutex };

		m_fileChanges.fileChanges.clear();
	}

	////////////////////////////////////////////////////////////////
	//
	//	directory
	//
	////////////////////////////////////////////////////////////////

	const FilePath& DirectoryWatcher::DirectoryWatcherDetail::directory() const noexcept
	{
		return m_directory;
	}

	////////////////////////////////////////////////////////////////
	//
	//	applicableExtensions
	//
	////////////////////////////////////////////////////////////////

	const Array<String>& DirectoryWatcher::DirectoryWatcherDetail::applicableExtensions() const
	{
		return m_extensionFilter.getSortedExtensions();
	}

	////////////////////////////////////////////////////////////////
	//
	//	(private function)
	//
	////////////////////////////////////////////////////////////////

	void DirectoryWatcher::DirectoryWatcherDetail::watchTree(const std::string& directory, const bool reportContents, Array<FileChange>& changes)
	{
		const uint32 mask = (m_watchedDirectories.empty() ? WatchMask : (WatchMask | IN_DONT_FOLLOW));
		const int watch = ::inotify_add_watch(m_inotify, directory.c_str(), mask);

		if (watch == -1)
		{
			LOG_FAIL(fmt::format("❌ DirectoryWatcher: Failed to watch `{}` ({})", directory, std::strerror(errno)));
			return;
		}

		m_watchedDirectories[watch] = directory;

		// Entries created before the watch was added produce no events. A new directory
		// reports them, so a tree created at once is reported like a recursive watch would.
		std::error_code error;
		for (std::filesystem::directory_iterator it{ directory, std::filesystem::directory_options::skip_permission_denied, error }, end;
			(not error) && (it != end); it.increment(error))
		{
			const bool isDirectory = std::filesystem::is_directory(it->symlink_status(error));
			const std::string path = it->path().string();

			if (reportContents)
			{
				push(changes, Unicode::FromUTF8(path), FileChangeAction::Added, isDirectory);
			}

			if (isDirectory)
			{
				watchTree(path + '/', reportContents, changes);
			}
		}
	}

	void DirectoryWatcher::DirectoryWatcherDetail::unwatchTree(const std::string& directory)
	{
		std::erase_if(m_watchedDirectories, [&](const auto& watched)
			{
				if (watched.second.starts_with(directory))
				{
					::inotify_rm_watch(m_inotify, watched.first);
					return true;
				}

				return false;
			});
	}

	void DirectoryWatcher::DirectoryWatcherDetail::push(Array<FileChange>& changes, FilePath&& path, const FileChangeAction action, const bool isDirectory) const
	{
		if (isDirectory)
		{
			path.push_back(U'/');
		}
		else if (m_extensionFilter && (not m_extensionFilter.includes(FileSystem::Extension(path))))
		{
			return;
		}

		// A write is reported by both IN_MODIFY and IN_CLOSE_WRITE.
		if (changes && (changes.back().action == action) && (changes.back().path == path))
		{
			return;
		}

		changes.push_back({ std::move(path), action });
	}

	void DirectoryWatcher::DirectoryWatcherDetail::readEvents()
	{
		alignas(inotify_event) char buffer[64 * 1024];
		Array<FileChange> changes;

		for (;;)
		{
			const ssize_t size = ::read(m_inotify, buffer, sizeof(buffer));

			if (size <= 0)
			{
				break;
			}

			for (const char* p = buffer; p < (buffer + size);)
			{
				const inotify_event* event = reinterpret_cast<const inotify_event*>(p);
				p += (sizeof(inotify_event) + event->len);

				if (event->mask & IN_Q_OVERFLOW)
				{
					LOG_FAIL(fmt::format("❌ DirectoryWatcher: The inotify queue overflowed and changes in `{}` were lost", m_directory.toUTF8()));
					continue;
				}

				if (event->mask & IN_IGNORED)
				{
					m_watchedDirectories.erase(event->wd);
					continue;
				}

				const auto it = m_watchedDirectories.find(event->wd);

				if ((it == m_watchedDirectories.end()) || (event->len == 0))
				{
					continue;
				}

				const std::string path = (it->second + event->name);
				const bool isDirectory = (event->mask & IN_ISDIR);

				if (event->mask & IN_CREATE)
				{
					push(changes, Unicode::FromUTF8(path), FileChangeAction::Added, isDirectory);

					if (isDirectory)
					{
						watchTree(path + '/', true, changes);
					}
				}
				else if (event->mask & IN_MOVED_TO)
				{
					push(changes, Unicode::FromUTF8(path), FileChangeAction::Added, isDirectory);

					if (isDirectory)
					{
						watchTree(path + '/', false, changes);
					}
				}
				else if (event->mask & IN_DELETE)
				{
					push(changes, Unicode::FromUTF8(path), FileChangeAction::Removed, isDirectory);
				}
				else if (event->mask & IN_MOVED_FROM)
				{
					push(changes, Unicode::FromUTF8(path), FileChangeAction::Removed, isDirectory);

					// The moved watches keep following the inodes; IN_MOVED_TO watches the new paths again.
					if (isDirectory)
					{
						unwatchTree(path + '/');
					}
				}
				else if (event->mask & (IN_MODIFY | IN_CLOSE_WRITE))
				{
					push(changes, Unicode::FromUTF8(path), FileChangeAction::Modified, isDirectory);
				}
			}
		}

		if (changes)
		{
			std::lock_guard lock{ m_fileChanges.mutex };

			m_fileChanges.fileChanges.append(changes);
		}
	}

	void DirectoryWatcher::DirectoryWatcherDetail::run()
	{
		pollfd fds[2] =
		{
			{ .fd = m_inotify, .events = POLLIN, .revents = 0 },
			{ .fd = m_stopEvent, .events = POLLIN, .revents = 0 },
		};

		for (;;)
		{
			if (::poll(fds, 2, -1) == -1)
			{
				if (errno == EINTR)
				{
					continue;
				}

				LOG_FAIL(fmt::format("❌ DirectoryWatcher: poll() failed ({})", std::strerror(errno)));
				return;
			}

			if (fds[1].revents != 0)
			{
				return;
			}

			if (fds[0].revents & POLLIN)
			{
				readEvents();
			}
		}
	}
}
