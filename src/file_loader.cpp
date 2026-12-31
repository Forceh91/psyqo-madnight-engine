/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "file_loader.hh"
#include "animation/animation_manager.hh"
#include "core/object/gameobject_manager.hh"
#include "font/font_manager.hh"
#include "helpers/load_queue.hh"
#include "madnight.hh"
#include "mesh/colbin_manager.hh"
#include "mesh/mesh_manager.hh"
#include "scenes/scene_loader.hh"
#include "sound/mod_sound.hh"
#include "sound/sound_manager.hh"

#include <psyqo/xprintf.h>

psyqo::Coroutine<> FileLoader::LoadFiles(eastl::vector<LoadQueue>&& files, bool clearPools) {
	if (clearPools) {
		g_madnightEngine.m_gameObjectManager.Dump();
		g_madnightEngine.m_billboardManager.Dump();
		g_madnightEngine.m_particleEmitterManager.Dump();
		g_madnightEngine.m_meshManager.Dump();
		g_madnightEngine.m_textureManager.Dump();
		g_madnightEngine.m_colbinManager.Dump();
		g_madnightEngine.m_soundManager.Dump();
	}

	if (!files.size()) {
		co_return;
	}

	// copy the queue over to the class and begin FIFO work
	m_queue = eastl::move(files);
	m_totalFiles = m_queue.size();
	m_loadedFiles = 0;

	// FIFO worklist, both the initial m_queue and any nested scene's contents load in reverse order
	// nothing in here should depend on the other existing.
	while (m_loadedFiles != m_totalFiles) {
		if (m_loadedFiles >= m_totalFiles) {
			printf("[FILE_LOADER] Index is out of range, aborting.\n");
			break;
		}

		auto const& file = m_queue[m_loadedFiles];
		switch (file.type) {
		case LoadFileType::OBJECT: {
			MeshBin* out = nullptr;
			co_await g_madnightEngine.m_meshManager.LoadMesh(file.name, &out);
			break;
		}

		case LoadFileType::TEXTURE:
		case LoadFileType::TEXTURE_EXTRA: {
			TimFile* out = nullptr;
			co_await g_madnightEngine.m_textureManager.LoadTIM(file.name, file.x, file.y, file.clutX, file.clutY, &out,
															   file.flags);
			break;
		}

		case LoadFileType::MOD_FILE: {
			ModSoundFile* out = nullptr;
			co_await g_madnightEngine.m_modSoundManager.LoadMODSound(file.name, &out);
			break;
		}

		case LoadFileType::ANIMATION:
		case LoadFileType::ANIMATION_KEEP: {
			co_await g_madnightEngine.m_animationManager.LoadAnimation(file.name,
																	   file.type == LoadFileType::ANIMATION_KEEP);
			break;
		}

		case LoadFileType::COLBIN: {
			ColBin* out = nullptr;
			co_await g_madnightEngine.m_colbinManager.LoadColbin(file.name, &out);
			break;
		}

		case LoadFileType::VAG: {
			VagEntry* out = nullptr;
			co_await g_madnightEngine.m_soundManager.LoadVAGFile(file.name, &out);
			break;
		}

		case LoadFileType::FONT: {
			FontBin* out = nullptr;
			co_await g_madnightEngine.m_fontManager.LoadFont(file.name, file.x, file.y, file.clutX, file.clutY, &out);
			break;
		}

		case LoadFileType::SCENE: {
			auto before = m_totalFiles;
			co_await m_sceneLoader.LoadScene(file.name, m_queue);
			m_totalFiles += m_queue.size() - before;
			break;
		}

		case LoadFileType::LEVEL: {
			co_await g_madnightEngine.m_levelbinLoader.LoadLevel(file.name);
			break;
		}
		}

		m_loadedFiles++;
	}

	m_queue.set_capacity(0);
}
