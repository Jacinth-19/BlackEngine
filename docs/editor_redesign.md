# Editor redesign (Dec 2026) — Jasper editor systems adapted to BlackEngine

JasperEngine's editor UI was studied (`editor/layout`, `editor/Theme.*`,
`editor/window`, `docs/editor/keyboard-shortcuts.md`) and its *systems*
adapted into BlackEngine's editor. BlackEngine's editor identity is kept:
frameless title bar with traffic lights, custom top bar, Phosphor icons,
the existing panel set and graph editors (shader/face/dialogue/animator),
snapshot undo, `.blevel` model. What's new is Jasper's shell machinery:
theme tokens, layout presets with persistence, a Window menu/panel registry,
and the missing utility panels.

Captures: `sakura_captures/editor_dark2.png` (dark + Undo History),
`editor_light2.png` (light), `editor_prefs_light.png` (Preferences > Appearance).

## Implemented in the redesign

- **Theme system (dark + light)** — Jasper has a tokenized `Theme::apply()`
  (dark only). BlackEngine now has the same structure with both themes:
  `editorStyle()` picks StyleColorsDark/Light + a 34-entry palette table per
  theme, `applyThemeColors()` rewrites the shared color globals (TXT/DIM/…)
  and shell tokens (title/top bars, rows, canvases, asset cards). Toggle in
  View menu, Preferences > Appearance, or `BLACK_EDITOR_THEME=light|dark`;
  persisted in `saved/editor_prefs.json` (`theme`, `uiScale`). **Play-mode
  tint** (Jasper `setPlayModeTint`): title bar shifts blue while playing.
- **UI scale** — Preferences slider → `io.FontGlobalScale` (Jasper's
  Editor Settings > UI Scale equivalent), persisted.
- **Layout presets + persistence** — Jasper `LayoutPresets` adapted:
  per-project `.blackeditor/imgui.ini` (was: persistence disabled in
  `main.cpp`), named presets in `.blackeditor/layouts/*.layout.json`
  (filtered ini — document `###` windows stripped — plus panel visibility +
  geometry variant), built-ins Default/Wide/Compact, save/load from
  View > Layouts, modified-layout tracking (`layout: Name *` in the status
  bar) with a "Switch layout?" save-first prompt, exactly Jasper's UX rule.
- **Window menu + panel registry** — every docked panel is now toggleable
  (Hierarchy/Inspector/Assets/Console/Statistics) and every floating editor
  window is listed (code, shader/face/dialogue/animator/controller graphs,
  VS debugger, AI assistant, input actions, build profiles, project
  settings, preferences, shortcuts, tutorial). New top-bar menu between
  View and Tools.
- **Undo History panel** (Jasper `UndoHistoryWindow`) — lists the snapshot
  stack (`#n · KB · <- current`), click to jump (step through `undo()`).
- **Camera Bookmarks** (Jasper `BookmarksWindow`) — save named camera poses
  (persisted in prefs), Go/Delete, `Ctrl+1..4` to jump.
- **Statistics frame graph** (Jasper Profiler parity) — last-240 frame-ms
  sparkline with >20 ms highlighting at the top of Statistics.
- **Status bar** (Jasper `StatusBar`) — now shows layout preset (+modified
  flag) and `N err  N warn` log counts alongside entities/selection/dirty.
- **Main toolbar transform tools** (Jasper `MainToolbar`) — Select/Move/
  Rotate/Scale buttons in the top bar; `Q` gizmo on/off (new `ed.gizmo`
  guard in the viewport), `W/E/R` mirror `1/2/3`.
- **Shortcuts** — existing Shortcuts dialog extended (Q/W/E/R, Ctrl+Shift+S
  Save As — also wired in `keys()`, Ctrl+A, Ctrl+1..4). Help > Shortcuts
  already existed; Jasper's rebindable catalog (`shortcuts.yaml`) remains
  roadmap (below).
- **CI** — the build step now compiles `blackeditor` as well as
  `blackplayer`, so editor regressions fail CI (13/13 passing).

## Jasper editor inventory → BlackEngine disposition

Every window header in Jasper's `editor/window/` (108) plus its layout/theme
systems, grouped. **Exists** = BlackEngine already had it pre-redesign.
**Ported** = implemented in this redesign. **Roadmap** = real gap, listed
honestly. **N/A** = Jasper-only surface (2D/HTML-UI/mobile) with no
BlackEngine counterpart by design.

