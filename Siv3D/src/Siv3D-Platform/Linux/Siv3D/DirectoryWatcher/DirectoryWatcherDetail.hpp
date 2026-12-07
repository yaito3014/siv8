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
# include <mutex>
# include <string>
# include <thread>
# include <unordered_map>
# include <Siv3D/DirectoryWatcher.hpp>
# include <Siv3D/ExtensionFilter/ExtensionFilter.hpp>

namespace s3d
{
	class DirectoryWatcher::DirectoryWatcherDetail
	{
	public:

		////////////////////////////////////////////////////////////////
		//
		//	(constructor)
		//
		////////////////////////////////////////////////////////////////

		DirectoryWatcherDetail() = default;

		////////////////////////////////////////////////////////////////
		//
		//	(destructor)
		//
		////////////////////////////////////////////////////////////////

		~DirectoryWatcherDetail();

		////////////////////////////////////////////////////////////////
		//
		//	start
		//
		////////////////////////////////////////////////////////////////

		bool start(const FilePathView directory, const Array<String>& applicableExtensions);

		////////////////////////////////////////////////////////////////
		//
		//	isActive
		//
		////////////////////////////////////////////////////////////////

		bool isActive() const;

		////////////////////////////////////////////////////////////////
		//
		//	extractChanges
		//
		////////////////////////////////////////////////////////////////

		void extractChanges(Array<FileChange>& fileChanges);

		////////////////////////////////////////////////////////////////
		//
		//	clearChanges
		//
		////////////////////////////////////////////////////////////////

		void clearChanges();

		////////////////////////////////////////////////////////////////
		//
		//	directory
		//
		////////////////////////////////////////////////////////////////

		const FilePath& directory() const noexcept;

		////////////////////////////////////////////////////////////////
		//
		//	applicableExtensions
		//
		////////////////////////////////////////////////////////////////

		[[nodiscard]]
		const Array<String>& applicableExtensions() const;

	private:

		FilePath m_directory;

		ExtensionFilter m_extensionFilter;

		int m_inotify = -1;

		// Wakes the worker thread from poll() for shutdown.
		int m_stopEvent = -1;

		std::jthread m_thread;

		// inotify has no recursive watch, so every directory of the tree has its own
		// watch descriptor. Accessed by the worker thread only once it has started.
		std::unordered_map<int, std::string> m_watchedDirectories;

		struct FileChanges
		{
			std::mutex mutex;

			Array<FileChange> fileChanges;

		} m_fileChanges;

		void watchTree(const std::string& directory, bool reportContents, Array<FileChange>& changes);

		void unwatchTree(const std::string& directory);

		void push(Array<FileChange>& changes, FilePath&& path, FileChangeAction action, bool isDirectory) const;

		void readEvents();

		void run();
	};
}
