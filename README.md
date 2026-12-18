# HELL ENGINE: rewrite one billion++

#### August 20 2026

![Image](http://www.principiaprogrammatica.com/images/PianoRoom.png)

I know I haven't updated this readme in  2 years. I'll get to it, I've just been busy. See https://www.youtube.com/@tokyospliff for the latest.

**************************

#### June 26 2024

<!-- December 27 2023 -->
This codebase began as a CPU raycaster to explore the viability of a voxel based idea I had for global illumination. The voxel idea didn't work out in the end, the voxel grid caused lighting artefacts, but rewriting it to use a pointcloud did and here we are. This is now the new Hell Engine, the engine I'm writing to house a splitscreen roguelike/deathmatch survival horror game.

![Image](https://www.principiaprogrammatica.com/dump/githubthumb2.jpg)


### Controls

| Input | Action |
| --- | --- |
| WASD, mouse | Move and look |
| Space, Shift, Ctrl | Jump, sprint, crouch |
| Left click, right click | Fire, aim down sights |
| E, R, Q | Interact, reload, cycle weapons |
| V, F, Tab | Melee, flashlight, inventory |
| X, C, K | Toggle fullscreen, cycle split-screen layouts, respawn players |
| Backtick | Open the debug menu |
| Backslash (\) | Cycle renderer modes |
| H | Reload shaders |

### Gamepad controls

The first connected gamepad controls Player 1 alongside keyboard and mouse. For a wired DualSense or DualSense Edge, plug it into the Windows PC running the game.

| Input | Action |
| --- | --- |
| Left stick, right stick | Move, look |
| L3, Cross, Circle | Sprint while held, jump, crouch while held |
| L2, R2 | Aim, fire |
| Square, R1, Triangle | Interact, reload, cycle weapons |
| L1, R3 | Melee, flashlight |
| Options | Open or close inventory |
| D-pad, Cross, Circle | Navigate, confirm, go back in inventory and the shop |
| Square, right stick | Examine the selected item, rotate it |
| Triangle in inventory | Discard the selected item if it can be discarded |

### Editor controls

Press **F4** for the House editor or **F5** for the Map editor. For the Ragdoll or Bone Mask editor, open the debug menu with **Backtick**, navigate with the arrow keys, and press **Enter** to select an editor.

| Input | Action |
| --- | --- |
| Middle mouse drag | Orbit the hovered viewport |
| Left Shift + middle mouse drag | Pan |
| Mouse wheel | Zoom |
| F | Toggle fly mode over a viewport. Use WASD to move and Q/E to rise and descend. |
| C, V | Center the viewport on the gizmo, cycle viewport layouts |
| T, R, S | Move, rotate, or scale with the gizmo, where supported |
| Tab | Switch between object and vertex selection for supported objects in the House and Map editors |
| Ctrl+N, Ctrl+O, Ctrl+S | New, open, save |

In the **Ragdoll** editor, **Tab** cycles shape and joint-limit editing modes, and **1–4** toggle the skinned model, skeleton, joint limits, and limit frames. **Backtick** starts a test of the open ragdoll when it has at least one shape. Use **File → Close Editor** to leave the editor, and **Ctrl+Shift+S** to save a copy.

### Download via terminal

```
git clone https://github.com/livinamuk/Hell2025.git
```

Older commits (before 18/3/25) were managed by LFS:

```
git lfs install
git clone https://github.com/livinamuk/Hell2025.git
git checkout adc37f7
```

### Usage

In VS Code on Windows, press **Ctrl+Shift+B** to run **Run Hell2025**. The task builds Release x64 with an installed MSVC toolset and launches with a separate asset copy under `Build/Run`.

The task refreshes changed source assets and keeps local saves and generated files when their source has stayed the same. If a source update replaces a locally modified copy or removes a previously staged file, look for the previous copy under `Build/Run/asset-backups`.

Run in Release. PhysX runs like shit in Debug.

### Vulkan campaign

OpenGL is the default. To launch the experimental Vulkan renderer from PowerShell in the repository root, run:

```powershell
powershell -NoProfile -ExecutionPolicy RemoteSigned -File scripts/Run-Hell2025.ps1 -Vulkan
```

Vulkan requests the Khronos validation layer when it is available. Run `Hell2025.exe --vulkan-smoke` from the staged run directory to load the default map, present frames at two window sizes, and exit.

### Vulkan ray tracing room

The room's C++ code and fragment shaders live together in [sandbox/RayTracingRoom](sandbox/RayTracingRoom).

```powershell
powershell -NoProfile -ExecutionPolicy RemoteSigned -File scripts/Run-Hell2025.ps1 -RayTracingRoom
```

The room runs from `Build/RayTracingRoom` with three shaders and generates its own geometry. It uses Vulkan hardware ray queries for visibility, soft area-light shadows, mirror and rough reflections, and indirect light. Use the arrow keys to orbit and zoom. Press **1** for the full render, **2** for direct lighting, and **Esc** to exit. The image accumulates samples while the camera is still.

Run `Hell2025.exe --raytracing-room-preview` from `Build/RayTracingRoom` to save a higher-sample image as `raytracing-room.png`.

### Standalone room

Run this from PowerShell in the workspace root.

```powershell
powershell -NoProfile -ExecutionPolicy RemoteSigned -File scripts/Run-Hell2025.ps1 -StandaloneScene
```

The room uses one point light and solid boxes. Use **WASD** to move, the **arrow keys** to look, and **Esc** to exit. The room, camera, and light are defined in [standalone-room.json](res/scenes/standalone-room.json).

The room previews a Blender chair imported from a `.glb` file. The `model` entry accepts a path relative to the run directory and a position in meters. The preview supports static, opaque triangle meshes with base color, normal, metallic-roughness, and occlusion textures embedded in the GLB and mapped to UV0. The chair is render-only. The room boxes provide collision.

To run the room as a separate project, build and launch **Hell Sandbox**.

```powershell
powershell -NoProfile -ExecutionPolicy RemoteSigned -File scripts/Run-HellSandbox.ps1
```

The sandbox builds into `Build/Sandbox` and reads [its own room file](sandbox/res/sandbox-room.json). It uses the same controls as the standalone room.

### Static GLB assets

Put a static, opaque `.glb` in `res/models/glb`. The campaign loader registers it by filename without the extension. A world prop can use that name as its `modelName`, and each mesh uses its imported material by default.

Export with embedded images and UV0. The campaign packs roughness, metallic, and occlusion into its runtime RMA texture. If the GLB supplies separate metallic-roughness and occlusion images, give them the same wrap modes.

### Rigged GLB assets

Put a rigged `.glb` in `res/skinned_models/glb`. The campaign registers the model by filename and the embedded clip as `ModelName/ClipName`. The example [snake](res/skinned_models/glb/SnakeGltf.glb) registers as `SnakeGltf` with the clip `SnakeGltf/slither`.

Export one skin and one or more uniquely named animations with baked linear translation, rotation, and scale keys. Each clip loads as `ModelName/ClipName`. Use opaque, weighted triangle meshes and UV0 for any embedded maps. This import supports skeletal motion. Shape keys and physics ragdolls have their own paths.

### Unit tests

In VS Code, open **Tasks: Run Task** and select **Test Hell2025**. You can run the same tests from PowerShell in the workspace root.

```powershell
powershell -NoProfile -ExecutionPolicy RemoteSigned -File scripts/Test-Hell2025.ps1
```

The task builds the separate C++ test executable under `Build/Tests`. The suite covers weapon selection, inventory grid placement, and shop item checkout. It runs without game assets or a graphics context and uses [Catch2 v3.16.1](https://github.com/catchorg/Catch2/releases/tag/v3.16.1), included with its license under `vendor/Catch2`.

<br>

---


#### December 27 2023

![Image](https://www.principiaprogrammatica.com/dump/ChristmasShot.png)

#### November 14 2023
Huge improvements since the entries below. I scrapped the voxel thing entirely because it was causing lighting artefacts for geometry that didn't fit nicely into the voxel grid, most importantly swinging doors. It now calculates direct lighting for an approximated point cloud of the scene which is in turn used to propogate light through a 3D grid to simulate bounced light, both these passes are performed with raytracing in custom compute shaders. I've got skeletal animation too now and we're running realtime baby.

![Image](https://www.principiaprogrammatica.com/dump/SHITT2.jpg)

#### September 12 2023
Things are looking promising. I really need to move to Vulkan so I can do visiblity checks for each pixel against any probe that may contribute indirect light to it. Gonna see how far I can push this in GL first though. All direct and indirect light is still calculated on the CPU, would be nice to move to compute but there's really no point if I'm moving to VK soon. I'll work on voxelizing regular mesh next I think.

![Image](https://www.principiaprogrammatica.com/dump/vxgi2.jpg)

#### September 10 2023
Indirect light is working. It's all done with ray-triangle intersection tests at this point, need to look into faster methods for geometry visiblity checks and light propogation.

![Image](https://www.principiaprogrammatica.com/dump/vxgi.png)

#### September 4 2023

I started a new project today, to explore using voxels to calculate and render indirect diffuse light at realtime speeds. So far direct lighting only. Will finish light propogation on the cpu, then move it all to compute if it looks any good. Rendered in OpenGL. Will likely eventually port to Vulkan and let them evaluate the raycasts for me, don't really see myself writing something faster, gonna have a crack in GL compute first tho.

![Image](https://www.principiaprogrammatica.com/dump/Voxel.jpg)
