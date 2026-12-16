// ============================================================
// units.c — 小兵系統實作（B 的模組）
// ============================================================
#include "units.h"
#include "game.h"
#include "arena.h"
#include "towers.h"
#include "audio.h"
#include <math.h>
#include <string.h>

// 塔攻擊冷卻計時（每側每塔一個；units_init 時重置）
static float towerCd[2][TOWERS_PER_SIDE] = {0};

// 部署延遲開關（預設開）。headless 邏輯測試關掉，讓小兵立即行動。
static bool g_deployDelayEnabled = true;

void units_set_deploy_delay(bool enabled)
{
    g_deployDelayEnabled = enabled;
}

// --- 小工具 ---

static float dist2(float ax, float ay, float bx, float by)
{
    float dx = ax - bx, dy = ay - by;
    return dx * dx + dy * dy;
}

// 某塔是否存活
static bool tower_alive(const struct GameState *g, int side, int idx)
{
    const TowerSide *s = (side == TEAM_PLAYER) ? &g->player : &g->enemy;
    return !s->tower[idx].destroyed;
}

// 取得某塔中心座標
static void tower_pos(int side, int idx, float *cx, float *cy)
{
    arena_tower_center(side, idx, cx, cy);
}

// 取得「敵方」側（相對於 attackTeam）
static int enemy_side_of(UnitTeam team)
{
    return (team == TEAM_PLAYER) ? 1 : 0;
}

// --- 擊殺（含氣球死亡爆裂）---

void units_kill(Unit *u, Unit *units, struct GameState *g)
{
    if (!u->alive) return;
    u->alive = false;
    u->targetType = TARGET_NONE;
    audio_play_sfx(SFX_UNIT_DEATH);

    // 一般單位死亡：陣營色糖果爆米花（氣球另有爆裂特效，不重複）
    if (u->deathBombDamage <= 0.0f)
        fx_push(g, FX_DEATH, (int)u->team, u->x, u->y, u->x, u->y, 0.40f);

    // 氣球死亡爆裂：對範圍內敵方單位造成範圍傷害（可連鎖引爆其他氣球）
    if (u->deathBombDamage > 0.0f) {
        fx_push(g, FX_EXPLOSION, (int)u->team,
                u->x, u->y, u->x, u->y, 0.35f);
        float br2 = u->deathBombRadius * u->deathBombRadius;
        for (int i = 0; i < MAX_UNITS; i++) {
            Unit *v = &units[i];
            if (!v->alive) continue;
            if (v->team == u->team) continue;
            float dx = u->x - v->x, dy = u->y - v->y;
            if (dx * dx + dy * dy > br2) continue;
            v->hp -= u->deathBombDamage;
            if (v->hp <= 0.0f) units_kill(v, units, g);   // 連鎖
        }
    }
}

// --- 初始化 / 生成 ---

void units_init(Unit *units)
{
    memset(units, 0, sizeof(Unit) * MAX_UNITS);
    memset(towerCd, 0, sizeof(towerCd));
}

int units_spawn(Unit *units, CardType card, UnitTeam team, float x, float y)
{
    const CardDef *def = card_get(card);
    if (def == NULL) return 0;
    if (def->category != CARD_TROOP && def->category != CARD_BUILDING) return 0;
    return units_spawn_ex(units, card, team, x, y, def->count);
}

