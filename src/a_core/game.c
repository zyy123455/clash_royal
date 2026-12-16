// ============================================================
// game.c — 遊戲核心邏輯實作
// ============================================================
#include "game.h"
#include "arena.h"
#include "ai.h"
#include "audio.h"

#define MATCH_TIME      180.0f   // 全場 3 分鐘
#define OVERTIME_TIME   120.0f   // 加時賽 2 分鐘（第4、5分鐘）
// 1x 倍率：真實皇室戰爭為「1 滴／2.8 秒」＝ 1/2.8 ≈ 0.357/秒
#define ELIXIR_BASE_RATE (1.0f / 2.8f)

void game_init_with_deck(GameState *g, const CardType *playerDeck)
{
    g->elixir = 5.0f;            // 開場 5 滴圣水
    g->enemyElixir = 5.0f;       // 敵方開場同樣 5 滴
    g->elixirMultiplier = 1.0f;
    g->timeLeft = MATCH_TIME;
    g->overtime = false;
    g->phase = PHASE_PLAYING;
    g->winnerSide = -1;
    g->endReason = END_NONE;
    g->lastEnemyCard = CARD_COUNT;
    g->lastEnemyTimer = 0.0f;
    g->playerCardsPlayed = 0;   // M8b：統計計數清零

    // M5a：玩家牌組可自選（NULL = 預設 8 張）；敵方牌組隨機
    if (playerDeck != NULL)
        deck_init_custom(&g->playerDeck, playerDeck);
    else
        deck_init(&g->playerDeck);
    deck_init_random(&g->enemyDeck);

    tower_side_init(&g->player, PRINCESS_TOWER_HP, KING_TOWER_HP);
    tower_side_init(&g->enemy,  PRINCESS_TOWER_HP, KING_TOWER_HP);

    units_init(g->units);
    ai_init();

    // M6c：清空 FX 事件池
    for (int i = 0; i < FX_MAX; i++) g->fx[i].active = false;

    // 清空待生效法術池
    for (int i = 0; i < PENDING_SPELL_MAX; i++) g->pendingSpells[i].active = false;
}

void game_init(GameState *g)
{
    game_init_with_deck(g, NULL);
}

// Tiebreaker 用：取得某側「存活塔中最低血量」。無存活塔回傳極大值。
static float lowest_tower_hp(const TowerSide *s)
{
    float best = 1e30f;
    for (int i = 0; i < TOWERS_PER_SIDE; i++) {
        if (s->tower[i].destroyed) continue;
        if (s->tower[i].hp < best) best = s->tower[i].hp;
    }
    return best;
}

