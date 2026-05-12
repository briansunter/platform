#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if defined(__EMSCRIPTEN__)
#define SOKOL_GLES3
#elif defined(__APPLE__)
#define SOKOL_METAL
#else
#define SOKOL_GLCORE
#endif
#define SOKOL_IMPL
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "sokol_gl.h"
#include "sokol_debugtext.h"
#include "sokol_log.h"

#define CECS_MAX_ENTITIES 1024u
#define CECS_MAX_COMPONENTS 32u
#define CECS_MAX_SYSTEMS 12u
#define CECS_COMPONENT_STORAGE_BYTES 262144u
#define CECS_IMPLEMENTATION
#include "cecs.h"

#include "generated_assets.h"

#define PI 3.14159265358979323846f
#define ARRAY_COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

#define LEVEL_END_X 137.0f
#define DEATH_Y -8.0f
#define GRAVITY -32.0f
#define RUN_SPEED 9.2f
#define RUN_ACCEL 62.0f
#define AIR_ACCEL 34.0f
#define FRICTION 44.0f
#define JUMP_SPEED 15.4f
#define JUMP_CUT_SPEED 5.4f
#define PLAYER_W 0.72f
#define PLAYER_H 1.28f
#define STAR_COUNT 120

typedef struct Position { float x, y, z; } Position;
typedef struct Velocity { float x, y; } Velocity;
typedef struct Collider { float w, h; } Collider;
typedef struct Health { int hp; } Health;
typedef struct Lifetime { float seconds; } Lifetime;
typedef struct Pickup {
    uint8_t kind;
    int value;
    float phase;
} Pickup;
typedef struct Renderable {
    uint8_t mesh;
    uint8_t kind;
    float sx, sy, sz;
    float yaw, pitch, roll;
    uint8_t r, g, b, a;
    float pulse;
} Renderable;
typedef struct Platform {
    float prev_x, prev_y;
    float base_x, base_y;
    float range_x, range_y;
    float speed, phase;
    bool moving;
    uint8_t style;
} Platform;
typedef struct EnemyBrain {
    float min_x, max_x;
    float speed;
    float dir;
    float phase;
    uint8_t type;
} EnemyBrain;
typedef struct PlayerState {
    float facing;
    float coyote;
    float jump_buffer;
    float dash_cd;
    float invuln;
    float anim;
    bool grounded;
} PlayerState;

typedef struct PlayerTag PlayerTag;
typedef struct EnemyTag EnemyTag;
typedef struct PlatformTag PlatformTag;
typedef struct PickupTag PickupTag;
typedef struct HazardTag HazardTag;
typedef struct ParticleTag ParticleTag;
typedef struct GoalTag GoalTag;

CECS_COMPONENT_DECLARE(Position);
CECS_COMPONENT_DECLARE(Velocity);
CECS_COMPONENT_DECLARE(Collider);
CECS_COMPONENT_DECLARE(Health);
CECS_COMPONENT_DECLARE(Lifetime);
CECS_COMPONENT_DECLARE(Pickup);
CECS_COMPONENT_DECLARE(Renderable);
CECS_COMPONENT_DECLARE(Platform);
CECS_COMPONENT_DECLARE(EnemyBrain);
CECS_COMPONENT_DECLARE(PlayerState);
CECS_TAG_DECLARE(PlayerTag);
CECS_TAG_DECLARE(EnemyTag);
CECS_TAG_DECLARE(PlatformTag);
CECS_TAG_DECLARE(PickupTag);
CECS_TAG_DECLARE(HazardTag);
CECS_TAG_DECLARE(ParticleTag);
CECS_TAG_DECLARE(GoalTag);

enum {
    RK_MESH,
    RK_PLAYER,
    RK_ENEMY,
    RK_PICKUP,
    RK_HAZARD,
    RK_PARTICLE,
    RK_GOAL,
    RK_DECOR
};

enum {
    PICKUP_COIN,
    PICKUP_HEART,
    PICKUP_JEWEL,
    PICKUP_STAR,
    PICKUP_KEY
};

enum {
    PLATFORM_SOLID,
    PLATFORM_ONE_WAY
};

typedef struct InputState {
    bool keys[512];
    bool mouse_down;
    float mouse_x, mouse_y;
    bool touch_move_down;
    uintptr_t touch_move_id;
    float touch_move_x, touch_move_y;
    bool touch_left, touch_right, touch_up, touch_down;
    bool touch_fire_down;
    uintptr_t touch_fire_id;
    float touch_fire_x, touch_fire_y;
    bool mouse_move_control;
    bool mouse_jump_control;
    float touch_overlay_timer;
    bool fire_pressed;
    bool b_pressed;
} InputState;

typedef struct Star {
    float x, y, z;
    float size;
    float drift;
    uint8_t r, g, b;
} Star;

typedef struct Game {
    cecs_world world;
    cecs_schedule schedule;
    cecs_entity player;
    InputState input;
    Star stars[STAR_COUNT];
    uint32_t rng;
    float dt;
    float time;
    float camera_x, camera_y;
    float checkpoint_x, checkpoint_y;
    float flash;
    float shake;
    int score;
    int coins;
    int lives;
    bool game_over;
    bool victory;
    sgl_pipeline solid_pip;
    sgl_pipeline alpha_pip;
} Game;

static Game g;

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static float lerpf(float a, float b, float t) {
    return a + (b - a) * clampf(t, 0.0f, 1.0f);
}

static uint32_t rnd_u32(void) {
    uint32_t x = g.rng ? g.rng : 0x6d2b79f5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g.rng = x;
    return x;
}

static float rnd_range(float lo, float hi) {
    return lo + (hi - lo) * ((float)(rnd_u32() & 0xffffu) / 65535.0f);
}

static bool overlap_aabb(Position *a, Collider *ac, Position *b, Collider *bc) {
    return fabsf(a->x - b->x) < (ac->w + bc->w) * 0.5f &&
           fabsf(a->y - b->y) < (ac->h + bc->h) * 0.5f;
}

static bool overlap_x_width(float ax, float aw, float bx, float bw) {
    return fabsf(ax - bx) < (aw + bw) * 0.5f;
}

static void add_component_types(cecs_world *world) {
    cecs_type_registration types[] = {
        CECS_COMPONENT_TYPE(Position),
        CECS_COMPONENT_TYPE(Velocity),
        CECS_COMPONENT_TYPE(Collider),
        CECS_COMPONENT_TYPE(Health),
        CECS_COMPONENT_TYPE(Lifetime),
        CECS_COMPONENT_TYPE(Pickup),
        CECS_COMPONENT_TYPE(Renderable),
        CECS_COMPONENT_TYPE(Platform),
        CECS_COMPONENT_TYPE(EnemyBrain),
        CECS_COMPONENT_TYPE(PlayerState),
        CECS_TAG_TYPE(PlayerTag),
        CECS_TAG_TYPE(EnemyTag),
        CECS_TAG_TYPE(PlatformTag),
        CECS_TAG_TYPE(PickupTag),
        CECS_TAG_TYPE(HazardTag),
        CECS_TAG_TYPE(ParticleTag),
        CECS_TAG_TYPE(GoalTag),
    };
    (void)CECS_REGISTER_TYPES(world, types);
}

static bool touch_controls_visible(void) {
    float w = sapp_widthf();
    float h = sapp_heightf();
    return (w < h * 1.35f) || g.input.touch_overlay_timer > 0.0f ||
           g.input.touch_move_down || g.input.touch_fire_down;
}

static float control_reserve_h(void) {
    if (!touch_controls_visible()) return 0.0f;
    float h = sapp_heightf();
    return clampf(h * 0.34f, 260.0f, 520.0f);
}

static float gameplay_view_h(void) {
    float h = sapp_heightf() - control_reserve_h();
    return h < 260.0f ? 260.0f : h;
}

static float view_half_y(void) {
    return 7.2f;
}

static float view_half_x(void) {
    float aspect = sapp_widthf() / (gameplay_view_h() > 1.0f ? gameplay_view_h() : 1.0f);
    return view_half_y() * aspect;
}

static cecs_entity spawn_renderable(uint8_t mesh, uint8_t kind, float x, float y, float z,
                                    float sx, float sy, float sz, float yaw) {
    cecs_entity e = cecs_spawn(&g.world);
    Position p = { x, y, z };
    Renderable r = { mesh, kind, sx, sy, sz, yaw, 0.0f, 0.0f, 255, 255, 255, 255, rnd_range(0.0f, 6.0f) };
    (void)CECS_ADD(&g.world, e, Position, &p);
    (void)CECS_ADD(&g.world, e, Renderable, &r);
    return e;
}

static void spawn_particle(float x, float y, uint8_t r, uint8_t gg, uint8_t b) {
    cecs_entity e = cecs_spawn(&g.world);
    Position p = { x, y, rnd_range(-0.24f, 0.24f) };
    Velocity v = { rnd_range(-4.6f, 4.6f), rnd_range(2.0f, 7.8f) };
    Lifetime lt = { rnd_range(0.28f, 0.68f) };
    float s = rnd_range(0.055f, 0.15f);
    Renderable rr = { 0, RK_PARTICLE, s, s, s, 0.0f, 0.0f, 0.0f, r, gg, b, 235, 0.0f };
    (void)CECS_ADD(&g.world, e, Position, &p);
    (void)CECS_ADD(&g.world, e, Velocity, &v);
    (void)CECS_ADD(&g.world, e, Lifetime, &lt);
    (void)CECS_ADD(&g.world, e, Renderable, &rr);
    (void)CECS_ADD(&g.world, e, ParticleTag, NULL);
}