| Jasper editor area | BlackEngine |
|---|---|
| Theme tokens, play tint, UI scale | **Ported** (both themes; Jasper is dark-only) |
| LayoutManager/DockArrangement/LayoutPresets, per-project working layout | **Ported** (presets, ini persistence, dirty prompt) |
| MainToolbar, StatusBar, PaneLayout plumbing | **Ported/extended** (transform tools; status counts) |
| HierarchyWindow + HierarchyKeys | Exists (tree, search, drag-reparent, double-click frame); F2-rename/clipboard keys **roadmap** |
| InspectorWindow + InspectorRows/Helpers/Notes/ReferencedBy | Exists (component sections + property search); referenced-by/notes **roadmap** |
| InspectorWindowCamera/Clips/AnimLayers | Exists via component inspectors (camera, animator clips/layers in ctrlWin) |
| InspectorWindowTitleArt / InspectorWindowVat / InspectorVatBake | TitleArt/VAT: **roadmap** (no title designer / VAT in BlackEngine) |
| ProjectWindow + AssetPanels + AssetCreateMenu | Exists as Assets (breadcrumb grid cards, wheel zoom, filters); create-asset menu **roadmap** |
| PaletteWindow (Ctrl+K Search All) | Command palette **exists**; PaletteAssetField (asset-field palette) **roadmap**; ApplyPaletteDialog **roadmap** |
| SceneWindow / GameWindow / ViewOverlays | **Adapted**: one unified Viewport (edit = Scene, play = Game, F8 = free-cam in play); grid/icon/wire overlays exist |
| GameWindow extras: GameResolutions, PlayInput, PlayModeChangesWindow | Window size in Project Settings exists; in-editor resolutions/input/changes panels **roadmap** |
| CodeEditor, ScriptValueEditor, ScriptStatusBadge | Code editor **exists** (live reload); script props in Inspector exist; status badge **roadmap** |
| AnimationWindow/Clip/Curves/Util/Toolbar/UiSettings, ReduceKeysDialog | Animator **graph** editor exists (live weights); timeline clip/curve editing **roadmap** (biggest animation-editor gap) |
| AnimatorWindow | Animation controller editor (ctrlWin) **exists** |
| AvatarWindow, HumanoidConvertDialog | Retargeting exists at cook/runtime; avatar/hub dialogs **roadmap** |
| PoseAnimationWindow | Pose runtime exists; pose editor **roadmap** |
| AnimationStatisticsWindow, GameStats, JobsMemoryWindow | Statistics panel **exists**, now + frame graph; jobs panel **roadmap** |
| UndoHistoryWindow, BookmarksWindow | **Ported** (both) |
| ConsoleWindow | **Exists** (filters/search/follow; counts now in status bar) |
| AudioMixerWindow, AudioCapturesWindow, SoundBrowserWindow | Audio buses/`sound.master` exist in Lua; mixer/browser panels **roadmap** |
| ParticleEffectWindow/ModuleRows/Overlay, VisualEffectDesignerWindow | Runtime particle bursts + spark presets exist; designer windows **roadmap** |
| ProceduralMaterialWindow | Shader graph editor (sgWin) **exists** (adapted equivalent) |
| NoiseGraphWindow | Noise textures in runtime/tools; graph editor **roadmap** |
| TextureImporterView, TextureSynthesisWindow, ImageViewerWindow | Model import dialog exists; texture import/synthesis windows **roadmap** (CLI texture gen exists) |
| ModelImporterView, ImporterFields, ModelClipSettingsView | Import model dialog **exists**; per-clip import settings **roadmap** |
| MeshAuditWindow, HeightImportFields | Cook diagnostics in log; audit/height import panels **roadmap** |
| TerrainEditWindow, TerrainFoliagePanel, TerrainGenerateSection, TerrainQualityPanel | Terrain runtime exists; sculpt/foliage/generate editors **roadmap** (biggest world-editor gap) |
| VoxelCreateDialog/EditWindow/SliceView | **N/A** (no voxel runtime) |
| SpriteAtlasInspector, SpritePreviewWindow, SpriteNormals*, AsepriteImporterView | **N/A** (3D engine; no sprite pipeline) |
| PixelArtCheck/Cleanup*, ContactSheetWindow | **N/A** (pixel-art pipeline); captures via --shot/CI exist |
| BitmapFontInspector | Fonts shipped in content/fonts; inspector **roadmap** |
| PhysicsPlacementWindow | Gizmo placement exists; place-with-physics **roadmap** |
| SkinningEditorWindow | Skinning runtime exists; weight-paint editor **roadmap** |
| VertexAnimationBakerWindow | **Roadmap** (no VAT) |
| TitleDesignerWindow, TitleArtInterchangeWindows, CanvasScalerFields | Main-menu shell exists; title designer/UI scaler editors **roadmap** |
| HtmlUi windows (editor/htmlui) | **N/A** (BlackEngine UI is ImGui) |
| DeviceProfiles, TargetPlatformsUi | Build profiles (platform field) exist; device profiles **roadmap** |
| BuildReportWindow, CrashReportsWindow | Build profiles exist; `tools/symbolicate.py` exists; report windows **roadmap** |
| TestRunnerWindow | CI systests + MCP `run_level`; in-editor runner **roadmap** |
| SceneCheckWindow | Player `--validate` exists; editor scene-check **roadmap** |
| SavedDataWindow, LoadingWindow | Save system + boot/main-menu shell exist; panels **roadmap** |
| LocalizationTablesWindow | `content/loc` + loccheck exist; tables editor **roadmap** |
| InputActionsWindow | **Exists** (content/inputmap.json editor) |
| SystemsWindow, RotationHints | Inspector covers components; gizmo hints exist; dedicated windows **roadmap** |
| EditorFilePicker, FolderHistory, EditorModal, Widgets | Assets breadcrumb/up exists; file-picker/history **roadmap**; modal helper + widgets **exist** in state.h |
| ProjectHubWindow | Getting Started tour (tutWin) **exists** as the partial equivalent; full hub **roadmap** |
| Keyboard shortcuts (rebindable catalog, `shortcuts.yaml`) | Shortcuts dialog **exists** (extended); rebinding **roadmap** |
| DialogueWindow (+Runner inspector) | Dialogue graph editor (dlgWin) **exists** |
| Face graph editor | BlackEngine-only (Jasper has none) — **exists**, preserved as identity |

