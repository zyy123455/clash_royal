// ============================================================
// arena.c — 戰場判定實作
// ============================================================
#include "arena.h"
#include "towers.h"   // TOWER_KING

bool arena_is_own_half(float x, float y)
{
    (void)x; // 整條半場都能放，只檢查 Y
    return y >= DEPLOY_MIN_Y && y <= DEPLOY_MAX_Y;
}

bool arena_in_bounds(float x, float y)
{
    return x >= ARENA_X && x <= ARENA_X + ARENA_W &&
           y >= ARENA_Y && y <= ARENA_Y + ARENA_H;
}

void arena_tower_center(int side, int idx, float *cx, float *cy)
{
    float x, y;
    if (side == 0) {
        // 我方（下方）
        if (idx == 0)      { x = P_TOWER_L_X; y = P_TOWER_Y; }   // 左公主
        else if (idx == 1) { x = P_TOWER_R_X; y = P_TOWER_Y; }   // 右公主
        else               { x = P_KING_X;    y = P_KING_Y;   }   // 國王
    } else {
        // 敵方（上方）
        if (idx == 0)      { x = E_TOWER_L_X; y = E_TOWER_Y; }   // 左公主
        else if (idx == 1) { x = E_TOWER_R_X; y = E_TOWER_Y; }   // 右公主
        else               { x = E_KING_X;    y = E_KING_Y;   }   // 國王
    }
    if (cx) *cx = x + TOWER_W / 2.0f;
    if (cy) *cy = y + TOWER_H / 2.0f;
}

bool arena_near_king(int side, float x, float y)
{
    float cx, cy;
    arena_tower_center(side, TOWER_KING, &cx, &cy);
    float dx = x - cx, dy = y - cy;
    float r = KING_NO_DEPLOY_RADIUS;
    return (dx * dx + dy * dy) <= r * r;
}

const char *arena_theme_name(ArenaTheme theme)
{
    switch (theme) {
        case ARENA_THEME_CANDY: return "Candy Meadow";
        case ARENA_THEME_FROST: return "Frosting Glacier";
        default:                return "Unknown";
    }
}
