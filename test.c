// ============================================================
// test.c — _headless 邏輯迴歸測試（M0~M8：含存檔模組）
// 編譯：gcc -std=c99 -Wall -Isrc -Ilib\raylib\include test.c src\*.c ...
// 音訊未初始化 → audio_play_sfx 自動跳過，可安全 headless 執行
// ============================================================
#include <stdio.h>
#include <stdlib.h>   // M5a: srand()（隨機牌組測試固定種子）
#include <string.h>   // M7: strcmp()（難度名稱測試）
#include <math.h>
#include "game.h"
#include "arena.h"
#include "towers.h"
#include "units.h"
#include "cards.h"
#include "deck.h"
#include "ai.h"
#include "save.h"

static int g_pass = 0, g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("  FAIL: %s  (line %d)\n", msg, __LINE__); } \
} while (0)

// 產生一個乾淨的遊戲狀態
static void fresh_game(GameState *g)
{
    ai_seed_fixed();          // 鎖定 AI 種子 → headless 測試可重現
    units_set_deploy_delay(false);  // 邏輯測試：小兵立即行動（部署延遲另有專測）
    game_init(g);
}

// --- 1. 初始化狀態 ---
static void test_init(void)
{
    printf("[test_init]\n");
    GameState g;
    fresh_game(&g);
    CHECK(g.elixir == 5.0f, "start elixir = 5");
    CHECK(g.enemyElixir == 5.0f, "enemy start elixir = 5");
    CHECK(g.timeLeft == 180.0f, "match time = 180s");
    CHECK(g.phase == PHASE_PLAYING, "phase = playing");
    CHECK(!g.overtime, "not overtime");
    CHECK(g.player.tower[TOWER_KING].hp == KING_TOWER_HP, "king tower hp");
    CHECK(g.enemy.tower[TOWER_PRINCESS_L].hp == PRINCESS_TOWER_HP, "princess tower hp");
    int alive = 0;
    for (int i = 0; i < MAX_UNITS; i++) if (g.units[i].alive) alive++;
    CHECK(alive == 0, "no units at start");
}

// --- 2. 牌組：8 張不重複、手牌 4 張 ---
static void test_deck(void)
{
    printf("[test_deck]\n");
    GameState g;
    fresh_game(&g);
    for (int i = 0; i < DECK_SIZE; i++)
        for (int j = i + 1; j < DECK_SIZE; j++)
            CHECK(g.playerDeck.deck[i] != g.playerDeck.deck[j], "deck cards unique");
    for (int i = 0; i < HAND_SIZE; i++)
        for (int j = i + 1; j < HAND_SIZE; j++)
            CHECK(g.playerDeck.hand[i] != g.playerDeck.hand[j], "hand cards unique");
    // 手牌都來自牌組
    for (int i = 0; i < HAND_SIZE; i++) {
        bool found = false;
        for (int k = 0; k < DECK_SIZE; k++)
            if (g.playerDeck.hand[i] == g.playerDeck.deck[k]) found = true;
        CHECK(found, "hand card from deck");
    }
}

// --- 3. 聖水回復與倍率 ---
static void test_elixir(void)
{
    printf("[test_elixir]\n");
    GameState g;
    fresh_game(&g);
    game_update(&g, 1.0f);
    // 真實皇室戰爭速率：1x = 1 滴／2.8 秒 ≈ 0.357/秒
    CHECK(fabsf(g.elixir - (5.0f + 1.0f / 2.8f)) < 0.01f, "elixir +1/2.8s at 1x");
    CHECK(g.elixirMultiplier == 1.0f, "multiplier 1x early");

    g.timeLeft = 59.0f;   // 最後 60 秒 → 2x
    game_update(&g, 1.0f);
    CHECK(g.elixirMultiplier == 2.0f, "multiplier 2x in last minute");
    CHECK(fabsf(g.elixir - (5.0f + 1.0f / 2.8f + 2.0f / 2.8f)) < 0.01f, "elixir +2/2.8s at 2x");

    // 上限 10
    g.elixir = 9.9f;
    game_update(&g, 1.0f);
    CHECK(g.elixir == ELIXIR_MAX, "elixir capped at 10");
}

// --- 4. 出牌：扣聖水、循環補牌 ---
static void test_play_card(void)
{
    printf("[test_play_card]\n");
    GameState g;
    fresh_game(&g);
    g.elixir = 10.0f;
    CardType played = deck_get(&g.playerDeck, 0);
    int cost = card_get(played)->elixir;
    bool ok = game_play_card(&g, 0, 640.0f, 430.0f);
    CHECK(ok, "play card succeeds");
    CHECK(fabsf(g.elixir - (10.0f - cost)) < 0.01f, "elixir deducted");
    CHECK(deck_get(&g.playerDeck, 0) != played, "hand slot recycled");

    // 聖水不足 → 失敗
    g.elixir = 0.0f;
    CardType c2 = deck_get(&g.playerDeck, 1);
    bool ok2 = game_play_card(&g, 1, 640.0f, 430.0f);
    CHECK(!ok2, "insufficient elixir fails");
    CHECK(deck_get(&g.playerDeck, 1) == c2, "failed play keeps hand");
}

// --- 5. 部署區域 ---
static void test_deploy_zone(void)
{
    printf("[test_deploy_zone]\n");
    GameState g;
    fresh_game(&g);
    g.elixir = 10.0f;
    // 找一張小兵卡
    int slot = -1;
    for (int i = 0; i < HAND_SIZE; i++)
        if (card_get(deck_get(&g.playerDeck, i))->category == CARD_TROOP) { slot = i; break; }
    CHECK(slot >= 0, "have a troop card in hand");

    CHECK(!game_play_card(&g, slot, 640.0f, 150.0f), "cannot deploy on enemy half");
    CHECK(game_play_card(&g, slot, 640.0f, 430.0f), "can deploy on own half");

    // 摧毀敵方左公主塔 → 該側敵方半場可部署
    g.elixir = 10.0f;
    tower_apply_damage(&g.enemy, TOWER_PRINCESS_L, 99999.0f, &g.player);
    CHECK(game_can_deploy(&g, 560.0f, 150.0f), "deploy expands after tower down (left)");
    CHECK(!game_can_deploy(&g, 700.0f, 150.0f), "right side still locked");
}

// --- 5b. 國王塔禁放區（符合皇室戰爭：兩塔倒了也不能貼著國王塔放）---
static void test_king_no_deploy(void)
{
    printf("[test_king_no_deploy]\n");
    GameState g;
    fresh_game(&g);
    g.elixir = 10.0f;

    // 摧毀 BOTH 敵方公主塔 → 整個敵方半場擴張，但國王塔近身仍禁放
    tower_apply_damage(&g.enemy, TOWER_PRINCESS_L, 99999.0f, &g.player);
    tower_apply_damage(&g.enemy, TOWER_PRINCESS_R, 99999.0f, &g.player);

    // 敵方國王塔中心 = (640, 80)，禁放半徑 = 48px
    CHECK(!game_can_deploy(&g, 640.0f,  80.0f), "blocked: on enemy king tower");
    CHECK(!game_can_deploy(&g, 640.0f, 110.0f), "blocked: within king no-deploy radius (below)");
    CHECK(!game_can_deploy(&g, 600.0f,  80.0f), "blocked: within king no-deploy radius (left)");
    CHECK(!game_can_deploy(&g, 680.0f,  80.0f), "blocked: within king no-deploy radius (right)");

    // 半徑外（距離 > 48px）→ 敵方半場可部署
    CHECK(game_can_deploy(&g, 640.0f, 160.0f), "allowed: outside king no-deploy radius");
    CHECK(game_can_deploy(&g, 560.0f,  80.0f), "allowed: left of king, outside radius");

    // 對稱：AI 摧毀我方公主塔後，也不能貼著我方國王塔
    GameState g2;
    fresh_game(&g2);
    g2.elixir = 10.0f;
    tower_apply_damage(&g2.player, TOWER_PRINCESS_L, 99999.0f, &g2.enemy);
    tower_apply_damage(&g2.player, TOWER_PRINCESS_R, 99999.0f, &g2.enemy);
    // 我方國王塔中心 = (640, 512)
    CHECK(!game_can_deploy_side(&g2, 1, 640.0f, 512.0f), "AI blocked: on player king tower");
    CHECK(!game_can_deploy_side(&g2, 1, 640.0f, 480.0f), "AI blocked: within player king radius");
    CHECK(game_can_deploy_side(&g2, 1, 640.0f, 440.0f), "AI allowed: outside player king radius");
}