Appendix — Jasper `editor/window/*.h` names accounted for above:
AnimationStatisticsWindow, AnimationToolbar, AnimationUiSettings,
AnimationWindow, AnimationWindowClip, AnimationWindowClipCurves,
AnimationWindowClipUtil, AnimatorWindow, ApplyPaletteDialog,
AsepriteImporterView, AssetCreateMenu, AssetPanels, AudioCapturesWindow,
AudioClipText, AudioMixerWindow, AvatarWindow, BitmapFontInspector,
BookmarksWindow, BuildReportWindow, CanvasScalerFields, CodeEditor,
ConsoleWindow, ContactSheetWindow, CrashReportsWindow, DeviceProfiles,
EditorFilePicker, EditorModal, FolderHistory, GameResolutions, GameStats,
GameWindow, GraphEditorWindow, HeightImportFields, HierarchyKeys,
HierarchyWindow, HumanoidConvertDialog, ImageViewerWindow, ImporterFields,
InputActionsWindow, InspectorAnimLayers, InspectorNotes,
InspectorReferencedBy, InspectorRows, InspectorVatBake, InspectorWindow,
InspectorWindowCamera, InspectorWindowClips, InspectorWindowHelpers,
InspectorWindowTitleArt, InspectorWindowVat, JobsMemoryWindow,
LoadingWindow, LocalizationTablesWindow, MainToolbar, MeshAuditWindow,
ModelClipSettingsView, ModelImporterView, NoiseGraphWindow,
PaletteAssetField, PaletteWindow, PaneLayout, ParticleEffectOverlay,
ParticleEffectWindow, ParticleModuleRows, PhysicsPlacementWindow,
PixelArtCheckWindow, PixelArtCleanupEntry, PixelArtCleanupWindow,
PlayInput, PlayModeChangesWindow, PoseAnimationWindow,
ProceduralMaterialWindow, ProjectWindow, ReduceKeysDialog, RotationHints,
SavedDataWindow, SceneCheckWindow, SceneWindow, ScriptStatusBadge,
ScriptValueEditor, SheetPreviewTextures, SkinningEditorWindow,
SoundBrowserWindow, SpriteAtlasInspector, SpriteNormalsEntry,
SpriteNormalsWindow, SpriteNormalsWindowSettings, SpritePreviewWindow,
StatusBar, SystemsWindow, TargetPlatformsUi, TerrainEditWindow,
TerrainFoliagePanel, TerrainGenerateSection, TerrainQualityPanel,
TestRunnerWindow, TextureImporterView, TextureSynthesisWindow,
TitleArtInterchangeWindows, TitleDesignerWindow, UndoHistoryWindow,
VertexAnimationBakerWindow, ViewOverlays, VisualEffectDesignerWindow,
VoxelCreateDialog, VoxelEditWindow, VoxelSliceView, Widgets.
(AudioClipText/Sprite* sub-entries roll into their parent rows above;
SheetPreviewTextures rolls into AnimationWindow.)

