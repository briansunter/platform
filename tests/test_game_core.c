#include "game_core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define EPS 0.0005f

static int tests_run = 0;

#define ASSERT_TRUE(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: assertion failed: %s\n", __FILE__, __LINE__, #expr); \
        exit(1); \
    } \
} while (0)

#define ASSERT_FALSE(expr) ASSERT_TRUE(!(expr))

#define ASSERT_EQ_INT(actual, expected) do { \
    int _a = (int)(actual); \
    int _e = (int)(expected); \
    if (_a != _e) { \
        fprintf(stderr, "%s:%d: expected %s == %d, got %d\n", __FILE__, __LINE__, #actual, _e, _a); \
        exit(1); \
    } \
} while (0)

#define ASSERT_CLOSE(actual, expected) do { \
    float _a = (float)(actual); \
    float _e = (float)(expected); \
    if (fabsf(_a - _e) > EPS) { \
        fprintf(stderr, "%s:%d: expected %s ~= %.6f, got %.6f\n", __FILE__, __LINE__, #actual, _e, _a); \
        exit(1); \
    } \
} while (0)

#define ASSERT_GT(actual, expected) ASSERT_TRUE((actual) > (expected))
#define ASSERT_LT(actual, expected) ASSERT_TRUE((actual) < (expected))

#define RUN_TEST(fn) do { \
    tests_run++; \
    fn(); \
} while (0)

static GamePlatformCollision platform(float x, float y, float w, float h, uint8_t style) {
    GamePlatformCollision p = { x, y, w, h, style };
    return p;
}

static void test_clampf_and_lerpf(void) {
    ASSERT_CLOSE(game_clampf(3.0f, 1.0f, 5.0f), 3.0f);
    ASSERT_CLOSE(game_clampf(-2.0f, 1.0f, 5.0f), 1.0f);
    ASSERT_CLOSE(game_clampf(9.0f, 1.0f, 5.0f), 5.0f);
    ASSERT_CLOSE(game_lerpf(10.0f, 20.0f, 0.25f), 12.5f);
    ASSERT_CLOSE(game_lerpf(10.0f, 20.0f, -1.0f), 10.0f);
    ASSERT_CLOSE(game_lerpf(10.0f, 20.0f, 2.0f), 20.0f);
}

static void test_aabb_overlap_requires_strict_overlap(void) {
    ASSERT_TRUE(game_overlap_aabb(0.0f, 0.0f, 2.0f, 2.0f, 0.5f, 0.5f, 2.0f, 2.0f));
    ASSERT_FALSE(game_overlap_aabb(0.0f, 0.0f, 2.0f, 2.0f, 2.0f, 0.0f, 2.0f, 2.0f));
    ASSERT_FALSE(game_overlap_aabb(0.0f, 0.0f, 2.0f, 2.0f, 0.0f, 2.0f, 2.0f, 2.0f));
    ASSERT_FALSE(game_overlap_aabb(0.0f, 0.0f, 1.0f, 1.0f, 8.0f, 8.0f, 1.0f, 1.0f));
}

static void test_overlap_x_width(void) {
    ASSERT_TRUE(game_overlap_x_width(0.0f, 1.0f, 0.49f, 1.0f));
    ASSERT_FALSE(game_overlap_x_width(0.0f, 1.0f, 1.0f, 1.0f));
    ASSERT_TRUE(game_overlap_x_width(-2.0f, 0.5f, -2.2f, 0.5f));
}

static void test_touch_controls_visibility(void) {
    ASSERT_TRUE(game_touch_controls_visible(600.0f, 900.0f, 0.0f, false, false));
    ASSERT_FALSE(game_touch_controls_visible(1400.0f, 800.0f, 0.0f, false, false));
    ASSERT_TRUE(game_touch_controls_visible(1400.0f, 800.0f, 0.1f, false, false));
    ASSERT_TRUE(game_touch_controls_visible(1400.0f, 800.0f, 0.0f, true, false));
    ASSERT_TRUE(game_touch_controls_visible(1400.0f, 800.0f, 0.0f, false, true));
}