static void spawn_burst(float x, float y, int count, uint8_t r, uint8_t gg, uint8_t b) {
    for (int i = 0; i < count; i++) {
        spawn_particle(x + rnd_range(-0.2f, 0.2f), y + rnd_range(-0.1f, 0.28f), r, gg, b);
    }
}

static bool platform_mesh_is_unit_width(uint8_t mesh) {
    return mesh == TRAD_MESH_PLATFORM ||
           mesh == TRAD_MESH_PLATFORM_OVERHANG ||
           mesh == TRAD_MESH_PLATFORM_RAMP ||
           mesh == TRAD_MESH_BLOCK_MOVING ||
           mesh == TRAD_MESH_BLOCK_MOVING_BLUE;
}

static void spawn_platform(float x, float y, float w, float h, uint8_t mesh,
                           bool moving, float range_x, float range_y, float speed, float phase) {
    float visual_sx = platform_mesh_is_unit_width(mesh) ? w : w * 0.50f;
    cecs_entity e = spawn_renderable(mesh, RK_MESH, x, y, 0.0f, visual_sx, h, 1.24f, 0.0f);
    float edge_skin = platform_mesh_is_unit_width(mesh) ? 0.66f : 0.12f;
    Collider c = { fmaxf(w - edge_skin, 0.35f), h };
    Platform p = { x, y, x, y, range_x, range_y, speed, phase, moving,
                   platform_mesh_is_unit_width(mesh) ? PLATFORM_ONE_WAY : PLATFORM_SOLID };
    (void)CECS_ADD(&g.world, e, Collider, &c);
    (void)CECS_ADD(&g.world, e, Platform, &p);
    (void)CECS_ADD(&g.world, e, PlatformTag, NULL);
}

static void spawn_pickup(uint8_t kind, float x, float y) {
    static const uint8_t meshes[] = {
        TRAD_MESH_COIN_GOLD,
        TRAD_MESH_HEART,
        TRAD_MESH_JEWEL,
        TRAD_MESH_STAR,
        TRAD_MESH_KEY
    };
    cecs_entity e = spawn_renderable(meshes[kind], RK_PICKUP, x, y, 0.0f, 1.22f, 1.22f, 1.22f, 0.0f);
    Collider c = { 0.58f, 0.58f };
    Pickup pickup = { kind, kind == PICKUP_COIN ? 100 : 500, rnd_range(0.0f, 6.0f) };
    (void)CECS_ADD(&g.world, e, Collider, &c);
    (void)CECS_ADD(&g.world, e, Pickup, &pickup);
    (void)CECS_ADD(&g.world, e, PickupTag, NULL);
    if (kind == PICKUP_KEY) {
        (void)CECS_ADD(&g.world, e, GoalTag, NULL);
    }
}

static void spawn_hazard(uint8_t mesh, float x, float y, float w, float h, float scale) {
    cecs_entity e = spawn_renderable(mesh, RK_HAZARD, x, y, 0.0f, scale, scale, scale, 0.0f);
    Collider c = { w, h };
    (void)CECS_ADD(&g.world, e, Collider, &c);
    (void)CECS_ADD(&g.world, e, HazardTag, NULL);
}

static void spawn_enemy(float x, float y, float min_x, float max_x, uint8_t type) {
    uint8_t mesh = type ? TRAD_MESH_CHARACTER_OOBI : TRAD_MESH_CHARACTER_OOZI;
    float s = 1.18f;
    cecs_entity e = spawn_renderable(mesh, RK_ENEMY, x, y, 0.0f, s, s, s, PI * 0.5f);
    Velocity v = { 0.0f, 0.0f };
    Collider c = { 0.74f, 1.15f };
    Health h = { 1 };
    EnemyBrain brain = { min_x, max_x, type ? 3.1f : 2.45f, (rnd_u32() & 1u) ? 1.0f : -1.0f, rnd_range(0.0f, 6.0f), type };
    (void)CECS_ADD(&g.world, e, Velocity, &v);
    (void)CECS_ADD(&g.world, e, Collider, &c);
    (void)CECS_ADD(&g.world, e, Health, &h);
    (void)CECS_ADD(&g.world, e, EnemyBrain, &brain);
    (void)CECS_ADD(&g.world, e, EnemyTag, NULL);
}

static void spawn_player(void) {
    float s = PLAYER_H / trad_meshes[TRAD_MESH_CHARACTER_OOPI].height;
    g.player = spawn_renderable(TRAD_MESH_CHARACTER_OOPI, RK_PLAYER, 1.8f, 2.0f, 0.0f, s, s, s, PI * 0.5f);
    Velocity v = { 0.0f, 0.0f };
    Collider c = { PLAYER_W, PLAYER_H };
    Health h = { 4 };
    PlayerState ps = { 1.0f, 0.0f, 0.0f, 0.0f, 1.2f, 0.0f, false };
    (void)CECS_ADD(&g.world, g.player, Velocity, &v);
    (void)CECS_ADD(&g.world, g.player, Collider, &c);
    (void)CECS_ADD(&g.world, g.player, Health, &h);
    (void)CECS_ADD(&g.world, g.player, PlayerState, &ps);
    (void)CECS_ADD(&g.world, g.player, PlayerTag, NULL);
}

typedef struct LevelPlatform {
    float x, y, w, h;
    uint8_t mesh;
} LevelPlatform;

typedef struct LevelPickup {
    uint8_t kind;
    float x, y;
} LevelPickup;

typedef struct LevelEnemy {
    float x, y, min_x, max_x;
    uint8_t type;
} LevelEnemy;