## Identity preserved

Kept as-is: frameless custom title bar (traffic lights, project–scene
title), top-bar menus + play cluster + Ctrl+K search box, Phosphor icon
set, dark palette values (light palette mirrors them token-for-token),
Assets (not "Project"), unified Viewport, snapshot undo model, and every
BlackEngine-only editor (face graph, shader graph, dialogue graph,
animator graph + controller, visual script debugger, AI assistant,
build profiles, cloth/skin inspectors).

## Roadmap (editor)

Rebindable shortcuts; animation clip timeline/curve editor; terrain
sculpt/generate editors; particle/VFX designer windows; audio mixer;
texture synthesis/importer windows; skinning weight editor; VAT baker;
title designer; hierarchy clipboard + F2 rename; project hub; in-editor
test runner. Engine work (physics/animation depth) comes after the editor
shell, per plan.

## Asset previews (added 2026-12-24)

Every asset type now shows a generated preview card in the Assets panel
(was: icon-only except `.btex`). Previews are rendered on the CPU, budgeted
at 3 per frame (`thumbPump()` in `src/editor/state.h`), cached as PNGs under
`<project>/.blackeditor/thumbs/` (key = FNV hash of path|size|mtime), and
uploaded on demand via `Gpu::image`/`uploadImage` +
`ImGui_ImplVulkan_AddTexture`. Generation only runs for cards inside the
visible rect, so big folders stay cheap.

