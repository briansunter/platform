#ifndef TRAD_GAME_CORE_H
#define TRAD_GAME_CORE_H

#include <stdbool.h>
#include <stdint.h>

#define TRAD_LEVEL_END_X 137.0f
#define TRAD_DEATH_Y -8.0f
#define TRAD_GRAVITY -32.0f
#define TRAD_RUN_SPEED 9.2f
#define TRAD_RUN_ACCEL 62.0f
#define TRAD_AIR_ACCEL 34.0f
#define TRAD_FRICTION 44.0f
#define TRAD_JUMP_SPEED 15.4f
#define TRAD_JUMP_CUT_SPEED 5.4f
#define TRAD_PLAYER_W 0.72f
#define TRAD_PLAYER_H 1.28f

typedef struct TradPosition {
    float x, y, z;
} TradPosition;

typedef struct TradVelocity {
    float x, y;
} TradVelocity;

typedef struct TradCollider {
    float w, h;
} TradCollider;

typedef struct TradPlayerState {
    float facing;
    float coyote;
    float jump_buffer;
    float dash_cd;
    float invuln;
    float anim;
    bool grounded;
} TradPlayerState;

typedef struct TradTouchLayout {
    float size;
    float gap;
    float left_x, left_y;
    float right_x, right_y;
    float jump_x, jump_y;
} TradTouchLayout;

typedef enum TradControl {
    TRAD_CONTROL_NONE = 0,
    TRAD_CONTROL_LEFT,
    TRAD_CONTROL_RIGHT,
    TRAD_CONTROL_JUMP
} TradControl;

typedef enum TradPlatformStyle {
    TRAD_PLATFORM_SOLID = 0,
    TRAD_PLATFORM_ONE_WAY
} TradPlatformStyle;

typedef struct TradPlatformMetrics {
    float visual_sx;
    float collider_w;
    uint8_t style;
} TradPlatformMetrics;

typedef struct TradPlatformCollision {
    float x, y;
    float w, h;
    uint8_t style;
} TradPlatformCollision;

typedef struct TradPhysicsBody {
    float x, y;
    float vx, vy;
    float w, h;
    bool grounded;
} TradPhysicsBody;

typedef struct TradPlayerInput {
    float move;
    bool jump_pressed;
    bool jump_down;
    bool dash_down;
    bool dash_pressed;
} TradPlayerInput;

typedef struct TradPlayerKinematics {
    float x, y;
    float vx, vy;
    float checkpoint_x, checkpoint_y;
} TradPlayerKinematics;

typedef struct TradPlayerStepResult {
    bool jumped;
    bool dashed;
    bool checkpoint_advanced;
    float render_yaw;
    float render_roll;
} TradPlayerStepResult;

float trad_clampf(float v, float lo, float hi);
float trad_lerpf(float a, float b, float t);
bool trad_overlap_aabb(float ax, float ay, float aw, float ah,
                       float bx, float by, float bw, float bh);
bool trad_overlap_x_width(float ax, float aw, float bx, float bw);

bool trad_touch_controls_visible(float width, float height, float overlay_timer,
                                 bool move_down, bool jump_down);
float trad_control_reserve_h(float height, bool controls_visible);
float trad_gameplay_view_h(float height, float control_reserve_h);
float trad_view_half_x(float width, float gameplay_view_h, float half_y);
TradTouchLayout trad_touch_layout(float width, float height, float reserve_h);
TradControl trad_control_hit_at(const TradTouchLayout *layout, bool controls_visible,
                                float x, float y);

TradPlatformMetrics trad_platform_metrics(float width, bool unit_width_mesh);
float trad_default_draw_y(float collider_center_y, float collider_h);
float trad_unit_platform_draw_y(float collider_center_y, float collider_h,
                                float mesh_height, float render_sy);

void trad_physics_apply_gravity(TradPhysicsBody *body, float dt);
void trad_physics_resolve_horizontal(TradPhysicsBody *body, float old_y,
                                     const TradPlatformCollision *platforms,
                                     int platform_count);
bool trad_physics_resolve_vertical(TradPhysicsBody *body, float old_y,
                                   const TradPlatformCollision *platforms,
                                   int platform_count);
bool trad_physics_step(TradPhysicsBody *body, float dt,
                       const TradPlatformCollision *platforms,
                       int platform_count);

TradPlayerStepResult trad_player_step(TradPlayerKinematics *body,
                                      TradPlayerState *state,
                                      const TradPlayerInput *input,
                                      float dt);

#endif /* TRAD_GAME_CORE_H */