static void test_touch_reserve_and_gameplay_height(void) {
    ASSERT_CLOSE(game_control_reserve_h(720.0f, false), 0.0f);
    ASSERT_CLOSE(game_control_reserve_h(500.0f, true), 260.0f);
    ASSERT_CLOSE(game_control_reserve_h(1200.0f, true), 408.0f);
    ASSERT_CLOSE(game_control_reserve_h(2400.0f, true), 520.0f);
    ASSERT_CLOSE(game_gameplay_view_h(900.0f, 260.0f), 640.0f);
    ASSERT_CLOSE(game_gameplay_view_h(420.0f, 260.0f), 260.0f);
}

static void test_view_half_x_uses_safe_height(void) {
    ASSERT_CLOSE(game_view_half_x(1280.0f, 720.0f, 7.2f), 12.8f);
    ASSERT_CLOSE(game_view_half_x(320.0f, 0.0f, 7.2f), 2304.0f);
}

static void test_touch_layout_has_large_square_buttons(void) {
    GameTouchLayout layout = game_touch_layout(900.0f, 1200.0f, 408.0f);
    ASSERT_CLOSE(layout.size, 252.0f);
    ASSERT_CLOSE(layout.gap, 16.2f);
    ASSERT_CLOSE(layout.left_x, 31.5f);
    ASSERT_CLOSE(layout.right_x, 299.7f);
    ASSERT_CLOSE(layout.jump_x, 616.5f);
    ASSERT_CLOSE(layout.left_y, 870.0f);
    ASSERT_TRUE(layout.right_x > layout.left_x + layout.size);
    ASSERT_TRUE(layout.jump_x > layout.right_x + layout.size);
}

static void test_touch_layout_clamps_for_small_and_wide_screens(void) {
    GameTouchLayout small = game_touch_layout(320.0f, 480.0f, 260.0f);
    ASSERT_CLOSE(small.size, 79.333336f);
    ASSERT_CLOSE(small.left_x, 20.0f);
    ASSERT_TRUE(small.jump_x + small.size <= 300.0f);

    GameTouchLayout wide = game_touch_layout(2400.0f, 1200.0f, 520.0f);
    ASSERT_CLOSE(wide.size, 320.0f);
    ASSERT_CLOSE(wide.gap, 34.0f);
    ASSERT_CLOSE(wide.left_x, 52.0f);
    ASSERT_CLOSE(wide.jump_x, 2028.0f);
}

static void test_control_hit_at_buttons_edges_and_gaps(void) {
    GameTouchLayout layout = game_touch_layout(900.0f, 1200.0f, 408.0f);
    ASSERT_EQ_INT(game_control_hit_at(&layout, true, layout.left_x + 1.0f, layout.left_y + 1.0f), GAME_CONTROL_LEFT);
    ASSERT_EQ_INT(game_control_hit_at(&layout, true, layout.right_x + layout.size * 0.5f, layout.right_y + layout.size * 0.5f), GAME_CONTROL_RIGHT);
    ASSERT_EQ_INT(game_control_hit_at(&layout, true, layout.jump_x + layout.size, layout.jump_y + layout.size), GAME_CONTROL_JUMP);
    ASSERT_EQ_INT(game_control_hit_at(&layout, true, layout.left_x + layout.size + layout.gap * 0.5f, layout.left_y + 5.0f), GAME_CONTROL_NONE);
    ASSERT_EQ_INT(game_control_hit_at(&layout, true, layout.left_x + 5.0f, layout.left_y - 1.0f), GAME_CONTROL_NONE);
    ASSERT_EQ_INT(game_control_hit_at(&layout, true, layout.left_x + 5.0f, layout.left_y + layout.size + 1.0f), GAME_CONTROL_NONE);
    ASSERT_EQ_INT(game_control_hit_at(&layout, false, layout.left_x + 5.0f, layout.left_y + 5.0f), GAME_CONTROL_NONE);
    ASSERT_EQ_INT(game_control_hit_at(NULL, true, 10.0f, 10.0f), GAME_CONTROL_NONE);
}

