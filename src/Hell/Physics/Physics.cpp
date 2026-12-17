#include "Physics.h"
#include "Hell/Physics/PhysicsTypes.h"
#include "Hell/Logging.h"
#include <algorithm>
#include <iostream>
#include <utility>

PxFilterFlags contactReportFilterShader(PxFilterObjectAttributes /*attributes0*/, PxFilterData filterData0, PxFilterObjectAttributes /*attributes1*/, PxFilterData filterData1, PxPairFlags& pairFlags, const void* /*constantBlock*/, PxU32 /*constantBlockSize*/) {
    // generate contacts for all that were not filtered above
    pairFlags = PxPairFlag::eCONTACT_DEFAULT;

    if (filterData0.word2 == CollisionGroup::NO_COLLISION) {
        return PxFilterFlag::eKILL;
    }
    else if ((filterData0.word3 & RAGDOLL_SELF_COLLISION_FILTER_TAG_MASK) == RAGDOLL_SELF_COLLISION_FILTER_TAG &&
             filterData0.word3 == filterData1.word3) {
        return PxFilterFlag::eKILL;
    }
    else if ((filterData0.word2 & filterData1.word1) && (filterData1.word2 & filterData0.word1)) {
        pairFlags |= PxPairFlag::eNOTIFY_TOUCH_FOUND | PxPairFlag::eNOTIFY_CONTACT_POINTS;
        return PxFilterFlag::eDEFAULT;
    }

    return PxFilterFlag::eKILL;
}

class UserErrorCallback : public physx::PxErrorCallback {
public:
    virtual void reportError(physx::PxErrorCode::Enum /*code*/, const char* message, const char* file, int line) {
        std::cout << file << " line " << line << ": " << message << "\n";
        std::cout << "\n";
    }
} gErrorCallback;

namespace Hell::Physics {
    namespace {
        Settings g_settings;
    }

    PxPhysics* g_physics = NULL;
    PxScene* g_scene = NULL;
    PxFoundation* g_foundation;
    PxDefaultAllocator g_allocator;
    PxDefaultCpuDispatcher* g_dispatcher = NULL;
    PxPvd* g_pvd = NULL;
    bool g_enablePvdDebugger = false;
    PxMaterial* g_defaultMaterial = NULL;
    PxMaterial* g_grassMaterial = NULL;
    PxControllerManager* g_characterControllerManager;
    std::vector<CollisionReport> g_collisionReports;
    std::vector<CharacterCollisionReport> g_characterCollisionReports;
    ContactReportCallback g_contactReportCallback;
    CCTHitCallback g_cctHitCallback;

    // ABSTRACT ME OUTTA HERE!!!
    PxRigidStatic* g_groundPlane = NULL;

    PxRigidStatic* GetGroundPlanePxRigidStatic() {
        return g_groundPlane;
    }
    // ABSTRACT ME OUTTA HERE!!!

    #define PVD_HOST "127.0.0.1"

