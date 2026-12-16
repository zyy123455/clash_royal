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
        u->radius = UNIT_RADIUS;
        u->splashRadius = def->splashRadius * TILE_PX;   // M5a：濺射半徑
        u->stunTimer = 0.0f;
        u->deathBombDamage = (float)def->deathBombDamage;
        u->deathBombRadius = def->deathBombRadius * TILE_PX;
        u->targetType = TARGET_NONE;
        u->targetIndex = -1;
        u->retargetTimer = 0.0f;
        u->locked = false;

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

// 目前目標是否仍有效
static bool target_valid(const Unit *u, const Unit *units,
                         const struct GameState *g)
{
    if (u->targetType == TARGET_NONE) return false;

    if (u->targetType == TARGET_UNIT) {
        int ti = u->targetIndex;
        if (ti < 0 || ti >= MAX_UNITS) return false;
        const Unit *t = &units[ti];
        if (!t->alive) return false;
        // 對空限制：不能打飛行的目標
        if (t->flying && !u->targetsAir) return false;
        return true;
    }

    if (u->targetType == TARGET_TOWER) {
        int side = enemy_side_of(u->team);
        return tower_alive(g, side, u->targetIndex);
    }
    return false;
}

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

// 目標的「碰撞半徑」（計算攻擊距離用）
static float target_radius(const Unit *u, const Unit *units,
                           const struct GameState *g)
{
    (void)g;
    if (u->targetType == TARGET_UNIT) return units[u->targetIndex].radius;
    return TOWER_W / 2.0f;   // 塔約略半徑（寬的一半）
}

// 重新索敵（含黏著性：目前目標仍有效時，只有新目標明顯更近才切換，
// 避免在兩個距離相近的目標間反覆跳換）
static void acquire_target(Unit *u, Unit *units, const struct GameState *g)
{
    // 黏著性參考：目前有效小兵目標的距離平方（滯後比較用）
    float keepD2 = 1e30f;
    bool hasKeep = false;
    if (u->targetType == TARGET_UNIT && target_valid(u, units, g)) {
        const Unit *kt = &units[u->targetIndex];
        keepD2 = dist2(u->x, u->y, kt->x, kt->y);
        hasKeep = true;
    }

    // 只打建築（巨人／飛斧騎士／氣球）→ 最近的敵方建築（加農砲／電塔），
    // 沒有建築就打最近敵塔
    if (u->buildingsOnly) {
        int bestB = -1;
        float bestD2 = 1e30f;
        for (int i = 0; i < MAX_UNITS; i++) {
            const Unit *t = &units[i];
            if (!t->alive) continue;
            if (t->team == u->team) continue;
            if (!t->isBuilding) continue;
            if (t->hidden) continue;   // 隱藏電塔：不能鎖定
            float d2 = dist2(u->x, u->y, t->x, t->y);
            if (d2 < bestD2) { bestD2 = d2; bestB = i; }
        }
        if (bestB >= 0) {
            // 黏著性：目前建築目標仍有效且新目標未明顯更近 → 維持原目標
            if (hasKeep && bestD2 > keepD2 * RETARGET_SWITCH_RATIO) return;
            u->targetType = TARGET_UNIT;
            u->targetIndex = bestB;
            return;
        }
        if (hasKeep) return;   // 目前目標仍有效 → 維持
        int t = nearest_tower(g, u->team, u->x, u->y);
        if (t >= 0) { u->targetType = TARGET_TOWER; u->targetIndex = t; }
        else u->targetType = TARGET_NONE;
        return;
    }

    // 一般：索敵範圍內找最近可打的敵方小兵或建築
    // （皇室戰爭規則：防禦建築會吸引附近敵方小兵，地面／飛行單位皆然；
    //   建築「能否攻擊空中」只影響它開不打得到，不影響它吸不吸引；
    //   隱藏電塔揭曉前不能被鎖定）
    int bestUnit = -1;
    float bestD2 = AGGRO_RANGE * AGGRO_RANGE;
    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *t = &units[i];
        if (!t->alive) continue;
        if (t->team == u->team) continue;
        if (t->hidden) continue;                   // 隱藏電塔：不能鎖定
        if (t->flying && !u->targetsAir) continue;   // 對空限制（只作用于 flying 小兵）
        float d2 = dist2(u->x, u->y, t->x, t->y);
        if (d2 < bestD2) { bestD2 = d2; bestUnit = i; }
    }

    if (bestUnit >= 0) {
        // 黏著性（滯後）：目前目標仍有效且新目標未明顯更近 → 維持原目標
        if (hasKeep && bestD2 > keepD2 * RETARGET_SWITCH_RATIO) return;
        u->targetType = TARGET_UNIT;
        u->targetIndex = bestUnit;
        return;
    }

    // 無新目標：目前目標仍有效 → 維持追擊（不因超出索敵圈而放棄）
    if (hasKeep) return;

    // 無小兵可打 → 往最近敵塔推進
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
            fx_push(g, FX_MELEE, u->team, t->x, t->y, t->x, t->y, 0.18f);
        else
            fx_push(g, FX_PROJECTILE, u->team, u->x, u->y, t->x, t->y, 0.22f);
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
            fx_push(g, FX_MELEE, u->team, tx, ty, tx, ty, 0.18f);
        else
            fx_push(g, FX_PROJECTILE, u->team, u->x, u->y, tx, ty, 0.22f);
    }
}