int units_spawn_ex(Unit *units, CardType card, UnitTeam team,
                   float x, float y, int count)
{
    const CardDef *def = card_get(card);
    if (def == NULL) return 0;
    if (def->category != CARD_TROOP && def->category != CARD_BUILDING) return 0;
    if (count < 1) count = 1;

    int spawned = 0;

    // 多隻小兵橫向排開，避免完全重疊（1.6 格間距）
    const float spacing = 1.6f * TILE_PX;
    float rowW = (count - 1) * spacing;

    for (int i = 0; i < count; i++) {
        // 找空位
        int slot = -1;
        for (int k = 0; k < MAX_UNITS; k++) {
            if (!units[k].alive) { slot = k; break; }
        }
        if (slot < 0) break;   // 池滿

        float ox = (count == 1) ? 0.0f : (-rowW / 2.0f + i * spacing);
        float sx = x + ox;
        float sy = y;

        // 夾在戰場內（預留半徑，避免超出邊界）
        if (sx < ARENA_X + UNIT_RADIUS) sx = ARENA_X + UNIT_RADIUS;
        if (sx > ARENA_X + ARENA_W - UNIT_RADIUS) sx = ARENA_X + ARENA_W - UNIT_RADIUS;
        if (sy < ARENA_Y + UNIT_RADIUS) sy = ARENA_Y + UNIT_RADIUS;
        if (sy > ARENA_Y + ARENA_H - UNIT_RADIUS) sy = ARENA_Y + ARENA_H - UNIT_RADIUS;

        Unit *u = &units[slot];
        u->card = card;
        u->team = team;
        u->alive = true;
        u->flying = def->flying;
        u->buildingsOnly = def->buildingsOnly;
        u->targetsAir = def->targetsAir;
        u->isBuilding = (def->category == CARD_BUILDING);
        u->hidden = def->hidden;   // 電塔：敵人進入範圍前隱藏
        u->x = sx;
        u->y = sy;
        u->hp = (float)def->hp;
        u->maxHp = (float)def->hp;
        u->damage = (float)def->damage;
        u->attackRange = def->attackRange * TILE_PX;
        u->attackCooldown = def->attackCooldown;
        u->attackTimer = 0.0f;
        u->moveSpeed = def->moveSpeed * TILE_PX;
        u->vx = 0.0f;
        u->vy = 0.0f;
        u->radius = UNIT_RADIUS;
        u->splashRadius = def->splashRadius * TILE_PX;   // M5a：濺射半徑
        u->stunTimer = 0.0f;
        // 部署延遲（多隻交錯）；測試模式可關掉
        u->deployTimer = g_deployDelayEnabled ? DEPLOY_DELAY + i * DEPLOY_STAGGER : 0.0f;
        u->deathBombDamage = (float)def->deathBombDamage;
        u->deathBombRadius = def->deathBombRadius * TILE_PX;
        u->targetType = TARGET_NONE;
        u->targetIndex = -1;
        u->retargetTimer = 0.0f;

        spawned++;
    }
    return spawned;
}

// --- 尋路：橋樑 Waypoint ---
// 地面單位若需跨河，先水平對齊最近的橋，再垂直過橋。
// 飛行單位直接直線。
static void unit_waypoint(const Unit *u, float tx, float ty,
                          float *wx, float *wy)
{
    if (u->flying) {
        *wx = tx; *wy = ty;
        return;
    }

    float riverCenter = RIVER_Y + RIVER_H * 0.5f;
    bool uAbove = u->y < riverCenter;
    bool tAbove = ty < riverCenter;

    // 同一側 → 直線
    if (uAbove == tAbove) {
        *wx = tx; *wy = ty;
        return;
    }

    // 需跨河 → 選最近的橋
    float lcx = BRIDGE_L_X + BRIDGE_W * 0.5f;
    float rcx = BRIDGE_R_X + BRIDGE_W * 0.5f;
    float bridgeX = (fabsf(u->x - lcx) <= fabsf(u->x - rcx)) ? lcx : rcx;

    // 尚未在橋的 x 範圍內 → 先水平移動到橋
    if (fabsf(u->x - bridgeX) > BRIDGE_W * 0.5f) {
        *wx = bridgeX;
        *wy = u->y;
        return;
    }

    // 已對齊 → 垂直過橋朝目標
    *wx = bridgeX;
    *wy = ty;
}

// --- 索敵 ---

// 找最近的存活敵方塔索引；無存活塔回傳 -1
static int nearest_tower(const struct GameState *g, UnitTeam team,
                         float x, float y)
{
    int side = enemy_side_of(team);
    int best = -1;
    float bestD2 = 1e30f;
    for (int i = 0; i < TOWERS_PER_SIDE; i++) {
        if (!tower_alive(g, side, i)) continue;
        float tx, ty;
        tower_pos(side, i, &tx, &ty);
        float d2 = dist2(x, y, tx, ty);
        if (d2 < bestD2) { bestD2 = d2; best = i; }
    }
    return best;
}

