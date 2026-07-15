#include "game_core.h"

#include <math.h>

#define GAME_PI 3.14159265358979323846f

float game_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

float game_lerpf(float a, float b, float t) {
    return a + (b - a) * game_clampf(t, 0.0f, 1.0f);
}

bool game_overlap_aabb(float ax, float ay, float aw, float ah,
                       float bx, float by, float bw, float bh) {
    return fabsf(ax - bx) < (aw + bw) * 0.5f &&
           fabsf(ay - by) < (ah + bh) * 0.5f;
}

bool game_overlap_x_width(float ax, float aw, float bx, float bw) {
    return fabsf(ax - bx) < (aw + bw) * 0.5f;
}

bool game_touch_controls_visible(float width, float height, float overlay_timer,
                                 bool move_down, bool jump_down) {
    return (width < height * 1.35f) || overlay_timer > 0.0f || move_down || jump_down;
}

float game_control_reserve_h(float height, bool controls_visible) {
    if (!controls_visible) return 0.0f;
    return game_clampf(height * 0.34f, 260.0f, 520.0f);
}

float game_gameplay_view_h(float height, float control_reserve_h) {
    float gameplay_h = height - control_reserve_h;
    return gameplay_h < 260.0f ? 260.0f : gameplay_h;
}

float game_view_half_x(float width, float gameplay_view_h, float half_y) {
    float safe_h = gameplay_view_h > 1.0f ? gameplay_view_h : 1.0f;
    return half_y * (width / safe_h);
}

GameTouchLayout game_touch_layout(float width, float height, float reserve_h) {
    float band_y = height - reserve_h;
    float margin_x = game_clampf(width * 0.035f, 20.0f, 52.0f);
    float gap = game_clampf(width * 0.018f, 14.0f, 34.0f);
    float ideal = fminf(width * 0.28f, reserve_h * 0.76f);
    float max_size = fmaxf(76.0f, (width - margin_x * 2.0f - gap * 3.0f) / 3.0f);
    float size = fminf(game_clampf(ideal, 118.0f, 320.0f), max_size);
    float y = band_y + (reserve_h - size) * 0.50f;
    GameTouchLayout layout = {
        size,
        gap,
        margin_x,
        y,
        margin_x + size + gap,
        y,
        width - margin_x - size,
        y
    };
    return layout;
}

static bool game_point_in_rect(float x, float y, float rx, float ry, float rw, float rh) {
    return x >= rx && x <= rx + rw && y >= ry && y <= ry + rh;
}

GameControl game_control_hit_at(const GameTouchLayout *layout, bool controls_visible,
                                float x, float y) {
    if (!controls_visible || !layout) {
        return GAME_CONTROL_NONE;
    }
    if (game_point_in_rect(x, y, layout->left_x, layout->left_y, layout->size, layout->size)) {
        return GAME_CONTROL_LEFT;
    }
    if (game_point_in_rect(x, y, layout->right_x, layout->right_y, layout->size, layout->size)) {
        return GAME_CONTROL_RIGHT;
    }
    if (game_point_in_rect(x, y, layout->jump_x, layout->jump_y, layout->size, layout->size)) {
        return GAME_CONTROL_JUMP;
    }
    return GAME_CONTROL_NONE;
}

GamePlatformMetrics game_platform_metrics(float width, bool unit_width_mesh) {
    float edge_skin = unit_width_mesh ? 0.66f : 0.12f;
    GamePlatformMetrics metrics = {
        unit_width_mesh ? width : width * 0.50f,
        fmaxf(width - edge_skin, 0.35f),
        (uint8_t)(unit_width_mesh ? GAME_PLATFORM_ONE_WAY : GAME_PLATFORM_SOLID)
    };
    return metrics;
}

float game_default_draw_y(float collider_center_y, float collider_h) {
    return collider_center_y - collider_h * 0.5f;
}

float game_unit_platform_draw_y(float collider_center_y, float collider_h,
                                float mesh_height, float render_sy) {
    return collider_center_y + collider_h * 0.5f - mesh_height * render_sy;
}

void game_physics_apply_gravity(GamePhysicsBody *body, float dt) {
    body->vy = game_clampf(body->vy + GAME_GRAVITY * dt, -24.0f, 24.0f);
}

void game_physics_resolve_horizontal(GamePhysicsBody *body, float old_y,
                                     const GamePlatformCollision *platforms,
                                     int platform_count) {
    for (int i = 0; i < platform_count; i++) {
        const GamePlatformCollision *platform = &platforms[i];
        if (platform->style == GAME_PLATFORM_ONE_WAY) continue;
        if (!game_overlap_aabb(body->x, body->y, body->w, body->h,
                               platform->x, platform->y, platform->w, platform->h)) {
            continue;
        }
        float top = platform->y + platform->h * 0.5f;
        float bottom = platform->y - platform->h * 0.5f;
        float old_bottom = old_y - body->h * 0.5f;
        float old_top = old_y + body->h * 0.5f;
        if ((old_bottom >= top - 0.16f && body->vy <= 1.0f) ||
            (old_top <= bottom + 0.12f && body->vy > 0.0f)) {
            continue;
        }
        float dx = body->x - platform->x;
        float push = (body->w + platform->w) * 0.5f - fabsf(dx);
        if (push > 0.0f) {
            body->x += (dx >= 0.0f ? push : -push);
            body->vx = 0.0f;
        }
    }
}

