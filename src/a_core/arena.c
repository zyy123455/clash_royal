// ============================================================
// arena.c — 戰場判定實作
// ============================================================
#include "arena.h"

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

// 單塔佔地範圍判定（左上角 + 尺寸）
static bool point_in_tower_rect(float x, float y, float tx, float ty)
{
    return x >= tx && x <= tx + TOWER_W &&
           y >= ty && y <= ty + TOWER_H;
}

bool arena_on_tower(float x, float y)
{
    // 敵方（上方）：國王＋左右公主塔
    if (point_in_tower_rect(x, y, E_KING_X,    E_KING_Y)) return true;
    if (point_in_tower_rect(x, y, E_TOWER_L_X, E_TOWER_Y)) return true;
    if (point_in_tower_rect(x, y, E_TOWER_R_X, E_TOWER_Y)) return true;
    // 我方（下方）：國王＋左右公主塔
    if (point_in_tower_rect(x, y, P_KING_X,    P_KING_Y)) return true;
    if (point_in_tower_rect(x, y, P_TOWER_L_X, P_TOWER_Y)) return true;
    if (point_in_tower_rect(x, y, P_TOWER_R_X, P_TOWER_Y)) return true;
    return false;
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

const char *arena_theme_name(ArenaTheme theme)
{
    switch (theme) {
        case ARENA_THEME_CANDY: return "糖果牧場";
        case ARENA_THEME_FROST: return "霜糖冰河";
        default:                return "未知";
    }
}
