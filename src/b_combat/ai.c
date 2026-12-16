// ============================================================
// ai.c — 敵方 AI 實作（B 的模組）
//
// 行為模式：
//   1. 威脅偵測：玩家小兵逼近／入侵 AI 半場
//      （集群聚合：多隻一起推時以 ThreatCluster 整體評估，非一次防一隻）
//   2. 法術評估：玩家小兵群聚在法術範圍內 → 施放
//   3. 小兵部署：
//      - 有威脅 → 防守部署（攔截／掩護塔）
//      - 無威脅 → 進攻推進（橋頭集結，優先弱線）
//   4. 圣水管理：空閒時存聖水（>=5 才進攻），被壓制時即時防守
//      （A1：玩家低水時 AI 進攻門檻下調，把握壓制機會）
//
// M7：三級難度（AiProfile 參數表）
//   Easy   —— 反應慢（首 3.0s、間隔 2.2~4.5s）、視野窄、法術門檻高、
//              存水才進攻（>=7）、35% 機率-random 失誤、圣水無加成
//   Normal —— 基準行為（原參數）
//   Hard   —— 反應快（首 1.0s、間隔 0.6~1.6s）、視野廣、法術積極、
//              進攻門檻低（>=4）、敵方圣水回復 +15%
// ============================================================
#include "ai.h"
#include "arena.h"
#include "units.h"
#include "towers.h"
#include <math.h>
#include <time.h>

// --- M7：難度參數表 ---
typedef struct {
    float firstDelay;            // 首次決策延遲（秒）
    float thinkMin, thinkMax;    // 決策間隔範圍（秒）
    float threatRangeTiles;      // 威脅偵測範圍（格）
    float spellHpFb, spellHpArr; // 火球／箭雨施放門檻（範圍內總血量）
    float offenseElixir;         // 進攻所需最低圣水
    float elixirMult;            // 敵方圣水回復倍率
    float mistakeChance;         // 每次決策「Random 失誤」機率
} AiProfile;

static const AiProfile AI_PROFILES[AI_DIFF_COUNT] = {
    //              first  thinkMin thinkMax threat  FB     ARR    offEl  elix  mistake
    /* EASY   */ { 3.0f,  2.2f,    4.5f,    4.0f,  700.0f, 350.0f, 7.0f, 1.00f, 0.35f },
    /* NORMAL */ { 2.0f,  1.2f,    2.8f,    6.0f,  400.0f, 200.0f, 5.0f, 1.00f, 0.00f },
    /* HARD   */ { 1.0f,  0.6f,    1.6f,    8.0f,  250.0f, 120.0f, 4.0f, 1.15f, 0.00f },
};

// --- A1：聖水優勢反應（進攻門檻）---
// 玩家圣水低於 PUNISH_ELIXIR_THRESHOLD 時防守薄弱 →
// AI 把進攻門檻下調 PUNISH_ELIXIR_REDUCTION（最低 2），把握機會壓制；
// 否則照 usual 存圣水達 offenseElixir 才進攻。
#define PUNISH_ELIXIR_THRESHOLD  3.0f   // 玩家「低水」判定線
#define PUNISH_ELIXIR_REDUCTION  2.0f   // 進攻門檻下調量

// --- AI 狀態 ---
static float thinkTimer = AI_PROFILES[AI_DIFF_NORMAL].firstDelay;
static unsigned int rng = 24680u;
static bool rngSeeded = false;   // true = 已用時間種子（每場不同）；false = 固定種子（測試用）
static AIDifficulty difficulty = AI_DIFF_NORMAL;

static const AiProfile *profile(void)
{
    return &AI_PROFILES[difficulty];
}

static float rnd01(void)
{
    rng = rng * 1103515245u + 12345u;
    return (float)((rng >> 16) & 0x7FFFu) / 32767.0f;
}

static float rnd_range(float a, float b)
{
    return a + (b - a) * rnd01();
}

void ai_init(void)
{
    thinkTimer = profile()->firstDelay;
    // 每場用時間種子 → AI 隨機決策（失誤／選牌加權／法術落點）不再每場重播。
    // 測試可先呼叫 ai_seed_fixed() 鎖定種子，確保可重現。
    if (!rngSeeded) {
        rng = (unsigned int)time(NULL);
        if (rng == 0u) rng = 24680u;   // 時間解析失敗 → 退回固定種子
    }
}