static void test_platform_metrics_for_solid_and_one_way_platforms(void) {
    GamePlatformMetrics solid = game_platform_metrics(12.0f, false);
    ASSERT_CLOSE(solid.visual_sx, 6.0f);
    ASSERT_CLOSE(solid.collider_w, 11.88f);
    ASSERT_EQ_INT(solid.style, GAME_PLATFORM_SOLID);

    GamePlatformMetrics one_way = game_platform_metrics(6.0f, true);
    ASSERT_CLOSE(one_way.visual_sx, 6.0f);
    ASSERT_CLOSE(one_way.collider_w, 5.34f);
    ASSERT_EQ_INT(one_way.style, GAME_PLATFORM_ONE_WAY);

    GamePlatformMetrics tiny = game_platform_metrics(0.2f, true);
    ASSERT_CLOSE(tiny.collider_w, 0.35f);
}

static void test_draw_y_aligns_visuals_to_collider_surface(void) {
    ASSERT_CLOSE(game_default_draw_y(2.0f, 1.2f), 1.4f);
    float draw_y = game_unit_platform_draw_y(2.7f, 0.6f, 1.0f, 0.6f);
    ASSERT_CLOSE(draw_y, 2.4f);
    ASSERT_CLOSE(draw_y + 1.0f * 0.6f, 3.0f);
}

static void test_gravity_clamps_velocity(void) {
    GamePhysicsBody fast_up = { 0.0f, 0.0f, 0.0f, 100.0f, 1.0f, 1.0f, false };
    game_physics_apply_gravity(&fast_up, 1.0f);
    ASSERT_CLOSE(fast_up.vy, 24.0f);

    GamePhysicsBody fast_down = { 0.0f, 0.0f, 0.0f, -100.0f, 1.0f, 1.0f, false };
    game_physics_apply_gravity(&fast_down, 1.0f);
    ASSERT_CLOSE(fast_down.vy, -24.0f);
}

static void test_solid_platform_landing_sets_grounded(void) {
    GamePlatformCollision ground[] = { platform(0.0f, 0.0f, 10.0f, 1.0f, GAME_PLATFORM_SOLID) };
    GamePhysicsBody body = { 0.0f, 1.52f, 0.0f, -1.0f, 1.0f, 2.0f, false };
    ASSERT_TRUE(game_physics_step(&body, 0.02f, ground, 1));
    ASSERT_CLOSE(body.y, 1.5f);
    ASSERT_CLOSE(body.vy, 0.0f);
    ASSERT_TRUE(body.grounded);
}

static void test_solid_platform_ceiling_bump_stops_upward_motion(void) {
    GamePlatformCollision ceiling[] = { platform(0.0f, 3.0f, 8.0f, 1.0f, GAME_PLATFORM_SOLID) };
    GamePhysicsBody body = { 0.0f, 2.1f, 0.0f, 5.0f, 1.0f, 1.0f, false };
    ASSERT_FALSE(game_physics_resolve_vertical(&body, 1.95f, ceiling, 1));
    ASSERT_CLOSE(body.y, 2.0f);
    ASSERT_CLOSE(body.vy, 0.0f);
}

static void test_solid_platform_side_collision_pushes_out(void) {
    GamePlatformCollision wall[] = { platform(0.0f, 0.0f, 2.0f, 2.0f, GAME_PLATFORM_SOLID) };
    GamePhysicsBody body = { -1.2f, 0.0f, 3.0f, 0.0f, 1.0f, 1.0f, false };
    game_physics_resolve_horizontal(&body, 0.0f, wall, 1);
    ASSERT_CLOSE(body.x, -1.5f);
    ASSERT_CLOSE(body.vx, 0.0f);

    body = (GamePhysicsBody){ 1.2f, 0.0f, -3.0f, 0.0f, 1.0f, 1.0f, false };
    game_physics_resolve_horizontal(&body, 0.0f, wall, 1);
    ASSERT_CLOSE(body.x, 1.5f);
    ASSERT_CLOSE(body.vx, 0.0f);
}