// --- 6. 法術：全場可丟、打塔、對空限制 ---
static void test_spells(void)
{
    printf("[test_spells]\n");
    GameState g;
    fresh_game(&g);
    g.elixir = 10.0f;
    // 手牌換成火球
    g.playerDeck.hand[0] = CARD_FIREBALL;
    float tx, ty;
    arena_tower_center(1, TOWER_PRINCESS_L, &tx, &ty);   // 敵左塔 (568,144)
    bool ok = game_play_card(&g, 0, tx, ty);
    CHECK(ok, "fireball anywhere in bounds");
    CHECK(g.enemy.tower[TOWER_PRINCESS_L].hp == PRINCESS_TOWER_HP,
          "fireball damage delayed (pending spell, not instant)");
    game_update_spells(&g, 1.0f);   // 落地結算
    CHECK(g.enemy.tower[TOWER_PRINCESS_L].hp == PRINCESS_TOWER_HP - 207.0f,
          "fireball damages tower 207 (spellDamageTower)");

    // 火球不打飛行、箭雨打飛行（幼龍＝新卡池唯一便宜飛行單位，1152hp）
    GameState g2;
    fresh_game(&g2);
    g2.elixir = 10.0f;
    units_spawn(g2.units, CARD_BABY_DRAGON, TEAM_ENEMY, 640.0f, 150.0f);
    g2.playerDeck.hand[0] = CARD_FIREBALL;
    game_play_card(&g2, 0, 640.0f, 150.0f);
    game_update_spells(&g2, 1.0f);   // 落地結算
    int aliveAfterFireball = 0;
    for (int i = 0; i < MAX_UNITS; i++) if (g2.units[i].alive) aliveAfterFireball++;
    CHECK(aliveAfterFireball == 1 && g2.units[0].hp == 1152.0f,
          "fireball does NOT hit air");

    GameState g3;
    fresh_game(&g3);
    g3.elixir = 10.0f;
    units_spawn(g3.units, CARD_BABY_DRAGON, TEAM_ENEMY, 640.0f, 150.0f);
    g3.playerDeck.hand[0] = CARD_ARROWS;
    game_play_card(&g3, 0, 640.0f, 150.0f);
    game_update_spells(&g3, 1.1f);   // 落地結算
    int aliveAfterArrows = 0;
    for (int i = 0; i < MAX_UNITS; i++) if (g3.units[i].alive) aliveAfterArrows++;
    CHECK(aliveAfterArrows == 1 && g3.units[0].hp == 1152.0f - 122.0f,
          "arrows hit air (122 dmg)");
}

// --- 7. 生成小兵數量 ---
static void test_spawn(void)
{
    printf("[test_spawn]\n");
    GameState g;
    fresh_game(&g);
    int n = units_spawn(g.units, CARD_SKELETONS, TEAM_PLAYER, 640.0f, 430.0f);
    CHECK(n == 3, "skeletons spawn 3");
    int alive = 0;
    for (int i = 0; i < MAX_UNITS; i++) if (g.units[i].alive) alive++;
    CHECK(alive == 3, "3 alive");
    CHECK(g.units[0].hp == 81.0f, "skeleton hp 81");
}

// --- 8. 巨人只打建築 ---
static void test_giant_buildings_only(void)
{
    printf("[test_giant_buildings_only]\n");
    GameState g;
    fresh_game(&g);
    units_spawn(g.units, CARD_GIANT, TEAM_PLAYER, 640.0f, 430.0f);
    units_spawn(g.units, CARD_SKELETONS, TEAM_ENEMY, 640.0f, 400.0f);  // 很近
    units_update(g.units, &g, 0.1f);
    CHECK(g.units[0].targetType == TARGET_TOWER, "giant ignores units, targets tower");
}

// --- 9. 地面單位走橋 ---
static void test_bridge_pathing(void)
{
    printf("[test_bridge_pathing]\n");
    GameState g;
    fresh_game(&g);
    // 騎士在 (600,430)，目標敵方塔在河對面 → 先水平靠近左橋 (x=568)
    units_spawn(g.units, CARD_KNIGHT, TEAM_PLAYER, 600.0f, 430.0f);
    float x0 = g.units[0].x;
    units_update(g.units, &g, 0.5f);
    CHECK(g.units[0].x < x0, "ground unit moves toward bridge x");
    CHECK(fabsf(g.units[0].y - 430.0f) < 0.01f, "stays on own y while aligning to bridge");
}

// --- 10. 塔反擊 ---
static void test_tower_counterattack(void)
{
    printf("[test_tower_counterattack]\n");
    GameState g;
    fresh_game(&g);
    // SKELETONS 生成 3 隻：542.4 / 568 / 593.6（y=420）
    // 塔中心 (568,448) → 最近的是中間那隻 idx 1
    units_spawn(g.units, CARD_SKELETONS, TEAM_ENEMY, 568.0f, 420.0f);
    float hp0 = g.units[1].hp;
    units_update(g.units, &g, 0.1f);
    CHECK(g.units[1].hp == hp0 - TOWER_DAMAGE, "tower shoots nearest enemy");
}

// --- 11. 國王塔啟用 ---
static void test_king_activation(void)
{
    printf("[test_king_activation]\n");
    GameState g;
    fresh_game(&g);
    CHECK(!g.enemy.tower[TOWER_KING].activated, "king inactive at start");
    tower_apply_damage(&g.enemy, TOWER_PRINCESS_L, 99999.0f, &g.player);
    CHECK(g.enemy.tower[TOWER_KING].activated, "king activates when princess falls");
    CHECK(g.player.crowns == 1, "princess tower = 1 crown");
}

// --- 12. 國王塔被拆 → 直接勝利 ---
static void test_king_destroy_win(void)
{
    printf("[test_king_destroy_win]\n");
    GameState g;
    fresh_game(&g);
    tower_apply_damage(&g.enemy, TOWER_KING, 99999.0f, &g.player);
    game_check_end(&g);
    CHECK(g.phase == PHASE_WIN, "king destroyed = win");
    CHECK(g.winnerSide == 0, "winner = player");
    CHECK(g.endReason == END_KING_TOWER, "end reason = king tower");
    CHECK(g.player.crowns == 3, "king tower = 3 crowns");
    // 結束時不能再出牌
    g.elixir = 10.0f;
    CHECK(!game_play_card(&g, 0, 640.0f, 430.0f), "input locked after end");
}

// --- 13. 時間到：皇冠多者勝 / 平手進加時 ---
static void test_time_up(void)
{
    printf("[test_time_up]\n");
    GameState g;
    fresh_game(&g);
    g.player.crowns = 1;
    g.timeLeft = 0.01f;
    game_update(&g, 0.1f);
    CHECK(g.phase == PHASE_WIN, "more crowns = win");
    CHECK(g.endReason == END_CROWNS, "end reason = crowns");

    GameState g2;
    fresh_game(&g2);
    g2.timeLeft = 0.01f;
    game_update(&g2, 0.1f);
    CHECK(g2.phase == PHASE_PLAYING, "draw at 3min = overtime, not end");
    CHECK(g2.overtime, "overtime flag set");
    CHECK(fabsf(g2.timeLeft - 120.0f) < 0.01f, "overtime = 2 minutes");
}