// 取得目標座標；回傳 false 表示目標已失效
static bool target_pos(const Unit *u, const Unit *units,
                       const struct GameState *g, float *tx, float *ty)
{
    (void)g;
    if (u->targetType == TARGET_UNIT) {
        const Unit *t = &units[u->targetIndex];
        *tx = t->x; *ty = t->y;
        return true;
    }
    if (u->targetType == TARGET_TOWER) {
        tower_pos(enemy_side_of(u->team), u->targetIndex, tx, ty);
        return true;
    }
    return false;
}

// 目標「碰撞半徑」（計算攻擊距離用）
static float target_radius(const Unit *u, const Unit *units,
                           const struct GameState *g)
{
    (void)g;
    if (u->targetType == TARGET_UNIT) return units[u->targetIndex].radius;
    return TOWER_W / 2.0f;   // 塔約略半徑（寬的一半）
}

// 目前目標是否仍有效（存活、索引合法、對空限制成立）
static bool target_valid(const Unit *u, const Unit *units,
                         const struct GameState *g)
{
    if (u->targetType == TARGET_NONE) return false;

    if (u->targetType == TARGET_UNIT) {
        int ti = u->targetIndex;
        if (ti < 0 || ti >= MAX_UNITS) return false;
        const Unit *t = &units[ti];
        if (!t->alive) return false;
        // 對空限制：目標飛行但無法對空 → 失效
        if (t->flying && !u->targetsAir) return false;
        return true;
    }

    if (u->targetType == TARGET_TOWER) {
        int side = enemy_side_of(u->team);
        return tower_alive(g, side, u->targetIndex);
    }
    return false;
}