void game_update(GameState *g, float dt)
{
    if (g->phase != PHASE_PLAYING) return;

    // --- 敵方出牌特效倒計時 ---
    if (g->lastEnemyTimer > 0.0f) g->lastEnemyTimer -= dt;

    // --- M6c：攻擊 FX 老化 ---
    for (int i = 0; i < FX_MAX; i++) {
        FxEvent *f = &g->fx[i];
        if (!f->active) continue;
        f->t += dt;
        if (f->t >= f->life) f->active = false;
    }

    // --- 計時 ---
    g->timeLeft -= dt;
    if (g->timeLeft <= 0.0f) {
        g->timeLeft = 0.0f;

        // 平手且還沒加時 → 進入加時 2 分鐘（第4、5分鐘）
        if (!g->overtime && g->player.crowns == g->enemy.crowns) {
            g->overtime = true;
            g->timeLeft = OVERTIME_TIME;
            return;
        }

        // 時間到（或加時結束）：皇冠多者勝
        if (g->player.crowns > g->enemy.crowns) {
            g->phase = PHASE_WIN;  g->winnerSide = 0;
            g->endReason = END_CROWNS;
            audio_play_sfx(SFX_WIN);  // M4b: 勝利音效
        } else if (g->enemy.crowns > g->player.crowns) {
            g->phase = PHASE_LOSE; g->winnerSide = 1;
            g->endReason = END_CROWNS;
            audio_play_sfx(SFX_LOSE);  // M4b: 失敗音效
        } else {
            // 皇冠平手（只在加時結束仍平手時到達）→ Tiebreaker：
            // 比雙方「存活塔最低血量」，最低者輸；完全相同才平手。
            float pMin = lowest_tower_hp(&g->player);
            float eMin = lowest_tower_hp(&g->enemy);
            if (pMin < eMin) {
                // 玩家最低血塔較低 → 玩家輸
                g->phase = PHASE_LOSE; g->winnerSide = 1;
                g->endReason = END_TIEBREAKER;
                audio_play_sfx(SFX_LOSE);  // M4b: 失敗音效
            } else if (eMin < pMin) {
                // 敵方最低血塔較低 → 敵方輸
                g->phase = PHASE_WIN;  g->winnerSide = 0;
                g->endReason = END_TIEBREAKER;
                audio_play_sfx(SFX_WIN);  // M4b: 勝利音效
            } else {
                g->phase = PHASE_DRAW; g->winnerSide = -1;
                g->endReason = END_DRAW;
            }
        }
        return;
    }

    // --- 圣水倍率（依階段＋剩餘時間）---
    //   對戰：第1、2分鐘 = 1x；第3分鐘（最後60秒）= 2x
    //   加時：第4分鐘（前60秒）= 2x；第5分鐘（後60秒）= 3x
    float mult;
    if (!g->overtime) {
        mult = (g->timeLeft <= 60.0f) ? 2.0f : 1.0f;
    } else {
        mult = (g->timeLeft <= 60.0f) ? 3.0f : 2.0f;
    }
    g->elixirMultiplier = mult;

    // --- 圣水回復（雙方各自回復；M7：敵方另乘難度倍率，Easy/Normal=1.0、Hard=1.15）---
    g->elixir += ELIXIR_BASE_RATE * mult * dt;
    if (g->elixir > ELIXIR_MAX) g->elixir = ELIXIR_MAX;
    g->enemyElixir += ELIXIR_BASE_RATE * mult * ai_elixir_mult() * dt;
    if (g->enemyElixir > ELIXIR_MAX) g->enemyElixir = ELIXIR_MAX;

    // --- 待生效法術：飛行時間到 → 落地結算（傷害／生成／勝負檢查）---
    game_update_spells(g, dt);

    // --- 小兵更新（移動、索敵、攻擊、塔反擊、勝負檢查）---
    units_update(g->units, g, dt);

    // --- 敵方 AI（索敵、決策、出牌）---
    ai_update(g, dt);
}

// M6c：推入攻擊 FX 事件（找空位；已滿則覆寫剩餘時間最短的）
void fx_push(GameState *g, FxKind kind, int team,
             float x0, float y0, float x1, float y1, float life)
{
    FxEvent *slot = NULL;
    for (int i = 0; i < FX_MAX; i++) {
        if (!g->fx[i].active) { slot = &g->fx[i]; break; }
    }
    if (slot == NULL) {   // 全滿 → 挑剩餘時間最短的覆寫
        float bestRemain = -1.0f;
        for (int i = 0; i < FX_MAX; i++) {
            float remain = g->fx[i].life - g->fx[i].t;
            if (bestRemain < 0.0f || remain < bestRemain) {
                bestRemain = remain;
                slot = &g->fx[i];
            }
        }
    }
    slot->active = true;
    slot->kind   = kind;
    slot->team   = team;
    slot->x0 = x0; slot->y0 = y0;
    slot->x1 = x1; slot->y1 = y1;
    slot->t  = 0.0f;
    slot->life = life;
}

bool game_play_card(GameState *g, int handSlot, float x, float y)
{
    return game_play_card_side(g, 0, handSlot, x, y);
}