// ============================================================
// 規則修正測試（A 部署延遲／B 加時 sudden-death／C Tiebreaker）
// ============================================================

// --- A. 部署延遲：放卡後約 1 秒不能移動／攻擊（但可被攻擊）---
static void test_deploy_delay(void)
{
    printf("[test_deploy_delay]\n");
    GameState g;
    fresh_game(&g);
    units_set_deploy_delay(true);   // 本測試明確開啟

    // 騎士在 (600,430)：延遲結束後會朝左橋移動（x 減少）
    units_spawn(g.units, CARD_KNIGHT, TEAM_PLAYER, 600.0f, 430.0f);
    float x0 = g.units[0].x;
    CHECK(fabsf(g.units[0].deployTimer - DEPLOY_DELAY) < 0.01f, "deployTimer set to 1.0s");

    // 延遲期間（1.0s 尚未耗盡）：不移動
    units_update(g.units, &g, 0.5f);
    units_update(g.units, &g, 0.5f);   // deployTimer 1.0 → 0.0
    CHECK(g.units[0].x == x0, "no movement during deploy delay");

    // 延遲結束：開始移動
    units_update(g.units, &g, 0.1f);
    CHECK(g.units[0].x < x0, "moves after deploy delay expires");

    // 多隻交錯生成：每隻 +0.1s
    GameState g2;
    fresh_game(&g2);
    units_set_deploy_delay(true);
    int n = units_spawn(g2.units, CARD_SKELETONS, TEAM_PLAYER, 640.0f, 430.0f);
    CHECK(n == 3, "skeletons spawn 3 units");
    CHECK(fabsf(g2.units[0].deployTimer - DEPLOY_DELAY) < 0.01f, "unit0 delay 1.0s");
    CHECK(fabsf(g2.units[1].deployTimer - (DEPLOY_DELAY + DEPLOY_STAGGER)) < 0.01f, "unit1 delay 1.1s");
    CHECK(fabsf(g2.units[2].deployTimer - (DEPLOY_DELAY + 2 * DEPLOY_STAGGER)) < 0.01f, "unit2 delay 1.2s");

    units_set_deploy_delay(false);   // 還原測試預設（關閉）
}

// --- B. 加時 sudden-death：第一座塔被拆（皇冠領先）即獲勝 ---
static void test_overtime_sudden_death(void)
{
    printf("[test_overtime_sudden_death]\n");

    // 加時中、時間尚多：玩家拆塔 → 皇冠 1-0 → 立即勝利（不必等時間到）
    GameState g;
    fresh_game(&g);
    g.overtime = true;
    g.timeLeft = 60.0f;
    tower_apply_damage(&g.enemy, TOWER_PRINCESS_L, PRINCESS_TOWER_HP + 1.0f, &g.player);
    game_update(&g, 0.1f);   // units_update 尾端會呼叫 game_check_end
    CHECK(g.player.crowns == 1, "crown awarded for princess tower");
    CHECK(g.phase == PHASE_WIN, "OT first crown = instant win");
    CHECK(g.endReason == END_CROWNS, "end reason = crowns");
    CHECK(g.timeLeft > 0.0f, "match ends before time runs out");

    // 雙方同幀各拆一座 → 皇冠相等 → 加時繼續
    GameState g2;
    fresh_game(&g2);
    g2.overtime = true;
    g2.timeLeft = 60.0f;
    g2.player.crowns = 1;
    g2.enemy.crowns = 1;
    game_update(&g2, 0.1f);
    CHECK(g2.phase == PHASE_PLAYING, "equal crowns in OT = continue");
}

// --- C. Tiebreaker：加時結束仍平手 → 比最低血量塔（低者敗）---
static void test_tiebreaker(void)
{
    printf("[test_tiebreaker]\n");

    // 玩家最低血塔較低 → 玩家輸
    GameState g;
    fresh_game(&g);
    g.overtime = true;
    g.timeLeft = 0.01f;          // 加時即將結束
    g.player.crowns = 1;
    g.enemy.crowns = 1;
    g.player.tower[TOWER_PRINCESS_L].hp = 100.0f;   // 玩家最低塔 100
    g.enemy.tower[TOWER_PRINCESS_L].hp  = 500.0f;   // 敵方最低塔 500
    game_update(&g, 0.1f);
    CHECK(g.phase == PHASE_LOSE, "lower-HP tower loses (player)");
    CHECK(g.endReason == END_TIEBREAKER, "end reason = tiebreaker");

    // 敵方最低血塔較低 → 敵方輸（玩家勝）
    GameState g2;
    fresh_game(&g2);
    g2.overtime = true;
    g2.timeLeft = 0.01f;
    g2.player.crowns = 1;
    g2.enemy.crowns = 1;
    g2.player.tower[TOWER_PRINCESS_L].hp = 500.0f;
    g2.enemy.tower[TOWER_PRINCESS_L].hp  = 100.0f;
    game_update(&g2, 0.1f);
    CHECK(g2.phase == PHASE_WIN, "lower-HP tower loses (enemy)");
    CHECK(g2.endReason == END_TIEBREAKER, "end reason = tiebreaker");

    // 雙方最低血塔完全相同 → 平手
    GameState g3;
    fresh_game(&g3);
    g3.overtime = true;
    g3.timeLeft = 0.01f;
    g3.player.crowns = 1;
    g3.enemy.crowns = 1;
    game_update(&g3, 0.1f);   // 所有塔皆滿血、相同
    CHECK(g3.phase == PHASE_DRAW, "identical lowest HP = draw");
    CHECK(g3.endReason == END_DRAW, "end reason = draw");
}

// ============================================================
// M5a 新卡牌測試
// ============================================================

// --- 14. 18 張卡池定義 ---
static void test_new_cards(void)
{
    printf("[test_new_cards]\n");
    CHECK(CARD_COUNT == 18, "18 cards total");
    const CardDef *sk = card_get(CARD_SKELETONS);
    CHECK(sk && sk->elixir == 1 && sk->count == 3 && sk->hp == 81, "Skeletons 1e x3");
    const CardDef *go = card_get(CARD_GOBLINS);
    CHECK(go && go->elixir == 2 && go->count == 4, "Goblins 2e x4");
    const CardDef *zp = card_get(CARD_ZAP);
    CHECK(zp && zp->category == CARD_SPELL && zp->spellAffectsAir, "Zap spell hits air");
    CHECK(zp && fabsf(zp->stunDuration - 0.5f) < 0.001f, "Zap stun 0.5s");
    const CardDef *kn = card_get(CARD_KNIGHT);
    CHECK(kn && kn->elixir == 3 && kn->hp == 1766, "Knight 3e tanky");
    const CardDef *ar = card_get(CARD_ARCHERS);
    CHECK(ar && ar->count == 2 && ar->targetsAir, "Archers x2 anti-air");
    const CardDef *cn = card_get(CARD_CANNON);
    CHECK(cn && cn->category == CARD_BUILDING && cn->moveSpeed == 0.0f, "Cannon is a building");
    CHECK(cn && !cn->targetsAir, "Cannon ground-only");
    const CardDef *aw = card_get(CARD_ARROWS);
    CHECK(aw && aw->category == CARD_SPELL && aw->spellAffectsAir, "Arrows spell hits air");
    const CardDef *gbr = card_get(CARD_GOBLIN_BARREL);
    CHECK(gbr && gbr->category == CARD_SPELL &&
          gbr->spawnCard == CARD_GOBLINS && gbr->spawnCount == 3,
          "Goblin Barrel spawns 3 Goblins");
    const CardDef *ts = card_get(CARD_TESLA);
    CHECK(ts && ts->category == CARD_BUILDING && ts->hidden, "Tesla hidden building");
    CHECK(ts && ts->targetsAir, "Tesla hits air");
    const CardDef *mk = card_get(CARD_MUSKETEER);
    CHECK(mk && mk->targetsAir && mk->attackRange >= 5.0f, "Musketeer long-range anti-air");
    const CardDef *vk = card_get(CARD_VALKYRIE);
    CHECK(vk && vk->splashRadius > 0.0f, "Valkyrie has splash");
    const CardDef *mp = card_get(CARD_MINI_PEKKA);
    CHECK(mp && mp->damage >= 350, "Mini P.E.K.K.A high damage");
    const CardDef *hr = card_get(CARD_HOG_RIDER);
    CHECK(hr && hr->buildingsOnly, "Hog Rider buildings-only");
    const CardDef *fb = card_get(CARD_FIREBALL);
    CHECK(fb && fb->spellDamage == 689 && fb->spellDamageTower == 207,
          "Fireball dmg 689 / tower 207");
    const CardDef *bd = card_get(CARD_BABY_DRAGON);
    CHECK(bd && bd->flying && bd->targetsAir && bd->splashRadius > 0.0f,
          "Baby Dragon flying splash anti-air");
    const CardDef *gi = card_get(CARD_GIANT);
    CHECK(gi && gi->buildingsOnly, "Giant buildings-only");
    const CardDef *bl = card_get(CARD_BALLOON);
    CHECK(bl && bl->buildingsOnly && bl->flying, "Balloon flying buildings-only");
    CHECK(bl && bl->deathBombDamage > 0 && bl->deathBombRadius > 0.0f,
          "Balloon death bomb");
    const CardDef *rk = card_get(CARD_ROCKET);
    CHECK(rk && rk->category == CARD_SPELL && rk->spellAffectsAir, "Rocket spell hits air");
    CHECK(rk && rk->spellDamage == 1484 && rk->spellDamageTower == 371,
          "Rocket dmg 1484 / tower 371");
    // 所有卡牌定義完整（name 非空）
    for (int i = 0; i < CARD_COUNT; i++) {
        const CardDef *d = card_get((CardType)i);
        CHECK(d && d->name != NULL, "card has name");
    }
}

