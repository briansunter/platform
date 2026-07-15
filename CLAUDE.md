# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

Platform is a 2D platformer rendered with isometric 3D models, written in C99. It targets both native (macOS/Linux) and WebAssembly (browser) via [Sokol](https://github.com/floooh/sokol) for graphics/input and a header-only ECS library (`c-ecs`) for gameplay entities.

## Commands

```bash
make native       # Build native binary to build/platform
make web          # Build WASM to dist/
make run          # Build and run native
make serve        # Build web and serve at http://127.0.0.1:8000 (cache-busting dev server)
make assets       # Regenerate src/generated_assets.{h,c} from OBJ files
make clean        # Remove build/ and dist/
make all          # Build both native and web
```

**Dev environment:** `nix develop` drops into a shell with clang, emscripten, and python3. Without Nix, provide those yourself.

**Web dev server:** `make serve` uses `tools/serve_no_cache.py` which sends no-cache headers and appends a version query param to break browser caches.

## Architecture

`src/main.c` owns the Sokol host, ECS adapter, level construction, systems, and rendering. Deterministic controls, physics, and player kinematics live in the testable `src/game_core.{h,c}` module.

### Asset pipeline

`tools/obj_to_c.py` converts OBJ meshes from `assets/vendor/kenney-platformer-kit/` into `src/generated_assets.{h,c}`. It bakes per-vertex lighting at conversion time so the renderer does zero lighting math at runtime. The Makefile runs this script automatically when OBJ files change. `generated_assets.c` defines `game_meshes[]` (array of `GameMesh`) and the `GameMeshId` enum used throughout `main.c`.

### ECS layout

`main.c` uses the current `c-ecs` filter/query API with a flat, stack-allocated world. Components are plain structs (`Position`, `Velocity`, `Collider`, `Health`, `Lifetime`, `Pickup`, `Renderable`, `Platform`, `EnemyBrain`, `PlayerState`). Tags (`PlayerTag`, `EnemyTag`, `PlatformTag`, `PickupTag`, `HazardTag`, `ParticleTag`, `GoalTag`) identify entity types. Type registration and named `cecs_filter` masks are rebuilt together when the world resets; systems and rendering use `CECS_QUERY_EACH_FILTER` so query intent is centralized and validated once.

### System execution order (registered in `init`)

1. `platform_system` — updates moving platform positions
2. `carry_system` — moves actors with platforms
3. `player_system` — input, movement, jump, and dash
4. `enemy_system` — AI steering
5. `physics_system` — gravity and platform collision
6. `pickup_system` — pickup animation
7. `hazard_system` — hazard animation
8. `collision_system` — player/entity interactions
9. `particle_system` — particle motion
10. `lifetime_system` — despawns expired entities
11. `cleanup_system` — removes off-screen transient entities

### Rendering

`draw_world()` renders the 3D isometric scene (parallax starfield, scenery, all entities). `draw_ui()` renders the 2D HUD and touch controls. Both use Sokol GL immediate-mode (`sgl_*`). Two pipelines exist: opaque and alpha-blended (used for transparent/glowing objects).

### Input

Desktop: WASD/arrows for movement, Space/Z/X to fire, R to restart, mouse aim. Mobile: left-half touch for d-pad movement, right-half for fire button.

### Platform backends

- macOS: Objective-C entry point, Metal/MetalKit frameworks (`-framework Metal -framework MetalKit`)
- Linux: OpenGL + X11 (`-lGL -lX11`)
- Web: Emscripten with WebGL2 (`USE_WEBGL2=1`), no filesystem, memory growth enabled

## Agent skills

### Issue tracker

Issues live as local markdown files under `.scratch/`. See `docs/agents/issue-tracker.md`.

### Triage labels

Default label strings (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). See `docs/agents/triage-labels.md`.

### Domain docs

Single-context layout: one `CONTEXT.md` + `docs/adr/` at the repo root. See `docs/agents/domain.md`.