static void test_horizontal_pass_skips_when_actor_is_landing_from_above(void) {
    GamePlatformCollision ground[] = { platform(0.0f, 0.0f, 4.0f, 1.0f, GAME_PLATFORM_SOLID) };
    GamePhysicsBody body = { 0.4f, 0.9f, 2.0f, -1.0f, 1.0f, 1.0f, false };
    game_physics_resolve_horizontal(&body, 1.2f, ground, 1);
    ASSERT_CLOSE(body.x, 0.4f);
    ASSERT_CLOSE(body.vx, 2.0f);
}

static void test_horizontal_pass_skips_when_actor_is_hitting_ceiling_from_below(void) {
    GamePlatformCollision ceiling[] = { platform(0.0f, 3.0f, 4.0f, 1.0f, GAME_PLATFORM_SOLID) };
    GamePhysicsBody body = { 0.25f, 3.0f, 2.0f, 3.0f, 1.0f, 1.0f, false };
    game_physics_resolve_horizontal(&body, 1.9f, ceiling, 1);
    ASSERT_CLOSE(body.x, 0.25f);
    ASSERT_CLOSE(body.vx, 2.0f);
}

static void test_vertical_pass_ignores_non_overlapping_solid_platform(void) {
    GamePlatformCollision block[] = { platform(8.0f, 0.0f, 2.0f, 2.0f, GAME_PLATFORM_SOLID) };
    GamePhysicsBody body = { 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, 1.0f, false };
    ASSERT_FALSE(game_physics_resolve_vertical(&body, 0.2f, block, 1));
    ASSERT_CLOSE(body.y, 0.2f);
}

static void test_vertical_overlap_inside_solid_pushes_to_nearest_side(void) {
    GamePlatformCollision block[] = { platform(0.0f, 0.0f, 4.0f, 2.0f, GAME_PLATFORM_SOLID) };
    GamePhysicsBody body = { 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, 1.0f, false };
    ASSERT_FALSE(game_physics_resolve_vertical(&body, 0.0f, block, 1));
    ASSERT_CLOSE(body.y, 1.5f);

    body = (GamePhysicsBody){ 0.0f, -0.2f, 0.0f, 0.0f, 1.0f, 1.0f, false };
    ASSERT_FALSE(game_physics_resolve_vertical(&body, 0.0f, block, 1));
    ASSERT_CLOSE(body.y, -1.5f);
}

static void test_one_way_platform_does_not_create_horizontal_invisible_wall(void) {
    GamePlatformCollision ledge[] = { platform(12.5f, 2.7f, 5.34f, 0.6f, GAME_PLATFORM_ONE_WAY) };
    GamePhysicsBody body = { 9.95f, 3.35f, 6.0f, 0.0f, GAME_PLAYER_W, GAME_PLAYER_H, false };
    game_physics_resolve_horizontal(&body, 3.35f, ledge, 1);
    ASSERT_CLOSE(body.x, 9.95f);
    ASSERT_CLOSE(body.vx, 6.0f);
}

static void test_one_way_platform_lands_only_when_falling_from_above(void) {
    GamePlatformCollision ledge[] = { platform(12.5f, 2.7f, 5.34f, 0.6f, GAME_PLATFORM_ONE_WAY) };
    GamePhysicsBody body = { 12.5f, 3.5312f, 0.0f, -4.96f, GAME_PLAYER_W, GAME_PLAYER_H, false };
    ASSERT_TRUE(game_physics_resolve_vertical(&body, 3.68f, ledge, 1));
    ASSERT_CLOSE(body.y, 3.64f);
    ASSERT_CLOSE(body.vy, 0.0f);
}