    void Init(const Settings& settings) {
        Logging::Init() << "Hell::Physics::Init()";
        SetSettings(settings);

        g_foundation = PxCreateFoundation(PX_PHYSICS_VERSION, g_allocator, gErrorCallback);
        if (g_enablePvdDebugger) {
            g_pvd = physx::PxCreatePvd(*g_foundation);
            physx::PxPvdTransport* transport = physx::PxDefaultPvdSocketTransportCreate(PVD_HOST, 5425, 10);
            g_pvd->connect(*transport, physx::PxPvdInstrumentationFlag::eALL);
        }
        g_physics = PxCreatePhysics(PX_PHYSICS_VERSION, *g_foundation, physx::PxTolerancesScale(), true, g_pvd);

        g_dispatcher = physx::PxDefaultCpuDispatcherCreate(2);

        physx::PxSceneDesc sceneDesc(g_physics->getTolerancesScale());
        sceneDesc.gravity = PxVec3(0.0f, g_settings.gravityEnabled ? -9.81f : 0.0f, 0.0f);
        sceneDesc.solverType = PxSolverType::eTGS;
        sceneDesc.sceneQueryUpdateMode = PxSceneQueryUpdateMode::eBUILD_ENABLED_COMMIT_ENABLED; // forces automatic query updates for raycasts
        sceneDesc.cpuDispatcher = g_dispatcher;
        sceneDesc.filterShader = contactReportFilterShader;
        sceneDesc.simulationEventCallback = &g_contactReportCallback;

        g_scene = g_physics->createScene(sceneDesc);
        if (g_enablePvdDebugger) {
            g_scene->setVisualizationParameter(physx::PxVisualizationParameter::eSCALE, 1.0f);
            g_scene->setVisualizationParameter(physx::PxVisualizationParameter::eCOLLISION_SHAPES, 2.0f);

            physx::PxPvdSceneClient* pvdClient = g_scene->getScenePvdClient();
            if (pvdClient) {
                pvdClient->setScenePvdFlag(physx::PxPvdSceneFlag::eTRANSMIT_CONSTRAINTS, true);
                pvdClient->setScenePvdFlag(physx::PxPvdSceneFlag::eTRANSMIT_CONTACTS, true);
                pvdClient->setScenePvdFlag(physx::PxPvdSceneFlag::eTRANSMIT_SCENEQUERIES, true);
            }
        }
        g_defaultMaterial = g_physics->createMaterial(
            g_settings.defaultMaterialStaticFriction,
            g_settings.defaultMaterialDynamicFriction,
            g_settings.defaultMaterialRestitution
        );
        g_grassMaterial = g_physics->createMaterial(0.5f, 0.5f, 0.6f);
        //g_grassMaterial = g_physics->createMaterial(0.8f, 0.7f, 0.05f);

        // Character controller shit
        g_characterControllerManager = PxCreateControllerManager(*g_scene);

        // temporary ground plane
        PxShape* groundShape = NULL;

        g_groundPlane = PxCreatePlane(*g_physics, PxPlane(0, 1, 0, 0.01f), *g_defaultMaterial);
        g_scene->addActor(*g_groundPlane);
        g_groundPlane->getShapes(&groundShape, 1);
        PxFilterData filterData;
        filterData.word0 = RaycastGroup::RAYCAST_ENABLED; // must be disabled or it causes crash in scene::update when it tries to retrieve rigid body flags from this actor
        filterData.word1 = CollisionGroup::ENVIROMENT_OBSTACLE;
        filterData.word2 = CollisionGroup::BULLET_CASING | CollisionGroup::GENERIC_BOUNCEABLE | CollisionGroup::CHARACTER_CONTROLLER | CollisionGroup::RAGDOLL_ENEMY;
        groundShape->setQueryFilterData(filterData);
        groundShape->setSimulationFilterData(filterData); // sim is for ragz

        PhysicsUserData userData;
        userData.physicsId = CreatePhysicsId(PhysicsObjectType::GROUND_PLANE);
        userData.objectId = 0;
        userData.physicsType = PhysicsType::GROUND_PLANE;
        g_groundPlane->userData = new PhysicsUserData(userData);

        PxScene* pxScene = GetPxScene();
        if (g_enablePvdDebugger) {
            pxScene->setVisualizationParameter(PxVisualizationParameter::eJOINT_LOCAL_FRAMES, 1.0f);
            pxScene->setVisualizationParameter(PxVisualizationParameter::eJOINT_LIMITS, 1.0f);
        }
    }