// 重新索敵（含黏著性：目前目標仍有效時，只有新目標明顯更近才切換，
// 避免在兩個距離相近的目標間反覆跳換）
static void acquire_target(Unit *u, Unit *units, const struct GameState *g)
{
    // 黏著性參考：目前有效小兵／建築目標的距離平方（滯後比較用）
    float keepD2 = 1e30f;
    bool hasKeep = false;
    if (u->targetType == TARGET_UNIT && target_valid(u, units, g)) {
        const Unit *kt = &units[u->targetIndex];
        keepD2 = dist2(u->x, u->y, kt->x, kt->y);
        hasKeep = true;
    }
    // 只打建築（巨人／飛斧騎士／氣球）→ 最近的敵方建築（加農砲／電塔），
    // 但「建築必須比最近敵塔更近」才打建築，否則直直往敵塔推進。
    // 修正：原本無視距離鎖定最近建築，導致遠處電塔把單位吸過半個地圖。
    if (u->buildingsOnly) {
        int bestB = -1;
        float bestBD2 = 1e30f;
        for (int i = 0; i < MAX_UNITS; i++) {
            const Unit *t = &units[i];
            if (!t->alive) continue;
            if (t->team == u->team) continue;
            if (!t->isBuilding) continue;
            if (t->hidden) continue;   // 隱藏電塔：不能鎖定
            float d2 = dist2(u->x, u->y, t->x, t->y);
            if (d2 < bestBD2) { bestBD2 = d2; bestB = i; }
        }
        // 最近敵塔距離（與建築比較用）
        int side = enemy_side_of(u->team);
        float towerD2 = 1e30f;
        for (int i = 0; i < TOWERS_PER_SIDE; i++) {
            if (!tower_alive(g, side, i)) continue;
            float tx, ty;
            tower_pos(side, i, &tx, &ty);
            float d2 = dist2(u->x, u->y, tx, ty);
            if (d2 < towerD2) towerD2 = d2;
        }
        // 建築引開：建築比最近敵塔更近 → 打建築；否則往敵塔
        if (bestB >= 0 && bestBD2 < towerD2) {
            // 黏著性：目前目標仍有效且新建築未明顯更近 → 維持原目標
            if (hasKeep && bestBD2 > keepD2 * RETARGET_SWITCH_RATIO) return;
            u->targetType = TARGET_UNIT;
            u->targetIndex = bestB;
            return;
        }
        // 建築沒比塔近 → 不轉打建築；但目前目標仍有效就維持（避免抖動）
        if (hasKeep) return;
        int t = nearest_tower(g, u->team, u->x, u->y);
        if (t >= 0) { u->targetType = TARGET_TOWER; u->targetIndex = t; }
        else u->targetType = TARGET_NONE;
        return;
    }

    // 一般：找「最近的敵方目標」（小兵或建築，取最近者）。
    // 建築吸引保留：防禦建築（加農砲/電塔）會吸引附近敵兵，
    // 但「更近的敵方小兵」優先，不會被較遠建築搶走（修正相鄰小兵被忽略）。
    int bestB = -1, bestUnit = -1;
    float bestBD2 = 1e30f, bestUnitD2 = 1e30f;
    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *t = &units[i];
        if (!t->alive) continue;
        if (t->team == u->team) continue;
        if (t->hidden) continue;                   // 隱藏電塔：不能鎖定
        float d2 = dist2(u->x, u->y, t->x, t->y);
        if (t->isBuilding) {
            if (d2 < bestBD2) { bestBD2 = d2; bestB = i; }
        } else {
            if (t->flying && !u->targetsAir) continue;   // 對空限制（只作用於 flying 小兵）
            if (d2 < bestUnitD2) { bestUnitD2 = d2; bestUnit = i; }
        }
    }

    bool unitInRange  = (bestUnit >= 0 && bestUnitD2 <= AGGRO_RANGE * AGGRO_RANGE);
    bool buildInRange = (bestB    >= 0 && bestBD2    <= AGGRO_RANGE * AGGRO_RANGE);

    // 建築吸引：建築在索敵範圍內，且（無小兵 或 建築比最近小兵更近）→ 打建築
    if (buildInRange && (!unitInRange || bestBD2 < bestUnitD2)) {
        // 黏著性：目前目標仍有效且新建築未明顯更近 → 維持原目標
        if (hasKeep && bestBD2 > keepD2 * RETARGET_SWITCH_RATIO) return;
        u->targetType = TARGET_UNIT;
        u->targetIndex = bestB;
        return;
    }
    // 否則打最近的敵方小兵
    if (unitInRange) {
        // 黏著性：目前目標仍有效且新目標未明顯更近 → 維持原目標
        if (hasKeep && bestUnitD2 > keepD2 * RETARGET_SWITCH_RATIO) return;
        u->targetType = TARGET_UNIT;
        u->targetIndex = bestUnit;
        return;
    }

    // 無小兵／建築可打 → 往最近敵塔推進
    // （目前目標仍有效就維持；是否放脫由 units_update 的 CHASE_RANGE 決定）
    if (hasKeep) return;
    int t = nearest_tower(g, u->team, u->x, u->y);
    if (t >= 0) { u->targetType = TARGET_TOWER; u->targetIndex = t; }
    else u->targetType = TARGET_NONE;
}

// --- 攻擊 ---

// M5a：濺射 — 對「目標位置」周圍 splashRadius 內的敵方小兵造成傷害
// （主目標已受完整傷害，此處只波及旁邊的單位；遵守對空限制）
static void splash_damage(Unit *attacker, Unit *units, struct GameState *g,
                          float cx, float cy, float excludeIndex)
{
    float sr = attacker->splashRadius;
    float sr2 = sr * sr;
    for (int i = 0; i < MAX_UNITS; i++) {
        if (i == (int)excludeIndex) continue;   // 主目標已單獨計算
        Unit *v = &units[i];
        if (!v->alive) continue;
        if (v->team == attacker->team) continue;
        if (v->flying && !attacker->targetsAir) continue;   // 對空限制
        float dx = cx - v->x, dy = cy - v->y;
        if (dx * dx + dy * dy > sr2) continue;
        v->hp -= attacker->damage;
        if (v->hp <= 0.0f) units_kill(v, units, g);
    }
}

