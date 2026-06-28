/*
 * Modul: drive_policy.c (ehemals speed.c)
 * Beschreibung: Heuristische Geschwindigkeitsregelung und Fahrprofil-Verwaltung
 */

#include "drive_policy.h"

/* Sürüş Karakterleri (Fahrprofile) */
#define PROFILE_SAFE        0   // Anne sürüşü (Asla raydan çıkmaz, yavaş turlar)
#define PROFILE_BALANCED    1   // Standart sınav sürüşü (Senin rapordaki ayarlar)
#define PROFILE_AGGRESSIVE  2   // "Ya herro ya merro" sürüşü (Fizik sınırlarını zorlar)

/* Laboratuvarda test ederken burayı değiştiriyordunuz: */
static int current_profile = PROFILE_BALANCED;

void policy_set_profile(int profile_id) {
    if (profile_id >= PROFILE_SAFE && profile_id <= PROFILE_AGGRESSIVE) {
        current_profile = profile_id;
    }
}

unsigned char policy_get_target_speed(int segment_type, int segment_length, unsigned char base_speed) {
    int calculated_speed = (int)base_speed;

    switch (current_profile) {
        
        /* 1. TEMKİNLİ MOD (Sınavdan garanti 4.0 alıp geçmek isteyen öğrenci ayarı) */
        case PROFILE_SAFE:
            if (is_curve(segment_type))         calculated_speed -= 0x1A; // Viraja kağnı gibi girer
            else if (is_crossing(segment_type)) calculated_speed -= 0x12;
            else if (segment_length > 300)      calculated_speed += 0x08; // Düzlükte bile basmaz
            break;

        /* 2. DENGELİ MOD (Senin koddaki optimum ayarlar) */
        case PROFILE_BALANCED:
            if (is_curve(segment_type))         calculated_speed -= 0x14;
            else if (is_crossing(segment_type)) calculated_speed -= 0x0C;
            else {
                if (segment_length > 350)       calculated_speed += 0x15; // Uzun düzlük -> Turbo
                else if (segment_length < 150)  calculated_speed -= 0x05; // Kısa düzlük -> Temkin
            }
            break;

        /* 3. AGRESİF MOD (Rekor kırmaya çalışırken arabayı duvara çaktıran mod) */
        case PROFILE_AGGRESSIVE:
            if (is_curve(segment_type))         calculated_speed -= 0x0C; // Viraja dipgaz girer
            else if (is_crossing(segment_type)) calculated_speed -= 0x06;
            else if (segment_length > 200)      calculated_speed += 0x22; // Hayvan gibi turbo açar
            break;
    }

    /* Hardware Clipping (Arabanın fiziksel sınır koruması) */
    if (calculated_speed < MIN_ALLOWED_SPEED) calculated_speed = MIN_ALLOWED_SPEED;
    if (calculated_speed > MAX_ALLOWED_SPEED) calculated_speed = MAX_ALLOWED_SPEED;

    return (unsigned char)calculated_speed;
}

unsigned char policy_handle_drift_recovery(unsigned char current_base_speed) {
    /* Savrulma anında motoru boğarak arabayı raya geri oturtma katsayısı */
    int recovery = (int)current_base_speed - 0x08;
    return (recovery < MIN_ALLOWED_SPEED) ? MIN_ALLOWED_SPEED : (unsigned char)recovery;
}