static void spawn_level(void) {
    const LevelPlatform solids[] = {
        { 4.0f, -0.72f, 12.0f, 1.45f, TRAD_MESH_BLOCK_GRASS_LONG },
        { 18.0f, -0.72f, 8.0f, 1.45f, TRAD_MESH_BLOCK_GRASS_LARGE },
        { 30.0f, -0.72f, 14.0f, 1.45f, TRAD_MESH_BLOCK_GRASS_LONG },
        { 51.0f, -0.72f, 20.0f, 1.45f, TRAD_MESH_BLOCK_GRASS_LONG },
        { 76.0f, -0.72f, 12.0f, 1.45f, TRAD_MESH_BLOCK_GRASS_LONG },
        { 94.0f, -0.72f, 20.0f, 1.45f, TRAD_MESH_BLOCK_GRASS_LONG },
        { 122.0f, -0.72f, 30.0f, 1.45f, TRAD_MESH_BLOCK_GRASS_LONG },
        { 12.5f, 2.7f, 6.0f, 0.60f, TRAD_MESH_PLATFORM },
        { 23.0f, 4.5f, 5.0f, 0.60f, TRAD_MESH_PLATFORM_OVERHANG },
        { 36.5f, 2.8f, 7.2f, 0.60f, TRAD_MESH_PLATFORM },
        { 58.0f, 3.8f, 6.5f, 0.60f, TRAD_MESH_PLATFORM },
        { 72.0f, 6.6f, 7.0f, 0.60f, TRAD_MESH_PLATFORM_OVERHANG },
        { 86.0f, 3.4f, 6.0f, 0.60f, TRAD_MESH_PLATFORM },
        { 104.0f, 5.4f, 7.5f, 0.60f, TRAD_MESH_PLATFORM },
        { 117.5f, 7.6f, 6.0f, 0.60f, TRAD_MESH_PLATFORM_OVERHANG },
        { 132.5f, 3.2f, 8.0f, 0.60f, TRAD_MESH_PLATFORM },
    };
    for (int i = 0; i < ARRAY_COUNT(solids); i++) {
        spawn_platform(solids[i].x, solids[i].y, solids[i].w, solids[i].h, solids[i].mesh, false, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    spawn_platform(44.0f, 5.0f, 4.8f, 0.58f, TRAD_MESH_BLOCK_MOVING_BLUE, true, 5.2f, 0.0f, 1.1f, 0.0f);
    spawn_platform(66.0f, 2.6f, 4.6f, 0.58f, TRAD_MESH_BLOCK_MOVING, true, 3.6f, 1.4f, 1.35f, 1.9f);
    spawn_platform(111.0f, 2.9f, 4.6f, 0.58f, TRAD_MESH_BLOCK_MOVING_BLUE, true, 4.6f, 0.0f, 1.0f, 2.7f);

    const LevelPickup pickups[] = {
        { PICKUP_COIN, 5.0f, 1.25f }, { PICKUP_COIN, 7.0f, 1.25f }, { PICKUP_COIN, 9.0f, 1.25f },
        { PICKUP_COIN, 12.0f, 3.65f }, { PICKUP_COIN, 14.0f, 3.95f }, { PICKUP_HEART, 23.0f, 5.75f },
        { PICKUP_COIN, 30.0f, 1.25f }, { PICKUP_COIN, 32.0f, 1.25f }, { PICKUP_JEWEL, 36.5f, 4.0f },
        { PICKUP_COIN, 44.0f, 6.25f }, { PICKUP_COIN, 51.0f, 1.25f }, { PICKUP_COIN, 54.0f, 1.25f },
        { PICKUP_STAR, 58.0f, 5.0f }, { PICKUP_COIN, 66.0f, 4.2f }, { PICKUP_COIN, 72.0f, 7.8f },
        { PICKUP_COIN, 74.0f, 8.1f }, { PICKUP_HEART, 86.0f, 4.55f }, { PICKUP_COIN, 94.0f, 1.25f },
        { PICKUP_COIN, 98.0f, 1.25f }, { PICKUP_JEWEL, 104.0f, 6.6f }, { PICKUP_COIN, 117.5f, 8.8f },
        { PICKUP_COIN, 121.0f, 1.25f }, { PICKUP_STAR, 128.0f, 1.25f }, { PICKUP_KEY, 132.5f, 4.55f },
    };
    for (int i = 0; i < ARRAY_COUNT(pickups); i++) {
        spawn_pickup(pickups[i].kind, pickups[i].x, pickups[i].y);
    }

    const LevelEnemy enemies[] = {
        { 18.5f, 1.1f, 15.0f, 21.0f, 0 },
        { 33.0f, 1.1f, 26.0f, 36.0f, 1 },
        { 52.0f, 1.1f, 44.0f, 60.0f, 0 },
        { 77.0f, 1.1f, 72.0f, 80.0f, 1 },
        { 96.0f, 1.1f, 88.0f, 103.0f, 0 },
        { 123.0f, 1.1f, 114.0f, 132.0f, 1 },
    };
    for (int i = 0; i < ARRAY_COUNT(enemies); i++) {
        spawn_enemy(enemies[i].x, enemies[i].y, enemies[i].min_x, enemies[i].max_x, enemies[i].type);
    }

    spawn_hazard(TRAD_MESH_SAW, 41.5f, 0.55f, 0.85f, 0.85f, 1.45f);
    spawn_hazard(TRAD_MESH_TRAP_SPIKES, 63.5f, 0.28f, 1.45f, 0.55f, 1.15f);
    spawn_hazard(TRAD_MESH_SAW, 82.0f, 0.55f, 0.85f, 0.85f, 1.45f);
    spawn_hazard(TRAD_MESH_SPIKE_BLOCK, 109.0f, 0.45f, 1.0f, 0.9f, 1.15f);

    cecs_entity spring = spawn_renderable(TRAD_MESH_SPRING, RK_MESH, 69.0f, 0.18f, 0.0f, 1.4f, 1.4f, 1.4f, 0.0f);
    Collider spring_c = { 0.9f, 0.35f };
    (void)CECS_ADD(&g.world, spring, Collider, &spring_c);
    (void)CECS_ADD(&g.world, spring, HazardTag, NULL);

    for (int i = 0; i < 15; i++) {
        float x = (float)i * 9.0f + rnd_range(1.5f, 6.5f);
        uint8_t mesh = (i & 1) ? TRAD_MESH_TREE_PINE : TRAD_MESH_TREE;
        float s = rnd_range(1.8f, 2.6f);
        (void)spawn_renderable(mesh, RK_DECOR, x, 0.0f, -2.9f - rnd_range(0.0f, 1.2f), s, s, s, rnd_range(-0.12f, 0.12f));
        if (i % 3 == 0) {
            (void)spawn_renderable(TRAD_MESH_FLOWERS, RK_DECOR, x + 2.2f, 0.05f, -1.45f, 1.2f, 1.2f, 1.2f, 0.0f);
        } else if (i % 3 == 1) {
            (void)spawn_renderable(TRAD_MESH_ROCKS, RK_DECOR, x - 2.0f, 0.05f, -1.25f, 1.25f, 1.25f, 1.25f, 0.0f);
        }
    }
    (void)spawn_renderable(TRAD_MESH_FLAG, RK_GOAL, LEVEL_END_X - 1.4f, 0.15f, 0.0f, 2.3f, 2.3f, 2.3f, 0.0f);
    g.checkpoint_x = 1.8f;
    g.checkpoint_y = 2.0f;
}

static void respawn_player(void) {
    if (!cecs_is_alive(&g.world, g.player)) return;
    Position *p = CECS_GET(&g.world, g.player, Position);
    Velocity *v = CECS_GET(&g.world, g.player, Velocity);
    PlayerState *ps = CECS_GET(&g.world, g.player, PlayerState);
    Health *hp = CECS_GET(&g.world, g.player, Health);
    if (p) {
        p->x = g.checkpoint_x;
        p->y = g.checkpoint_y;
        p->z = 0.0f;
    }
    if (v) {
        v->x = 0.0f;
        v->y = 0.0f;
    }
    if (ps) {
        ps->invuln = 1.35f;
        ps->grounded = false;
        ps->coyote = 0.0f;
        ps->jump_buffer = 0.0f;
    }
    if (hp && hp->hp <= 0) {
        hp->hp = 4;
    }
}

static void hurt_player(float x, float y) {
    if (!cecs_is_alive(&g.world, g.player)) return;
    PlayerState *ps = CECS_GET(&g.world, g.player, PlayerState);
    Health *hp = CECS_GET(&g.world, g.player, Health);
    Velocity *v = CECS_GET(&g.world, g.player, Velocity);
    if (!ps || !hp || ps->invuln > 0.0f) return;
    hp->hp--;
    ps->invuln = 1.15f;
    g.flash = 0.62f;
    g.shake = 0.34f;
    if (v) {
        v->y = 8.2f;
        v->x = (CECS_GET(&g.world, g.player, Position)->x < x) ? -5.5f : 5.5f;
    }
    spawn_burst(x, y, 18, 255, 145, 84);
    if (hp->hp <= 0) {
        g.lives--;
        if (g.lives < 0) {
            g.game_over = true;
            spawn_burst(x, y, 42, 255, 210, 110);
        } else {
            respawn_player();
        }
    }
}

static void reset_game(void) {
    memset(&g.world, 0, sizeof(g.world));
    cecs_world_init(&g.world);
    add_component_types(&g.world);
    g.player = cecs_entity_null();
    g.dt = 1.0f / 60.0f;
    g.time = 0.0f;
    g.camera_x = 7.0f;
    g.camera_y = 4.6f;
    g.flash = 0.0f;
    g.shake = 0.0f;
    g.score = 0;
    g.coins = 0;
    g.lives = 3;
    g.game_over = false;
    g.victory = false;
    spawn_level();
    spawn_player();
}

typedef struct TouchLayout {
    float size;
    float gap;
    float left_x, left_y;
    float right_x, right_y;
    float jump_x, jump_y;
} TouchLayout;

enum {
    CONTROL_NONE,
    CONTROL_LEFT,
    CONTROL_RIGHT,
    CONTROL_JUMP
};

static TouchLayout touch_layout(void) {
    float w = sapp_widthf();
    float h = sapp_heightf();
    float reserve = control_reserve_h();
    float band_y = h - reserve;
    float margin_x = clampf(w * 0.035f, 20.0f, 52.0f);
    float gap = clampf(w * 0.018f, 14.0f, 34.0f);
    float ideal = fminf(w * 0.28f, reserve * 0.76f);
    float max_size = fmaxf(76.0f, (w - margin_x * 2.0f - gap * 3.0f) / 3.0f);
    float size = fminf(clampf(ideal, 118.0f, 320.0f), max_size);
    float y = band_y + (reserve - size) * 0.50f;
    TouchLayout layout = {
        size,
        gap,
        margin_x,
        y,
        margin_x + size + gap,
        y,
        w - margin_x - size,
        y
    };
    return layout;
}

static void clear_touch_dpad(void) {
    g.input.touch_left = false;
    g.input.touch_right = false;
    g.input.touch_up = false;
    g.input.touch_down = false;
}

static bool point_in_rect2(float x, float y, float rx, float ry, float rw, float rh) {
    return x >= rx && x <= rx + rw && y >= ry && y <= ry + rh;
}

static int control_hit_at(float x, float y) {
    if (!touch_controls_visible()) {
        return CONTROL_NONE;
    }
    TouchLayout layout = touch_layout();
    if (point_in_rect2(x, y, layout.left_x, layout.left_y, layout.size, layout.size)) {
        return CONTROL_LEFT;
    }
    if (point_in_rect2(x, y, layout.right_x, layout.right_y, layout.size, layout.size)) {
        return CONTROL_RIGHT;
    }
    if (point_in_rect2(x, y, layout.jump_x, layout.jump_y, layout.size, layout.size)) {
        return CONTROL_JUMP;
    }
    return CONTROL_NONE;
}

static void set_move_control(int control) {
    clear_touch_dpad();
    g.input.touch_left = control == CONTROL_LEFT;
    g.input.touch_right = control == CONTROL_RIGHT;
}

static void collect_input(float *out_move, bool *out_jump_pressed, bool *out_jump_down, bool *out_dash_pressed) {
    float move = 0.0f;
    if (g.input.keys[SAPP_KEYCODE_A] || g.input.keys[SAPP_KEYCODE_LEFT]) move -= 1.0f;
    if (g.input.keys[SAPP_KEYCODE_D] || g.input.keys[SAPP_KEYCODE_RIGHT]) move += 1.0f;
    if (g.input.touch_move_down) {
        if (g.input.touch_left) move -= 1.0f;
        if (g.input.touch_right) move += 1.0f;
    }
    bool jump_down = g.input.keys[SAPP_KEYCODE_SPACE] || g.input.keys[SAPP_KEYCODE_W] ||
                     g.input.keys[SAPP_KEYCODE_UP] || g.input.keys[SAPP_KEYCODE_Z] ||
                     g.input.keys[SAPP_KEYCODE_X] || g.input.touch_fire_down;
    bool dash_down = g.input.keys[SAPP_KEYCODE_LEFT_SHIFT] || g.input.keys[SAPP_KEYCODE_RIGHT_SHIFT] ||
                     g.input.keys[SAPP_KEYCODE_ENTER];
    *out_move = clampf(move, -1.0f, 1.0f);
    *out_jump_pressed = g.input.fire_pressed;
    *out_jump_down = jump_down;
    *out_dash_pressed = g.input.b_pressed || dash_down;
}

static bool solid_below(float x, float y, float width) {
    bool found = false;
    CECS_QUERY_EACH(&g.world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Collider), CECS_COMPONENT_ID(PlatformTag) }), {
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            Collider *c = CECS_QUERY_GET_FAST(&_q, Collider);
            float top = p->y + c->h * 0.5f;
            if (fabsf(y - top) < 0.45f &&
                x > p->x - c->w * 0.5f - width * 0.5f &&
                x < p->x + c->w * 0.5f + width * 0.5f) {
                found = true;
            }
        });
    return found;
}

