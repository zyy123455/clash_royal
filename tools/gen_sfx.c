// ============================================================
// 音效生成工具 - 產生簡單佔位音效
// 編譯: gcc gen_sfx.c -lm -o gen_sfx.exe
// ============================================================
#include <stdio.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// WAV 檔案標頭
#pragma pack(push, 1)
typedef struct {
    char riff[4];        // "RIFF"
    uint32_t size;       // 檔案大小 - 8
    char wave[4];        // "WAVE"
    char fmt[4];         // "fmt "
    uint32_t fmt_size;   // 16
    uint16_t audio_format; // 1 = PCM
    uint16_t num_channels;
    uint32_t sample_rate;
    uint32_t byte_rate;
    uint16_t block_align;
    uint16_t bits_per_sample;
    char data[4];        // "data"
    uint32_t data_size;
} WAVHeader;
#pragma pack(pop)

// 生成正弦波
void gen_sine(float* buf, int samples, float freq, float sample_rate, float volume) {
    for (int i = 0; i < samples; i++) {
        float t = (float)i / sample_rate;
        buf[i] = sinf(2.0f * 3.14159265f * freq * t) * volume;
    }
}

// 生成噪音
void gen_noise(float* buf, int samples, float volume) {
    for (int i = 0; i < samples; i++) {
        buf[i] = ((float)rand() / RAND_MAX * 2.0f - 1.0f) * volume;
    }
}

// 生成掃描音（頻率變化）
void gen_sweep(float* buf, int samples, float start_freq, float end_freq, float sample_rate, float volume) {
    for (int i = 0; i < samples; i++) {
        float t = (float)i / samples;
        float freq = start_freq + (end_freq - start_freq) * t;
        buf[i] = sinf(2.0f * 3.14159265f * freq * t) * volume * (1.0f - t * 0.5f);
    }
}

// 寫入 WAV 檔案
void write_wav(const char* filename, float* samples, int num_samples, int sample_rate) {
    FILE* f = fopen(filename, "wb");
    if (!f) {
        printf("Error: Cannot create %s\n", filename);
        return;
    }

    WAVHeader hdr = {0};
    memcpy(hdr.riff, "RIFF", 4);
    memcpy(hdr.wave, "WAVE", 4);
    memcpy(hdr.fmt, "fmt ", 4);
    memcpy(hdr.data, "data", 4);

    hdr.fmt_size = 16;
    hdr.audio_format = 1;  // PCM
    hdr.num_channels = 1;
    hdr.sample_rate = sample_rate;
    hdr.bits_per_sample = 16;
    hdr.block_align = 2;
    hdr.byte_rate = sample_rate * 2;
    hdr.data_size = num_samples * 2;
    hdr.size = sizeof(WAVHeader) - 8 + num_samples * 2;

    fwrite(&hdr, sizeof(WAVHeader), 1, f);

    // 寫入取樣資料（16-bit PCM）
    for (int i = 0; i < num_samples; i++) {
        int16_t val = (int16_t)(samples[i] * 32767);
        fwrite(&val, 2, 1, f);
    }

    fclose(f);
    printf("Generated: %s\n", filename);
}

int main(void) {
    const int SR = 44100;  // 取樣率
    const int MAX_SAMPLES = SR * 2;  // 最大 2 秒
    float buf[MAX_SAMPLES];

    printf("Generating placeholder SFX...\n\n");

    // 1. card_deploy.wav - 短促的上升音
    gen_sweep(buf, SR / 4, 400, 800, SR, 0.5f);
    write_wav("assets/audio/card_deploy.wav", buf, SR / 4, SR);

    // 2. unit_attack.wav - 短促的噪音突發
    gen_noise(buf, SR / 8, 0.4f);
    write_wav("assets/audio/unit_attack.wav", buf, SR / 8, SR);

    // 3. unit_death.wav - 下降音
    gen_sweep(buf, SR / 3, 600, 200, SR, 0.4f);
    write_wav("assets/audio/unit_death.wav", buf, SR / 3, SR);

    // 4. tower_hit.wav - 低頻撞擊
    gen_sine(buf, SR / 4, 100, SR, 0.6f);
    write_wav("assets/audio/tower_hit.wav", buf, SR / 4, SR);

    // 5. tower_destroy.wav - 長噪音 + 低頻
    gen_noise(buf, SR, 0.5f);
    for (int i = 0; i < SR / 2; i++) {
        buf[i] += sinf(2.0f * 3.14159265f * 60.0f * i / SR) * 0.3f;
    }
    write_wav("assets/audio/tower_destroy.wav", buf, SR, SR);

    // 6. fireball.wav - 爆炸音（噪音 + 低頻掃描）
    gen_noise(buf, SR / 2, 0.6f);
    for (int i = 0; i < SR / 4; i++) {
        buf[i] += sinf(2.0f * 3.14159265f * (200 - i * 0.5f) * i / SR) * 0.4f;
    }
    write_wav("assets/audio/fireball.wav", buf, SR / 2, SR);

    // 7. arrows.wav - 快速掃描
    gen_sweep(buf, SR / 4, 1200, 400, SR, 0.3f);
    write_wav("assets/audio/arrows.wav", buf, SR / 4, SR);

    // 7.5 zap.wav - M5a 電擊糖：高頻buzz＋噪音爆閃（短促）
    {
        int n = SR / 5;  // 0.2 秒
        for (int i = 0; i < n; i++) {
            float t = (float)i / SR;
            float env = 1.0f - (float)i / n;             // 快速衰減
            float buzz = sinf(2.0f * 3.14159265f * 2400.0f * t)
                       + 0.5f * sinf(2.0f * 3.14159265f * 4800.0f * t);
            float crackle = ((float)rand() / RAND_MAX * 2.0f - 1.0f);
            buf[i] = (buzz * 0.25f + crackle * 0.45f) * env * 0.7f;
        }
        write_wav("assets/audio/zap.wav", buf, n, SR);
    }

    // 8. ui_click.wav - 短促點擊
    gen_sine(buf, SR / 16, 1000, SR, 0.4f);
    write_wav("assets/audio/ui_click.wav", buf, SR / 16, SR);

    // 9. win.wav - 上升琶音
    int win_samples = SR;
    float freqs[] = {523, 659, 784, 1047};  // C5, E5, G5, C6
    for (int i = 0; i < win_samples; i++) {
        float t = (float)i / SR;
        int note = (i * 4) / win_samples;
        if (note > 3) note = 3;
        buf[i] = sinf(2.0f * 3.14159265f * freqs[note] * t) * 0.4f * (1.0f - t * 0.3f);
    }
    write_wav("assets/audio/win.wav", buf, win_samples, SR);

    // 10. lose.wav - 下降音
    gen_sweep(buf, SR / 2, 400, 150, SR, 0.5f);
    write_wav("assets/audio/lose.wav", buf, SR / 2, SR);

    printf("\nDone! All SFX generated in assets/audio/\n");
    return 0;
}