// 測試用：鎖定固定種子，讓 AI 決策可重現（在 ai_init 前呼叫）
void ai_seed_fixed(void)
{
    rngSeeded = true;
    rng = 24680u;
}

// --- M7：難度 API ---

void ai_set_difficulty(AIDifficulty d)
{
    if (d < 0 || d >= AI_DIFF_COUNT) d = AI_DIFF_NORMAL;
    difficulty = d;
    thinkTimer = AI_PROFILES[d].firstDelay;   // 重設倒計時，新難度立即生效
}

AIDifficulty ai_get_difficulty(void)
{
    return difficulty;
}

float ai_elixir_mult(void)
{
    return profile()->elixirMult;
}

const char *ai_difficulty_name(AIDifficulty d)
{
    if (d < 0 || d >= AI_DIFF_COUNT) return "NORMAL";
    static const char *names[AI_DIFF_COUNT] = { "EASY", "NORMAL", "HARD" };
    return names[d];
}

// --- 小工具 ---

static float dist2(float ax, float ay, float bx, float by)
{
    float dx = ax - bx, dy = ay - by;
    return dx * dx + dy * dy;
}

// 最近的存活 AI 塔（side 1）；回傳索引並輸出中心座標，無塔回傳 -1
static int nearest_ai_tower(const GameState *g, float x, float y, float *tx, float *ty)
{
    int best = -1;
    float bestD2 = 1e30f;
    for (int i = 0; i < TOWERS_PER_SIDE; i++) {
        if (g->enemy.tower[i].destroyed) continue;
        float cx, cy;
        arena_tower_center(1, i, &cx, &cy);
        float d2 = dist2(x, y, cx, cy);
        if (d2 < bestD2) {
            bestD2 = d2; best = i;
            if (tx) *tx = cx;
            if (ty) *ty = cy;
        }
    }
    return best;
}

// 找最危險的玩家小兵（距離 AI 塔最近／已入侵半場）。
// 回傳索引；無威脅回傳 -1。輸出該小兵座標。
static int find_threat(const GameState *g, float *threatX, float *threatY)
{
    int best = -1;
    float bestScore = 1e30f;

    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *u = &g->units[i];
        if (!u->alive || u->team != TEAM_PLAYER) continue;

        float tx, ty;
        int tower = nearest_ai_tower(g, u->x, u->y, &tx, &ty);
        if (tower < 0) continue;   // AI 無塔（遊戲已結束）
        float d = sqrtf(dist2(u->x, u->y, tx, ty));

        // 威脅條件：已過河（入侵 AI 半場）或距塔足夠近
        bool onAiHalf = (u->y < RIVER_Y + RIVER_H);
        bool nearTower = (d < profile()->threatRangeTiles * TILE_PX);
        if (!onAiHalf && !nearTower) continue;

        // 危險分數：距離塔（越小越危險）；已過河加分
        float score = d;
        if (onAiHalf) score -= 2.0f * TILE_PX;

        if (score < bestScore) {
            bestScore = score;
            best = i;
            if (threatX) *threatX = u->x;
            if (threatY) *threatY = u->y;
        }
    }
    return best;
}

// --- 威脅集群 ---

// 集群資訊：以主要威脅為中心，聚合附近「同樣構成威脅」的玩家小兵。
// 用途：玩家多隻一起推時，AI 不再一次只防一隻——
//   count／totalHp → 判斷集群厚度（偏好坦克防守卡）
//   cx／cy         → 集群重心（決定防守路線）
//   hasFlying      → 含飛行單位（必須選對空卡）
typedef struct {
    int   count;      // 集群單位數
    float totalHp;    // 總血量
    float cx, cy;     // 集群重心
    bool  hasFlying;  // 是否含飛行單位
} ThreatCluster;

// 集群半徑（格）：距主要威脅單位在此範圍內的威脅小兵視為同一波推進
#define THREAT_CLUSTER_RADIUS_TILES 3.0f