// --- 15. 濺射傷害 ---
// 注意：SKELETONS 一次生成 3 隻（x-25.6 / x / x+25.6）。
// 技巧：「全部先生成、再移除多餘的」——若在生成之間移除，
// 空出的槽位會被下一次生成重複使用，索引會整個錯位。
// 位置選在場地中央 (y=300)：距所有塔 >120px（公主塔射程 7.5 格=120px），
// 避免塔反擊干擾濺射判定。
static void test_splash(void)
{
    printf("[test_splash]\n");
    GameState g;
    fresh_game(&g);
    // Valkyrie（玩家，idx 0）：傷 267、射程 0.7 格=11.2px、濺射半徑 2.0 格=32px
    units_spawn(g.units, CARD_VALKYRIE, TEAM_PLAYER, 640.0f, 300.0f);      // idx 0
    units_spawn(g.units, CARD_SKELETONS, TEAM_ENEMY, 650.0f, 300.0f);      // idx 1-3
    units_spawn(g.units, CARD_SKELETONS, TEAM_ENEMY, 668.0f, 300.0f);      // idx 4-6
    units_spawn(g.units, CARD_SKELETONS, TEAM_ENEMY, 690.0f, 300.0f);      // idx 7-9
    units_spawn(g.units, CARD_SKELETONS, TEAM_PLAYER, 640.0f, 316.0f);     // idx 10-12
    // 只保留每組「正好在生成 x 位置」的中間那隻
    g.units[1].alive = false;  g.units[3].alive = false;   // 留 idx2 @ (650,300) 主目標 A
    g.units[4].alive = false;  g.units[6].alive = false;   // 留 idx5 @ (668,300) B：距 A 18px < 32px
    g.units[7].alive = false;  g.units[9].alive = false;   // 留 idx8 @ (690,300) C：距 A 40px > 32px
    g.units[10].alive = false; g.units[12].alive = false;  // 留 idx11 @ (640,316) 友軍：距 A 18.9px

    units_update(g.units, &g, 0.1f);

    CHECK(!g.units[2].alive, "main target dies (267 > 81)");
    CHECK(!g.units[5].alive, "splash kills adjacent enemy (18px < 32px)");
    CHECK(g.units[8].alive, "enemy outside splash survives");
    CHECK(g.units[8].hp == 81.0f, "enemy outside splash takes no damage");
    CHECK(g.units[11].alive && g.units[11].hp == 81.0f, "same-team unit not splashed");
    CHECK(g.units[0].alive, "attacker survives");
}

// --- 16. 濺射遵守對空限制 ---
static void test_splash_air_limit(void)
{
    printf("[test_splash_air_limit]\n");
    GameState g;
    fresh_game(&g);
    units_spawn(g.units, CARD_VALKYRIE, TEAM_PLAYER, 640.0f, 340.0f);     // idx 0，地面、不可對空
    units_spawn(g.units, CARD_SKELETONS, TEAM_ENEMY, 650.0f, 340.0f);     // idx 1-3
    units_spawn(g.units, CARD_BABY_DRAGON, TEAM_ENEMY, 655.0f, 330.0f);   // idx 4，飛行（1152hp）
    // 先全部生成、再移除多餘的（避免槽位 reuse 錯位）
    g.units[1].alive = false;  g.units[3].alive = false;   // 留 idx2 @ (650,340) 主目標

    units_update(g.units, &g, 0.1f);
    CHECK(!g.units[2].alive, "main target dies");
    CHECK(g.units[4].alive && g.units[4].hp == 1152.0f,
          "ground splash does NOT hit flying unit");
}

// --- 17. Zap 眩暈 ---
static void test_zap_stun(void)
{
    printf("[test_zap_stun]\n");
    GameState g;
    fresh_game(&g);
    g.elixir = 10.0f;
    g.playerDeck.hand[0] = CARD_ZAP;

    // 敵方騎士在 (640,250)：所有塔都打不到
    units_spawn(g.units, CARD_KNIGHT, TEAM_ENEMY, 640.0f, 250.0f);        // idx 0
    // 同陣營（玩家）單位在法術範圍內 → 不被眩暈
    units_spawn(g.units, CARD_SKELETONS, TEAM_PLAYER, 645.0f, 255.0f);    // idx 1

    bool ok = game_play_card(&g, 0, 640.0f, 250.0f);
    CHECK(ok, "zap cast");
    CHECK(g.units[0].alive, "knight survives zap (192 < 1766)");
    CHECK(fabsf(g.units[0].stunTimer - 0.5f) < 0.001f, "knight stunned 0.5s");
    CHECK(g.units[1].stunTimer == 0.0f, "same-team unit not stunned");

    // 眩暈中：不移動、不攻擊
    float kx = g.units[0].x, ky = g.units[0].y;
    units_update(g.units, &g, 0.1f);
    CHECK(g.units[0].x == kx && g.units[0].y == ky, "stunned unit does not move");
    CHECK(fabsf(g.units[0].stunTimer - 0.4f) < 0.001f, "stun timer counts down");

    // 眩暈結束
    units_update(g.units, &g, 0.5f);
    CHECK(g.units[0].stunTimer <= 0.0f, "stun expires");
}

// --- 18. 火箭：高傷＋對空 ---
static void test_rocket(void)
{
    printf("[test_rocket]\n");
    GameState g;
    fresh_game(&g);
    g.elixir = 10.0f;
    g.playerDeck.hand[0] = CARD_ROCKET;

    units_spawn(g.units, CARD_BABY_DRAGON, TEAM_ENEMY, 640.0f, 250.0f);   // 飛行（1152hp）
    bool ok = game_play_card(&g, 0, 640.0f, 250.0f);
    CHECK(ok, "rocket cast");
    int aliveMid = 0;
    for (int i = 0; i < MAX_UNITS; i++) if (g.units[i].alive) aliveMid++;
    CHECK(aliveMid == 1, "rocket damage delayed (pending spell)");
    game_update_spells(&g, 1.5f);   // 落地結算
    int alive = 0;
    for (int i = 0; i < MAX_UNITS; i++) if (g.units[i].alive) alive++;
    CHECK(alive == 0, "rocket kills air units (1484 > 1152)");
}