static void test_one_way_platform_allows_jump_through_from_below(void) {
    GamePlatformCollision ledge[] = { platform(12.5f, 2.7f, 5.34f, 0.6f, GAME_PLATFORM_ONE_WAY) };
    GamePhysicsBody body = { 12.5f, 2.8f, 0.0f, 8.0f, GAME_PLAYER_W, GAME_PLAYER_H, false };
    ASSERT_FALSE(game_physics_resolve_vertical(&body, 2.65f, ledge, 1));
    ASSERT_CLOSE(body.vy, 8.0f);
}

static void test_one_way_platform_requires_feet_overlap_not_body_overlap(void) {
    GamePlatformCollision ledge[] = { platform(12.5f, 2.7f, 5.34f, 0.6f, GAME_PLATFORM_ONE_WAY) };
    GamePhysicsBody body = { 9.65f, 3.5312f, 0.0f, -4.96f, GAME_PLAYER_W, GAME_PLAYER_H, false };
    ASSERT_FALSE(game_physics_resolve_vertical(&body, 3.68f, ledge, 1));
    ASSERT_CLOSE(body.y, 3.5312f);
    ASSERT_CLOSE(body.vy, -4.96f);
}

static void test_one_way_platform_does_not_snap_when_actor_is_already_below_surface(void) {
    GamePlatformCollision ledge[] = { platform(12.5f, 2.7f, 5.34f, 0.6f, GAME_PLATFORM_ONE_WAY) };
    GamePhysicsBody body = { 12.5f, 3.10f, 0.0f, -2.0f, GAME_PLAYER_W, GAME_PLAYER_H, false };
    ASSERT_FALSE(game_physics_resolve_vertical(&body, 3.15f, ledge, 1));
    ASSERT_CLOSE(body.y, 3.10f);
}

static void test_one_way_platform_does_not_snap_when_actor_is_still_above_surface(void) {
    GamePlatformCollision ledge[] = { platform(12.5f, 2.7f, 5.34f, 0.6f, GAME_PLATFORM_ONE_WAY) };
    GamePhysicsBody body = { 12.5f, 3.85f, 0.0f, -2.0f, GAME_PLAYER_W, GAME_PLAYER_H, false };
    ASSERT_FALSE(game_physics_resolve_vertical(&body, 3.90f, ledge, 1));
    ASSERT_CLOSE(body.y, 3.85f);
}

static void test_physics_step_with_no_platforms_only_integrates(void) {
    GamePhysicsBody body = { 1.0f, 5.0f, 2.0f, 0.0f, 1.0f, 1.0f, true };
    ASSERT_FALSE(game_physics_step(&body, 0.25f, NULL, 0));
    ASSERT_CLOSE(body.x, 1.5f);
    ASSERT_CLOSE(body.y, 3.0f);
    ASSERT_CLOSE(body.vy, -8.0f);
    ASSERT_FALSE(body.grounded);
}

static void test_player_accelerates_and_faces_direction(void) {
    GamePlayerKinematics body = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f };
    GamePlayerState state = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true };
    GamePlayerInput input = { 1.0f, false, false, false, false };
    GamePlayerStepResult result = game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_GT(body.vx, 1.0f);
    ASSERT_CLOSE(state.facing, 1.0f);
    ASSERT_GT(result.render_yaw, 0.0f);

    input.move = -1.0f;
    result = game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_CLOSE(state.facing, -1.0f);
    ASSERT_LT(result.render_yaw, 0.0f);
}

static void test_player_friction_stops_small_ground_velocity(void) {
    GamePlayerKinematics body = { 0.0f, 0.0f, 0.2f, 0.0f, 0.0f, 2.0f };
    GamePlayerState state = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true };
    GamePlayerInput input = { 0.0f, false, false, false, false };
    (void)game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_CLOSE(body.vx, 0.0f);
}