// 以主要威脅單位（mainIdx）為中心收集威脅集群。
// 成員條件：玩家方、存活、本身也是威脅（已過河或近塔）、且在集群半徑內。
static ThreatCluster gather_threat_cluster(const GameState *g, int mainIdx)
{
    ThreatCluster c = { 0, 0.0f, 0.0f, 0.0f, false };
    const Unit *main = &g->units[mainIdx];
    float r2 = THREAT_CLUSTER_RADIUS_TILES * TILE_PX * THREAT_CLUSTER_RADIUS_TILES * TILE_PX;

    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *u = &g->units[i];
        if (!u->alive || u->team != TEAM_PLAYER) continue;
        if (dist2(u->x, u->y, main->x, main->y) > r2) continue;

        // 成員本身也要是威脅（避免把玩家半場深處的單位算進來）
        float tx, ty;
        int tower = nearest_ai_tower(g, u->x, u->y, &tx, &ty);
        if (tower < 0) continue;
        float d = sqrtf(dist2(u->x, u->y, tx, ty));
        bool onAiHalf = (u->y < RIVER_Y + RIVER_H);
        bool nearTower = (d < profile()->threatRangeTiles * TILE_PX);
        if (!onAiHalf && !nearTower) continue;

        c.count++;
        c.totalHp += u->hp;
        c.cx += u->x;
        c.cy += u->y;
        if (u->flying) c.hasFlying = true;
    }
    if (c.count > 0) {
        c.cx /= (float)c.count;
        c.cy /= (float)c.count;
    }
    return c;
}

// --- 法術評估 ---

// 法術預判：以 flight 秒外推小兵位置。
// 假設小兵以目前速度向量直線移動，並夾在戰場內（避免預測到界外）。
// 回傳預測位置寫入 *ox, *oy。
static void predict_unit_pos(const Unit *u, float flight, float *ox, float *oy)
{
    float px = u->x + u->vx * flight;
    float py = u->y + u->vy * flight;

    // 夾在戰場內（預留半徑，與部署夾邊一致）
    float minX = ARENA_X + u->radius, maxX = ARENA_X + ARENA_W - u->radius;
    float minY = ARENA_Y + u->radius, maxY = ARENA_Y + ARENA_H - u->radius;
    if (px < minX) px = minX; else if (px > maxX) px = maxX;
    if (py < minY) py = minY; else if (py > maxY) py = maxY;

    *ox = px;
    *oy = py;
}

// 統計 (x,y) 半徑 radius 內、可被法術傷到的玩家小兵數量與總血量。
// 使用 flight 秒「預測位置」評估（法術落地時小兵實際所在位置）。
// groundOnly：火球不能打飛行 → 只算地面。
static void count_player_units(const GameState *g, float x, float y, float radius,
                               float flight, bool groundOnly,
                               int *count, float *totalHp)
{
    *count = 0;
    *totalHp = 0.0f;
    float r2 = radius * radius;
    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *u = &g->units[i];
        if (!u->alive || u->team != TEAM_PLAYER) continue;
        if (groundOnly && u->flying) continue;

        float px, py;
        predict_unit_pos(u, flight, &px, &py);
        if (dist2(x, y, px, py) <= r2) {
            (*count)++;
            *totalHp += u->hp;
        }
    }
}

// 嘗試施放法術：評估每張付得起的法術，找最佳集群位置。
// 回傳 true 表示已施放（每個決策週期最多一張法術）。
static bool try_spells(GameState *g)
{
    for (int slot = 0; slot < HAND_SIZE; slot++) {
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        if (!def || def->category != CARD_SPELL) continue;
        if (def->spawnCard != CARD_COUNT) continue;   // 生成型法術（哥布林滾桶）不做傷害評估
        if (g->enemyElixir < (float)def->elixir) continue;

        float radius = def->spellRadius * TILE_PX;
        bool groundOnly = !def->spellAffectsAir;
        float flight = card_spell_flight(card);   // 法術落地延遲：預判以這段時間外推
        float threshold = (card == CARD_FIREBALL) ? profile()->spellHpFb
                                                  : profile()->spellHpArr;
        int minCount   = (card == CARD_FIREBALL) ? 2 : 3;

        // 以每個玩家小兵的「預測位置」為集群中心，找覆蓋最多／血量最高的位置。
        // 落點取預測位置，讓法術命中 flight 秒後小兵實際所在處。
        float bestX = 0, bestY = 0, bestHp = 0;
        int bestCount = 0;
        for (int i = 0; i < MAX_UNITS; i++) {
            const Unit *u = &g->units[i];
            if (!u->alive || u->team != TEAM_PLAYER) continue;
            if (groundOnly && u->flying) continue;

            float px, py;
            predict_unit_pos(u, flight, &px, &py);

            int count; float hp;
            count_player_units(g, px, py, radius, flight, groundOnly, &count, &hp);
            if (count > bestCount || (count == bestCount && hp > bestHp)) {
                bestCount = count;
                bestHp = hp;
                bestX = px;
                bestY = py;
            }
        }

        // 施放條件：群聚量達標，或單一高血量目標（值得法術傷害）
        bool worth = (bestCount >= minCount && bestHp >= threshold)
                  || bestHp >= threshold * 2.0f;
        if (!worth) continue;

        // 輕微隨機偏移，讓落點更自然
        float px = bestX + rnd_range(-0.3f, 0.3f) * TILE_PX;
        float py = bestY + rnd_range(-0.3f, 0.3f) * TILE_PX;
        if (game_play_card_side(g, 1, slot, px, py)) {
            return true;
        }
    }
    return false;
}