// --- 19. 新卡牌可正常打出（聖水/循環） ---
static void test_new_card_play(void)
{
    printf("[test_new_card_play]\n");
    GameState g;
    fresh_game(&g);
    g.elixir = 10.0f;
    g.playerDeck.hand[0] = CARD_BABY_DRAGON;
    bool ok = game_play_card(&g, 0, 640.0f, 430.0f);
    CHECK(ok, "baby dragon playable");
    CHECK(fabsf(g.elixir - 6.0f) < 0.01f, "4 elixir deducted");
    CHECK(g.units[0].alive && g.units[0].flying, "baby dragon spawned flying");
    CHECK(fabsf(g.units[0].splashRadius - 1.5f * TILE_PX) < 0.01f, "splash radius in px");
}

// --- 20. 自選牌組 API（M5a-4） ---
static void test_deck_custom(void)
{
    printf("[test_deck_custom]\n");
    const CardType chosen[DECK_SIZE] = {
        CARD_ROCKET, CARD_BABY_DRAGON, CARD_VALKYRIE,
        CARD_TESLA, CARD_ZAP, CARD_SKELETONS,
        CARD_KNIGHT, CARD_GIANT
    };
    Deck d;
    deck_init_custom(&d, chosen);
    for (int i = 0; i < DECK_SIZE; i++)
        CHECK(d.deck[i] == chosen[i], "custom deck loaded in order");
    for (int i = 0; i < HAND_SIZE; i++)
        CHECK(d.hand[i] == chosen[i], "hand = first 4 of custom deck");
    for (int i = 0; i < WAIT_SIZE; i++)
        CHECK(d.waiting[i] == chosen[HAND_SIZE + i], "waiting = last 4 of custom deck");

    // game_init_with_deck：玩家牌組自選、敵方牌組隨機且合法
    GameState g;
    game_init_with_deck(&g, chosen);
    for (int i = 0; i < DECK_SIZE; i++)
        CHECK(g.playerDeck.deck[i] == chosen[i], "game uses custom player deck");
    for (int i = 0; i < DECK_SIZE; i++)
        for (int j = i + 1; j < DECK_SIZE; j++)
            CHECK(g.enemyDeck.deck[i] != g.enemyDeck.deck[j], "enemy deck unique");
    for (int i = 0; i < DECK_SIZE; i++)
        CHECK(g.enemyDeck.deck[i] < CARD_COUNT, "enemy deck card in range");
}

// --- 21. 隨機牌組（AI 用，M5a-4） ---
static void test_deck_random(void)
{
    printf("[test_deck_random]\n");
    srand(12345);   // 固定種子 → 可重現
    Deck d;
    deck_init_random(&d);
    for (int i = 0; i < DECK_SIZE; i++)
        for (int j = i + 1; j < DECK_SIZE; j++)
            CHECK(d.deck[i] != d.deck[j], "random deck unique");
    for (int i = 0; i < DECK_SIZE; i++)
        CHECK(d.deck[i] < CARD_COUNT, "random deck card in range");
    // 手牌/待補來自牌組
    for (int i = 0; i < HAND_SIZE; i++) {
        bool found = false;
        for (int k = 0; k < DECK_SIZE; k++)
            if (d.hand[i] == d.deck[k]) found = true;
        CHECK(found, "random hand from deck");
    }
}

// --- 22. 多單位生成（Goblins 4 隻） ---
static void test_multi_spawn(void)
{
    printf("[test_multi_spawn]\n");
    GameState g;
    fresh_game(&g);
    int n = units_spawn(g.units, CARD_GOBLINS, TEAM_PLAYER, 640.0f, 430.0f);
    CHECK(n == 4, "goblins spawn 4 units");
    int alive = 0;
    for (int i = 0; i < MAX_UNITS; i++)
        if (g.units[i].alive) alive++;
    CHECK(alive == 4, "all 4 goblins alive");
    // 檢查橫向對稱排列：以中心 640 對稱
    float sum = 0.0f;
    for (int i = 0; i < MAX_UNITS; i++)
        if (g.units[i].alive) sum += g.units[i].x;
    CHECK(fabsf(sum / 4.0f - 640.0f) < 1.0f, "formation centered on spawn point");
    // 相鄰間距 = 1.6 格 = 25.6px；最左與最右距離 = 3 * 25.6 = 76.8
    float xs[8];
    int k = 0;
    for (int i = 0; i < MAX_UNITS; i++)
        if (g.units[i].alive) xs[k++] = g.units[i].x;
    float minx = xs[0], maxx = xs[0];
    for (int i = 1; i < k; i++) {
        if (xs[i] < minx) minx = xs[i];
        if (xs[i] > maxx) maxx = xs[i];
    }
    CHECK(fabsf((maxx - minx) - 3.0f * 1.6f * TILE_PX) < 1.0f, "formation width = 3 spacings");
}

// --- 23. 18 張卡池牌組 ---
static void test_deck_18_pool(void)
{
    printf("[test_deck_18_pool]\n");
    CHECK(CARD_COUNT == 18, "card pool has 18 cards");
    // 自選 8 張新卡池的卡
    const CardType chosen[DECK_SIZE] = {
        CARD_ZAP, CARD_TESLA, CARD_GOBLIN_BARREL, CARD_MUSKETEER,
        CARD_MINI_PEKKA, CARD_HOG_RIDER, CARD_BALLOON, CARD_ROCKET
    };
    Deck d;
    deck_init_custom(&d, chosen);
    for (int i = 0; i < DECK_SIZE; i++)
        CHECK(d.deck[i] == chosen[i], "new-card deck loads in order");
    // 隨機牌組從 18 張抽（多次取樣，確認新卡可出現且合法）
    srand(777);
    bool sawNew = false;
    for (int trial = 0; trial < 50; trial++) {
        Deck r;
        deck_init_random(&r);
        for (int i = 0; i < DECK_SIZE; i++) {
            CHECK(r.deck[i] < CARD_COUNT, "random deck in 18-card range");
            if (r.deck[i] >= CARD_ROCKET) sawNew = true;
        }
    }
    CHECK(sawNew, "random deck can draw new-pool cards");
}

// --- M6c：攻擊 FX 事件池 ---
static void test_fx_events(void)
{
    printf("[test_fx_events]\n");
    GameState g;
    fresh_game(&g);

    // 初始：全部未激活
    int n = 0;
    for (int i = 0; i < FX_MAX; i++) if (g.fx[i].active) n++;
    CHECK(n == 0, "fx pool empty after init");

    // 推入兩個事件
    fx_push(&g, FX_MELEE, TEAM_PLAYER, 100, 100, 100, 100, 0.2f);
    fx_push(&g, FX_TOWER_SHOT, TEAM_ENEMY, 0, 0, 50, 50, 0.5f);
    n = 0;
    for (int i = 0; i < FX_MAX; i++) if (g.fx[i].active) n++;
    CHECK(n == 2, "two fx events active");

    // 0.25 秒後：近戰（0.2s）過期、塔射（0.5s）仍在
    game_update(&g, 0.25f);
    int meleeActive = 0, shotActive = 0;
    for (int i = 0; i < FX_MAX; i++) {
        if (!g.fx[i].active) continue;
        if (g.fx[i].kind == FX_MELEE) meleeActive++;
        if (g.fx[i].kind == FX_TOWER_SHOT) shotActive++;
    }
    CHECK(meleeActive == 0, "melee fx expired after life");
    CHECK(shotActive == 1, "tower shot fx still active");

    // 塞爆：FX_MAX+10 個事件 → 不崩潰、激活數上限 FX_MAX
    for (int i = 0; i < FX_MAX + 10; i++)
        fx_push(&g, FX_PROJECTILE, 0, 0, 0, 10, 10, 1.0f);
    n = 0;
    for (int i = 0; i < FX_MAX; i++) if (g.fx[i].active) n++;
    CHECK(n == FX_MAX, "fx pool capped at FX_MAX");
}