| Type | Preview |
|---|---|
| `.blevel` | Top-down level plan: entities as dots on a grid, colour-coded by component kind (sky/sun yellow, lights warm, camera blue, player green ring, cloth teal, scripts purple, terrain green, meshes grey), drawn low-to-high |
| `.bmdl` | Software-rasterized 3D render from `Mesh.cpuP/cpuI` — painter-sorted Lambert shading with a soft ground shadow |
| `.btex` / `.ktx2` | Mip 0 decoded offline: ASTC via astcenc (same SW-decode path as the renderer), KTX2 RGBA8 raw; BC formats fall back to the type icon |
| `.png/.jpg/.jpeg/.tga/.bmp/.gif/.webp` | Decoded with stb_image and fit into the card (also added to the asset-type table as "Textures" so loose sprites list at all) |
| `.lua/.json/.md/.txt/.xml/.glsl/.face/.vs` | First lines rasterized like a tiny code editor — line numbers, comment/string tinting — via stb_truetype in the isolated TU `src/editor/thumbfont.cpp` (kept out of the main editor TU: its embedded rect-pack clashes with ImGui's `stbrp_node`) |
| `.wav` | PCM waveform (8/16-bit int, float32), min/max column plot |

> Note: the old `.btex` fast-path that called `renderer.textureView()`
> synchronously while building the ImGui frame segfaults llvmpipe
> deterministically (even for a single texture) — verified by bisection and
> removed. Texture cards now go through the same offline decode as every
> other preview, which is crash-free on software and real GPUs alike.

Verified with headed captures (`sakura_captures/assets_{levels,models,
scripts,audio,tex,sprites}_ui.png`) and full CI 13/13. The same pass removed
the red `Cape` cloth entity (id 12, parent Player) from the glasshouse,
glass, cloth and polygon levels — no children, no script references; the
white chiffon cape/gown set in `cloth.blevel` is untouched.

## Jasper editor re-check: 3D only (2026-12-24)

Per direction, Jasper's 2D features are **not** wanted. The complete
filename-by-filename inventory of Jasper's `editor/` tree is in
`docs/jasper_editor_inventory.md`: 3,600 first-party code files listed by
directory — 421 marked 2D-only (sprite/tilemap/pixel-art/aseprite systems,
listed separately and excluded) and 3,179 3D/general files that form the
surface this redesign draws from; 319 vendored files under
`editor/libs|external` are counted, not listed. The window-by-window
disposition of those (adopted / adapted / not applicable) is the table above.

---

## Addendum 2026-12-24 — FSR fix, Auto preset, GPU pick, Tracy, ocean, tabs/icons (batches 1–4)

**FSR "bad in editor" root causes fixed:** TAA jitter/history was being fed into the
spatial EASU upscaler (now TAA is bypassed while FSR is active), mobile presets forced
over-sharpening (fsrSharp 0.85 → 0.25), and a new Ultra Quality **1.3×** mode was added
(6 modes total: Off / Ultra quality / Quality / Balanced / Performance / Ultra perf.,
divisors 1 / 1.3 / 1.5 / 1.7 / 2 / 3). Editor toolbar and menu combo list all six.

**Auto quality preset actually switches now:** `UserSettings::effectiveMobile()` resolves
Auto → project quality profile → integrated-GPU detection. `apply()` routes through
`Renderer::setMobile()`, which live-rebuilds the mesh pipelines (PCF is baked as a
specialization constant) and the outline pipeline (desktop vs mobile shader) when the
preset flips — previously mobile/desktop outline and PCF were chosen once at init.
(Init-only remainder: HDR target format.)

**GPU preference / iGPU power boost:** `Gpu::pref` (Auto / Integrated / Discrete) with
`BLACK_GPU_PREF=integrated|discrete` env override at enumeration, persisted as `gpuPref`
in settings, wired at boot in both desktop and Android mains (`gpu.pref = settings.gpuPref`
before `gpu.init`), and exposed in Settings as "Graphics processor" (applies next launch).
Integrated-first is the low-power path on hybrid laptops.

**Tracy profiling:** Tracy v0.11.1 client vendored under `third_party/tracy/` (BSD-3),
CMake option `BLACK_TRACY` (default ON) builds `tracy_client` and defines `TRACY_ENABLE`.
`src/core/zones.h` provides `BK_ZONE("name")` RAII scopes that always self-time into the
editor Statistics panel (avg/max per zone: Render, World update, Editor frame, Texture
load, Thumb gen) and emit matching Tracy zones; `BK_FRAME()` marks frames. Run the Tracy
server to capture the timeline; with no server attached the cost is negligible.
Thumbnail generation is now additionally time-budgeted (~3 ms/frame) so asset browsing
never hitches the UI.

**Ocean ("beast ocean" request):** no GitHub repo literally named that exists (searched
repo titles/descriptions). Implemented from the canonical open-source water shader
`tuxalin/water-shader` (MIT — Gerstner waves after GPU Gems ch.1) instead: new `COcean`
component + `shaders/ocean.vert/frag` (6-wave Gerstner sum in world space, analytical
normals, Jacobian-determinant crest foam, fresnel sky-cube reflection, sun glitter) on a
193×193 grid pipeline drawn in the main pass against the frame UBO. Editor: Add Component
→ Ocean. Test level: `projects/glasshouse/content/levels/ocean_test.blevel`.

**Post-processing additions:** film grain strength and chromatic aberration are now
scene-controllable (`CSky` → "Film grain" / "Chromatic aberration" sliders → post push
constants), on top of the existing ACES/saturation/contrast/tint/vignette stack.

**Editor UI:** Phosphor icons in panel titles (Hierarchy, Inspector, Assets, Console,
Statistics, Viewport), Statistics shows device + GPU type (Integrated/Discrete/CPU) +
quality path + upscaling mode + zone table, viewport gained Unity-style **Scene/Game
tabs** (Game = player/SCENE camera, Scene = editor fly camera; legacy auto behaviour when
neither was explicitly picked), and the code editor gained an **External** button that
opens the script in `$BLACK_CODE_EDITOR` / `$EDITOR` / `code` while Ctrl+S live-reload
still works in-engine.

**Importer `.meta` sidecars:** `blackcook` now writes `<output>.meta.json` next to every
cooked model/texture/video (tool, kind, source path/size, FNV-1a hash, output name); the
editor asset grid hides `*.meta.json` so sidecars never show as assets.

**Multithreading:** audit found cook ASTC encode (all cores), texture prefetch, GI bake
and editor tasks already threaded; raised Jolt physics workers cap 3 → 7 and GI bake
workers 3 → 6 so 8-thread laptop CPUs (e.g. the UHD 24EU host class: 720p–768p, 15 W shared
memory) are fully used while staying real-time.

Verified: full CI `bash tools/ci.sh` → **pass=13 fail=0** (golden diff unchanged 886 px);
captures `~/sakura_captures/menu_polished.png`, `editor_polished.png`, `ocean_test.png`.

**Level thumbnails are now Game-view renders:** `.blevel` previews previously drew a
top-down entity plan; they now software-render each level from its own Camera (the same
view as the editor Game tab) with near-plane clipping, wrapped lambert shading, material
base colours, depth fog and a sky gradient derived from the level's sun position.
Cache keys for `.blevel` thumbs carry a `gameview2` suffix.

**Published:** engine initial import pushed to github.com/Jacinth-19/BlackEngine.

## Jasper tranche — Dec 2026 (tabs fix + editor windows port)

Scene/Game viewport tabs moved from top-right (overlapping the axis gizmo) to
top-left under the viewport toolbar, Unity-style (`viewport.inl`).

Ported from JasperEngine's editor (implemented against BlackEngine APIs, not
copied code):

