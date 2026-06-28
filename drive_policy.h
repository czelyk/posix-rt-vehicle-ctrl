/*
 * Header: drive_policy.h
 * Beschreibung: Schnittstellendefinition für die heuristische Geschwindigkeitsregelung
 */

#ifndef DRIVE_POLICY_H
#define DRIVE_POLICY_H

#include <asm/types.h>

/* Zulässige Geschwindigkeitsgrenzen (Hardware-Limits) */
#define MIN_ALLOWED_SPEED 0x50
#define MAX_ALLOWED_SPEED 0x95

/* Bitmasken zur Erkennung der Streckentopologie */
#define is_drifting(s) (((s) & 0xf000) == 0x0000)
#define is_start(s)    (((s) & 0xf000) == 0x1000)
#define is_crossing(s) (((s) & 0xf000) == 0x2000)
#define is_curve(s)    (((s) & 0x8000) == 0x8000)

/* Öffentliche Funktionen des Regelmoduls */
void policy_set_profile(int profile_id);
unsigned char policy_get_target_speed(int segment_type, int segment_length, unsigned char base_speed);
unsigned char policy_handle_drift_recovery(unsigned char current_base_speed);

#endif /* DRIVE_POLICY_H */