// --- 法術打塔 ---

// A1：依玩家聖水決定 AI 進攻門檻。
// 玩家低水 → 防守薄弱，門檻下調把握機會；否則照 usual 存水到 offenseElixir。
static float offense_elixir_need(const GameState *g)
{
    float need = profile()->offenseElixir;
    if (g->elixir < PUNISH_ELIXIR_THRESHOLD) {
        need = fmaxf(2.0f, need - PUNISH_ELIXIR_REDUCTION);
    }
    return need;
}

// 用「傷害法術」攻擊玩家塔（法術對塔傷害＝spellDamageTower，0 則用 spellDamage）。
// 兩種目標：
//   收頭（finishOnly=true）：塔血量 ≤ 法術對塔傷害 → 可直接擊殺拿皇冠。
//   壓血（finishOnly=false）：塔血量 ≤ 40% 上限 → 壓低受損的塔。
// 收頭優先級最高（皇冠價值 > 防守），有威脅也照丟。
// 壓血屬「閒置行為」：有威脅或聖水不足（未達進攻門檻）時不施放，避免荒廢防守與進攻。
// 塔不會移動 → 直接瞄準塔中心，不需預判。
static bool try_spells_on_tower(GameState *g, bool finishOnly)
{
    if (!finishOnly) {
        // 壓血：有威脅 → 不施放（防守優先）
        float dummyX, dummyY;
        if (find_threat(g, &dummyX, &dummyY) >= 0) return false;
        // 壓血：聖水未達進攻門檻 → 保留聖水（防守／進攻優先）
        if (g->enemyElixir < offense_elixir_need(g)) return false;
    }

    for (int slot = 0; slot < HAND_SIZE; slot++) {
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        if (!def || def->category != CARD_SPELL) continue;
        if (def->spawnCard != CARD_COUNT) continue;   // 生成型法術（哥布林滾桶）另由 try_offense_barrel 處理
        if (g->enemyElixir < (float)def->elixir) continue;

        // 法術對塔傷害（spellDamageTower；0 = 與 spellDamage 相同）
        int towerDmg = (def->spellDamageTower > 0) ? def->spellDamageTower
                                                   : def->spellDamage;
        if (towerDmg <= 0) continue;

        // 找最佳塔目標：收頭優先（2），其次壓血（1）；同級取血量最低（最接近擊殺）
        int bestTower = -1;
        int bestPriority = 0;
        float bestHp = 1e30f;
        for (int i = 0; i < TOWERS_PER_SIDE; i++) {
            if (g->player.tower[i].destroyed) continue;
            float hp = g->player.tower[i].hp;
            float maxHp = (i == TOWER_KING) ? KING_TOWER_HP : PRINCESS_TOWER_HP;

            int priority = 0;
            if (hp <= (float)towerDmg) priority = 2;                       // 可收頭
            else if (!finishOnly && hp <= maxHp * 0.40f) priority = 1;     // 可壓血
            if (priority == 0) continue;

            if (priority > bestPriority ||
                (priority == bestPriority && hp < bestHp)) {
                bestTower = i; bestPriority = priority; bestHp = hp;
            }
        }
        if (bestTower < 0) continue;

        float tx, ty;
        arena_tower_center(0, bestTower, &tx, &ty);
        if (game_play_card_side(g, 1, slot, tx, ty)) return true;
    }
    return false;
}

// --- 小兵部署 ---