static void perform_attack(Unit *u, Unit *units, struct GameState *g)
{
    // M6c：近戰（射程 ≤1 格）→ 揮擊弧光；遠程 → 糖果球飛行
    bool melee = (u->attackRange <= 1.0f * TILE_PX);

    if (u->targetType == TARGET_UNIT) {
        Unit *t = &units[u->targetIndex];
        t->hp -= u->damage;
        audio_play_sfx(SFX_UNIT_ATTACK);  // M4b: 攻擊音效
        if (melee)
            fx_push(g, FX_MELEE, u->team, u->x, u->y, t->x, t->y, 0.30f);
        else
            fx_push(g, FX_PROJECTILE, u->team, u->x, u->y, t->x, t->y, 0.34f);
        if (t->hp <= 0.0f) units_kill(t, units, g);
        // M5a：濺射（以目標位置為中心）
        if (u->splashRadius > 0.0f)
            splash_damage(u, units, g, t->x, t->y, u->targetIndex);
    } else if (u->targetType == TARGET_TOWER) {
        int atkSide = (u->team == TEAM_PLAYER) ? 0 : 1;   // 攻擊方（拿皇冠）
        int defSide = enemy_side_of(u->team);              // 被拆的塔
        TowerSide *defTower = (defSide == 0) ? &g->player : &g->enemy;
        TowerSide *atkTower = (atkSide == 0) ? &g->player : &g->enemy;
        tower_apply_damage(defTower, u->targetIndex, u->damage, atkTower);
        audio_play_sfx(SFX_TOWER_HIT);  // M4b: 塔受擊音效
        // M6c：打塔的攻擊特效（目標＝塔中心）
        float tx, ty;
        tower_pos(defSide, u->targetIndex, &tx, &ty);
        if (melee)
            fx_push(g, FX_MELEE, u->team, u->x, u->y, tx, ty, 0.30f);
        else
            fx_push(g, FX_PROJECTILE, u->team, u->x, u->y, tx, ty, 0.34f);
    }
}

// --- 移動 ---

static void move_unit(Unit *u, float tx, float ty, float dt)
{
    float wx, wy;
    unit_waypoint(u, tx, ty, &wx, &wy);

    float dx = wx - u->x, dy = wy - u->y;
    float d = sqrtf(dx * dx + dy * dy);
    if (d < 1.0f) { u->vx = 0.0f; u->vy = 0.0f; return; }   // 已到 waypoint

    float step = u->moveSpeed * dt;
    if (step > d) step = d;
    // 記錄速度向量（像素/秒），供 AI 法術預判外推位置
    u->vx = dx / d * u->moveSpeed;
    u->vy = dy / d * u->moveSpeed;
    u->x += dx / d * step;
    u->y += dy / d * step;
}

// --- 單位分離（C1）---
// 同隊小兵重疊時互相推開，避免整團完全疊在一起。
// 規則：
//   - 只分離「同隊」單位（敵對單位近戰貼合是正常戰鬥行為）
//   - 建築不動、不參與分離
//   - 暈眩／部署中的單位不移動，但會把別人推開
//   - 推開後限縮在arena邊界內
#define SEPARATION_PUSH 0.5f   // 重疊量中各方分攤推開的比例（兩方皆可動 → 各推 1/4）