bool game_physics_resolve_vertical(GamePhysicsBody *body, float old_y,
                                   const GamePlatformCollision *platforms,
                                   int platform_count) {
    bool grounded = false;
    for (int i = 0; i < platform_count; i++) {
        const GamePlatformCollision *platform = &platforms[i];
        float top = platform->y + platform->h * 0.5f;
        float bottom = platform->y - platform->h * 0.5f;
        float old_bottom = old_y - body->h * 0.5f;
        float old_top = old_y + body->h * 0.5f;
        if (platform->style == GAME_PLATFORM_ONE_WAY) {
            float feet_w = fminf(body->w * 0.42f, 0.34f);
            float new_bottom = body->y - body->h * 0.5f;
            if (!game_overlap_x_width(body->x, feet_w, platform->x, platform->w) ||
                body->vy > 0.0f ||
                old_bottom < top - 0.08f ||
                new_bottom > top + 0.16f) {
                continue;
            }
            body->y = top + body->h * 0.5f;
            body->vy = 0.0f;
            grounded = true;
            continue;
        }
        if (!game_overlap_aabb(body->x, body->y, body->w, body->h,
                               platform->x, platform->y, platform->w, platform->h)) {
            continue;
        }
        if (old_bottom >= top - 0.05f && body->vy <= 0.0f) {
            body->y = top + body->h * 0.5f;
            body->vy = 0.0f;
            grounded = true;
        } else if (old_top <= bottom + 0.05f && body->vy > 0.0f) {
            body->y = bottom - body->h * 0.5f;
            body->vy = 0.0f;
        } else {
            float dy = body->y - platform->y;
            float push = (body->h + platform->h) * 0.5f - fabsf(dy);
            body->y += (dy >= 0.0f ? push : -push);
        }
    }
    body->grounded = grounded;
    return grounded;
}

bool game_physics_step(GamePhysicsBody *body, float dt,
                       const GamePlatformCollision *platforms,
                       int platform_count) {
    game_physics_apply_gravity(body, dt);
    float old_y = body->y;
    body->x += body->vx * dt;
    game_physics_resolve_horizontal(body, old_y, platforms, platform_count);
    body->y += body->vy * dt;
    return game_physics_resolve_vertical(body, old_y, platforms, platform_count);
}

GamePlayerStepResult game_player_step(GamePlayerKinematics *body,
                                      GamePlayerState *state,
                                      const GamePlayerInput *input,
                                      float dt) {
    GamePlayerStepResult result = { 0 };
    float move = game_clampf(input->move, -1.0f, 1.0f);
    if (fabsf(move) > 0.05f) state->facing = move > 0.0f ? 1.0f : -1.0f;
    if (state->grounded) state->coyote = 0.13f;
    else state->coyote -= dt;
    if (input->jump_pressed) state->jump_buffer = 0.15f;
    else state->jump_buffer -= dt;
    if (state->dash_cd > 0.0f) state->dash_cd -= dt;
    if (state->invuln > 0.0f) state->invuln -= dt;

    float target = move * GAME_RUN_SPEED * (input->dash_down ? 1.18f : 1.0f);
    float accel = state->grounded ? GAME_RUN_ACCEL : GAME_AIR_ACCEL;
    body->vx = game_lerpf(body->vx, target, accel * dt / fmaxf(fabsf(target - body->vx), 1.0f));
    if (fabsf(move) < 0.05f && state->grounded) {
        float friction = GAME_FRICTION * dt;
        if (fabsf(body->vx) <= friction) body->vx = 0.0f;
        else body->vx -= (body->vx > 0.0f ? friction : -friction);
    }
    if (state->jump_buffer > 0.0f && state->coyote > 0.0f) {
        body->vy = GAME_JUMP_SPEED;
        state->jump_buffer = 0.0f;
        state->coyote = 0.0f;
        state->grounded = false;
        result.jumped = true;
    }
    if (!input->jump_down && body->vy > GAME_JUMP_CUT_SPEED) {
        body->vy = game_lerpf(body->vy, GAME_JUMP_CUT_SPEED, 10.0f * dt);
    }
    if (input->dash_pressed && state->dash_cd <= 0.0f) {
        body->vx += state->facing * 7.4f;
        state->dash_cd = 0.55f;
        result.dashed = true;
    }

    body->x = game_clampf(body->x, -1.5f, GAME_LEVEL_END_X + 2.0f);
    if (body->x > body->checkpoint_x + 18.0f) {
        body->checkpoint_x = body->x - 4.5f;
        body->checkpoint_y = fmaxf(body->y + 1.2f, 2.2f);
        result.checkpoint_advanced = true;
    }
    state->anim += dt * (state->grounded ? (4.0f + fabsf(body->vx) * 1.15f) : 2.2f);
    result.render_yaw = state->facing > 0.0f ? GAME_PI * 0.5f : -GAME_PI * 0.5f;
    result.render_roll = state->grounded
        ? sinf(state->anim) * game_clampf(fabsf(body->vx) * 0.018f, 0.0f, 0.18f)
        : game_clampf(body->vy * 0.018f, -0.22f, 0.22f);
    return result;
}
