# Runtime order and system ownership

## Startup and frame order

The entry point is [Main.cpp](../src/Main.cpp). Unloved supplies the graphics API, window settings, and texture size limit to [Hell's backend](../src/Hell/Backend/BackEnd.h). The backend starts graphics, input, audio, and asset loading. [Unloved](../src/Unloved/Unloved.cpp) loads its own configuration and initializes its renderer, UI, definitions, editor, physics, and systems. Its loading screen advances the asset loader before starting the main renderer, house and map tools, and first campaign session.

The following order describes the current game path in [Unloved.cpp](../src/Unloved/Unloved.cpp) and [Systems.cpp](../src/Unloved/Systems/Systems.cpp).

| Phase | Current work |
| --- | --- |
| Backend begin | Update time, poll GLFW and input, update audio, begin physics and renderer work |
| Game begin | Apply pending session changes first, then begin debug draw, render data, session, systems, UI and world frame state |
| Before world update | Advance animation, openables, indoor navigation, piano, game audio, feature tests and legacy blood. Run the renderer's pre-game compute work. |
| World update | Process editor and viewport input, rebuild dirty house geometry, update the session, players, bullets, enemies and objects, rebuild spatial queries, and update the environment |
| Physics and sync | Step PhysX during gameplay, synchronize its runtime state, and update active terrain collision. The editor activates its terrain fields. |
| After world update | Run session and system follow-up work, including blood, dirty tracking, mirrors and shadow maps. Submit world and UI data, then update render commands. |
| Render and present | Render the frame, finish game cleanup for the frame, and present through the backend |

Indoor navigation updates before enemy movement reads its routes. Physics sync happens before world render submission. The spatial queries rebuilt after world objects are used by earlier gameplay phases on a later frame. Check those dependencies before moving a call across a phase.

## Reset and shutdown

- A game request is applied at the next game frame's start. [Session.cpp](../src/Unloved/Session/Session.cpp) can recreate the local players, resets session mode and time, and asks the world to load the map.
- [World.cpp](../src/Unloved/World/World.cpp) validates the requested map before starting a new run. World reset waits for the renderer, clears the map and terrain state, resets procedural buffers, cleans up world objects and flushes pending PhysX removals. It advances the scene generation after cleanup. Game runs and house, map, and ragdoll editor transitions share this reset path.
- Shutdown waits for the renderer, then cleans up systems, the world, the coarse BVH and the renderer. Backend cleanup runs afterward.

## House and Map editors

[EditorWorkspace](../src/Unloved/EditorSession/Core/EditorWorkspace.cpp) tracks the open document and its world generation. It frames the document and commits live edits to the document in memory when the editor closes. Saving writes those edits to disk. World owns scene replacement for Open and Revert. The Map editor loads terrain, objects, and house placement markers. The campaign also instantiates the houses at those markers. Terrain resize and reset rebuild the current terrain in place, preserving placed objects. Editor overlays use the existing render submissions, and both workspaces share the shell, gizmo, and viewport controls.

## Gameplay boundaries

[Shop checkout](../src/Unloved/Systems/Shop/ShopCheckout.cpp) owns stock validation, fulfillment and charging. The [player adapter](../src/Unloved/Player/Player.cpp) resolves the open shopkeeper, passes the buyer state, and handles the result through messages, audio, weapon equip and shop UI transitions. Inventory owns item storage, and the mermaid owns the timed effect. Checkout has no dependency on a player, a scene lookup or a render call.

[Combat rewards](../src/Unloved/Systems/Combat/CombatRewards.cpp) resolves the attacker and applies the game mode's cash and kill credit rules. Players and enemies report the attacker ID when they transition to dead. Their health, death animation and ragdoll state stay with the character. The Dobermann, kangaroo and shark pay $100 when defeated by a player in campaign mode.

## Architecture cleanup order

1. **Weapon equipment.** Keep the equipped weapon ID in [WeaponEquipment](../src/Unloved/Weapons/WeaponEquipment.h). Inventory owns weapons and ammo. The [player equip path](../src/Unloved/Player/Player_equipment.cpp) checks ownership, configures the view model, and tells the world model which weapon to show. Cycle, purchase, discard, and respawn all use that path.
2. **Inventory and shop UI.** [Inventory](../src/Unloved/Inventory/Inventory.h) owns grid placement, item ownership, and ammo. [InventoryMenu](../src/Unloved/Inventory/InventoryMenu.h) owns the selected cell, examine preview, and menu drawing. The player pairs each menu with its inventory and delegates purchases to the existing shop checkout.
3. **Render frame preparation.** [Viewport submission](../src/Unloved/Viewport/Viewport_render_submit.cpp) gathers the active gameplay or editor cameras, screen rectangles, and culling frustums after the world update. [RenderDataManager](../src/Unloved/Render/RenderDataManager.cpp) uses those submissions to prepare GPU view data and per-view draw commands.
4. **Scene lifecycle and terrain.** [World](../src/Unloved/World/World.cpp) owns scene reset, loaded map instances, and ocean setup. [HeightMap](../src/Unloved/Systems/HeightMap/HeightMap.cpp) owns terrain dimensions, chunks, render meshes, and collision rebuilding. The game and editor load terrain through the same World entry point.
5. **Player input.** [Player input](../src/Unloved/Player/Player_Input.cpp) resolves movement and look once per player update and maps button bindings to named actions. Camera look applies mouse displacement directly and scales stick turning by frame time. World interaction and menu confirmation use explicit actions, with held and pressed queries reading the current input state so a consumed press cannot carry through a menu transition.
6. **Combat and hit feedback.** [BulletSystem](../src/Unloved/Systems/Bullets/BulletSystem.cpp) resolves each trace to one hit and handles bullet continuation. [BulletImpact](../src/Unloved/Systems/Bullets/BulletImpact.cpp) sends damage and impulses to the target. [BulletHitFeedback](../src/Unloved/Systems/Bullets/BulletHitFeedback.cpp) uses the same hit to place decals and play effects. Characters still own health and death, and CombatRewards handles credit and cash.

Use composition for stateful pieces, plain structs for data exchanged across boundaries, and functions for calculations and rules. Keep frame order explicit so ownership changes are easy to verify.

## Engine separation roadmap

1. **Give OpenGL explicit frame inputs.** Pass scene data through render submissions instead of reading live game objects from OpenGL passes.
   - [x] Submit the optional ocean surface height from [World](../src/Unloved/World/World_render_submit.cpp) for deferred lighting in both OpenGL renderer modes. Frame begin clears the submission so a house-only scene uses the dry-scene fallback.
   - [x] Use the same submission for ocean FFT, water rendering and readback, water-dependent particles, and grass generation. All of these paths run after frame submission.
   - [x] Submit ocean readback query positions by local player viewport slot. Frame begin clears the slots, and OpenGL uses the submitted positions for water-height sampling.
   - [x] Use the existing frame clock for OpenGL particle and bubble animation.
   - [x] Submit packed Christmas lights from World for OpenGL tile culling. An empty frame submission clears the GPU light and tile buffers.
   - [x] Submit legacy screen-space blood decals after the world update. OpenGL uses the same frame instances for GPU upload and tile culling.
   - [x] Submit inventory blur and examine meshes with each view. OpenGL draws the preview using that view's rectangle and projection.
   - [x] Submit editor shading mode with the frame. Skybox and fog use its presence to distinguish editor frames, and RE-style deferred lighting uses it to select PBR or debug shading.
   - [x] Submit terrain editing state and the optional brush preview with the frame. Terrain materials, grass, and the preview pass use those inputs.
   - [x] Submit pickup highlight meshes for each view. OpenGL draws the submitted target without looking up a player or pickup.
   - [x] Count DDGI point lights from the uploaded frame list. Refresh each volume on its next scheduled update after the list changes so removed or hidden lights clear their old contribution.
   - [x] Use the submitted editor state to skip wound decal painting in both OpenGL renderer modes.
   - [x] Resolve terrain control-map brush updates in HeightMap. Keep the assembled CPU data in sync and pass only the changed texture region to the renderer.
   - [x] Submit gizmo meshes, transforms, and colors per editor view. The editor uses the same mesh data for hit testing that OpenGL uses for drawing.
   - [x] Retire the unused light-bounds, test decal, and metaball experiments. OpenGL has no direct reads from World, Session, or the editor.
2. **Separate engine and game startup.** Hell accepts window and graphics settings from its caller. Unloved owns loading its configuration and starting the campaign and session.
3. **Pass game-specific policy into engine services.** Unloved loads and saves its physics configuration and retains gameplay impulse values. Hell consumes simulation and material settings at startup and receives live changes from the physics debug menu. Solver iteration changes apply when ragdolls spawn.
4. **Load a small standalone scene.** The `--standalone-scene` launch mode reads a small [room definition](../res/scenes/standalone-room.json), draws it with a point light, and uses Hell's PhysX controller for camera collision. This path boots the backend without game asset discovery or campaign, map, and session initialization. It uses a small OpenGL draw pass while the main game renderer still lives in Unloved.
5. **Run a second project on the engine.** [Hell Sandbox](../sandbox/Hell.Sandbox.vcxproj) builds an independent executable from Hell sources and a shared room runner. It supplies its own startup settings and scene, stages only the room assets, and releases its PhysX scene before shutting down the backend. Both applications compile Hell from source today. A future common engine library would belong under `src/Hell`, with the game and sandbox as clients.

## Animated render submission

[World render submission](../src/Unloved/World/World_render_submit.cpp) resolves visibility and selection, submits the current and previous poses, then advances pose history on each skinned object. [RenderDataManager](../src/Unloved/Render/RenderDataManager.cpp) builds skinning jobs from those poses and uses submitted bounds for point-light shadow culling. It clears the bounds at the start of each frame.

## Spotlight submission

World submits active spotlights once per frame. RenderDataManager copies their parameters, bounds and frustums, assigns shadow layers, and builds the GPU light list and shadow draw commands from the same submissions. A local player's flashlight gets first claim on its viewport's layer. Other shadow-casting spotlights take the available layers in world order.

## Point lights, moonlight and terrain submission

[Point-light submission](../src/Unloved/Render/RenderDataManager_point_lights.cpp) packs GPU lights and captures cubemap projections and frustums for lights with assigned shadow maps. The shadow map manager owns allocation and dirty-face tracking. Draw preparation and both graphics backends consume the submitted shadow data.

[World render submission](../src/Unloved/World/World_render_submit.cpp) passes the moonlight direction used by shading and cascade setup. It also submits terrain mesh IDs and world bounds for the main terrain draws and flashlight shadows. The terrain editing, grass and compute paths retain their own terrain data access.

## Regression checks

Use these regression checks when moving work between systems:

- Launch and load the default map, restart it, then verify player spawn, terrain collision and shop interaction.
- Open a house in the editor, run a ragdoll test, and return to a game session.
- In split-screen, verify respawn and combat rewards for the correct player.
- In the shop, verify successful and denied purchases, full inventory, duplicate weapons, and a repeat purchase after the timer expires.

## Deferred fixes

- [x] **FMOD startup failure.** Log the startup error and keep the frame loop, sound loading, and playback calls safe while FMOD audio is unavailable.
- [x] **Refresh compiled textures when their source changes.** At startup, rebuild missing DDS files and those older than their source image. Replace the runtime DDS after the new file passes the normal DDS loader. A failed rebuild preserves the previous file for play and retries at the next startup.
- Add dedicated Rat King aim, firing, and reload poses for weapons that use the shared wrist attachment. The Remington 870 draw-and-pump action now blends in a two-handed pose. The right hand brings the receiver into reach, and the left hand tracks the pump using the grip offset sampled from the first-person rig. Both arms retain their bone lengths. The world mesh and shadow use the resulting pose.
- [x] **Review House and Map editor boundaries.** Use World for scene replacement and terrain rebuilds. Keep editor rendering on the existing submission path.
- **Import glTF 2.0 models and materials.** Add `.glb` import alongside the existing FBX, OBJ, and texture paths. Re-export [the Blender chair](../res/blender/models/Chair.blend) and use it in the standalone scene to verify material assignments, base color, normals, and occlusion, roughness, and metallic values. Translate the source material data into Hell's runtime format during import. Try a rigged character with animation after the chair works, then assess whether batch migration of existing assets is worthwhile.
  - **Static GLB complete for OpenGL.** The [chair export](../res/models/glb/Chair.glb) and a textured fixture were verified in the standalone preview and the campaign's OpenGL renderers. The campaign loader builds a mesh BVH, converts material inputs to runtime textures, and preserves each mesh's material assignment. The chair remains the standalone room preview model. Campaign checks place it through the world prop API.
  - **First animated GLB.** [SnakeGltf](../res/skinned_models/glb/SnakeGltf.glb) was exported from [Snake.blend](../res/blender/Snake.blend) with the existing slither action sampled at 30 fps, shape keys disabled, and a simple opaque material. The campaign loads it through its existing animator and OpenGL skinning path. The shipped snake still uses its FBX assets. Validate a character that needs additional features before deciding whether to migrate existing rigs.
  - **FBX and OBJ workflow.** Put loose texture images in `res/textures/uncompressed` or source images for compression in `res/textures/compress_me`. A shared prefix groups `_ALB`, `_NRM`, and `_RMA` into one material that the game assigns to the mesh. Hell's `_RMA` packs roughness in red, metallic in green, and ambient occlusion in blue.
  - **Planned workflow for new assets.** Paint on the Blender mesh's UV layout in Substance Painter, then assign the exported maps in Blender. Use sRGB for base color and Non-Color for normal and packed data maps. Export as glTF Binary (`.glb`) with the material assignments and images. When glTF shares a single packed image, ambient occlusion uses red, roughness uses green, and metallic uses blue. Hell reads the material bindings and handles the conversion at import. [Blender glTF export guide](https://docs.blender.org/manual/en/latest/addons/scene_gltf2.html) · [glTF material specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#materials)

## OpenGL render benchmark

On Windows, run `powershell -NoProfile -ExecutionPolicy RemoteSigned -File scripts/Run-Hell2025.ps1 -Benchmark` from the repository root. It builds Release x64, stages assets in `Build/Benchmark`, and runs the default campaign map in two separate processes with static point-shadow caching on and off. Each process exits after 120 warm-up frames and 120 measured frames.

The benchmark uses a fixed camera near TinyHouse, a 1280×720 window, and the standard 1920×1080 G-buffer. It starts with one gameplay update, then freezes simulation and submits the same dynamic shadow bounds each frame. The CPU update metric covers this render-only workload. Frame and pass timings use the engine profiler's 60-sample rolling averages. The reported drawable size is in pixels and can vary with display scaling.

The report includes GPU timings for point-light shadows, spotlight shadows, moonlight shadows, deferred lighting, forward hair lighting and volumetric fog. It also records active spotlight shadow layers and counts their geometry and terrain draws. A run with zero active layers can still measure spotlight shadow setup and clears. A pass timing of zero can indicate that the profiler has no samples for that pass.

Use `-BenchmarkFlashlight` in place of `-Benchmark` to hold an active flashlight at the benchmark camera in both cache modes. This writes `benchmark-flashlight-cache-on.csv` and `benchmark-flashlight-cache-off.csv` in the same directory. Use matching flashlight and cache modes for before-and-after comparisons.

`Build/Benchmark/benchmark-cache-on.csv` and `benchmark-cache-off.csv` contain one row per sample. Compare matching cache modes across code changes, and check resolution and workload counts before interpreting timings. The cache-on and cache-off runs intentionally submit different numbers of shadow draws.