// 法術落地結算：對範圍內的「對側塔」＋「對側小兵」造成傷害、
// 落地生成小兵（哥布林滾桶），並檢查勝負。
// Zap（flight=0）出牌瞬間立即呼叫；其他法術由 game_update_spells
// 在飛行時間到達時呼叫。
static void apply_spell_impact(GameState *g, CardType card, int side, float x, float y)
{
    const CardDef *def = card_get(card);
    if (def == NULL) return;

    TowerSide *mine = (side == 0) ? &g->player : &g->enemy;
    TowerSide *foe  = (side == 0) ? &g->enemy  : &g->player;
    UnitTeam  team  = (side == 0) ? TEAM_PLAYER : TEAM_ENEMY;

    float radius = def->spellRadius * TILE_PX;
    float r2 = radius * radius;

    // 塔傷害（spellDamageTower；0 = 與 spellDamage 相同）
    int towerDmg = (def->spellDamageTower > 0) ? def->spellDamageTower
                                               : def->spellDamage;

    // 塔
    for (int i = 0; i < TOWERS_PER_SIDE; i++) {
        float tx, ty;
        arena_tower_center(1 - side, i, &tx, &ty);   // 對側的塔
        float dx = x - tx, dy = y - ty;
        if (dx * dx + dy * dy <= r2) {
            tower_apply_damage(foe, i, (float)towerDmg, mine);
        }
    }

    // 小兵（對側、範圍內；遵守對空限制）
    for (int i = 0; i < MAX_UNITS; i++) {
        Unit *u = &g->units[i];
        if (!u->alive) continue;
        if (u->team == team) continue;                    // 不打自己側
        if (u->flying && !def->spellAffectsAir) continue; // 對空限制
        float dx = x - u->x, dy = y - u->y;
        if (dx * dx + dy * dy <= r2) {
            u->hp -= (float)def->spellDamage;
            if (u->hp <= 0.0f) {
                units_kill(u, g->units, g);   // 氣球死亡爆裂可連鎖
            } else if (def->stunDuration > 0.0f) {
                u->stunTimer = def->stunDuration;   // M5a：Zap 眩暈
            }
        }
    }

    // 哥布林滾桶：落地生成小兵（對 casting 側）
    if (def->spawnCard != CARD_COUNT) {
        units_spawn_ex(g->units, def->spawnCard, team, x, y, def->spawnCount);
    }

    game_check_end(g);
}

// 待生效法術更新：飛行時間到的法術落地結算。
// 遊戲已結束時清空所有待生效法術（不再結算）。
void game_update_spells(GameState *g, float dt)
{
    if (g->phase != PHASE_PLAYING) {
        for (int i = 0; i < PENDING_SPELL_MAX; i++)
            g->pendingSpells[i].active = false;
        return;
    }

    for (int i = 0; i < PENDING_SPELL_MAX; i++) {
        PendingSpell *ps = &g->pendingSpells[i];
        if (!ps->active) continue;
        ps->t += dt;
        if (ps->t < ps->flight) continue;
        ps->active = false;
        apply_spell_impact(g, ps->card, ps->side, ps->x, ps->y);
        if (g->phase != PHASE_PLAYING) {
            // 落地瞬間拆掉國王塔 → 遊戲結束，捨棄其餘飛行中法術
            for (int j = 0; j < PENDING_SPELL_MAX; j++)
                g->pendingSpells[j].active = false;
            return;
        }
    }
}

bool game_play_card_side(GameState *g, int side, int handSlot, float x, float y)
{
    if (g->phase != PHASE_PLAYING) return false;
    if (side != 0 && side != 1) return false;

    Deck       *deck  = (side == 0) ? &g->playerDeck : &g->enemyDeck;
    float      *elix  = (side == 0) ? &g->elixir     : &g->enemyElixir;
    UnitTeam    team  = (side == 0) ? TEAM_PLAYER    : TEAM_ENEMY;

    CardType card = deck_get(deck, handSlot);
    if (card == CARD_COUNT) return false;

    const CardDef *def = card_get(card);
    if (def == NULL) return false;

    // 圣水不足
    if (*elix < def->elixir) return false;

    // 部署位置：
    //   法術 → 可丟全場任何地方（皇室戰爭規則）
    //   小兵 → 只能放自己半場（摧毀對側公主塔後可擴大）
    if (def->category == CARD_SPELL) {
        if (!arena_in_bounds(x, y)) return false;
    } else {
        if (!game_can_deploy_side(g, side, x, y)) return false;
    }

    // 扣圣水、循環補牌
    *elix -= def->elixir;
    deck_play(deck, handSlot);

    // M8b：統計玩家出牌數
    if (side == 0) g->playerCardsPlayed++;

    if (def->category == CARD_SPELL) {
        // --- 法術：飛行時間後落地才生效（Zap 除外＝立即）---
        float flight = card_spell_flight(card);
        if (flight <= 0.0f) {
            apply_spell_impact(g, card, side, x, y);   // Zap：立即生效
        } else {
            // 註冊待生效法術：flight 秒後由 game_update_spells 落地結算
            for (int i = 0; i < PENDING_SPELL_MAX; i++) {
                if (g->pendingSpells[i].active) continue;
                PendingSpell *ps = &g->pendingSpells[i];
                ps->active = true;
                ps->card   = card;
                ps->side   = side;
                ps->x = x;  ps->y = y;
                ps->t = 0.0f;
                ps->flight = flight;
                break;
            }
        }
    } else {
        // --- 小兵卡：生成單位（此側）---
        units_spawn(g->units, card, team, x, y);
    }

    // 敵方出牌 → 記錄供 UI 顯示（位置＋卡牌＋特效時間）
    if (side == 1) {
        g->lastEnemyCard = card;
        g->lastEnemyX = x;
        g->lastEnemyY = y;
        g->lastEnemyTimer = 1.2f;
    }

    return true;
}