- **Hierarchy**: F2 inline rename (+ context menu), Ctrl+C/X/V clipboard
  (clone-based cut/copy/paste-as-child).
- **Assets**: back/forward folder history, Create menu (Folder, Lua Script,
  Level, JSON, Text) with name modal and collision-safe uniquing, card
  context menu (Find References, Copy Path).
- **Find References** window: scans `.blevel/.lua/.json` for asset mentions.
- **Scene Check**: component-less entities, missing model/script/texture/anim
  graph files, camera/sky sanity. Click an issue to select the entity.
- **Mesh Audit**: selected model/mesh/cloth stats (verts, tris, submeshes,
  materials, joints, clips, bounds).
- **Audio Mixer**: Master + SFX/UI/Ambience/Music bus sliders with mute
  (live, via `audioBusVol`/`audioMasterSet`).
- **Saved Data**: save slots from `saveListSlots()` with delete.
- **Localization Tables**: edit `loc/*.json` keys, search, save.
- **Test Runner**: run full CI / level validate / systems smoke from the
  editor (output to Console).
- **Device Profiles**: one-click presets (Intel UHD 24EU Mobile, Battery
  saver, Balanced Auto, Desktop discrete) written to user settings.
- **Crash Reports**: browse `crashDir()` reports.
- **Post Presets**: Cinematic/Vibrant/Muted/Clean/Noir applied to the scene's
  Sky entity (bloom, saturation, contrast, exposure, grain, CA).
- **Systems**: per-component entity counts; click to select all users.
- **Code editor**: warns when the file changed on disk (Reload / Keep mine),
  mtime tracked on open/save.
- **Statistics**: logical cores, physics workers, GI bake workers, current
  background task.

Still deferred (large systems from Jasper's roadmap, documented honestly):
animation timeline/curve editing UI, terrain sculpting + foliage painting,
particle/VFX graph designers, and skinning-weight painting.
(Prefab authoring/instances shipped in Batch EZ; the model
import-settings UI in Batch EY; interactive cloth damage — the
FabricPlay window with viewport paint tools — in Batch FA; additive
multi-scene editing in Batch FB; the Frame Debugger
(captured draw-list inspection) in Batch FC; Jobs & Memory + the
Sound Browser with master-output capture in Batch FD; edit-time
physics placement in Batch FE; input recording/replay in Batch FF; the
SpringFX spring-bone window (groups/presets/colliders/bake/export) in Batch FG; the Batch FH suite (Title/VCS/Image/Font/Height/Loading/Build Report/Anim Stats/Game Stats/Shadow Budgets/Dopesheet/Lattice/Mask/Post Authoring/Fluid/Crowd/Cvars windows + inspector notes/refs + Play missing-asset check) in Batch FH.) These need runtime
features (timeline tracks, terrain brushes, weight buffers) beyond an editor
pass; the editor windows above are all backed by working engine APIs today.