// 防守選牌：集群含飛行單位 → 只能選對空卡；地面 → 依集群總血量挑坦克或 DPS。
static int pick_defense_card(const GameState *g, const ThreatCluster *c)
{
    int bestSlot = -1;
    float bestScore = -1.0f;
    bool flyingThreat = c->hasFlying;

    for (int slot = 0; slot < HAND_SIZE; slot++) {
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        // 防守：小兵＋建築皆可（加農砲/電塔可固定防守點）
        if (!def || (def->category != CARD_TROOP && def->category != CARD_BUILDING)) continue;
        if (g->enemyElixir < (float)def->elixir) continue;

        float score;
        if (flyingThreat) {
            if (!def->targetsAir) continue;             // 打不到飛行 → 跳過
            score = 100.0f + (float)def->damage * def->count;
        } else {
            // 地面：HP＋輸出；集群很厚 → 額外偏坦
            score = (float)def->hp + (float)def->damage * def->count * 0.5f;
            if (c->totalHp > 1000.0f) score += (float)def->hp * 0.5f;
        }
        if (score > bestScore) { bestScore = score; bestSlot = slot; }
    }
    return bestSlot;
}

// 進攻選牌：偏好巨人（坦克推進），其餘隨機加權，避免每張都打同一張。
static int pick_offense_card(const GameState *g)
{
    int bestSlot = -1;
    float bestScore = -1.0f;

    for (int slot = 0; slot < HAND_SIZE; slot++) {
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        if (!def || def->category != CARD_TROOP) continue;
        if (g->enemyElixir < (float)def->elixir) continue;

        float score = (float)def->hp * 0.3f + (float)def->damage * def->count;
        if (card == CARD_GIANT) score += 50.0f;         // 坦克推進加成
        score *= rnd_range(0.8f, 1.2f);                 // 隨機性
        if (score > bestScore) { bestScore = score; bestSlot = slot; }
    }
    return bestSlot;
}

// 嘗試部署小兵：有威脅 → 防守；無威脅 → 進攻。回傳 true 表示已部署。
static bool try_troops(GameState *g)
{
    float deployX, deployY;
    int bestSlot = -1;

    float tx = 0, ty = 0;
    int threat = find_threat(g, &tx, &ty);

    if (threat >= 0) {
        // --- 防守：攔截在「威脅集群→最近 AI 塔」之間 ---
        const Unit *tu = &g->units[threat];
        ThreatCluster cluster = gather_threat_cluster(g, threat);
        float towerX, towerY;
        nearest_ai_tower(g, tu->x, tu->y, &towerX, &towerY);

        if (tu->y > RIVER_Y + RIVER_H) {
            // 威脅還在玩家半場 → 部署在塔前（塔與河之間）預備抵禦
            // x 取集群重心：沿推進路線防守，而非死守塔中心
            deployX = cluster.cx;
            deployY = towerY + 2.5f * TILE_PX;
        } else {
            // 威脅已入侵 → 攔截點：主要威脅（前鋒）往塔方向 35% 處
            deployX = tu->x + (towerX - tu->x) * 0.35f;
            deployY = tu->y + (towerY - tu->y) * 0.35f;
        }
        bestSlot = pick_defense_card(g, &cluster);
    } else {
        // --- 進攻：無威脅 → 橋頭集結，優先攻玩家公主塔較弱的那一路 ---
        // A1：玩家低水 → 門檻下調把握進攻機會
        if (g->enemyElixir < offense_elixir_need(g)) return false;   // 存聖水

        float lhp = g->player.tower[TOWER_PRINCESS_L].destroyed ? 0.0f
                                                          : g->player.tower[TOWER_PRINCESS_L].hp;
        float rhp = g->player.tower[TOWER_PRINCESS_R].destroyed ? 0.0f
                                                          : g->player.tower[TOWER_PRINCESS_R].hp;
        bool useLeft = (lhp <= rhp);   // 較弱一路（相同優先左）

        float bridgeX = useLeft ? (BRIDGE_L_X + BRIDGE_W * 0.5f)
                                : (BRIDGE_R_X + BRIDGE_W * 0.5f);
        deployX = bridgeX;
        deployY = RIVER_Y - 2.0f * TILE_PX;   // 橋頭（AI 半場，河上方 2 格）

        // 擴大部署區：該路玩家公主塔已拆 → 可越河 deeper 部署
        bool expanded = useLeft ? g->player.tower[TOWER_PRINCESS_L].destroyed
                                : g->player.tower[TOWER_PRINCESS_R].destroyed;
        if (expanded) {
            deployY = RIVER_Y + RIVER_H + 2.0f * TILE_PX;   // 玩家半場、河下方 2 格
        }
        bestSlot = pick_offense_card(g);
    }

    if (bestSlot < 0) return false;

    // 驗證部署位置（AI 半場／擴大區）；非法則夾回 AI 半場再試
    if (!game_can_deploy_side(g, 1, deployX, deployY)) {
        deployY = fminf(deployY, DEPLOY_ENEMY_MAX_Y - UNIT_RADIUS);
        deployY = fmaxf(deployY, ARENA_Y + UNIT_RADIUS);
        if (!game_can_deploy_side(g, 1, deployX, deployY)) return false;
    }

    return game_play_card_side(g, 1, bestSlot, deployX, deployY);
}

