/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "scene_loader.hh"
#include "../madnight.hh"

#include <EASTL/fixed_string.h>
#include <EASTL/string_view.h>
#include <psyqo/xprintf.h>

psyqo::Coroutine<> SceneLoader::LoadScene(const eastl::string_view& sceneFile, eastl::vector<LoadQueue>& queue) {
	// load the file from the archive
	auto buffer = co_await g_madnightEngine.m_archiveHelper.LoadFile(sceneFile);
	uint8_t* data = buffer.data();
	size_t size = buffer.size();

	if (!data || !size) {
		buffer.clear();
		printf("SCENE: Failed to load file or it has no file size.\n");
		co_return;
	}

	uint8_t* ptr = data;

	// magic check
	eastl::fixed_string<char, 8> magic(reinterpret_cast<char*>(ptr), 8);
	if (magic.compare("SCENEBIN")) {
		printf("SCENE: Header magic is invalid, aborting.\n");
		buffer.clear();

		co_return;
	}
	ptr += 8;

	// version 1 has a uint8_t file count here. version 2 has a 0 here, then the version byte and
	// a uint16_t file count. a version 1 file with 0 files ends after that 0, so a 0 followed by
	// more data can only be version 2.
	uint16_t fileCount = 0;
	uint8_t firstByte = *ptr++;
	if (firstByte == 0 && size > 9) {
		uint8_t version = *ptr++;
		if (version != SCENEBIN_VERSION) {
			printf("SCENE: Unsupported version %d, aborting.\n", version);
			buffer.clear();

			co_return;
		}

		__builtin_memcpy(&fileCount, ptr, sizeof(uint16_t));
		ptr += sizeof(uint16_t);
	} else {
		fileCount = firstByte;
	}
	queue.reserve(queue.size() + fileCount);

	for (int i = 0; i < fileCount; i++) {
		// file type
		uint8_t typeByte = 0;
		__builtin_memcpy(&typeByte, ptr, sizeof(uint8_t));
		ptr += sizeof(uint8_t);
		LoadFileType type = static_cast<LoadFileType>(typeByte);

		// how long is the file name
		uint8_t nameLen = 0;
		__builtin_memcpy(&nameLen, ptr, sizeof(uint8_t));
		ptr += sizeof(uint8_t);

		if (nameLen > MAX_ARCHIVE_FILE_NAME_LEN) {
			printf("SCENE: Corrupt entry %d, name too long (%d).\n", i, nameLen);
			buffer.clear();
			co_return;
		}

		// file name
		eastl::fixed_string<char, MAX_ARCHIVE_FILE_NAME_LEN + 1> fileName(reinterpret_cast<char*>(ptr), nameLen);
		ptr += nameLen;

		// if its a tim then we have extra data like x, y, clutx, cluty, and flags
		if (type == LoadFileType::TEXTURE || type == LoadFileType::TEXTURE_EXTRA || type == LoadFileType::FONT) {
			uint16_t vramX = 0, vramY = 0, clutX = 0, clutY = 0;
			uint32_t flags = 0;

			__builtin_memcpy(&vramX, ptr, sizeof(uint16_t));
			ptr += sizeof(uint16_t);

			__builtin_memcpy(&vramY, ptr, sizeof(uint16_t));
			ptr += sizeof(uint16_t);

			__builtin_memcpy(&clutX, ptr, sizeof(uint16_t));
			ptr += sizeof(uint16_t);

			__builtin_memcpy(&clutY, ptr, sizeof(uint16_t));
			ptr += sizeof(uint16_t);

			if (type == LoadFileType::TEXTURE_EXTRA) {
				__builtin_memcpy(&flags, ptr, sizeof(uint32_t));
				ptr += sizeof(uint32_t);
			}

			// add this to the out queue
			queue.push_back({{fileName.data(), fileName.length()}, type, vramX, vramY, clutX, clutY, flags});
		} else { // add this to the out queue
			queue.push_back({{fileName.data(), fileName.length()}, type});
		}
	}

	buffer.clear();
	printf("SCENE: Successfully added %d files to the load queue.\n", queue.size());
}