// --- M7：24. 難度 API ---
static void test_ai_difficulty_api(void)
{
    printf("[test_ai_difficulty_api]\n");
    ai_set_difficulty(AI_DIFF_NORMAL);
    CHECK(ai_get_difficulty() == AI_DIFF_NORMAL, "default difficulty = normal");
    CHECK(strcmp(ai_difficulty_name(AI_DIFF_EASY), "EASY") == 0, "easy name");
    CHECK(strcmp(ai_difficulty_name(AI_DIFF_NORMAL), "NORMAL") == 0, "normal name");
    CHECK(strcmp(ai_difficulty_name(AI_DIFF_HARD), "HARD") == 0, "hard name");

    ai_set_difficulty(AI_DIFF_HARD);
    CHECK(ai_get_difficulty() == AI_DIFF_HARD, "setter stores hard");
    CHECK(fabsf(ai_elixir_mult() - 1.15f) < 0.001f, "hard elixir mult = 1.15");
    ai_set_difficulty(AI_DIFF_EASY);
    CHECK(fabsf(ai_elixir_mult() - 1.00f) < 0.001f, "easy elixir mult = 1.0");
    ai_set_difficulty(AI_DIFF_NORMAL);
    CHECK(fabsf(ai_elixir_mult() - 1.00f) < 0.001f, "normal elixir mult = 1.0");

    // 越界輸入 → 夾回 NORMAL
    ai_set_difficulty((AIDifficulty)(AI_DIFF_COUNT + 5));
    CHECK(ai_get_difficulty() == AI_DIFF_NORMAL, "invalid difficulty clamps to normal");
    ai_set_difficulty(AI_DIFF_NORMAL);
}

// --- M7：25. 首次決策時間依難度（HARD 1.0s / NORMAL 2.0s / EASY 3.0s）---
// dt=0.25 可整除所有首延遲 → 完全決定性（rng 不影響首次行動時刻）
static void ai_first_action_time(AIDifficulty d, float expected)
{
    ai_set_difficulty(d);
    GameState g;
    fresh_game(&g);
    g.enemyElixir = 10.0f;
    // 手牌全設便宜小兵 → AI 首次決策必定部署（無threat、無法術目標）
    const CardType hand[HAND_SIZE] = {
        CARD_SKELETONS, CARD_GOBLINS, CARD_KNIGHT, CARD_VALKYRIE
    };
    for (int i = 0; i < HAND_SIZE; i++) g.enemyDeck.hand[i] = hand[i];

    float t = -1.0f;
    for (int i = 1; i <= 60 && t < 0.0f; i++) {
        ai_update(&g, 0.25f);
        if (g.lastEnemyCard != CARD_COUNT) t = i * 0.25f;
    }
    CHECK(t >= 0.0f, "ai acts within 15s");
    CHECK(fabsf(t - expected) < 0.01f, "first action at profile firstDelay");
}

static void test_ai_first_action(void)
{
    printf("[test_ai_first_action]\n");
    ai_first_action_time(AI_DIFF_HARD,   1.0f);
    ai_first_action_time(AI_DIFF_NORMAL, 2.0f);
    ai_first_action_time(AI_DIFF_EASY,   3.0f);
    ai_set_difficulty(AI_DIFF_NORMAL);
}

// --- M7：26. 敵方圣水回復套難度倍率 ---
static void test_ai_elixir_in_game(void)
{
    printf("[test_ai_elixir_in_game]\n");
    // 基礎速率 1/2.8 滴/秒；HARD 敵方 ×1.15
    const float base = 1.0f / 2.8f;
    ai_set_difficulty(AI_DIFF_HARD);
    GameState g;
    fresh_game(&g);
    g.elixir = 0.0f;
    g.enemyElixir = 0.0f;
    game_update(&g, 0.5f);   // HARD 首延遲 1.0s → AI 不會行動，不耗水
    CHECK(fabsf(g.elixir - base * 0.5f) < 0.001f, "player elixir unchanged rate");
    CHECK(fabsf(g.enemyElixir - base * 1.15f * 0.5f) < 0.001f, "hard enemy elixir +15%");

    // EASY：雙方速率相同
    ai_set_difficulty(AI_DIFF_EASY);
    GameState g2;
    fresh_game(&g2);
    g2.elixir = 0.0f;
    g2.enemyElixir = 0.0f;
    game_update(&g2, 0.5f);
    CHECK(fabsf(g2.elixir - g2.enemyElixir) < 0.001f, "easy enemy elixir same rate");
    ai_set_difficulty(AI_DIFF_NORMAL);
}

// --- 27. 存檔模組（M8a）---
static void test_save(void)
{
    printf("[test_save]\n");
    const char *tmp = "test_save_tmp.dat";
    save_set_path(tmp);

    // 27a. 預設值
    SaveData d;
    save_default(&d);
    CHECK(!d.deckValid, "default deckValid false");
    CHECK(d.difficulty == AI_DIFF_NORMAL, "default difficulty NORMAL");
    CHECK(d.arenaTheme == ARENA_THEME_CANDY, "default arenaTheme CANDY");
    CHECK(d.battles == 0 && d.wins == 0 && d.losses == 0 && d.draws == 0, "default stats zero");
    CHECK(d.crownsEarned == 0 && d.cardsPlayed == 0 && d.kingKills == 0 && d.overtimeWins == 0, "default counters zero");
    for (int i = 0; i < ACH_COUNT; i++) CHECK(!d.ach[i], "default ach locked");

    // 27b. 檔案不存在 → load 回傳 false
    remove(tmp);
    CHECK(!save_load(&d), "load missing file returns false");

    // 27c. 寫入＋讀回 round-trip
    d.deckValid = true;
    for (int i = 0; i < DECK_SIZE; i++) d.deck[i] = (CardType)((i * 3) % CARD_COUNT);
    d.difficulty = AI_DIFF_HARD;
    d.arenaTheme = ARENA_THEME_FROST;   // M5c
    d.battles = 12; d.wins = 7; d.losses = 4; d.draws = 1;
    d.crownsEarned = 23; d.cardsPlayed = 156; d.kingKills = 2; d.overtimeWins = 1;
    d.ach[0] = true; d.ach[4] = true; d.ach[9] = true;
    CHECK(save_write(&d), "write succeeds");

    SaveData d2;
    save_default(&d2);
    CHECK(save_load(&d2), "load succeeds");
    CHECK(d2.deckValid, "round-trip deckValid");
    for (int i = 0; i < DECK_SIZE; i++)
        CHECK(d2.deck[i] == d.deck[i], "round-trip deck card");
    CHECK(d2.difficulty == AI_DIFF_HARD, "round-trip difficulty");
    CHECK(d2.arenaTheme == ARENA_THEME_FROST, "round-trip arenaTheme FROST");   // M5c
    CHECK(d2.battles == 12 && d2.wins == 7 && d2.losses == 4 && d2.draws == 1, "round-trip W/L/D");
    CHECK(d2.crownsEarned == 23 && d2.cardsPlayed == 156 && d2.kingKills == 2 && d2.overtimeWins == 1, "round-trip counters");
    CHECK(d2.ach[0] && d2.ach[4] && d2.ach[9], "round-trip unlocked ach");
    CHECK(!d2.ach[1] && !d2.ach[2], "round-trip locked ach stay locked");

    // 27d. 損毀檔案 → false
    FILE *f = fopen(tmp, "w");
    fprintf(f, "GARBAGE\nnot a save\n");
    fclose(f);
    CHECK(!save_load(&d2), "corrupt file returns false");

    // 27e. 成就定義表
    CHECK(achievement_count() == ACH_COUNT, "ach count");
    for (int i = 0; i < ACH_COUNT; i++) {
        CHECK(achievement_name(i) != NULL && achievement_name(i)[0] != '\0', "ach name non-empty");
        CHECK(achievement_desc(i) != NULL && achievement_desc(i)[0] != '\0', "ach desc non-empty");
    }
    CHECK(strcmp(achievement_name(-1), "?") == 0, "ach name OOB");
    CHECK(strcmp(achievement_desc(ACH_COUNT), "?") == 0, "ach desc OOB");

    // 27f. M5c：舊版存檔（CANDYRV1，無 arenaTheme 欄位）→ 向後相容，主題預設糖果草原
    f = fopen(tmp, "w");
    fprintf(f, "CANDYRV1\n");
    fprintf(f, "1\n");                       // deckValid
    for (int i = 0; i < DECK_SIZE; i++) fprintf(f, "%d\n", (i * 3) % CARD_COUNT);
    fprintf(f, "%d\n", (int)AI_DIFF_HARD);   // difficulty
    // （舊版沒有 arenaTheme 這一行）
    fprintf(f, "%d %d %d %d %d %d %d %d\n", 5, 3, 2, 0, 7, 40, 1, 0);
    for (int i = 0; i < ACH_COUNT; i++) fprintf(f, "%d\n", i == 0 ? 1 : 0);
    fclose(f);

    SaveData d3;
    save_default(&d3);
    CHECK(save_load(&d3), "CANDYRV1 legacy save loads");
    CHECK(d3.deckValid, "legacy deckValid");
    CHECK(d3.difficulty == AI_DIFF_HARD, "legacy difficulty");
    CHECK(d3.arenaTheme == ARENA_THEME_CANDY, "legacy arenaTheme defaults to CANDY");
    CHECK(d3.battles == 5 && d3.wins == 3 && d3.kingKills == 1, "legacy stats read");
    CHECK(d3.ach[0] && !d3.ach[1], "legacy ach flags read");

    remove(tmp);
}

