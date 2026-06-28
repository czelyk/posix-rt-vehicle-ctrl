/* --- COMPILER FIXES --- */
#define _POSIX_C_SOURCE 200809L 
#include <signal.h>
/* ---------------------- */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
#include <sys/time.h>
#include <asm/types.h>

/* --- TUNING SETTINGS --- */
#define START_SPEED     0x75
#define MAX_SPEED       0x95  
#define MIN_SPEED       0x50

#define PENALTY_CURVE    0x14  
#define PENALTY_CROSSING 0x0C  
#define PENALTY_SHORT    0x05  
#define TURBO_BONUS      0x15  

#define LENGTH_THRESHOLD 150   
#define LONG_STRAIGHT    350   

/* --- GLOBAL VARIABLES --- */
static int fd_car = 0;   
static int fd_opp = 0;   

static unsigned char base_speed = START_SPEED;

/* Track Data Structure */
typedef struct _segment track_segment_t;
struct _segment {
    int type;
    int length;
    struct _segment *next;
};
static track_segment_t *track_head = NULL;

/* Tracking Pointers (Shared with Thread) */
static track_segment_t *opponent_pos = NULL; 
static track_segment_t *my_global_pos = NULL; // Global pointer for thread visibility
static struct timespec opponent_time;        

/* --- HELPER FUNCTIONS --- */
unsigned long timespec_to_ulong_microseconds(struct timespec *ts) {
    return (ts->tv_sec * 1000000) + (ts->tv_nsec / 1000);
}

static void set_speed( int fd, int speed ) {
    if( fd > 0 ) write( fd, &speed, sizeof(speed) );
}

static void exit_handler( int signr ) {
    set_speed( fd_car, 0x0 );
    printf("\n[SYSTEM] Race terminated safely via Signal.\n");
    exit( 0 );
}

static track_segment_t *add_segment( int type, int length ) {
    track_segment_t *ptr, *new_seg;
    new_seg = malloc( sizeof(track_segment_t) );
    new_seg->type = type; new_seg->length = length; new_seg->next = track_head;
    if( track_head == NULL ) { track_head = new_seg; new_seg->next = new_seg; return track_head; }
    for( ptr = track_head; ptr->next != track_head; ptr = ptr->next );
    ptr->next = new_seg;
    return new_seg->next;
}

static __u16 read_with_timestamp( int fd, unsigned long *ts_micro ) {
    struct timespec ts; __u16 state;
    if (read( fd, &state, sizeof(state) ) < 0) return 0;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    if(ts_micro) *ts_micro = (ts.tv_sec * 1000000) + (ts.tv_nsec / 1000);
    return state;
}

static inline int is_drifting( __u16 s ) { return (s & 0xf000) == 0x0000; }
static inline int is_start( __u16 s )    { return (s & 0xf000) == 0x1000; }
static inline int is_crossing( __u16 s ) { return (s & 0xf000) == 0x2000; }
static inline int is_curve( __u16 s )    { return (s & 0x8000) == 0x8000; }

/* --- PHASE 1: EXPLORATION (MAPPING) --- */
static void exploration( int fd ) {
    __u16 prev, curr;
    unsigned long t_curr, t_prev;
    int laps = 0, len, total_len = 0, vel;
    printf("[SYSTEM] EXPLORATION STARTED...\n");

    do { prev = read_with_timestamp( fd, &t_prev ); } while( !is_start(prev) );
    
    while( laps < 2 ) {
        do { curr = read_with_timestamp( fd, &t_curr ); } while( is_drifting(curr) );

        if( curr == prev ) {
            if (t_curr > t_prev) vel = 22000000 / (t_curr - t_prev); else vel = 0;
            if( is_start(curr) ) {
                laps++; total_len = 0;
                printf("[EXPLORE] Lap %d Complete.\n", laps);
            }
        } else {
            len = vel * (t_curr - t_prev) / 1000000;
            total_len += len;
            add_segment( curr, len );
            printf("[MAP] Added Segment: 0x%04x (Len: %d mm)\n", curr, len);
        }
        prev = curr; t_prev = t_curr;
    }
}

/* --- OPPONENT TRACKER THREAD (FAST REACTION) --- */
void *opponent_thread_func(void *arg) {
    __u16 raw_val, old=0;

    printf("[THREAD] Opponent tracker started...\n");

    opponent_pos = track_head;
    while(1) {
        // Precise reading logic (filtering duplicates)
        do {
            if (read(fd_opp, &raw_val, sizeof(raw_val)) < 0) {
                break;
            }
        } while (old == raw_val);
        
        old = raw_val;
        clock_gettime(CLOCK_MONOTONIC, &opponent_time);

        // Debug output
        printf("[OPP-RAW] opponent changed position: 0x%04x\n", raw_val);
        
        // ID Mapping (using 0x0800 mask as identified in tests)
        while (opponent_pos->type == (raw_val ^ 0x0800)) { 
             printf("[OPP-MATCH] Map ID: 0x%04x - raw_val: 0x%04x\n", opponent_pos->type, raw_val);
             opponent_pos = opponent_pos->next;
        }
        
        /* --- ASYNCHRONOUS BRAKE INTERVENTION --- */
        /* Eliminates latency caused by blocking I/O in main loop */
        if (my_global_pos != NULL && opponent_pos == my_global_pos) {
            
            struct timespec now;
            clock_gettime(CLOCK_MONOTONIC, &now);
            unsigned long diff = timespec_to_ulong_microseconds(&now) - timespec_to_ulong_microseconds(&opponent_time);
            
            if (diff < 2500000UL) {
                printf("[THREAD] !!! FAST REACTION BRAKE !!! Diff: %ld us\n", diff);
                set_speed(fd_car, 0x0b); // EMERGENCY BRAKE
            }
        }
    }
    return NULL;
}