static void separate_units(Unit *units)
{
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *a = &units[i];
        if (!a->alive || a->isBuilding) continue;

        for (int j = i + 1; j < MAX_UNITS; j++) {
            Unit *b = &units[j];
            if (!b->alive || b->isBuilding) continue;
            if (a->team != b->team) continue;   // 只分離同隊

            // 河流帶內（過橋中）不干預：避免被推離橋面
            float riverTop = RIVER_Y, riverBot = RIVER_Y + RIVER_H;
            if ((a->y >= riverTop && a->y <= riverBot) ||
                (b->y >= riverTop && b->y <= riverBot)) continue;

            float dx = b->x - a->x, dy = b->y - a->y;
            float d2 = dx * dx + dy * dy;
            float minD = a->radius + b->radius;
            if (d2 >= minD * minD) continue;    // 未重疊

            float d = sqrtf(d2);
            if (d < 0.001f) { dx = 1.0f; dy = 0.0f; d = 1.0f; }   // 完全重疊 → 固定方向推開
            float overlap = minD - d;

            // 暈眩／部署中 → 該方不移動（份額給對方）
            float pa = (a->stunTimer > 0.0f || a->deployTimer > 0.0f) ? 0.0f : 1.0f;
            float pb = (b->stunTimer > 0.0f || b->deployTimer > 0.0f) ? 0.0f : 1.0f;
            float tot = pa + pb;
            if (tot <= 0.0f) continue;

            float nx = dx / d, ny = dy / d;
            float sa = overlap * SEPARATION_PUSH * pa / tot;
            float sb = overlap * SEPARATION_PUSH * pb / tot;
            a->x -= nx * sa; a->y -= ny * sa;
            b->x += nx * sb; b->y += ny * sb;

            // 限縮在 arena 邊界內
            if (a->x < ARENA_X + UNIT_RADIUS) a->x = ARENA_X + UNIT_RADIUS;
            if (a->x > ARENA_X + ARENA_W - UNIT_RADIUS) a->x = ARENA_X + ARENA_W - UNIT_RADIUS;
            if (a->y < ARENA_Y + UNIT_RADIUS) a->y = ARENA_Y + UNIT_RADIUS;
            if (a->y > ARENA_Y + ARENA_H - UNIT_RADIUS) a->y = ARENA_Y + ARENA_H - UNIT_RADIUS;
            if (b->x < ARENA_X + UNIT_RADIUS) b->x = ARENA_X + UNIT_RADIUS;
            if (b->x > ARENA_X + ARENA_W - UNIT_RADIUS) b->x = ARENA_X + ARENA_W - UNIT_RADIUS;
            if (b->y < ARENA_Y + UNIT_RADIUS) b->y = ARENA_Y + UNIT_RADIUS;
            if (b->y > ARENA_Y + ARENA_H - UNIT_RADIUS) b->y = ARENA_Y + ARENA_H - UNIT_RADIUS;
        }
    }
}

// --- 塔反擊：每座存活塔射擊範圍內最近敵方小兵 ---

static void tower_attacks(Unit *units, struct GameState *g, float dt)
{
    for (int side = 0; side < 2; side++) {
        TowerSide *s = (side == 0) ? &g->player : &g->enemy;
        for (int ti = 0; ti < TOWERS_PER_SIDE; ti++) {
            Tower *t = &s->tower[ti];
            if (t->destroyed) continue;
            // 國王塔需啟用（公主塔倒下或自身受傷）後才開火
            if (ti == TOWER_KING && !t->activated) continue;

            // 公主塔／國王塔射程與攻速不同
            float range = (ti == TOWER_KING) ? KING_TOWER_RANGE : PRINCESS_TOWER_RANGE;
            float cdSet = (ti == TOWER_KING) ? KING_TOWER_CD : PRINCESS_TOWER_CD;

            towerCd[side][ti] -= dt;

            // 找範圍內最近的敵方小兵（敵方 = 非 side）
            float tx, ty;
            tower_pos(side, ti, &tx, &ty);

            int best = -1;
            float bestD2 = range * range;
            for (int i = 0; i < MAX_UNITS; i++) {
                const Unit *u = &units[i];
                if (!u->alive) continue;
                if ((int)u->team == side) continue;   // 同側不打
                if (u->hidden) continue;              // 隱藏電塔：塔不打
                float d2 = dist2(tx, ty, u->x, u->y);
                if (d2 < bestD2) { bestD2 = d2; best = i; }
            }

            if (best >= 0 && towerCd[side][ti] <= 0.0f) {
                units[best].hp -= TOWER_DAMAGE;
                if (units[best].hp <= 0.0f) units_kill(&units[best], units, g);
                towerCd[side][ti] = cdSet;
                // M6c：塔反擊特效（糖果球從塔飛向小兵）
                fx_push(g, FX_TOWER_SHOT, side, tx, ty,
                        units[best].x, units[best].y, 0.30f);
            }
        }
    }
}

// --- 主更新 ---