static void platform_system(cecs_world *world, void *ctx) {
    (void)ctx;
    CECS_QUERY_EACH(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Platform) }), {
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            Platform *pl = CECS_QUERY_GET_FAST(&_q, Platform);
            pl->prev_x = p->x;
            pl->prev_y = p->y;
            if (pl->moving) {
                float t = g.time * pl->speed + pl->phase;
                p->x = pl->base_x + sinf(t) * pl->range_x;
                p->y = pl->base_y + sinf(t * 0.83f) * pl->range_y;
            }
        });
}

static void carry_system(cecs_world *world, void *ctx) {
    (void)ctx;
    CECS_QUERY_EACH(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Collider), CECS_COMPONENT_ID(Velocity) }), {
            if (CECS_QUERY_HAS_FAST(&_q, PlatformTag) || CECS_QUERY_HAS_FAST(&_q, ParticleTag)) continue;
            Position *ap = CECS_QUERY_GET_FAST(&_q, Position);
            Collider *ac = CECS_QUERY_GET_FAST(&_q, Collider);
            float bottom = ap->y - ac->h * 0.5f;
            CECS_QUERY_EACH(world,
                ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Collider), CECS_COMPONENT_ID(Platform) }), {
                    Position *pp = CECS_QUERY_GET_FAST(&_q, Position);
                    Collider *pc = CECS_QUERY_GET_FAST(&_q, Collider);
                    Platform *pl = CECS_QUERY_GET_FAST(&_q, Platform);
                    float top = pp->y + pc->h * 0.5f;
                    if (fabsf(bottom - top) < 0.12f &&
                        ap->x > pp->x - pc->w * 0.5f - ac->w * 0.35f &&
                        ap->x < pp->x + pc->w * 0.5f + ac->w * 0.35f) {
                        ap->x += pp->x - pl->prev_x;
                        ap->y += pp->y - pl->prev_y;
                    }
                });
        });
}

static void player_system(cecs_world *world, void *ctx) {
    (void)ctx;
    if (!cecs_is_alive(world, g.player)) return;
    Position *p = CECS_GET(world, g.player, Position);
    Velocity *v = CECS_GET(world, g.player, Velocity);
    Renderable *r = CECS_GET(world, g.player, Renderable);
    PlayerState *ps = CECS_GET(world, g.player, PlayerState);
    if (!p || !v || !r || !ps) return;

    float move;
    bool jump_pressed, jump_down, dash_pressed;
    collect_input(&move, &jump_pressed, &jump_down, &dash_pressed);

    if (fabsf(move) > 0.05f) ps->facing = move > 0.0f ? 1.0f : -1.0f;
    if (ps->grounded) ps->coyote = 0.13f;
    else ps->coyote -= g.dt;
    if (jump_pressed) ps->jump_buffer = 0.15f;
    else ps->jump_buffer -= g.dt;
    if (ps->dash_cd > 0.0f) ps->dash_cd -= g.dt;
    if (ps->invuln > 0.0f) ps->invuln -= g.dt;

    float target = move * RUN_SPEED * (dash_pressed ? 1.18f : 1.0f);
    float accel = ps->grounded ? RUN_ACCEL : AIR_ACCEL;
    v->x = lerpf(v->x, target, accel * g.dt / fmaxf(fabsf(target - v->x), 1.0f));
    if (fabsf(move) < 0.05f && ps->grounded) {
        float f = FRICTION * g.dt;
        if (fabsf(v->x) <= f) v->x = 0.0f;
        else v->x -= (v->x > 0.0f ? f : -f);
    }
    if (ps->jump_buffer > 0.0f && ps->coyote > 0.0f) {
        v->y = JUMP_SPEED;
        ps->jump_buffer = 0.0f;
        ps->coyote = 0.0f;
        ps->grounded = false;
        spawn_burst(p->x, p->y - PLAYER_H * 0.45f, 8, 210, 240, 190);
    }
    if (!jump_down && v->y > JUMP_CUT_SPEED) {
        v->y = lerpf(v->y, JUMP_CUT_SPEED, 10.0f * g.dt);
    }
    if (g.input.b_pressed && ps->dash_cd <= 0.0f) {
        v->x += ps->facing * 7.4f;
        ps->dash_cd = 0.55f;
        spawn_burst(p->x - ps->facing * 0.25f, p->y - 0.15f, 10, 120, 220, 255);
    }

    p->x = clampf(p->x, -1.5f, LEVEL_END_X + 2.0f);
    if (p->x > g.checkpoint_x + 18.0f) {
        g.checkpoint_x = p->x - 4.5f;
        g.checkpoint_y = fmaxf(p->y + 1.2f, 2.2f);
    }
    ps->anim += g.dt * (ps->grounded ? (4.0f + fabsf(v->x) * 1.15f) : 2.2f);
    r->yaw = ps->facing > 0.0f ? PI * 0.5f : -PI * 0.5f;
    r->roll = ps->grounded ? sinf(ps->anim) * clampf(fabsf(v->x) * 0.018f, 0.0f, 0.18f) : clampf(v->y * 0.018f, -0.22f, 0.22f);
}

static void enemy_system(cecs_world *world, void *ctx) {
    (void)ctx;
    CECS_QUERY_EACH(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Velocity), CECS_COMPONENT_ID(Collider), CECS_COMPONENT_ID(EnemyBrain), CECS_COMPONENT_ID(Renderable) }), {
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            Velocity *v = CECS_QUERY_GET_FAST(&_q, Velocity);
            Collider *c = CECS_QUERY_GET_FAST(&_q, Collider);
            EnemyBrain *brain = CECS_QUERY_GET_FAST(&_q, EnemyBrain);
            Renderable *rr = CECS_QUERY_GET_FAST(&_q, Renderable);
            brain->phase += g.dt;
            float ahead = p->x + brain->dir * (c->w * 0.75f + 0.45f);
            float foot_y = p->y - c->h * 0.5f - 0.08f;
            if (p->x < brain->min_x || p->x > brain->max_x || !solid_below(ahead, foot_y, c->w * 0.8f)) {
                brain->dir *= -1.0f;
                p->x = clampf(p->x, brain->min_x, brain->max_x);
            }
            v->x = brain->dir * brain->speed;
            rr->yaw = brain->dir > 0.0f ? PI * 0.5f : -PI * 0.5f;
            rr->roll = sinf(brain->phase * 9.0f) * 0.05f;
        });
}

static void physics_system(cecs_world *world, void *ctx) {
    (void)ctx;
    CECS_QUERY_EACH(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Velocity), CECS_COMPONENT_ID(Collider) }), {
            if (CECS_QUERY_HAS_FAST(&_q, PlatformTag) || CECS_QUERY_HAS_FAST(&_q, ParticleTag)) continue;
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            Velocity *v = CECS_QUERY_GET_FAST(&_q, Velocity);
            Collider *c = CECS_QUERY_GET_FAST(&_q, Collider);
            PlayerState *ps = CECS_GET(world, _q.entity, PlayerState);

            v->y = clampf(v->y + GRAVITY * g.dt, -24.0f, 24.0f);
            float old_y = p->y;
            p->x += v->x * g.dt;
            CECS_QUERY_EACH(world,
                ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Collider), CECS_COMPONENT_ID(Platform) }), {
                    Position *pp = CECS_QUERY_GET_FAST(&_q, Position);
                    Collider *pc = CECS_QUERY_GET_FAST(&_q, Collider);
                    Platform *pl = CECS_QUERY_GET_FAST(&_q, Platform);
                    if (pl->style == PLATFORM_ONE_WAY) continue;
                    if (!overlap_aabb(p, c, pp, pc)) continue;
                    float top = pp->y + pc->h * 0.5f;
                    float bottom = pp->y - pc->h * 0.5f;
                    float old_bottom = old_y - c->h * 0.5f;
                    float old_top = old_y + c->h * 0.5f;
                    if ((old_bottom >= top - 0.16f && v->y <= 1.0f) ||
                        (old_top <= bottom + 0.12f && v->y > 0.0f)) {
                        continue;
                    }
                    float dx = p->x - pp->x;
                    float push = (c->w + pc->w) * 0.5f - fabsf(dx);
                    if (push > 0.0f) {
                        p->x += (dx >= 0.0f ? push : -push);
                        v->x = 0.0f;
                    }
                });

            p->y += v->y * g.dt;
            bool grounded = false;
            CECS_QUERY_EACH(world,
                ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Collider), CECS_COMPONENT_ID(Platform) }), {
                    Position *pp = CECS_QUERY_GET_FAST(&_q, Position);
                    Collider *pc = CECS_QUERY_GET_FAST(&_q, Collider);
                    Platform *pl = CECS_QUERY_GET_FAST(&_q, Platform);
                    float top = pp->y + pc->h * 0.5f;
                    float bottom = pp->y - pc->h * 0.5f;
                    float old_bottom = old_y - c->h * 0.5f;
                    float old_top = old_y + c->h * 0.5f;
                    if (pl->style == PLATFORM_ONE_WAY) {
                        float feet_w = fminf(c->w * 0.42f, 0.34f);
                        float new_bottom = p->y - c->h * 0.5f;
                        if (!overlap_x_width(p->x, feet_w, pp->x, pc->w) ||
                            v->y > 0.0f ||
                            old_bottom < top - 0.08f ||
                            new_bottom > top + 0.16f) {
                            continue;
                        }
                        p->y = top + c->h * 0.5f;
                        v->y = 0.0f;
                        grounded = true;
                        continue;
                    }
                    if (!overlap_aabb(p, c, pp, pc)) continue;
                    if (old_bottom >= top - 0.05f && v->y <= 0.0f) {
                        p->y = top + c->h * 0.5f;
                        v->y = 0.0f;
                        grounded = true;
                    } else if (old_top <= bottom + 0.05f && v->y > 0.0f) {
                        p->y = bottom - c->h * 0.5f;
                        v->y = 0.0f;
                    } else {
                        float dy = p->y - pp->y;
                        float push = (c->h + pc->h) * 0.5f - fabsf(dy);
                        p->y += (dy >= 0.0f ? push : -push);
                    }
                });
            if (ps) {
                ps->grounded = grounded;
                if (p->y < DEATH_Y) {
                    hurt_player(p->x, p->y);
                    respawn_player();
                }
            } else if (p->y < DEATH_Y - 3.0f) {
                (void)cecs_despawn(world, _q.entity);
            }
        });
}