/* --- MAIN LOOP COLLISION CHECK (Safety Backup) --- */
static void avoid_collision(track_segment_t *my_current_pos) {
    if (opponent_pos == NULL) return;

    if (my_current_pos == opponent_pos)
    {
        struct timespec acctime;
        if (clock_gettime(CLOCK_MONOTONIC, &acctime)) return;

        unsigned long timediff_mic_sec = timespec_to_ulong_microseconds(&acctime) - timespec_to_ulong_microseconds(&opponent_time);

        printf("[COLL-WARN] SAME SEGMENT! Time Diff: %ld us\n", timediff_mic_sec);

        // Low latency check loop
        struct timespec sleeptime;
        sleeptime.tv_sec = 0;
        sleeptime.tv_nsec = 10000000; // 10ms

        while (my_current_pos == opponent_pos && timediff_mic_sec < 2500000UL) {
            printf("\n!!! COLLISION RISK !!! BRAKING... Diff: %ld us\n", timediff_mic_sec);
            
            set_speed(fd_car, 0x0b); // BRAKE

            clock_nanosleep(CLOCK_MONOTONIC, 0, &sleeptime, NULL);

            if (clock_gettime(CLOCK_MONOTONIC, &acctime)) return;
            timediff_mic_sec = timespec_to_ulong_microseconds(&acctime) - timespec_to_ulong_microseconds(&opponent_time);
        }

        // Resume
        if (timediff_mic_sec >= 2500000UL) {
            printf("[COLL-SAFE] Distance is safe (%ld us). Resuming.\n", timediff_mic_sec);
            set_speed(fd_car, 0x0c);
        } else {
            printf("[COLL-SAFE] Path cleared (Opponent moved).\n");
            set_speed(fd_car, 0x0c);
        }
    }
}

/* --- PHASE 2: RACE TRACKING --- */
static void race_tracking(int laps_rem) {
    track_segment_t *my_pos = track_head;
    my_global_pos = track_head; // Initialize global pointer

    __u16 curr, last = 0;
    unsigned long t;
    int target_speed;

    read_with_timestamp(fd_car, &t);
    set_speed(fd_car, base_speed);

    do {
        curr = read_with_timestamp(fd_car, &t);

        if (is_drifting(curr)) {
            printf("[DRIFT] Drift detected!\n");
            set_speed(fd_car, base_speed - 0x05);
            continue;
        }

        if (curr != last) {
            // Update Map Position
            if (curr == my_pos->next->type) my_pos = my_pos->next;
            else if (curr != my_pos->type) {
                track_segment_t *s = track_head;
                int f = 0;
                do { if (s->type == curr) { my_pos = s; f=1; break; } s = s->next; } while (s != track_head);
                if (!f) my_pos = track_head;
            }

            // Update Global Pointer for Thread Visibility
            my_global_pos = my_pos;

            printf("[RACE] Entering Segment: 0x%04x\n", my_pos->type);

            // Synchronous Collision Check (Backup)
            avoid_collision(my_pos);

            // Speed Calculation
            target_speed = base_speed;

            if (is_curve(my_pos->type)) {
                target_speed -= PENALTY_CURVE;
            }
            else if (is_crossing(my_pos->type)) {
                target_speed -= PENALTY_CROSSING;
            }
            else {
                if (my_pos->length > LONG_STRAIGHT) target_speed += TURBO_BONUS;
                else if (my_pos->length < LENGTH_THRESHOLD) target_speed -= PENALTY_SHORT;
            }

            if (target_speed < MIN_SPEED) target_speed = MIN_SPEED;
            if (target_speed > MAX_SPEED) target_speed = MAX_SPEED;

            set_speed(fd_car, target_speed);

            if (is_start(curr)) {
                laps_rem--;
                printf("====== LAP COMPLETED! Remaining: %d ======\n", laps_rem);
                if (base_speed < MAX_SPEED) {
                    base_speed += 0x02;
                    printf(">>> Speed Increased to: 0x%x\n", base_speed);
                }
            }
            last = curr;
        }
    } while (laps_rem > 0);
}

int main(int argc, char **argv) {
    pthread_t thread_id;
    struct sigaction sa;

    printf("[SYSTEM] Opening car file...\n");
    fd_car = open("/dev/Carrera", O_RDWR);
    if (fd_car < 0) { perror("[ERROR] Cannot open /dev/Carrera"); return -1; }

    printf("[SYSTEM] Opening opponent file...\n");
    fd_opp = open("/dev/Carrera.other", O_RDONLY);
    if (fd_opp < 0) {
        printf("[WARNING] Opponent file NOT FOUND! Solo race mode.\n");
        exit( -1 );
    }

    if (argc > 1) base_speed = (unsigned char)strtoul(argv[1], NULL, 0);

    sa.sa_handler = exit_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);

    set_speed(fd_car, base_speed);
    exploration(fd_car);
    
    // Start Opponent Tracker Thread
    if (pthread_create(&thread_id, NULL, opponent_thread_func, NULL) != 0) {
            printf("[ERROR] Failed to create thread!\n");
    }
    printf("[SYSTEM] Starting Opponent Thread...\n");

    printf("\n[SYSTEM] RACE STARTED with Base Speed: 0x%x\n", base_speed);
    race_tracking(20);

    set_speed(fd_car, 0x0);
    return 0;
}