static void test_player_friction_reduces_large_positive_velocity(void) {
    GamePlayerKinematics body = { 0.0f, 0.0f, 5.0f, 0.0f, 0.0f, 2.0f };
    GamePlayerState state = { 1.0f, 0.0f, 0.0f, 0.0f, 0.25f, 0.0f, true };
    GamePlayerInput input = { 0.0f, false, false, false, false };
    (void)game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_GT(body.vx, 0.0f);
    ASSERT_LT(body.vx, 5.0f);
    ASSERT_LT(state.invuln, 0.25f);
}

static void test_player_jump_consumes_coyote_and_buffer(void) {
    GamePlayerKinematics body = { 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 2.0f };
    GamePlayerState state = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true };
    GamePlayerInput input = { 0.0f, true, true, false, false };
    GamePlayerStepResult result = game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_TRUE(result.jumped);
    ASSERT_CLOSE(body.vy, GAME_JUMP_SPEED);
    ASSERT_CLOSE(state.jump_buffer, 0.0f);
    ASSERT_CLOSE(state.coyote, 0.0f);
    ASSERT_FALSE(state.grounded);
}

static void test_player_jump_buffer_does_not_jump_without_coyote_time(void) {
    GamePlayerKinematics body = { 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 2.0f };
    GamePlayerState state = { 1.0f, -0.2f, 0.0f, 0.0f, 0.0f, 0.0f, false };
    GamePlayerInput input = { 0.0f, true, true, false, false };
    GamePlayerStepResult result = game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_FALSE(result.jumped);
    ASSERT_CLOSE(body.vy, 0.0f);
    ASSERT_GT(state.jump_buffer, 0.0f);
}

static void test_player_variable_jump_cut_reduces_upward_velocity(void) {
    GamePlayerKinematics body = { 0.0f, 2.0f, 0.0f, 15.0f, 0.0f, 2.0f };
    GamePlayerState state = { 1.0f, -0.2f, 0.0f, 0.0f, 0.0f, 0.0f, false };
    GamePlayerInput input = { 0.0f, false, false, false, false };
    (void)game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_LT(body.vy, 15.0f);
    ASSERT_GT(body.vy, GAME_JUMP_CUT_SPEED);
}

static void test_player_dash_impulse_and_cooldown(void) {
    GamePlayerKinematics body = { 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 2.0f };
    GamePlayerState state = { -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true };
    GamePlayerInput input = { 0.0f, false, false, false, true };
    GamePlayerStepResult result = game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_TRUE(result.dashed);
    ASSERT_LT(body.vx, -7.0f);
    ASSERT_CLOSE(state.dash_cd, 0.55f);

    result = game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_FALSE(result.dashed);
    ASSERT_LT(state.dash_cd, 0.55f);
}

static void test_player_dash_down_raises_run_target_without_impulse(void) {
    GamePlayerKinematics normal = { 0.0f, 2.0f, 8.5f, 0.0f, 0.0f, 2.0f };
    GamePlayerKinematics boosted = normal;
    GamePlayerState normal_state = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true };
    GamePlayerState boosted_state = normal_state;
    GamePlayerInput input = { 1.0f, false, false, false, false };
    (void)game_player_step(&normal, &normal_state, &input, 1.0f / 60.0f);
    input.dash_down = true;
    (void)game_player_step(&boosted, &boosted_state, &input, 1.0f / 60.0f);
    ASSERT_GT(boosted.vx, normal.vx);
}

static void test_player_checkpoint_advances_and_clamps_height(void) {
    GamePlayerKinematics body = { 20.0f, 0.4f, 0.0f, 0.0f, 0.0f, 2.0f };
    GamePlayerState state = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true };
    GamePlayerInput input = { 0.0f, false, false, false, false };
    GamePlayerStepResult result = game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_TRUE(result.checkpoint_advanced);
    ASSERT_CLOSE(body.checkpoint_x, 15.5f);
    ASSERT_CLOSE(body.checkpoint_y, 2.2f);
}