static void pickup_system(cecs_world *world, void *ctx) {
    (void)ctx;
    CECS_QUERY_EACH(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Pickup), CECS_COMPONENT_ID(Renderable), CECS_COMPONENT_ID(Position) }), {
            Pickup *pickup = CECS_QUERY_GET_FAST(&_q, Pickup);
            Renderable *r = CECS_QUERY_GET_FAST(&_q, Renderable);
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            pickup->phase += g.dt * 4.0f;
            r->yaw += g.dt * (pickup->kind == PICKUP_KEY ? 2.5f : 5.0f);
            p->z = sinf(pickup->phase) * 0.06f;
            p->y += sinf(pickup->phase * 1.8f) * 0.0025f;
        });
}

static void hazard_system(cecs_world *world, void *ctx) {
    (void)ctx;
    CECS_QUERY_EACH(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Renderable), CECS_COMPONENT_ID(HazardTag) }), {
            Renderable *r = CECS_QUERY_GET_FAST(&_q, Renderable);
            r->roll += g.dt * 5.6f;
            r->yaw += g.dt * 1.4f;
        });
}

static void collision_system(cecs_world *world, void *ctx) {
    (void)ctx;
    if (!cecs_is_alive(world, g.player)) return;
    Position *player_p = CECS_GET(world, g.player, Position);
    Velocity *player_v = CECS_GET(world, g.player, Velocity);
    Collider *player_c = CECS_GET(world, g.player, Collider);
    Health *player_h = CECS_GET(world, g.player, Health);
    if (!player_p || !player_v || !player_c) return;

    CECS_QUERY_EACH(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Collider), CECS_COMPONENT_ID(Pickup), CECS_COMPONENT_ID(PickupTag) }), {
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            Collider *c = CECS_QUERY_GET_FAST(&_q, Collider);
            Pickup *pickup = CECS_QUERY_GET_FAST(&_q, Pickup);
            if (!overlap_aabb(player_p, player_c, p, c)) continue;
            if (pickup->kind == PICKUP_COIN) {
                g.coins++;
                g.score += pickup->value;
                spawn_burst(p->x, p->y, 10, 255, 215, 80);
            } else if (pickup->kind == PICKUP_HEART) {
                if (player_h && player_h->hp < 5) player_h->hp++;
                g.score += 250;
                spawn_burst(p->x, p->y, 16, 255, 96, 135);
            } else if (pickup->kind == PICKUP_KEY) {
                g.score += 1500;
                g.victory = true;
                g.flash = 0.35f;
                spawn_burst(p->x, p->y, 34, 255, 240, 150);
            } else {
                g.score += pickup->value;
                spawn_burst(p->x, p->y, 18, 135, 230, 255);
            }
            (void)cecs_despawn(world, _q.entity);
        });

    CECS_QUERY_EACH(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Collider), CECS_COMPONENT_ID(EnemyTag) }), {
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            Collider *c = CECS_QUERY_GET_FAST(&_q, Collider);
            if (!overlap_aabb(player_p, player_c, p, c)) continue;
            if (player_v->y < -1.2f && player_p->y > p->y + c->h * 0.25f) {
                player_v->y = JUMP_SPEED * 0.66f;
                g.score += 300;
                spawn_burst(p->x, p->y, 22, 120, 235, 160);
                (void)cecs_despawn(world, _q.entity);
            } else {
                hurt_player(p->x, p->y);
            }
        });

    CECS_QUERY_EACH(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Collider), CECS_COMPONENT_ID(HazardTag) }), {
            if (CECS_QUERY_HAS_FAST(&_q, PlatformTag)) continue;
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            Collider *c = CECS_QUERY_GET_FAST(&_q, Collider);
            if (!overlap_aabb(player_p, player_c, p, c)) continue;
            Renderable *r = CECS_GET(world, _q.entity, Renderable);
            if (r && r->mesh == TRAD_MESH_SPRING && player_v->y <= 0.0f && player_p->y > p->y + 0.25f) {
                player_v->y = JUMP_SPEED * 1.18f;
                spawn_burst(p->x, p->y + 0.35f, 12, 112, 220, 255);
            } else {
                hurt_player(p->x, p->y);
            }
        });

    if (player_p->x >= LEVEL_END_X - 1.5f) {
        g.victory = true;
    }
}

static void particle_system(cecs_world *world, void *ctx) {
    (void)ctx;
    CECS_QUERY_EACH_WITHOUT(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Velocity) }),
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Collider) }), {
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            Velocity *v = CECS_QUERY_GET_FAST(&_q, Velocity);
            p->x += v->x * g.dt;
            p->y += v->y * g.dt;
            v->y += GRAVITY * 0.35f * g.dt;
        });
}

static void lifetime_system(cecs_world *world, void *ctx) {
    (void)ctx;
    CECS_QUERY_EACH(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Lifetime) }), {
            Lifetime *lt = CECS_QUERY_GET_FAST(&_q, Lifetime);
            lt->seconds -= g.dt;
            if (lt->seconds <= 0.0f) {
                (void)cecs_despawn(world, _q.entity);
            }
        });
}

static void cleanup_system(cecs_world *world, void *ctx) {
    (void)ctx;
    CECS_QUERY_EACH_WITHOUT(world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position) }),
        ((cecs_component_id[]){ CECS_COMPONENT_ID(PlayerTag) }), {
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            if (p->x < g.camera_x - 36.0f || p->x > LEVEL_END_X + 10.0f || p->y < DEATH_Y - 12.0f) {
                if (!CECS_QUERY_HAS_FAST(&_q, PlatformTag) && !CECS_QUERY_HAS_FAST(&_q, PickupTag) &&
                    !CECS_QUERY_HAS_FAST(&_q, HazardTag) && !CECS_QUERY_HAS_FAST(&_q, GoalTag)) {
                    (void)cecs_despawn(world, _q.entity);
                }
            }
        });
}

static void update_camera(void) {
    Position *p = CECS_GET(&g.world, g.player, Position);
    PlayerState *ps = CECS_GET(&g.world, g.player, PlayerState);
    if (!p) return;
    float face = ps ? ps->facing : 1.0f;
    float target_x = clampf(p->x + face * 2.2f, view_half_x() - 1.0f, LEVEL_END_X - view_half_x() + 3.0f);
    float target_y = clampf(p->y + 2.1f, 4.0f, 9.7f);
    g.camera_x = lerpf(g.camera_x, target_x, 1.0f - powf(0.00035f, g.dt));
    g.camera_y = lerpf(g.camera_y, target_y, 1.0f - powf(0.00055f, g.dt));
}

static void init_stars(void) {
    for (int i = 0; i < STAR_COUNT; i++) {
        g.stars[i].x = rnd_range(-12.0f, LEVEL_END_X + 16.0f);
        g.stars[i].y = rnd_range(3.8f, 14.5f);
        g.stars[i].z = rnd_range(-13.0f, -7.0f);
        g.stars[i].size = rnd_range(0.025f, 0.075f);
        g.stars[i].drift = rnd_range(0.08f, 0.32f);
        uint8_t shade = (uint8_t)rnd_range(145.0f, 255.0f);
        g.stars[i].r = shade;
        g.stars[i].g = (uint8_t)clampf((float)shade + rnd_range(-20.0f, 10.0f), 80.0f, 255.0f);
        g.stars[i].b = 255;
    }
}

static void v3(float x, float y, float z, uint8_t r, uint8_t gg, uint8_t b, uint8_t a) {
    sgl_v3f_c4b(x, y, z, r, gg, b, a);
}

static void draw_quad_xy(float x0, float y0, float x1, float y1, float z, uint8_t r, uint8_t gg, uint8_t b, uint8_t a) {
    sgl_begin_triangles();
    v3(x0, y0, z, r, gg, b, a); v3(x1, y0, z, r, gg, b, a); v3(x1, y1, z, r, gg, b, a);
    v3(x0, y0, z, r, gg, b, a); v3(x1, y1, z, r, gg, b, a); v3(x0, y1, z, r, gg, b, a);
    sgl_end();
}

static void draw_tri_xy(float x0, float y0, float x1, float y1, float x2, float y2, float z, uint8_t r, uint8_t gg, uint8_t b, uint8_t a) {
    sgl_begin_triangles();
    v3(x0, y0, z, r, gg, b, a);
    v3(x1, y1, z, r, gg, b, a);
    v3(x2, y2, z, r, gg, b, a);
    sgl_end();
}