// --- 28. 成就判定（M8c）---
static void test_achievements(void)
{
    printf("[test_achievements]\n");

    SaveData d;
    save_default(&d);
    int newly[ACH_COUNT];

    // 28a. 敗仗、無皇冠、失去塔 → 什麼都不解鎖
    BattleResult r = { false, 0, false, false, false };
    CHECK(achievements_check(&d, &r, newly, ACH_COUNT) == 0, "loss unlocks nothing");

    // 28b. 第一場勝利 → First Blood (0)（統計先累加，模擬 record_battle_result）
    r.win = true;
    d.wins++;
    int n = achievements_check(&d, &r, newly, ACH_COUNT);
    CHECK(n == 1 && newly[0] == 0, "first win unlocks First Blood");
    CHECK(d.ach[0], "ach[0] set");

    // 28c. 單場 3 皇冠 → +Crowd Pleaser (1)
    r.crownsThisBattle = 3;
    n = achievements_check(&d, &r, newly, ACH_COUNT);
    CHECK(n == 1 && newly[0] == 1, "3 crowns unlocks Crowd Pleaser");

    // 28d. 摧毀國王塔 → +Tower Siege (2)
    r.kingTowerKilled = true;
    n = achievements_check(&d, &r, newly, ACH_COUNT);
    CHECK(n == 1 && newly[0] == 2, "king kill unlocks Tower Siege");

    // 28e. 加時賽獲勝 → +Overtime Hero (3)
    r.overtimeWin = true;
    n = achievements_check(&d, &r, newly, ACH_COUNT);
    CHECK(n == 1 && newly[0] == 3, "overtime win unlocks Overtime Hero");

    // 28f. 勝＋3 皇冠＋未失塔 → +Spell Caster (8) 與 Flawless (9)
    r.lostNoTower = true;
    n = achievements_check(&d, &r, newly, ACH_COUNT);
    CHECK(n == 2, "flawless win unlocks 2 achievements");
    CHECK(newly[0] == 8 && newly[1] == 9, "Spell Caster + Flawless indices");

    // 28g. 相同結果重判 → 不重複解鎖（冪等）
    CHECK(achievements_check(&d, &r, newly, ACH_COUNT) == 0, "idempotent re-check");

    // 28h. 累計統計達標 → +Card Collector/Veteran/Undefeated/Crown Hoarder (4~7)
    d.battles = 10; d.wins = 5; d.cardsPlayed = 100; d.crownsEarned = 50;
    BattleResult loss = { false, 0, false, false, false };
    n = achievements_check(&d, &loss, newly, ACH_COUNT);
    CHECK(n == 4, "cumulative stats unlock 4 achievements");
    CHECK(newly[0] == 4 && newly[1] == 5 && newly[2] == 6 && newly[3] == 7,
          "cumulative achievement indices");

    // 28i. 此時 10 個成就全解鎖
    int unlocked = 0;
    for (int i = 0; i < ACH_COUNT; i++) if (d.ach[i]) unlocked++;
    CHECK(unlocked == ACH_COUNT, "all 10 achievements unlocked");

    // 28j. newly 容量限制：只寫入前 newCap 個，回傳仍為總解鎖數
    SaveData d2;
    save_default(&d2);
    d2.battles = 10; d2.wins = 10; d2.cardsPlayed = 200; d2.crownsEarned = 99;
    BattleResult big = { true, 3, true, true, true };
    int small[3];
    n = achievements_check(&d2, &big, small, 3);
    CHECK(n == ACH_COUNT, "capacity: total count still returned");
    CHECK(small[0] == 0 && small[1] == 1 && small[2] == 2, "capacity: first 3 written");

    // 28k. newly=NULL 不崩潰
    n = achievements_check(&d2, &big, NULL, 0);
    CHECK(n == 0, "NULL newly: nothing newly unlocked (already all set)");
}

// 找符合條件的單位索引（units_spawn 回傳生成數量而非索引，需另行搜尋）
static int find_unit(const Unit *units, CardType card, UnitTeam team)
{
    for (int i = 0; i < MAX_UNITS; i++) {
        if (units[i].alive && units[i].card == card && units[i].team == team)
            return i;
    }
    return -1;
}

// --- 建築吸引：地面小兵被加農砲吸引（皇室戰爭核心防禦機制）---
static void test_building_attraction(void)
{
    printf("[test_building_attraction]\n");
    GameState g;
    fresh_game(&g);
    // 玩家加農砲 (640,400)；敵方騎士 nearby (640,420)，距離 20px < AGGRO_RANGE(88px)
    units_spawn(g.units, CARD_CANNON, TEAM_PLAYER, 640.0f, 400.0f);
    units_spawn(g.units, CARD_KNIGHT, TEAM_ENEMY, 640.0f, 420.0f);
    int cannon = find_unit(g.units, CARD_CANNON, TEAM_PLAYER);
    int knight = find_unit(g.units, CARD_KNIGHT, TEAM_ENEMY);
    units_update(g.units, &g, 0.1f);
    CHECK(g.units[knight].targetType == TARGET_UNIT, "ground unit targets building (cannon)");
    CHECK(g.units[knight].targetIndex == cannon, "ground unit targets the cannon specifically");
}

// --- 建築吸引：飛行單位（幼龍）也被地面建築（加農砲）吸引（皇室戰爭原始設計）---
static void test_building_air_attracted(void)
{
    printf("[test_building_air_attracted]\n");
    GameState g;
    fresh_game(&g);
    // 玩家加農砲（僅地面、能打地面）；敵方幼龍（飛行）nearby
    // 皇室戰爭：建築吸引所有單位，加農砲雖打不到空中，照樣把幼龍拉過來
    units_spawn(g.units, CARD_CANNON, TEAM_PLAYER, 640.0f, 400.0f);
    units_spawn(g.units, CARD_BABY_DRAGON, TEAM_ENEMY, 640.0f, 420.0f);
    int cannon = find_unit(g.units, CARD_CANNON, TEAM_PLAYER);
    int dragon = find_unit(g.units, CARD_BABY_DRAGON, TEAM_ENEMY);
    units_update(g.units, &g, 0.1f);
    CHECK(g.units[dragon].targetType == TARGET_UNIT, "flying unit (baby dragon) attracted to cannon");
    CHECK(g.units[dragon].targetIndex == cannon, "baby dragon targets the cannon specifically");
}

