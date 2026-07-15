#ifndef GAME_CORE_H
#define GAME_CORE_H

#include <stdbool.h>
#include <stdint.h>

#define GAME_LEVEL_END_X 137.0f
#define GAME_DEATH_Y -8.0f
#define GAME_GRAVITY -32.0f
#define GAME_RUN_SPEED 9.2f
#define GAME_RUN_ACCEL 62.0f
#define GAME_AIR_ACCEL 34.0f
#define GAME_FRICTION 44.0f
#define GAME_JUMP_SPEED 15.4f
#define GAME_JUMP_CUT_SPEED 5.4f
#define GAME_PLAYER_W 0.72f
#define GAME_PLAYER_H 1.28f

typedef struct GamePosition {
    float x, y, z;
} GamePosition;

typedef struct GameVelocity {
    float x, y;
} GameVelocity;

typedef struct GameCollider {
    float w, h;
} GameCollider;

typedef struct GamePlayerState {
    float facing;
    float coyote;
    float jump_buffer;
    float dash_cd;
    float invuln;
    float anim;
    bool grounded;
} GamePlayerState;

typedef struct GameTouchLayout {
    float size;
    float gap;
    float left_x, left_y;
    float right_x, right_y;
    float jump_x, jump_y;
} GameTouchLayout;

typedef enum GameControl {
    GAME_CONTROL_NONE = 0,
    GAME_CONTROL_LEFT,
    GAME_CONTROL_RIGHT,
    GAME_CONTROL_JUMP
} GameControl;

typedef enum GamePlatformStyle {
    GAME_PLATFORM_SOLID = 0,
    GAME_PLATFORM_ONE_WAY
} GamePlatformStyle;

typedef struct GamePlatformMetrics {
    float visual_sx;
    float collider_w;
    uint8_t style;
} GamePlatformMetrics;

typedef struct GamePlatformCollision {
    float x, y;
    float w, h;
    uint8_t style;
} GamePlatformCollision;

typedef struct GamePhysicsBody {
    float x, y;
    float vx, vy;
    float w, h;
    bool grounded;
} GamePhysicsBody;

typedef struct GamePlayerInput {
    float move;
    bool jump_pressed;
    bool jump_down;
    bool dash_down;
    bool dash_pressed;
} GamePlayerInput;

typedef struct GamePlayerKinematics {
    float x, y;
    float vx, vy;
    float checkpoint_x, checkpoint_y;
} GamePlayerKinematics;

typedef struct GamePlayerStepResult {
    bool jumped;
    bool dashed;
    bool checkpoint_advanced;
    float render_yaw;
    float render_roll;
} GamePlayerStepResult;

float game_clampf(float v, float lo, float hi);
float game_lerpf(float a, float b, float t);
bool game_overlap_aabb(float ax, float ay, float aw, float ah,
                       float bx, float by, float bw, float bh);
bool game_overlap_x_width(float ax, float aw, float bx, float bw);

bool game_touch_controls_visible(float width, float height, float overlay_timer,
                                 bool move_down, bool jump_down);
float game_control_reserve_h(float height, bool controls_visible);
float game_gameplay_view_h(float height, float control_reserve_h);
float game_view_half_x(float width, float gameplay_view_h, float half_y);
GameTouchLayout game_touch_layout(float width, float height, float reserve_h);
GameControl game_control_hit_at(const GameTouchLayout *layout, bool controls_visible,
                                float x, float y);

GamePlatformMetrics game_platform_metrics(float width, bool unit_width_mesh);
float game_default_draw_y(float collider_center_y, float collider_h);
float game_unit_platform_draw_y(float collider_center_y, float collider_h,
                                float mesh_height, float render_sy);

void game_physics_apply_gravity(GamePhysicsBody *body, float dt);
void game_physics_resolve_horizontal(GamePhysicsBody *body, float old_y,
                                     const GamePlatformCollision *platforms,
                                     int platform_count);
bool game_physics_resolve_vertical(GamePhysicsBody *body, float old_y,
                                   const GamePlatformCollision *platforms,
                                   int platform_count);
bool game_physics_step(GamePhysicsBody *body, float dt,
                       const GamePlatformCollision *platforms,
                       int platform_count);

GamePlayerStepResult game_player_step(GamePlayerKinematics *body,
                                      GamePlayerState *state,
                                      const GamePlayerInput *input,
                                      float dt);

#endif /* GAME_CORE_H */