CardType game_get_hand_card(const GameState *g, int handSlot)
{
    return deck_get(&g->playerDeck, handSlot);
}

CardType game_get_next_card(const GameState *g)
{
    return deck_get_next(&g->playerDeck);
}

bool game_can_deploy(const GameState *g, float x, float y)
{
    return game_can_deploy_side(g, 0, x, y);
}

bool game_can_deploy_side(const GameState *g, int side, float x, float y)
{
    if (!arena_in_bounds(x, y)) return false;

    float midX = ARENA_X + ARENA_W / 2.0f;

    if (side == 0) {
        // 玩家：自己半場（河流以下）
        if (y >= DEPLOY_MIN_Y) return true;

        // 擴大：摧毀敵方公主塔 → 該側敵方半場（河流以上）可部署
        // 但不可貼著敵方國王塔（符合皇室戰爭：國王塔近身禁放）
        if (y < RIVER_Y) {
            if (arena_near_king(1, x, y)) return false;
            if (g->enemy.tower[TOWER_PRINCESS_L].destroyed && x < midX) return true;
            if (g->enemy.tower[TOWER_PRINCESS_R].destroyed && x >= midX) return true;
        }
        return false;
    } else {
        // 敵方（AI）：自己半場（河流以上）
        if (y <= DEPLOY_ENEMY_MAX_Y) return true;

        // 擴大：摧毀我方公主塔 → 該側我方半場（河流以下）可部署
        // 但不可貼著我方國王塔（對稱規則）
        if (y > RIVER_Y + RIVER_H) {
            if (arena_near_king(0, x, y)) return false;
            if (g->player.tower[TOWER_PRINCESS_L].destroyed && x < midX) return true;
            if (g->player.tower[TOWER_PRINCESS_R].destroyed && x >= midX) return true;
        }
        return false;
    }
}

void game_check_end(GameState *g)
{
    if (g->phase != PHASE_PLAYING) return;

    // 國王塔被拆 → 直接勝利／落敗
    if (tower_king_destroyed(&g->enemy)) {
        g->phase = PHASE_WIN;  g->winnerSide = 0;
        g->endReason = END_KING_TOWER;
        audio_play_sfx(SFX_WIN);  // M4b: 勝利音效
        return;
    }
    if (tower_king_destroyed(&g->player)) {
        g->phase = PHASE_LOSE; g->winnerSide = 1;
        g->endReason = END_KING_TOWER;
        audio_play_sfx(SFX_LOSE);  // M4b: 失敗音效
        return;
    }

    // 加時 sudden-death：第一座塔被拆（皇冠領先）即獲勝。
    // 若雙方同幀各拆一座 → 皇冠仍相等 → 加時繼續（符合皇室戰爭）。
    if (g->overtime) {
        if (g->player.crowns > g->enemy.crowns) {
            g->phase = PHASE_WIN;  g->winnerSide = 0;
            g->endReason = END_CROWNS;
            audio_play_sfx(SFX_WIN);  // M4b: 勝利音效
            return;
        }
        if (g->enemy.crowns > g->player.crowns) {
            g->phase = PHASE_LOSE; g->winnerSide = 1;
            g->endReason = END_CROWNS;
            audio_play_sfx(SFX_LOSE);  // M4b: 失敗音效
            return;
        }
    }
}
