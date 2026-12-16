#include "LegacyWorld.h"

#include "Hell/Audio.h"
#include "Hell/Common/Enum.h"
#include "Hell/Containers/SlotMap.h"
#include "Hell/Logging.h"

#include "Unloved/Bible/Bible.h"
#include "Unloved/ObjectId.h"
#include "Unloved/World/World.h"

#include "Unloved/Render/RenderDataManager.h"
#include "Unloved/Common/CreateInfo.h"
#include "Unloved/Common/Constants.h"
#include "Unloved/Common/Types.h"

using namespace Hell;

namespace Unloved::LegacyWorld {

    std::vector<Road> g_roads;

    std::vector<GPULight> g_gpuLightsLowRes;
    std::vector<GPULight> g_gpuLightsMidRes;
    std::vector<GPULight> g_gpuLightsHighRes;

    void BeginFrame() {
        for (GameObject& gameObject : Unloved::World::GetGameObjects()) {
            gameObject.BeginFrame();
        }
        //for (Tree& tree : g_trees) {
        //    tree.BeginFrame();
        //}
    }

    void EndFrame() {
        // Nothing as of yet
    }


    void CreateGameObject() {
        Unloved::World::AddGameObject(GameObjectCreateInfo());
    }


    DDGIVolume& GetTestDDGIVolume() {
        static DDGIVolume invalid;

        if (Unloved::World::GetDDGIVolumes().size() > 1) {
            Logging::Fatal() << "LegacyWorld::GetTestDDGIVolume() fucked up, you have more than one LightVolume and ALL your code assumes you only have one\n";
            return invalid;
        }
        if (Unloved::World::GetDDGIVolumes().size() == 1) {
            for (DDGIVolume& ddgiVolume : Unloved::World::GetDDGIVolumes()) {
                return ddgiVolume;
            }
        }
        else {
            Logging::Fatal() << "LegacyWorld::GetTestDDGIVolume() fucked up, you have zero LightVolumes and ALL your code assumes you only have one\n";
            return invalid;
        }

        return invalid;
    }

    void PrintObjectCounts() {
        Logging::Debug()
            << "Doors:          " << Unloved::World::GetDoors().size() << "\n"
            << "Lights:         " << Unloved::World::GetLights().size() << "\n"
            << "Pickups:        " << Unloved::World::GetPickUps().size() << "\n"
            << "Pianos:         " << Unloved::World::GetPianos().size() << "\n"
            << "Picture Frames: " << Unloved::World::GetPictureFrames().size() << "\n"
            << "Planes:         " << Unloved::World::GetWorldPlanes().size() << "\n"
            //<< "Trees:          " << g_trees.size() << "\n"
            << "Walls:          " << Unloved::World::GetWalls().size() << "\n"
            << "Windows:        " << Unloved::World::GetWindows().size() << "\n"
            << "";

    }

    std::vector<Road>& GetRoads()                                       { return g_roads; }

}