// --- 建築吸引：電塔（隱藏、對空）揭曉後吸引地面小兵 ---
static void test_tesla_attraction(void)
{
    printf("[test_tesla_attraction]\n");
    GameState g;
    fresh_game(&g);
    // 玩家電塔（隱藏）(640,400)；敵方騎士 nearby (640,420)
    // 騎士進入電塔攻擊範圍(6.0格=96px)→揭曉；且在索敵範圍(5.5格=88px)內→被吸引
    units_spawn(g.units, CARD_TESLA, TEAM_PLAYER, 640.0f, 400.0f);
    units_spawn(g.units, CARD_KNIGHT, TEAM_ENEMY, 640.0f, 420.0f);
    int tesla = find_unit(g.units, CARD_TESLA, TEAM_PLAYER);
    int knight = find_unit(g.units, CARD_KNIGHT, TEAM_ENEMY);
    units_update(g.units, &g, 0.1f);
    CHECK(!g.units[tesla].hidden, "tesla revealed when enemy enters attack range");
    CHECK(g.units[knight].targetType == TARGET_UNIT, "ground unit attracted to revealed tesla");
    CHECK(g.units[knight].targetIndex == tesla, "ground unit targets the tesla specifically");
}

// --- 建築吸引：氣球（飛行＋只打建築）會鎖定加農砲（皇室戰爭正確行為）---
// 對照 test_building_air_attracted：幼龍（非只打建築）也被加農砲吸引；氣球（只打建築）同樣鎖定它。
static void test_balloon_targets_cannon(void)
{
    printf("[test_balloon_targets_cannon]\n");
    GameState g;
    fresh_game(&g);
    units_spawn(g.units, CARD_CANNON, TEAM_PLAYER, 640.0f, 400.0f);
    units_spawn(g.units, CARD_BALLOON, TEAM_ENEMY, 640.0f, 420.0f);
    int cannon = find_unit(g.units, CARD_CANNON, TEAM_PLAYER);
    int balloon = find_unit(g.units, CARD_BALLOON, TEAM_ENEMY);
    units_update(g.units, &g, 0.1f);
    CHECK(g.units[balloon].targetType == TARGET_UNIT, "balloon (buildings-only) targets cannon");
    CHECK(g.units[balloon].targetIndex == cannon, "balloon targets the cannon specifically");
}

// --- 修正：相鄰敵方小兵優先於較遠建築（建築吸引不再蓋過更近的敵兵）---
static void test_adjacent_unit_over_building(void)
{
    printf("[test_adjacent_unit_over_building]\n");
    GameState g;
    fresh_game(&g);
    // 玩家騎士 (640,400)；敵方小兵(深藍)很近 (640,410)=10px；
    // 敵方加農砲較遠 (640,460)=60px，仍在索敵範圍(88px)內。
    // 騎士應先打更近的敵方小兵，而非被較遠建築搶走。
    units_spawn(g.units, CARD_KNIGHT, TEAM_PLAYER, 640.0f, 400.0f);
    units_spawn(g.units, CARD_MUSKETEER, TEAM_ENEMY, 640.0f, 410.0f);
    units_spawn(g.units, CARD_CANNON, TEAM_ENEMY, 640.0f, 460.0f);
    int knight   = find_unit(g.units, CARD_KNIGHT, TEAM_PLAYER);
    int musketeer = find_unit(g.units, CARD_MUSKETEER, TEAM_ENEMY);
    int cannon   = find_unit(g.units, CARD_CANNON, TEAM_ENEMY);
    units_update(g.units, &g, 0.1f);
    CHECK(g.units[knight].targetType == TARGET_UNIT, "knight targets a unit when one is adjacent");
    CHECK(g.units[knight].targetIndex == musketeer, "knight targets the nearer enemy unit, not the farther building");
    CHECK(g.units[knight].targetIndex != cannon, "knight does NOT switch to the farther building");
}

// --- 修正：只打建築單位「不被遠處建築吸引」（建築必須比最近敵塔更近才打）---
// 重現 bug：巨人（只打建築）靠近敵塔，敵方加農砲卻放在很遠的我方半場。
// 最近敵塔(≈91px) < 加農砲(250px) → 巨人應直直往敵塔，不被遠處加農砲吸走。
static void test_distant_building_ignored_giant(void)
{
    printf("[test_distant_building_ignored_giant]\n");
    GameState g;
    fresh_game(&g);
    units_spawn(g.units, CARD_GIANT,  TEAM_PLAYER, 640.0f, 200.0f);  // 靠近敵方半場、近敵塔
    units_spawn(g.units, CARD_CANNON, TEAM_ENEMY,  640.0f, 450.0f);  // 加農砲在很遠的我方半場
    int giant  = find_unit(g.units, CARD_GIANT,  TEAM_PLAYER);
    int cannon = find_unit(g.units, CARD_CANNON, TEAM_ENEMY);
    units_update(g.units, &g, 0.1f);
    CHECK(g.units[giant].targetType == TARGET_TOWER, "giant ignores distant building, targets tower");
    CHECK(g.units[giant].targetIndex != cannon, "giant does NOT target the distant cannon");
}

// --- 修正：飛行＋只打建築（氣球）同樣不被遠處建築吸引 ---
// 氣球（TEAM_ENEMY）靠近我方塔，我方加農砲放在很遠的敵方半場。
// 最近我方塔(≈99px) < 加農砲(230px) → 氣球應直直往我方塔。
static void test_distant_building_ignored_balloon(void)
{
    printf("[test_distant_building_ignored_balloon]\n");
    GameState g;
    fresh_game(&g);
    units_spawn(g.units, CARD_BALLOON, TEAM_ENEMY,  640.0f, 380.0f);  // 飛行、靠近我方塔
    units_spawn(g.units, CARD_CANNON,  TEAM_PLAYER, 640.0f, 150.0f);  // 加農砲在很遠的敵方半場
    int balloon = find_unit(g.units, CARD_BALLOON, TEAM_ENEMY);
    int cannon  = find_unit(g.units, CARD_CANNON,  TEAM_PLAYER);
    units_update(g.units, &g, 0.1f);
    CHECK(g.units[balloon].targetType == TARGET_TOWER, "balloon ignores distant building, targets tower");
    CHECK(g.units[balloon].targetIndex != cannon, "balloon does NOT target the distant cannon");
}

int main(void)
{
    printf("=== Candy Royale headless regression tests ===\n");
    test_init();
    test_deck();
    test_elixir();
    test_play_card();
    test_deploy_zone();
    test_king_no_deploy();
    test_spells();
    test_spawn();
    test_giant_buildings_only();
    test_bridge_pathing();
    test_tower_counterattack();
    test_king_activation();
    test_king_destroy_win();
    test_time_up();
    test_deploy_delay();
    test_overtime_sudden_death();
    test_tiebreaker();
    test_new_cards();
    test_splash();
    test_splash_air_limit();
    test_zap_stun();
    test_rocket();
    test_new_card_play();
    test_deck_custom();
    test_deck_random();
    test_multi_spawn();
    test_deck_18_pool();
    test_fx_events();
    test_ai_difficulty_api();
    test_ai_first_action();
    test_ai_elixir_in_game();
    test_save();
    test_achievements();
    test_building_attraction();
    test_building_air_attracted();
    test_tesla_attraction();
    test_balloon_targets_cannon();
    test_adjacent_unit_over_building();
    test_distant_building_ignored_giant();
    test_distant_building_ignored_balloon();
    printf("=== %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