// 進攻生成法術：無可打的小兵時，把哥布林滾桶丟向玩家最弱的塔。
// 回傳 true 表示已施放。
static bool try_offense_barrel(GameState *g)
{
    if (g->enemyElixir < offense_elixir_need(g)) return false;   // 與進攻一致：存聖水

    // 找玩家最弱的存活塔（公主塔優先：血量最低者）
    int best = -1;
    float bestHp = 1e30f;
    for (int i = 0; i < TOWERS_PER_SIDE; i++) {
        if (g->player.tower[i].destroyed) continue;
        if (g->player.tower[i].hp < bestHp) {
            bestHp = g->player.tower[i].hp;
            best = i;
        }
    }
    if (best < 0) return false;

    float tx, ty;
    arena_tower_center(0, best, &tx, &ty);

    for (int slot = 0; slot < HAND_SIZE; slot++) {
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        if (!def || def->category != CARD_SPELL) continue;
        if (def->spawnCard == CARD_COUNT) continue;   // 只認生成型法術（哥布林滾桶）
        if (g->enemyElixir < (float)def->elixir) continue;
        if (game_play_card_side(g, 1, slot, tx, ty)) return true;
    }
    return false;
}

// --- 主決策迴圈 ---

// M7：Easy 失誤——以一定機率「 randomly」打出一張付得起的牌（位置也隨機），
// 代表分心／判斷失誤。Normal／Hard 機率為 0，不受影響。
static bool try_mistake(GameState *g)
{
    const AiProfile *p = profile();
    if (p->mistakeChance <= 0.0f) return false;
    if (rnd01() >= p->mistakeChance) return false;

    // 隨機順序掃描手牌，挑第一張付得起的
    int order[HAND_SIZE];
    for (int i = 0; i < HAND_SIZE; i++) order[i] = i;
    for (int i = HAND_SIZE - 1; i > 0; i--) {          // Fisher-Yates
        int j = (int)(rnd01() * (float)(i + 1));
        if (j > i) j = i;
        int t = order[i]; order[i] = order[j]; order[j] = t;
    }

    for (int k = 0; k < HAND_SIZE; k++) {
        int slot = order[k];
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        if (!def || g->enemyElixir < (float)def->elixir) continue;

        // 隨機落點：法術全場；小兵限 AI 半場
        float px = rnd_range(ARENA_X + 24.0f, ARENA_X + ARENA_W - 24.0f);
        float py = (def->category == CARD_SPELL)
                 ? rnd_range(ARENA_Y + 24.0f, ARENA_Y + ARENA_H - 24.0f)
                 : rnd_range(ARENA_Y + 24.0f, DEPLOY_ENEMY_MAX_Y - 12.0f);

        if (game_play_card_side(g, 1, slot, px, py)) return true;
    }
    return false;
}

void ai_update(GameState *g, float dt)
{
    if (!g || g->phase != PHASE_PLAYING) return;

    thinkTimer -= dt;
    if (thinkTimer > 0.0f) return;

    // 重設倒計時（隨機間隔，避免節奏死板；範圍依難度）
    const AiProfile *p = profile();
    thinkTimer = rnd_range(p->thinkMin, p->thinkMax);

    // 決策順序：Easy 失誤（分心）→ 法術收頭 → 法術防守 → 小兵 → 法術壓血 → 進攻生成法術
    if (try_mistake(g)) return;
    if (try_spells_on_tower(g, true)) return;    // 收頭：皇冠價值最高，優先於一切
    if (try_spells(g)) return;
    if (try_troops(g)) return;
    if (try_spells_on_tower(g, false)) return;   // 壓血：僅在 AI 閒置（無法防守／進攻）時
    try_offense_barrel(g);
}