// --- 移動 ---

static void move_unit(Unit *u, float tx, float ty, float dt)
{
    float wx, wy;
    unit_waypoint(u, tx, ty, &wx, &wy);

    float dx = wx - u->x, dy = wy - u->y;
    float d = sqrtf(dx * dx + dy * dy);
    if (d < 1.0f) return;   // 已到 waypoint

    float step = u->moveSpeed * dt;
    if (step > d) step = d;
    u->x += dx / d * step;
    u->y += dy / d * step;
}

// --- 同陣營碰撞推擠 ---
// 同隊「地面」小兵兩兩檢查：距離小於半徑和時各退一半，避免完全重疊。
// 飛行單位與建築（固定不動）參與不了推擠，直接跳過。
static void resolve_collisions(Unit *units)
{
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *a = &units[i];
        if (!a->alive || a->flying || a->isBuilding) continue;
        for (int j = i + 1; j < MAX_UNITS; j++) {
            Unit *b = &units[j];
            if (!b->alive || b->flying || b->isBuilding) continue;
            if (a->team != b->team) continue;

            float dx = b->x - a->x, dy = b->y - a->y;
            float d2 = dx * dx + dy * dy;
            float minD = a->radius + b->radius;
            if (d2 >= minD * minD) continue;

            // 完全重疊時給一個任意方向，避免除以零
            float d = sqrtf(d2);
            float nx, ny;
            if (d < 0.0001f) { nx = 1.0f; ny = 0.0f; }
            else { nx = dx / d; ny = dy / d; }

            float push = (minD - d) * 0.5f;
            a->x -= nx * push;  a->y -= ny * push;
            b->x += nx * push;  b->y += ny * push;

            // 夾在戰場內（預留半徑）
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
            if (towerCd[side][ti] < 0.0f) towerCd[side][ti] = 0.0f;   // 夾到 0，避免長期無目標時負值漂移

            // 冷卻中 → 跳過本幀索敵（省下整池掃描；行為不變：索敵只在開火幀發生）
            if (towerCd[side][ti] > 0.0f) continue;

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

            if (best >= 0) {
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
    // 先收集隱藏建築；沒有就整段跳過（常見情況，省掉無意義的內圈檢查）
    int hiddenIdx[MAX_UNITS];
    int hiddenCount = 0;
    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *b = &units[i];
        if (b->alive && b->isBuilding && b->hidden) hiddenIdx[hiddenCount++] = i;
    }
    for (int k = 0; k < hiddenCount; k++) {
        Unit *b = &units[hiddenIdx[k]];
        float r2 = b->attackRange * b->attackRange;
        for (int j = 0; j < MAX_UNITS; j++) {
            const Unit *e = &units[j];
            if (!e->alive) continue;
            if (e->team == b->team) continue;
            float dx = b->x - e->x, dy = b->y - e->y;
            if (dx * dx + dy * dy <= r2) { b->hidden = false; break; }
        }
    }

    // 1c. 鎖定標記：先全部清除，再標記「正被敵方小兵鎖定」的單位
    // （繪製鎖定指示器用；反映本幀索敵前的鎖定狀態）
    for (int i = 0; i < MAX_UNITS; i++) units[i].locked = false;
    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *u = &units[i];
        if (!u->alive) continue;
        if (u->targetType == TARGET_UNIT && target_valid(u, units, g)) {
            units[u->targetIndex].locked = true;
        }
    }

    // 2. 小兵更新
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &units[i];
        if (!u->alive) continue;

        // M5a：眩暈中 — 不移動、不攻擊、不索敵
        if (u->stunTimer > 0.0f) {
            u->stunTimer -= dt;
            continue;
        }

        // 建築隨時間自動扣血衰減；歸零即拆除（安全標記死亡）
        if (u->isBuilding) {
            u->hp -= BUILDING_DECAY_HP * dt;
            if (u->hp <= 0.0f) {
                units_kill(u, units, g);
                continue;
            }
        }

        // 目標失效 → 立即重新索敵；目標仍有效 → 週期性重索敵（黏著性評估，
        // 只有新目標明顯更近才切換，避免抖動）
        u->retargetTimer -= dt;
        if (!target_valid(u, units, g) || u->retargetTimer <= 0.0f) {
            acquire_target(u, units, g);
            u->retargetTimer = RETARGET_INTERVAL;
        }
        if (u->targetType == TARGET_NONE) continue;   // 無目標，待機

        float tx, ty;
        if (!target_pos(u, units, g, &tx, &ty)) {
            u->targetType = TARGET_NONE;
            continue;
        }

        // 距離（含目標半徑）
        float dx = tx - u->x, dy = ty - u->y;
        float dist = sqrtf(dx * dx + dy * dy);
        float reach = u->attackRange + target_radius(u, units, g);

        // 追擊距離：目標超出追擊範圍 → 放棄追擊，立即重新索敵
        // （通常回落為推塔；不再空等下一幀）
        if (u->targetType == TARGET_UNIT && dist > CHASE_RANGE) {
            u->targetType = TARGET_NONE;
            u->targetIndex = -1;
            acquire_target(u, units, g);
            if (u->targetType == TARGET_NONE) continue;
            if (!target_pos(u, units, g, &tx, &ty)) {
                u->targetType = TARGET_NONE;
                continue;
            }
            dx = tx - u->x; dy = ty - u->y;
            dist = sqrtf(dx * dx + dy * dy);
            reach = u->attackRange + target_radius(u, units, g);
        }

        // 冷卻計時（夾到 0：長期範圍外時避免負值無限漂移）
        u->attackTimer -= dt;
        if (u->attackTimer < 0.0f) u->attackTimer = 0.0f;

        // 攻擊判定（含邊界滯後：reach + ATTACK_HYSTERESIS 內持續攻擊不移動，
        // 防止在攻擊邊緣進進退退）
        if (dist <= reach + ATTACK_HYSTERESIS) {
            // 範圍內：攻擊，不移動
            if (u->attackTimer <= 0.0f) {
                perform_attack(u, units, g);
                u->attackTimer = u->attackCooldown;
            }
        } else {
            // 範圍外：移動
            move_unit(u, tx, ty, dt);
        }
    }

    // 2b. 同陣營碰撞推擠（避免地面小兵完全重疊）
    resolve_collisions(units);

    // 3. 勝負檢查（塔被拆）
    game_check_end(g);
}