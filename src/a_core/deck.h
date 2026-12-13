// ============================================================
// deck.h — 牌組循環（A 的模組）
// 8 張牌組、手牌 4 張、打出後循環補牌
// ============================================================
#ifndef DECK_H
#define DECK_H

#include "cards.h"

#define HAND_SIZE 4
#define DECK_SIZE 8
#define WAIT_SIZE (DECK_SIZE - HAND_SIZE)   // 待補隊列容量 = 4

typedef struct {
    CardType deck[DECK_SIZE];    // 完整牌組（固定順序，供初始化/參考）
    CardType hand[HAND_SIZE];    // 目前手牌
    CardType waiting[WAIT_SIZE]; // 待補隊列（FIFO，前端 = 下一張）
} Deck;

// 初始化牌組與手牌（預設 8 張）
void deck_init(Deck *d);

// M5a：以自選牌組初始化（cards 需為 8 張不重複的合法卡牌）
void deck_init_custom(Deck *d, const CardType *cards);

// M5a：從 CARD_COUNT 張卡牌池隨機挑 8 張（AI 牌組用）
void deck_init_random(Deck *d);

// 取得手牌某格的卡牌
CardType deck_get(const Deck *d, int handSlot);

// 取得「下一張」將補進手牌的卡牌（預覽用）
CardType deck_get_next(const Deck *d);

// 打出某格手牌，循環補下一張
void deck_play(Deck *d, int handSlot);

#endif // DECK_H