static void draw_box3(float x, float y, float z, float sx, float sy, float sz, uint8_t r, uint8_t gg, uint8_t b, uint8_t a) {
    float x0 = x - sx * 0.5f, x1 = x + sx * 0.5f;
    float y0 = y - sy * 0.5f, y1 = y + sy * 0.5f;
    float z0 = z - sz * 0.5f, z1 = z + sz * 0.5f;
    sgl_begin_triangles();
    v3(x0, y0, z1, r, gg, b, a); v3(x1, y0, z1, r, gg, b, a); v3(x1, y1, z1, r, gg, b, a);
    v3(x0, y0, z1, r, gg, b, a); v3(x1, y1, z1, r, gg, b, a); v3(x0, y1, z1, r, gg, b, a);
    v3(x0, y1, z0, r, gg, b, a); v3(x1, y1, z0, r, gg, b, a); v3(x1, y1, z1, r, gg, b, a);
    v3(x0, y1, z0, r, gg, b, a); v3(x1, y1, z1, r, gg, b, a); v3(x0, y1, z1, r, gg, b, a);
    v3(x0, y0, z0, r / 2, gg / 2, b / 2, a); v3(x0, y0, z1, r, gg, b, a); v3(x0, y1, z1, r, gg, b, a);
    v3(x0, y0, z0, r / 2, gg / 2, b / 2, a); v3(x0, y1, z1, r, gg, b, a); v3(x0, y1, z0, r, gg, b, a);
    sgl_end();
}

static void draw_mesh(uint8_t mesh_id, float x, float y, float z, Renderable *rr) {
    const TradMesh *mesh = &trad_meshes[mesh_id];
    sgl_push_matrix();
    sgl_translate(x, y, z);
    sgl_rotate(rr->yaw, 0.0f, 1.0f, 0.0f);
    sgl_rotate(rr->pitch, 1.0f, 0.0f, 0.0f);
    sgl_rotate(rr->roll, 0.0f, 0.0f, 1.0f);
    sgl_scale(rr->sx, rr->sy, rr->sz);
    sgl_begin_triangles();
    for (int i = 0; i < mesh->vertex_count; i++) {
        const TradVertex *v = &mesh->vertices[i];
        sgl_v3f_c4b(v->x, v->y, v->z, v->r, v->g, v->b, rr->a);
    }
    sgl_end();
    sgl_pop_matrix();
}

static void draw_shadow(float x, float y, float z, float radius, uint8_t a) {
    const int segments = 24;
    sgl_begin_triangles();
    for (int i = 0; i < segments; i++) {
        float a0 = (float)i / (float)segments * 2.0f * PI;
        float a1 = (float)(i + 1) / (float)segments * 2.0f * PI;
        v3(x, y, z, 0, 0, 0, a);
        v3(x + cosf(a0) * radius, y, z + sinf(a0) * radius * 0.36f, 0, 0, 0, a);
        v3(x + cosf(a1) * radius, y, z + sinf(a1) * radius * 0.36f, 0, 0, 0, a);
    }
    sgl_end();
}

static void draw_background(float left, float right, float bottom, float top) {
    sgl_load_pipeline(g.alpha_pip);
    draw_quad_xy(left - 2.0f, bottom - 2.0f, right + 2.0f, top + 2.0f, -18.0f, 92, 164, 214, 255);
    draw_quad_xy(left - 2.0f, bottom - 2.0f, right + 2.0f, top * 0.35f, -17.5f, 147, 204, 202, 120);
    for (int i = 0; i < STAR_COUNT; i++) {
        float px = g.stars[i].x - g.camera_x * g.stars[i].drift;
        while (px < left - 8.0f) px += LEVEL_END_X * 0.75f;
        while (px > right + 8.0f) px -= LEVEL_END_X * 0.75f;
        float s = g.stars[i].size;
        draw_quad_xy(px - s, g.stars[i].y - s, px + s, g.stars[i].y + s, g.stars[i].z, g.stars[i].r, g.stars[i].g, g.stars[i].b, 150);
    }
    for (int i = 0; i < 10; i++) {
        float bx = (float)i * 18.0f - g.camera_x * 0.28f;
        while (bx < left - 30.0f) bx += 180.0f;
        float h = 3.2f + (float)(i % 3) * 1.0f;
        draw_tri_xy(bx - 18.0f, -1.3f, bx, h, bx + 18.0f, -1.3f, -12.0f, 74, 126, 152, 150);
    }
    draw_quad_xy(left - 2.0f, -1.3f, right + 2.0f, -0.8f, -10.5f, 64, 118, 92, 175);
}

static void draw_world(void) {
    float half_x = view_half_x();
    float half_y = view_half_y();
    float view_w = sapp_widthf();
    float view_h = gameplay_view_h();
    float sx = sinf(g.time * 73.0f) * g.shake;
    float sy = cosf(g.time * 61.0f) * g.shake * 0.45f;
    float left = g.camera_x - half_x;
    float right = g.camera_x + half_x;
    float bottom = g.camera_y - half_y;
    float top = g.camera_y + half_y;

    sgl_defaults();
    sgl_viewportf(0.0f, 0.0f, view_w, view_h, true);
    sgl_scissor_rectf(0.0f, 0.0f, view_w, view_h, true);
    sgl_matrix_mode_projection();
    sgl_load_identity();
    sgl_ortho(-half_x, half_x, -half_y, half_y, -64.0f, 64.0f);
    sgl_matrix_mode_modelview();
    sgl_load_identity();
    sgl_lookat(g.camera_x + sx, g.camera_y + sy, 18.0f, g.camera_x, g.camera_y, 0.0f, 0.0f, 1.0f, 0.0f);

    draw_background(left, right, bottom, top);

    sgl_load_pipeline(g.alpha_pip);
    CECS_QUERY_EACH(&g.world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Renderable) }), {
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            Renderable *r = CECS_QUERY_GET_FAST(&_q, Renderable);
            if (r->kind != RK_DECOR) continue;
            Renderable faint = *r;
            faint.a = 210;
            draw_mesh(faint.mesh, p->x, p->y, p->z, &faint);
        });

    sgl_load_pipeline(g.alpha_pip);
    CECS_QUERY_EACH(&g.world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Renderable), CECS_COMPONENT_ID(Collider) }), {
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            Renderable *r = CECS_QUERY_GET_FAST(&_q, Renderable);
            Collider *c = CECS_QUERY_GET_FAST(&_q, Collider);
            if (r->kind == RK_PLAYER || r->kind == RK_ENEMY || r->kind == RK_PICKUP) {
                draw_shadow(p->x, p->y - c->h * 0.5f + 0.025f, p->z + 0.05f, c->w * 0.78f, 82);
            }
        });

    sgl_load_pipeline(g.solid_pip);
    CECS_QUERY_EACH(&g.world,
        ((cecs_component_id[]){ CECS_COMPONENT_ID(Position), CECS_COMPONENT_ID(Renderable) }), {
            Position *p = CECS_QUERY_GET_FAST(&_q, Position);
            Renderable *r = CECS_QUERY_GET_FAST(&_q, Renderable);
            Collider *c = CECS_GET(&g.world, _q.entity, Collider);
            float draw_y = c ? p->y - c->h * 0.5f : p->y;
            if (r->kind == RK_PARTICLE) {
                draw_box3(p->x, p->y, p->z, r->sx, r->sy, r->sz, r->r, r->g, r->b, r->a);
                continue;
            }
            if (r->kind == RK_DECOR) {
                continue;
            }
            if (CECS_QUERY_HAS_FAST(&_q, PlayerTag)) {
                continue;
            } else if (r->kind == RK_MESH && c && platform_mesh_is_unit_width(r->mesh)) {
                draw_y = p->y + c->h * 0.5f - trad_meshes[r->mesh].height * r->sy;
            } else if (r->kind == RK_PICKUP) {
                draw_y += 0.1f + sinf(g.time * 4.0f + r->pulse) * 0.08f;
            } else if (r->kind == RK_HAZARD && r->mesh == TRAD_MESH_SAW) {
                draw_y += sinf(g.time * 6.0f + r->pulse) * 0.04f;
            }
            draw_mesh(r->mesh, p->x, draw_y, p->z, r);
        });

    if (cecs_is_alive(&g.world, g.player)) {
        Position *p = CECS_GET(&g.world, g.player, Position);
        Collider *c = CECS_GET(&g.world, g.player, Collider);
        Renderable *r = CECS_GET(&g.world, g.player, Renderable);
        PlayerState *ps = CECS_GET(&g.world, g.player, PlayerState);
        if (p && c && r && (!ps || ps->invuln <= 0.0f || ((int)(g.time * 18.0f) & 1) == 0)) {
            float draw_y = p->y - c->h * 0.5f;
            if (ps && ps->grounded) draw_y += sinf(ps->anim) * 0.035f;
            sgl_load_pipeline(g.alpha_pip);
            draw_shadow(p->x, p->y - c->h * 0.5f + 0.03f, p->z + 0.05f, c->w * 0.95f, 92);
            draw_mesh(r->mesh, p->x, draw_y, p->z + 0.08f, r);
        }
    }
}

static void draw_disc2(float cx, float cy, float radius, uint8_t r, uint8_t gg, uint8_t b, uint8_t a) {
    const int segments = 30;
    sgl_begin_triangles();
    for (int i = 0; i < segments; i++) {
        float a0 = (float)i / (float)segments * 2.0f * PI;
        float a1 = (float)(i + 1) / (float)segments * 2.0f * PI;
        sgl_v2f_c4b(cx, cy, r, gg, b, a);
        sgl_v2f_c4b(cx + cosf(a0) * radius, cy + sinf(a0) * radius, r, gg, b, a);
        sgl_v2f_c4b(cx + cosf(a1) * radius, cy + sinf(a1) * radius, r, gg, b, a);
    }
    sgl_end();
}

