// ============================================================
// arena.h — 戰場定義（A 的模組）
// 座標系統：原點在左上角，X 向右、Y 向下
// 我方（玩家）在下方，敵方（AI）在上方
// 視窗 1280x720，所有元素都排在視窗內
// ============================================================
#ifndef ARENA_H_INCLUDED
#define ARENA_H_INCLUDED

#include <stdbool.h>
#include "cards.h"   // TILE_PX

// --- 戰場外框：18 格寬 × 32 格高（真實皇室戰爭arena比例）---
// 幾何全部以「格」× TILE_PX 表示；水平居中、下方留給手牌
#define ARENA_W_TILES 18
#define ARENA_H_TILES 32
#define ARENA_X       ((1280 - ARENA_W_TILES * (int)TILE_PX) / 2)  // 水平居中 = 496
#define ARENA_Y       40
#define ARENA_W       (ARENA_W_TILES * TILE_PX)                    // 288
#define ARENA_H       (ARENA_H_TILES * TILE_PX)                    // 512

// --- 河流與橋（河流位於格 y 15~17；橋對齊公主塔 x=4.5 / 13.5 格）---
#define RIVER_Y       (ARENA_Y + 15.0f * TILE_PX)   // 河流上緣
#define RIVER_H       (2.0f * TILE_PX)              // 河流高 2 格
#define BRIDGE_W      (2.0f * TILE_PX)              // 橋寬 2 格
#define BRIDGE_L_X    (ARENA_X + 4.5f * TILE_PX - BRIDGE_W / 2.0f)   // 左橋
#define BRIDGE_R_X    (ARENA_X + 13.5f * TILE_PX - BRIDGE_W / 2.0f)  // 右橋

// --- 塔（2.5 × 2 格；位置以「中心座標（格）」定義，上下對稱）---
#define TOWER_W       (2.5f * TILE_PX)
#define TOWER_H       (2.0f * TILE_PX)

// 塔左上角 = 戰場原點 + 中心(格)×TILE_PX − 尺寸/2
#define TOWER_X_AT(cx) (ARENA_X + (cx) * TILE_PX - TOWER_W / 2.0f)
#define TOWER_Y_AT(cy) (ARENA_Y + (cy) * TILE_PX - TOWER_H / 2.0f)

// 敵方塔（上方）：國王 (9, 2.5)、公主塔 (4.5, 6.5) / (13.5, 6.5)
#define E_KING_X      TOWER_X_AT(9.0f)
#define E_KING_Y      TOWER_Y_AT(2.5f)
#define E_TOWER_L_X   TOWER_X_AT(4.5f)
#define E_TOWER_R_X   TOWER_X_AT(13.5f)
#define E_TOWER_Y     TOWER_Y_AT(6.5f)

// 我方塔（下方）：國王 (9, 29.5)、公主塔 (4.5, 25.5) / (13.5, 25.5)
#define P_KING_X      TOWER_X_AT(9.0f)
#define P_KING_Y      TOWER_Y_AT(29.5f)
#define P_TOWER_L_X   TOWER_X_AT(4.5f)
#define P_TOWER_R_X   TOWER_X_AT(13.5f)
#define P_TOWER_Y     TOWER_Y_AT(25.5f)

// --- 部署區域：只能放在自己半場（河流以下為我方、河流以上為敵方）---
#define DEPLOY_MIN_Y  (RIVER_Y + RIVER_H)   // 我方半場上界 = 312
#define DEPLOY_MAX_Y  (ARENA_Y + ARENA_H)   // 我方半場下界 = 552
#define DEPLOY_ENEMY_MIN_Y (ARENA_Y)        // 敵方半場上界 = 40
#define DEPLOY_ENEMY_MAX_Y (RIVER_Y)        // 敵方半場下界 = 280

// --- 國王塔禁放區（符合皇室戰爭）---
// 摧毀公主塔後可部署到敵方半場，但不能「貼著」敵方國王塔放兵。
// 以國王塔中心為圓心、此半徑為圓的範圍內禁止部署。
#define KING_NO_DEPLOY_RADIUS (3.0f * TILE_PX)   // 3 格 = 48px

// 判斷座標是否在我方半場（可部署）
bool arena_is_own_half(float x, float y);

// 判斷座標是否在戰場內
bool arena_in_bounds(float x, float y);

// 取得某側某塔的「中心座標」。
// side: 0=我方(下) 1=敵方(上)；idx: TOWER_PRINCESS_L / TOWER_PRINCESS_R / TOWER_KING
void arena_tower_center(int side, int idx, float *cx, float *cy);

// 判斷座標是否落在某側「國王塔禁放區」內（中心距離 <= KING_NO_DEPLOY_RADIUS）。
// side: 0=我方國王塔 1=敵方國王塔
bool arena_near_king(int side, float x, float y);

// --- M5c：場景／競技場主題 ---
typedef enum {
    ARENA_THEME_CANDY = 0,   // 經典糖果草原 (Candy Meadow)
    ARENA_THEME_FROST,       // 糖霜薄荷冰川 (Frosting Glacier)
    ARENA_THEME_COUNT
} ArenaTheme;

const char *arena_theme_name(ArenaTheme theme);

#endif // ARENA_H_INCLUDED
