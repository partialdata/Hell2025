#include "World.h"

#include "Hell/Common/Constants.h"
#include "Hell/Physics/Physics.h"
#include "Hell/ResourceManagement/ResourceManager.h"

#include "Unloved/Characters/Enemies/Kangaroo/Kangaroo.h"
#include "Unloved/Maps/Map.h"
#include "Unloved/Maps/MapData.h"
#include "Unloved/Objects/Props/GameObject.h"
#include "Unloved/Render/Renderer.h"
#include "Unloved/Systems/BloodOLD/BloodSystemOLD.h"
#include "Unloved/Systems/Blood/SpiderBlood.h"
#include "Unloved/Systems/Bullets/BulletSystem.h"
#include "Unloved/Systems/HeightMap/HeightMap.h"
#include "Unloved/Systems/House/HouseBuilder.h"
#include "Unloved/Systems/Map/MapManager.h"
#include "Unloved/Systems/Mirrors/MirrorManager.h"

#include <iostream>
#include <utility>

namespace {
    uint64_t g_generation = 0;
    std::vector<Unloved::Map> g_maps;

    void SetMapTerrain(std::vector<Unloved::Map> maps) {
        g_maps.clear();
        Unloved::World::RefreshOceanPhysics();
        g_maps = std::move(maps);
        Unloved::World::RefreshOceanPhysics();
        Unloved::World::RebuildMapTerrain();
    }
}

namespace Unloved::World {

    void NewRun(const std::string& mapName) {
        MapManager::LoadMapData(mapName);
        MapData* mapData = MapManager::GetMapDataByName(mapName);
        if (!mapData) return;

        ResetWorld();

        for (Kangaroo& kangaroo : GetKangaroos()) {
            kangaroo.Respawn();
        }

        MapCreateInfo mapCreateInfo;
        mapCreateInfo.mapName = mapName;
        LoadMaps({ mapCreateInfo });
    }

    void BeginFrame() {
        for (GameObject& object : GetGameObjects()) {
            object.BeginFrame();
        }
    }

    void Update() {
        UpdateEnvironment();
    }

    void CleanUp() {
        CleanUpAll();
    }

    bool LoadMapTerrain(const std::vector<MapCreateInfo>& mapCreateInfoSet) {
        std::vector<Map> maps;
        maps.reserve(mapCreateInfoSet.size());
        for (const MapCreateInfo& info : mapCreateInfoSet) {
            const int32_t index = MapManager::GetMapDataIndexByName(info.mapName);
            if (index < 0) return false;

            maps.push_back({
                .m_mapIndex = static_cast<uint32_t>(index),
                .spawnOffsetChunkX = static_cast<int32_t>(info.spawnOffsetChunkX),
                .spawnOffsetChunkZ = static_cast<int32_t>(info.spawnOffsetChunkZ),
            });
        }

        SetMapTerrain(std::move(maps));
        return true;
    }

    bool LoadMapForEditing(const std::string& mapName) {
        const int32_t index = MapManager::GetMapDataIndexByName(mapName);
        if (index < 0) return false;
        const MapData& mapData = *MapManager::GetMapDataByIndex(index);

        ResetWorld();
        SetMapTerrain({ Map{ .m_mapIndex = static_cast<uint32_t>(index) } });
        // Show placement markers without instantiating the houses they reference.
        LoadMapObjects(mapData, SpawnOffset());
        return true;
    }

    void RebuildMapTerrain() {
        HeightMap::Rebuild(g_maps);
    }

    const std::vector<Map>& GetMaps() {
        return g_maps;
    }

    void ResetWorld() {
        Renderer::WaitIdle();
        std::cout << "Reset world()\n";

        g_maps.clear();
        RefreshOceanPhysics();

        Hell::ResourceManager::GetMeshBuffer("Procedural").Reset();
        HeightMap::Clear();

        HouseBuilder::RemoveAllWeatherBoards();
        MirrorManager::CleanUp();
        BulletSystem::CleanUp();
        SpiderBlood::Clear();
        BloodSystemOLD::CleanUp();
        CleanUpAll();
        Hell::Physics::FlushPendingRemovals();

        HouseBuilder::ResetPictureFrameImageList();
        g_generation++;
    }

    uint64_t GetGeneration() {
        return g_generation;
    }
}