static void draw_rect2(float x, float y, float w, float h, uint8_t r, uint8_t gg, uint8_t b, uint8_t a) {
    sgl_begin_triangles();
    sgl_v2f_c4b(x, y, r, gg, b, a); sgl_v2f_c4b(x + w, y, r, gg, b, a); sgl_v2f_c4b(x + w, y + h, r, gg, b, a);
    sgl_v2f_c4b(x, y, r, gg, b, a); sgl_v2f_c4b(x + w, y + h, r, gg, b, a); sgl_v2f_c4b(x, y + h, r, gg, b, a);
    sgl_end();
}

static void draw_line2(float x0, float y0, float x1, float y1, uint8_t r, uint8_t gg, uint8_t b, uint8_t a) {
    sgl_begin_lines();
    sgl_v2f_c4b(x0, y0, r, gg, b, a);
    sgl_v2f_c4b(x1, y1, r, gg, b, a);
    sgl_end();
}

static void draw_tri2(float x0, float y0, float x1, float y1, float x2, float y2,
                      uint8_t r, uint8_t gg, uint8_t b, uint8_t a) {
    sgl_begin_triangles();
    sgl_v2f_c4b(x0, y0, r, gg, b, a);
    sgl_v2f_c4b(x1, y1, r, gg, b, a);
    sgl_v2f_c4b(x2, y2, r, gg, b, a);
    sgl_end();
}

static void draw_rect_outline2(float x, float y, float w, float h, uint8_t r, uint8_t gg, uint8_t b, uint8_t a) {
    draw_line2(x, y, x + w, y, r, gg, b, a);
    draw_line2(x + w, y, x + w, y + h, r, gg, b, a);
    draw_line2(x + w, y + h, x, y + h, r, gg, b, a);
    draw_line2(x, y + h, x, y, r, gg, b, a);
}

static void draw_arrow_icon2(float cx, float cy, float s, int dir_x, int dir_y,
                             uint8_t r, uint8_t gg, uint8_t b, uint8_t a) {
    if (dir_x < 0) {
        draw_tri2(cx - s * 0.36f, cy, cx + s * 0.06f, cy - s * 0.32f, cx + s * 0.06f, cy + s * 0.32f, r, gg, b, a);
        draw_rect2(cx + s * 0.02f, cy - s * 0.12f, s * 0.34f, s * 0.24f, r, gg, b, a);
    } else if (dir_x > 0) {
        draw_tri2(cx + s * 0.36f, cy, cx - s * 0.06f, cy - s * 0.32f, cx - s * 0.06f, cy + s * 0.32f, r, gg, b, a);
        draw_rect2(cx - s * 0.36f, cy - s * 0.12f, s * 0.34f, s * 0.24f, r, gg, b, a);
    } else if (dir_y < 0) {
        draw_tri2(cx, cy - s * 0.38f, cx - s * 0.33f, cy + s * 0.06f, cx + s * 0.33f, cy + s * 0.06f, r, gg, b, a);
        draw_rect2(cx - s * 0.12f, cy + s * 0.02f, s * 0.24f, s * 0.36f, r, gg, b, a);
    }
}

static void draw_square_control2(float x, float y, float size, bool active, int dir_x, int dir_y) {
    uint8_t fill_r = dir_y < 0 ? 136 : 26;
    uint8_t fill_g = dir_y < 0 ? 78 : 74;
    uint8_t fill_b = dir_y < 0 ? 86 : 78;
    uint8_t fill_a = active ? 235 : 188;
    draw_rect2(x + size * 0.035f, y + size * 0.045f, size, size, 8, 20, 24, 86);
    draw_rect2(x, y, size, size, fill_r, fill_g, fill_b, fill_a);
    draw_rect2(x + size * 0.055f, y + size * 0.055f, size * 0.89f, size * 0.16f, 255, 255, 255, active ? 52 : 30);
    draw_rect_outline2(x + 1.0f, y + 1.0f, size - 2.0f, size - 2.0f, 216, 252, 242, active ? 245 : 188);
    draw_arrow_icon2(x + size * 0.50f, y + size * 0.52f, size * 0.52f, dir_x, dir_y, 245, 255, 250, active ? 255 : 226);
}

static void draw_ui(void) {
    float w = sapp_widthf();
    float h = sapp_heightf();
    sgl_load_pipeline(g.alpha_pip);
    sgl_viewportf(0.0f, 0.0f, w, h, true);
    sgl_scissor_rectf(0.0f, 0.0f, w, h, true);
    sgl_matrix_mode_projection();
    sgl_load_identity();
    sgl_ortho(0.0f, w, h, 0.0f, -1.0f, 1.0f);
    sgl_matrix_mode_modelview();
    sgl_load_identity();

    if (g.flash > 0.0f) {
        uint8_t a = (uint8_t)clampf(g.flash * 130.0f, 0.0f, 130.0f);
        draw_rect2(0.0f, 0.0f, w, h, 255, 232, 170, a);
    }

    Health *hp = CECS_GET(&g.world, g.player, Health);
    draw_rect2(12.0f, 12.0f, 300.0f, 54.0f, 20, 32, 42, 170);
    draw_rect2(26.0f, 43.0f, 164.0f, 9.0f, 26, 54, 54, 190);
    float hp_t = hp ? clampf((float)hp->hp / 5.0f, 0.0f, 1.0f) : 0.0f;
    draw_rect2(26.0f, 43.0f, 164.0f * hp_t, 9.0f, 255, 91, 120, 230);
    for (int i = 0; i < g.lives; i++) {
        draw_disc2(212.0f + (float)i * 22.0f, 47.0f, 7.0f, 255, 96, 126, 230);
    }

    if (touch_controls_visible()) {
        TouchLayout layout = touch_layout();
        float band_y = h - control_reserve_h();
        draw_rect2(0.0f, band_y, w, h - band_y, 45, 111, 137, 96);
        draw_square_control2(layout.left_x, layout.left_y, layout.size, g.input.touch_left, -1, 0);
        draw_square_control2(layout.right_x, layout.right_y, layout.size, g.input.touch_right, 1, 0);
        draw_square_control2(layout.jump_x, layout.jump_y, layout.size, g.input.touch_fire_down, 0, -1);
    }

    float text_scale = clampf(sapp_dpi_scale(), 1.0f, 2.0f);
    float tw = w / text_scale;
    float th = h / text_scale;
    sdtx_canvas(tw, th);
    sdtx_font(0);
    sdtx_origin(18.0f, 17.0f);
    sdtx_color3b(234, 246, 238);
    sdtx_pos(0.0f, 0.0f);
    sdtx_printf("SCORE %06d", g.score);
    sdtx_pos(0.0f, 1.35f);
    sdtx_printf("COINS %02d  LIVES %d", g.coins, g.lives < 0 ? 0 : g.lives);
    if (g.game_over || g.victory) {
        sdtx_origin(tw * 0.5f - 96.0f, th * 0.42f);
        sdtx_color3b(255, 240, 190);
        sdtx_pos(0.0f, 0.0f);
        sdtx_puts(g.victory ? "RIDGE CLEARED" : "TRY AGAIN");
        sdtx_color3b(224, 246, 238);
        sdtx_pos(-1.0f, 1.55f);
        sdtx_puts("PRESS JUMP");
    }
}

static void init(void) {
    g.rng = 0x9146b72du;
    sg_environment env = sglue_environment();
    sg_setup(&(sg_desc){
        .environment = env,
        .logger.func = slog_func,
    });
    sgl_setup(&(sgl_desc_t){
        .max_vertices = 220000,
        .max_commands = 32768,
        .logger.func = slog_func,
        .color_format = env.defaults.color_format,
        .depth_format = env.defaults.depth_format,
        .sample_count = env.defaults.sample_count,
    });
    sdtx_setup(&(sdtx_desc_t){
        .fonts[0] = sdtx_font_kc853(),
        .context = {
            .color_format = env.defaults.color_format,
            .depth_format = env.defaults.depth_format,
            .sample_count = env.defaults.sample_count,
        },
        .logger.func = slog_func,
    });
    g.solid_pip = sgl_make_pipeline(&(sg_pipeline_desc){
        .depth = { .write_enabled = true, .compare = SG_COMPAREFUNC_LESS_EQUAL },
        .cull_mode = SG_CULLMODE_NONE,
    });
    g.alpha_pip = sgl_make_pipeline(&(sg_pipeline_desc){
        .depth = { .write_enabled = false, .compare = SG_COMPAREFUNC_ALWAYS },
        .colors[0].blend = {
            .enabled = true,
            .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA,
            .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .src_factor_alpha = SG_BLENDFACTOR_ONE,
            .dst_factor_alpha = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        },
        .cull_mode = SG_CULLMODE_NONE,
    });

    cecs_schedule_init(&g.schedule);
    (void)cecs_schedule_add(&g.schedule, platform_system, &g);
    (void)cecs_schedule_add(&g.schedule, carry_system, &g);
    (void)cecs_schedule_add(&g.schedule, player_system, &g);
    (void)cecs_schedule_add(&g.schedule, enemy_system, &g);
    (void)cecs_schedule_add(&g.schedule, physics_system, &g);
    (void)cecs_schedule_add(&g.schedule, pickup_system, &g);
    (void)cecs_schedule_add(&g.schedule, hazard_system, &g);
    (void)cecs_schedule_add(&g.schedule, collision_system, &g);
    (void)cecs_schedule_add(&g.schedule, particle_system, &g);
    (void)cecs_schedule_add(&g.schedule, lifetime_system, &g);
    (void)cecs_schedule_add(&g.schedule, cleanup_system, &g);
    init_stars();
    reset_game();
}