static void test_player_x_position_is_clamped_to_level_bounds(void) {
    GamePlayerKinematics body = { -4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 2.0f };
    GamePlayerState state = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true };
    GamePlayerInput input = { 0.0f, false, false, false, false };
    (void)game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_CLOSE(body.x, -1.5f);

    body.x = GAME_LEVEL_END_X + 8.0f;
    (void)game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_CLOSE(body.x, GAME_LEVEL_END_X + 2.0f);
}

static void test_player_airborne_render_roll_is_velocity_based_and_clamped(void) {
    GamePlayerKinematics body = { 0.0f, 2.0f, 0.0f, -40.0f, 0.0f, 2.0f };
    GamePlayerState state = { 1.0f, -0.2f, 0.0f, 0.0f, 0.0f, 0.0f, false };
    GamePlayerInput input = { 0.0f, false, true, false, false };
    GamePlayerStepResult result = game_player_step(&body, &state, &input, 1.0f / 60.0f);
    ASSERT_CLOSE(result.render_roll, -0.22f);
}

int main(void) {
    RUN_TEST(test_clampf_and_lerpf);
    RUN_TEST(test_aabb_overlap_requires_strict_overlap);
    RUN_TEST(test_overlap_x_width);
    RUN_TEST(test_touch_controls_visibility);
    RUN_TEST(test_touch_reserve_and_gameplay_height);
    RUN_TEST(test_view_half_x_uses_safe_height);
    RUN_TEST(test_touch_layout_has_large_square_buttons);
    RUN_TEST(test_touch_layout_clamps_for_small_and_wide_screens);
    RUN_TEST(test_control_hit_at_buttons_edges_and_gaps);
    RUN_TEST(test_platform_metrics_for_solid_and_one_way_platforms);
    RUN_TEST(test_draw_y_aligns_visuals_to_collider_surface);
    RUN_TEST(test_gravity_clamps_velocity);
    RUN_TEST(test_solid_platform_landing_sets_grounded);
    RUN_TEST(test_solid_platform_ceiling_bump_stops_upward_motion);
    RUN_TEST(test_solid_platform_side_collision_pushes_out);
    RUN_TEST(test_horizontal_pass_skips_when_actor_is_landing_from_above);
    RUN_TEST(test_horizontal_pass_skips_when_actor_is_hitting_ceiling_from_below);
    RUN_TEST(test_vertical_pass_ignores_non_overlapping_solid_platform);
    RUN_TEST(test_vertical_overlap_inside_solid_pushes_to_nearest_side);
    RUN_TEST(test_one_way_platform_does_not_create_horizontal_invisible_wall);
    RUN_TEST(test_one_way_platform_lands_only_when_falling_from_above);
    RUN_TEST(test_one_way_platform_allows_jump_through_from_below);
    RUN_TEST(test_one_way_platform_requires_feet_overlap_not_body_overlap);
    RUN_TEST(test_one_way_platform_does_not_snap_when_actor_is_already_below_surface);
    RUN_TEST(test_one_way_platform_does_not_snap_when_actor_is_still_above_surface);
    RUN_TEST(test_physics_step_with_no_platforms_only_integrates);
    RUN_TEST(test_player_accelerates_and_faces_direction);
    RUN_TEST(test_player_friction_stops_small_ground_velocity);
    RUN_TEST(test_player_friction_reduces_large_positive_velocity);
    RUN_TEST(test_player_jump_consumes_coyote_and_buffer);
    RUN_TEST(test_player_jump_buffer_does_not_jump_without_coyote_time);
    RUN_TEST(test_player_variable_jump_cut_reduces_upward_velocity);
    RUN_TEST(test_player_dash_impulse_and_cooldown);
    RUN_TEST(test_player_dash_down_raises_run_target_without_impulse);
    RUN_TEST(test_player_checkpoint_advances_and_clamps_height);
    RUN_TEST(test_player_x_position_is_clamped_to_level_bounds);
    RUN_TEST(test_player_airborne_render_roll_is_velocity_based_and_clamped);
    printf("game_core: %d tests passed\n", tests_run);
    return 0;
}