void units_update(Unit *units, struct GameState *g, float dt)
{
    if (g->phase != PHASE_PLAYING) return;

    // 1. 塔反擊
    tower_attacks(units, g, dt);

    // 1b. 隱藏電塔揭曉：敵方小兵進入攻擊範圍時揭曉（之後可被鎖定／開火）
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *b = &units[i];
        if (!b->alive || !b->isBuilding || !b->hidden) continue;
        float r2 = b->attackRange * b->attackRange;
        for (int j = 0; j < MAX_UNITS; j++) {
            const Unit *e = &units[j];
            if (!e->alive) continue;
            if (e->team == b->team) continue;
            float dx = b->x - e->x, dy = b->y - e->y;
            if (dx * dx + dy * dy <= r2) { b->hidden = false; break; }
        }
    }

    // 1c. 自己蓋的建築隨時間自動掉血（加農砲／電塔；場上公主塔／國王塔不掉血）
    // 掉血速率 = maxHp / BUILDING_LIFETIME → 約 30 秒融化（貼近真實 CR）
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *b = &units[i];
        if (!b->alive || !b->isBuilding) continue;
        b->hp -= (b->maxHp / BUILDING_LIFETIME) * dt;
        if (b->hp <= 0.0f) units_kill(b, units, g);
    }

    // 2. 小兵更新
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &units[i];
        if (!u->alive) continue;

        // M5a：眩暈中 — 不移動、不攻擊、不索敵
        if (u->stunTimer > 0.0f) {
            u->stunTimer -= dt;
            // 眩暈中實際沒有移動：歸零速度向量，避免 AI 法術預判
            // 以「殘留舊速度」外推位置（否則預判會漂移、法術落點失準）。
            u->vx = 0.0f;
            u->vy = 0.0f;
            continue;
        }

        // 部署延遲：剛放下，短時間不能移動/攻擊/索敵（但可被攻擊）
        if (u->deployTimer > 0.0f) {
            u->deployTimer -= dt;
            continue;
        }

        // 黏著性索敵（見 units.h）：
        // - 目標失效（死亡／對空限制不符）→ 立即重新索敵
        // - 目標仍有效 → 每 RETARGET_INTERVAL 秒才評估換目標，
        //   且新目標需明顯更近（RETARGET_SWITCH_RATIO）才切換，避免每幀抖動
        if (!target_valid(u, units, g)) {
            u->retargetTimer = 0.0f;
        } else {
            u->retargetTimer -= dt;
        }
        if (u->retargetTimer <= 0.0f) {
            acquire_target(u, units, g);
            u->retargetTimer = RETARGET_INTERVAL;
        }
        if (u->targetType == TARGET_NONE) continue;   // 無目標，待機

        // 建築吸引已由 acquire_target 依距離正確處理：
        // 防禦建築在索敵範圍內、且比最近敵方小兵更近時才會被鎖定，
        // 否則優先攻擊更近的敵方小兵（修正相鄰小兵被忽略的問題）。

        float tx, ty;
        if (!target_pos(u, units, g, &tx, &ty)) {
            u->targetType = TARGET_NONE;
            continue;
        }

        // 距離（含目標半徑）
        float dx = tx - u->x, dy = ty - u->y;
        float dist = sqrtf(dx * dx + dy * dy);
        float reach = u->attackRange + target_radius(u, units, g);

        // 追擊距離：鎖定的小兵目標超過 CHASE_RANGE → 解除鎖定重新索敵
        // （防止被逃跑的單位拖著走過半個地圖）
        if (u->targetType == TARGET_UNIT && dist > CHASE_RANGE) {
            u->targetType = TARGET_NONE;
            u->targetIndex = -1;
            u->retargetTimer = 0.0f;
            continue;
        }

        // 冷卻計時（夾在 0，避免長時間無法攻擊時負值累積）
        u->attackTimer -= dt;
        if (u->attackTimer < 0.0f) u->attackTimer = 0.0f;

        if (dist <= reach + ATTACK_HYSTERESIS) {
            // 範圍內（含邊界滯後）：攻擊，不移動
            u->vx = 0.0f;
            u->vy = 0.0f;
            if (u->attackTimer <= 0.0f) {
                perform_attack(u, units, g);
                u->attackTimer = u->attackCooldown;
            }
        } else {
            // 範圍外：移動
            move_unit(u, tx, ty, dt);
        }
    }

    // 2b. 同隊單位分離：重疊者互相推開（C1）
    separate_units(units);

    // 3. 勝負檢查（塔被拆）
    game_check_end(g);
}