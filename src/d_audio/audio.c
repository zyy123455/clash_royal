// ============================================================
// 音訊模組實作 (Audio Module Implementation) - M4a
// ============================================================
#include "audio.h"
#include <stdio.h>
#include <string.h>

// --- 內部狀態 ---
static bool g_audio_ready = false;
static Sound g_sfx[SFX_COUNT] = {0};
static bool g_sfx_loaded[SFX_COUNT] = {false};
static float g_sfx_volume = 0.7f;

static Music g_bgm = {0};
static bool g_bgm_loaded = false;
static bool g_bgm_playing = false;
static float g_bgm_volume = 0.5f;

// --- 音效檔案路徑（相對於執行檔）---
static const char* SFX_FILES[SFX_COUNT] = {
    "assets/audio/card_deploy.wav",
    "assets/audio/unit_attack.wav",
    "assets/audio/unit_death.wav",
    "assets/audio/tower_hit.wav",
    "assets/audio/tower_destroy.wav",
    "assets/audio/fireball.wav",
    "assets/audio/arrows.wav",
    "assets/audio/zap.wav",
    "assets/audio/ui_click.wav",
    "assets/audio/win.wav",
    "assets/audio/lose.wav"
};

// --- 初始化 ---
void audio_init(void)
{
    if (g_audio_ready) return;

    InitAudioDevice();
    g_audio_ready = true;

    // 嘗試載入音效檔案（如果存在）
    for (int i = 0; i < SFX_COUNT; i++) {
        g_sfx[i] = LoadSound(SFX_FILES[i]);
        // 檢查是否載入成功（raylib 沒有 IsSoundReady，檢查 stream buffer）
        g_sfx_loaded[i] = (g_sfx[i].stream.buffer != NULL);
        if (!g_sfx_loaded[i]) {
            // 檔案不存在，使用無聲佔位
            TraceLog(LOG_WARNING, "Audio: SFX file not found: %s", SFX_FILES[i]);
        }
    }

    // 設定所有已載入音效的初始音量
    for (int i = 0; i < SFX_COUNT; i++) {
        if (g_sfx_loaded[i]) SetSoundVolume(g_sfx[i], g_sfx_volume);
    }
}

// --- 關閉 ---
void audio_shutdown(void)
{
    if (!g_audio_ready) return;

    // 釋放音效
    for (int i = 0; i < SFX_COUNT; i++) {
        if (g_sfx_loaded[i]) {
            UnloadSound(g_sfx[i]);
        }
    }

    // 釋放 BGM
    if (g_bgm_loaded) {
        UnloadMusicStream(g_bgm);
    }

    CloseAudioDevice();
    g_audio_ready = false;
}

// --- 播放音效 ---
void audio_play_sfx(SoundType type)
{
    if (!g_audio_ready || type >= SFX_COUNT) return;
    if (!g_sfx_loaded[type]) return;  // 檔案不存在，跳過

    PlaySound(g_sfx[type]);
}

// --- SFX 音量 ---
void audio_set_sfx_volume(float volume)
{
    g_sfx_volume = volume < 0.0f ? 0.0f : (volume > 1.0f ? 1.0f : volume);
    for (int i = 0; i < SFX_COUNT; i++) {
        if (g_sfx_loaded[i]) {
            SetSoundVolume(g_sfx[i], g_sfx_volume);
        }
    }
}

float audio_get_sfx_volume(void)
{
    return g_sfx_volume;
}

// --- BGM ---
void audio_play_bgm(const char* filename)
{
    if (!g_audio_ready || !filename) return;

    // 如果已經在播放，先停止
    if (g_bgm_playing) {
        StopMusicStream(g_bgm);
    }

    // 載入新 BGM
    if (g_bgm_loaded) {
        UnloadMusicStream(g_bgm);
    }

    g_bgm = LoadMusicStream(filename);
    if (g_bgm.stream.buffer == NULL) {
        TraceLog(LOG_WARNING, "Audio: BGM file not found: %s", filename);
        g_bgm_loaded = false;
        g_bgm_playing = false;
        return;
    }

    g_bgm_loaded = true;
    SetMusicVolume(g_bgm, g_bgm_volume);
    PlayMusicStream(g_bgm);
    g_bgm_playing = true;
}

void audio_stop_bgm(void)
{
    if (!g_bgm_playing) return;
    StopMusicStream(g_bgm);
    g_bgm_playing = false;
}

void audio_set_bgm_volume(float volume)
{
    g_bgm_volume = volume < 0.0f ? 0.0f : (volume > 1.0f ? 1.0f : volume);
    if (g_bgm_loaded) {
        SetMusicVolume(g_bgm, g_bgm_volume);
    }
}

float audio_get_bgm_volume(void)
{
    return g_bgm_volume;
}

bool audio_is_bgm_playing(void)
{
    return g_bgm_playing;
}

// --- 每幀更新 ---
void audio_update(void)
{
    if (!g_audio_ready) return;

    // 更新 BGM 串流
    if (g_bgm_loaded && g_bgm_playing) {
        UpdateMusicStream(g_bgm);
    }
}