static void frame(void) {
    g.dt = (float)sapp_frame_duration();
    g.dt = clampf(g.dt, 1.0f / 120.0f, 1.0f / 30.0f);
    bool restart_pressed = g.input.fire_pressed || g.input.b_pressed;
    if ((g.game_over || g.victory) && restart_pressed) {
        reset_game();
    }
    if (!g.game_over && !g.victory) {
        g.time += g.dt;
        if (g.shake > 0.0f) g.shake = clampf(g.shake - g.dt * 1.9f, 0.0f, 1.0f);
        if (g.flash > 0.0f) g.flash = clampf(g.flash - g.dt * 1.7f, 0.0f, 1.0f);
        if (g.input.touch_overlay_timer > 0.0f) g.input.touch_overlay_timer -= g.dt;
        (void)cecs_schedule_run(&g.schedule, &g.world);
        update_camera();
    } else {
        g.time += g.dt * 0.45f;
        if (g.input.touch_overlay_timer > 0.0f) g.input.touch_overlay_timer -= g.dt;
    }

    sg_pass_action action = {
        .colors[0] = {
            .load_action = SG_LOADACTION_CLEAR,
            .clear_value = { 0.34f, 0.62f, 0.78f, 1.0f },
        },
        .depth = {
            .load_action = SG_LOADACTION_CLEAR,
            .clear_value = 1.0f,
        },
    };
    sg_begin_pass(&(sg_pass){ .action = action, .swapchain = sglue_swapchain() });
    draw_world();
    draw_ui();
    sgl_draw();
    sdtx_draw();
    sg_end_pass();
    sg_commit();
    g.input.fire_pressed = false;
    g.input.b_pressed = false;
}

static void cleanup(void) {
    sdtx_shutdown();
    sgl_shutdown();
    sg_shutdown();
}

static void release_touch_move(void) {
    g.input.touch_move_down = false;
    clear_touch_dpad();
}

static void assign_touch_control(const sapp_touchpoint *t) {
    int hit = control_hit_at(t->pos_x, t->pos_y);

    if (g.input.touch_move_down && g.input.touch_move_id == t->identifier) {
        g.input.touch_move_x = t->pos_x;
        g.input.touch_move_y = t->pos_y;
        set_move_control(hit);
        return;
    }
    if (g.input.touch_fire_down && g.input.touch_fire_id == t->identifier) {
        g.input.touch_fire_x = t->pos_x;
        g.input.touch_fire_y = t->pos_y;
        if (hit != CONTROL_JUMP) {
            g.input.touch_fire_down = false;
        }
        return;
    }

    if ((hit == CONTROL_LEFT || hit == CONTROL_RIGHT) && !g.input.touch_move_down) {
        g.input.touch_move_down = true;
        g.input.touch_move_id = t->identifier;
        g.input.touch_move_x = t->pos_x;
        g.input.touch_move_y = t->pos_y;
        set_move_control(hit);
    } else if (hit == CONTROL_JUMP && !g.input.touch_fire_down) {
        g.input.touch_fire_down = true;
        g.input.touch_fire_id = t->identifier;
        g.input.touch_fire_x = t->pos_x;
        g.input.touch_fire_y = t->pos_y;
        g.input.fire_pressed = true;
    }
}

static void press_mouse_control(float x, float y) {
    int hit = control_hit_at(x, y);
    if (hit == CONTROL_LEFT || hit == CONTROL_RIGHT) {
        g.input.mouse_move_control = true;
        g.input.touch_move_down = true;
        g.input.touch_move_x = x;
        g.input.touch_move_y = y;
        set_move_control(hit);
        g.input.touch_overlay_timer = 3.0f;
    } else if (hit == CONTROL_JUMP) {
        g.input.mouse_jump_control = true;
        g.input.touch_fire_down = true;
        g.input.touch_fire_x = x;
        g.input.touch_fire_y = y;
        g.input.fire_pressed = true;
        g.input.touch_overlay_timer = 3.0f;
    }
}

static void move_mouse_control(float x, float y) {
    if (g.input.mouse_move_control) {
        g.input.touch_move_x = x;
        g.input.touch_move_y = y;
        set_move_control(control_hit_at(x, y));
    }
    if (g.input.mouse_jump_control) {
        g.input.touch_fire_x = x;
        g.input.touch_fire_y = y;
        if (control_hit_at(x, y) != CONTROL_JUMP) {
            g.input.touch_fire_down = false;
        }
    }
}

static void release_mouse_controls(void) {
    if (g.input.mouse_move_control) {
        release_touch_move();
    }
    if (g.input.mouse_jump_control) {
        g.input.touch_fire_down = false;
    }
    g.input.mouse_move_control = false;
    g.input.mouse_jump_control = false;
}

static void touch_begin_or_move(const sapp_event *ev) {
    g.input.touch_overlay_timer = 3.0f;
    for (int i = 0; i < ev->num_touches; i++) {
        assign_touch_control(&ev->touches[i]);
    }
}

static bool touch_id_in_event(const sapp_event *ev, uintptr_t id) {
    for (int i = 0; i < ev->num_touches; i++) {
        if (ev->touches[i].identifier == id) return true;
    }
    return false;
}

static void touch_end_or_cancel(const sapp_event *ev) {
    for (int i = 0; i < ev->num_touches; i++) {
        const sapp_touchpoint *t = &ev->touches[i];
        if (g.input.touch_move_down && g.input.touch_move_id == t->identifier) {
            release_touch_move();
        }
        if (g.input.touch_fire_down && g.input.touch_fire_id == t->identifier) {
            g.input.touch_fire_down = false;
        }
    }
    g.input.touch_overlay_timer = 2.0f;
    if (g.input.touch_move_down && !touch_id_in_event(ev, g.input.touch_move_id)) {
        release_touch_move();
    }
    if (g.input.touch_fire_down && !touch_id_in_event(ev, g.input.touch_fire_id)) {
        g.input.touch_fire_down = false;
    }
    if (ev->num_touches == 0) {
        release_touch_move();
        g.input.touch_fire_down = false;
    }
}

static void event(const sapp_event *ev) {
    switch (ev->type) {
    case SAPP_EVENTTYPE_KEY_DOWN:
        if (ev->key_code >= 0 && ev->key_code < (sapp_keycode)ARRAY_COUNT(g.input.keys)) {
            g.input.keys[ev->key_code] = true;
        }
        if (!ev->key_repeat && (ev->key_code == SAPP_KEYCODE_SPACE || ev->key_code == SAPP_KEYCODE_W ||
                                ev->key_code == SAPP_KEYCODE_UP || ev->key_code == SAPP_KEYCODE_Z ||
                                ev->key_code == SAPP_KEYCODE_X)) {
            g.input.fire_pressed = true;
        }
        if (!ev->key_repeat && (ev->key_code == SAPP_KEYCODE_ENTER || ev->key_code == SAPP_KEYCODE_LEFT_SHIFT ||
                                ev->key_code == SAPP_KEYCODE_RIGHT_SHIFT)) {
            g.input.b_pressed = true;
        }
        if (!ev->key_repeat && ev->key_code == SAPP_KEYCODE_R) {
            reset_game();
        }
        break;
    case SAPP_EVENTTYPE_KEY_UP:
        if (ev->key_code >= 0 && ev->key_code < (sapp_keycode)ARRAY_COUNT(g.input.keys)) {
            g.input.keys[ev->key_code] = false;
        }
        break;
    case SAPP_EVENTTYPE_MOUSE_DOWN:
        if (ev->mouse_button == SAPP_MOUSEBUTTON_LEFT) {
            g.input.mouse_down = true;
            g.input.mouse_x = ev->mouse_x;
            g.input.mouse_y = ev->mouse_y;
            press_mouse_control(ev->mouse_x, ev->mouse_y);
        }
        break;
    case SAPP_EVENTTYPE_MOUSE_UP:
        if (ev->mouse_button == SAPP_MOUSEBUTTON_LEFT) {
            g.input.mouse_down = false;
            release_mouse_controls();
        }
        break;
    case SAPP_EVENTTYPE_MOUSE_MOVE:
        g.input.mouse_x = ev->mouse_x;
        g.input.mouse_y = ev->mouse_y;
        if (g.input.mouse_down) {
            move_mouse_control(ev->mouse_x, ev->mouse_y);
        }
        break;
    case SAPP_EVENTTYPE_TOUCHES_BEGAN:
    case SAPP_EVENTTYPE_TOUCHES_MOVED:
        touch_begin_or_move(ev);
        break;
    case SAPP_EVENTTYPE_TOUCHES_ENDED:
    case SAPP_EVENTTYPE_TOUCHES_CANCELLED:
        touch_end_or_cancel(ev);
        break;
    default:
        break;
    }
}

sapp_desc sokol_main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    return (sapp_desc){
        .init_cb = init,
        .frame_cb = frame,
        .cleanup_cb = cleanup,
        .event_cb = event,
        .width = 1280,
        .height = 720,
        .sample_count = 4,
        .high_dpi = true,
        .window_title = "TRAD Run",
        .icon.sokol_default = true,
        .logger.func = slog_func,
        .html5 = {
            .canvas_selector = "#canvas",
            .canvas_resize = false,
            .bubble_mouse_events = false,
            .bubble_touch_events = false,
            .bubble_key_events = false,
        },
    };
}