    void CleanUp() {
        if (!g_scene) return;

        MarkAllHeightFieldsForRemoval();
        for (auto& [id, joint] : GetD6Joints()) joint.MarkForRemoval();
        for (auto& [id, ragdoll] : GetRagdolls()) ragdoll.MarkForRemoval();
        for (auto& [id, body] : GetRigidDynamics()) body.MarkForRemoval();
        for (auto& [id, body] : GetRigidStatics()) body.MarkForRemoval();
        for (auto& [id, controller] : GetCharacterControllers()) controller.MarkForRemoval();
        FlushPendingRemovals();
        GetActiveRididDynamicAABBs().clear();
        ClearCollisionReports();
        ClearCharacterControllerCollsionReports();

        delete static_cast<PhysicsUserData*>(g_groundPlane->userData);
        std::exchange(g_groundPlane, nullptr)->release();
        std::exchange(g_characterControllerManager, nullptr)->release();
        std::exchange(g_scene, nullptr)->release();
        std::exchange(g_dispatcher, nullptr)->release();
        std::exchange(g_defaultMaterial, nullptr)->release();
        std::exchange(g_grassMaterial, nullptr)->release();
        std::exchange(g_physics, nullptr)->release();
        if (g_pvd) {
            PxPvdTransport* transport = g_pvd->getTransport();
            std::exchange(g_pvd, nullptr)->release();
            if (transport) transport->release();
        }
        std::exchange(g_foundation, nullptr)->release();
    }

    void AddCollisionReport(CollisionReport& collisionReport) {
        g_collisionReports.push_back(collisionReport);
    }

    void ClearCollisionReports() {
        g_collisionReports.clear();
    }

    void ClearCharacterControllerCollsionReports() {
        g_characterCollisionReports.clear();
    }

    std::vector<CollisionReport>& GetCollisionReports() {
        return g_collisionReports;
    }

    std::vector<CharacterCollisionReport>& GetCharacterCollisionReports() {
        return g_characterCollisionReports;
    }

    PxMaterial* GetDefaultMaterial() {
        return g_defaultMaterial;
    }

    PxMaterial* GetGrassMaterial() {
        return g_grassMaterial;
    }

    const Settings& GetSettings() {
        return g_settings;
    }

    Settings SetSettings(Settings settings) {
        settings.substeps = std::clamp(settings.substeps, 1u, 16u);
        settings.positionIterations = std::clamp(settings.positionIterations, 1u, 255u);
        settings.velocityIterations = std::clamp(settings.velocityIterations, 1u, 255u);
        settings.defaultMaterialStaticFriction = std::clamp(settings.defaultMaterialStaticFriction, 0.0f, 10.0f);
        settings.defaultMaterialDynamicFriction = std::clamp(settings.defaultMaterialDynamicFriction, 0.0f, 10.0f);
        settings.defaultMaterialRestitution = std::clamp(settings.defaultMaterialRestitution, 0.0f, 1.0f);
        g_settings = settings;

        if (g_defaultMaterial) {
            g_defaultMaterial->setStaticFriction(settings.defaultMaterialStaticFriction);
            g_defaultMaterial->setDynamicFriction(settings.defaultMaterialDynamicFriction);
            g_defaultMaterial->setRestitution(settings.defaultMaterialRestitution);
        }
        return settings;
    }

    PxPhysics* GetPxPhysics() {
        return g_physics;
    }

    PxScene* GetPxScene() {
        return g_scene;
    }

    CCTHitCallback& GetCharacterControllerHitCallback() {
        return g_cctHitCallback;
    }

    PxControllerManager* GetCharacterControllerManager() {
        return g_characterControllerManager;
    }

}

void CCTHitCallback::onShapeHit(const PxControllerShapeHit& hit) {
    CharacterCollisionReport report;
    report.hitNormal = Hell::Physics::PxVec3toGlmVec3(hit.worldNormal);
    report.worldPosition = Hell::Physics::PxVec3toGlmVec3(hit.worldPos);
    report.characterController = hit.controller;
    report.hitShape = hit.shape;
    report.hitActor = hit.actor;
    Hell::Physics::GetCharacterCollisionReports().push_back(report);
}

void CCTHitCallback::onControllerHit(const PxControllersHit& /*hit*/) {
}

void CCTHitCallback::onObstacleHit(const PxControllerObstacleHit& /*hit*/) {
}
