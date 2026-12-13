// ============================================================
// BGM 生成工具 - 產生簡單循環背景音樂
// 編譯: gcc gen_bgm.c -lm -o gen_bgm.exe
// ============================================================
#include <stdio.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// WAV 檔案標頭
#pragma pack(push, 1)
typedef struct {
    char riff[4];
    uint32_t size;
    char wave[4];
    char fmt[4];
    uint32_t fmt_size;
    uint16_t audio_format;
    uint16_t num_channels;
    uint32_t sample_rate;
    uint32_t byte_rate;
    uint16_t block_align;
    uint16_t bits_per_sample;
    char data[4];
    uint32_t data_size;
} WAVHeader;
#pragma pack(pop)

// 音符頻率（C 大調）
#define NOTE_C4  261.63
#define NOTE_D4  293.66
#define NOTE_E4  329.63
#define NOTE_F4  349.23
#define NOTE_G4  392.00
#define NOTE_A4  440.00
#define NOTE_B4  493.88
#define NOTE_C5  523.25
#define NOTE_D5  587.33
#define NOTE_E5  659.25
#define NOTE_F5  698.46

// 簡單旋律（C 大調，輕快）
static const float melody[] = {
    NOTE_C4, NOTE_E4, NOTE_G4, NOTE_C5,
    NOTE_G4, NOTE_E4, NOTE_C4, NOTE_E4,
    NOTE_D4, NOTE_F4, NOTE_A4, NOTE_D5,
    NOTE_A4, NOTE_F4, NOTE_D4, NOTE_F4,
    NOTE_E4, NOTE_G4, NOTE_C5, NOTE_E5,
    NOTE_C5, NOTE_G4, NOTE_E4, NOTE_G4,
    NOTE_F4, NOTE_A4, NOTE_C5, NOTE_F5,
    NOTE_C5, NOTE_A4, NOTE_F4, NOTE_A4
};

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
    hdr.audio_format = 1;
    hdr.num_channels = 1;
    hdr.sample_rate = sample_rate;
    hdr.bits_per_sample = 16;
    hdr.block_align = 2;
    hdr.byte_rate = sample_rate * 2;
    hdr.data_size = num_samples * 2;
    hdr.size = sizeof(WAVHeader) - 8 + num_samples * 2;

    fwrite(&hdr, sizeof(WAVHeader), 1, f);

    for (int i = 0; i < num_samples; i++) {
        int16_t val = (int16_t)(samples[i] * 32767);
        fwrite(&val, 2, 1, f);
    }

    fclose(f);
    printf("Generated: %s\n", filename);
}

int main(void) {
    const int SR = 44100;
    const int NOTE_DURATION = SR / 4;  // 每個音符 0.25 秒
    const int NUM_NOTES = sizeof(melody) / sizeof(melody[0]);
    const int TOTAL_SAMPLES = NOTE_DURATION * NUM_NOTES;

    float* buf = malloc(TOTAL_SAMPLES * sizeof(float));
    if (!buf) {
        printf("Error: Cannot allocate buffer\n");
        return 1;
    }

    printf("Generating BGM...\n");

    // 生成旋律
    for (int i = 0; i < TOTAL_SAMPLES; i++) {
        int note_idx = i / NOTE_DURATION;
        if (note_idx >= NUM_NOTES) note_idx = NUM_NOTES - 1;

        float freq = melody[note_idx];
        float t = (float)(i % NOTE_DURATION) / SR;

        // 主旋律（正弦波）
        float sample = sinf(2.0f * 3.14159265f * freq * t) * 0.3f;

        // 加入輕微的泛音
        sample += sinf(2.0f * 3.14159265f * freq * 2.0f * t) * 0.1f;

        // 包絡（淡入淡出）
        float envelope = 1.0f;
        float note_t = (float)(i % NOTE_DURATION) / NOTE_DURATION;
        if (note_t < 0.1f) envelope = note_t / 0.1f;
        else if (note_t > 0.9f) envelope = (1.0f - note_t) / 0.1f;

        buf[i] = sample * envelope;
    }

    write_wav("assets/audio/bgm.wav", buf, TOTAL_SAMPLES, SR);

    free(buf);
    printf("\nDone! BGM generated in assets/audio/\n");
    return 0;
}