#ifndef POSTURE_CLASSIFIER_H
#define POSTURE_CLASSIFIER_H

#include "posture_calibration.h"
#include <stdint.h>
#include <stdbool.h>

// ============================================================
// CONFIGURATION
// ============================================================
#define POSTURE_SAMPLE_RATE_HZ      10      // ~100ms loop
#define POSTURE_DT                  0.1f    // 1 / SAMPLE_RATE_HZ

// Complementary filter coefficient (0-1)
// Higher = trust gyro more (smoother, but drifts)
// Lower = trust accel more (noisier, but no drift)
#define POSTURE_FILTER_ALPHA        0.90f

// Pitch thresholds (degrees) - forward lean
#define THRESH_NEUTRAL_MAX          12.0f
#define THRESH_MILD_FLEX_MAX        25.0f
#define THRESH_MOD_FLEX_MAX         45.0f
#define THRESH_EXTENSION_MIN       -15.0f

// Roll thresholds (degrees) - side tilt
#define THRESH_ROLL_MILD            12.0f
#define THRESH_ROLL_SIGNIFICANT     20.0f

// Hysteresis to prevent state flickering
#define POSTURE_HYSTERESIS          4.0f

// Temporal thresholds (in samples at 10Hz)
#define STATIC_WARN_SAMPLES         (3 * 60 * POSTURE_SAMPLE_RATE_HZ)   // 3 minutes
#define POOR_ALERT_SAMPLES          (90 * POSTURE_SAMPLE_RATE_HZ / 10)  // 90 seconds (9 samples at 10Hz)

// Strain level scaling
#define STRAIN_ANGLE_WEIGHT         0.4f
#define STRAIN_DURATION_WEIGHT      0.5f
#define STRAIN_ASYMMETRY_WEIGHT     0.1f

// ============================================================
// POSTURE STATES
// ============================================================
typedef enum {
    POSTURE_NEUTRAL,
    POSTURE_MILD_FLEXION,
    POSTURE_MODERATE_FLEXION,
    POSTURE_SEVERE_FLEXION,
    POSTURE_EXTENSION,
    POSTURE_LEFT_TILT,
    POSTURE_RIGHT_TILT,
    POSTURE_COMBINED_RISK,      // Forward + tilt
    POSTURE_LYING,
    POSTURE_UNKNOWN
} posture_state_t;

// ============================================================
// HAPTIC TRIGGERS
// ============================================================
typedef struct {
    bool nudge;         // Gentle reminder (strain building)
    bool alert;         // Correct now (poor posture too long)
    bool urgent;        // Severe posture detected
    bool break_time;    // Static too long, time to move
} posture_haptic_t;

// ============================================================
// CLASSIFIER OUTPUT
// ============================================================
typedef struct {
    // Filtered angles (degrees)
    float pitch;                    // + = forward lean
    float roll;                     // + = right tilt
    
    // Classification
    posture_state_t state;
    const char *state_name;         // Human-readable state
    
    // Pain risk metrics
    uint8_t strain_level;           // 0-100 composite score
    uint32_t current_hold_ms;       // Time in current posture
    uint32_t flexion_total_ms;      // Cumulative forward lean this session
    float asymmetry_ratio;          // -1.0 (left bias) to +1.0 (right bias)
    
    // Haptic triggers
    posture_haptic_t haptic;
    
    // Motion detection
    bool is_static;                 // No significant movement
    bool is_lying;                  // Horizontal orientation detected
} posture_result_t;

// ============================================================
// CLASSIFIER STATE (internal)
// ============================================================
typedef struct {
    // Filtered angles
    float pitch_filtered;
    float roll_filtered;
    
    // Current classification
    posture_state_t current_state;
    uint32_t state_start_sample;
    
    // Temporal tracking
    uint32_t sample_count;
    uint32_t flexion_samples;       // Accumulated forward lean time
    uint32_t left_tilt_samples;     // For asymmetry calculation
    uint32_t right_tilt_samples;
    uint32_t static_samples;        // Consecutive static samples
    
    // Motion detection
    float prev_pitch;
    float prev_roll;
    
    // Haptic cooldown (prevent spam)
    uint32_t last_nudge_sample;
    uint32_t last_alert_sample;
    
    // Session stats
    uint32_t session_start_sample;
    
    // Initialization flag
    bool initialized;
} posture_classifier_t;

// ============================================================
// API
// ============================================================

/**
 * @brief Initialize the posture classifier
 * @param clf Classifier state to initialize
 */
void posture_clf_init(posture_classifier_t *clf);

/**
 * @brief Reset session statistics (call at start of tracking session)
 * @param clf Classifier state
 */
void posture_clf_reset_session(posture_classifier_t *clf);

/**
 * @brief Process one sample and classify posture
 * @param clf  Classifier state
 * @param cal  Calibration data (from posture_cal_finish)
 * @param data Raw IMU data (from qmi_data)
 * @return Posture analysis result
 * @note Call this at ~10Hz (in your 100ms timer callback)
 */
posture_result_t posture_clf_update(
    posture_classifier_t *clf,
    const posture_cal_data_t *cal,
    const qmi8658_data_t *data
);

/**
 * @brief Get string name for posture state
 * @param state Posture state enum
 * @return Human-readable string
 */
const char* posture_state_to_string(posture_state_t state);

/**
 * @brief Check if current posture is considered "poor" for pain risk
 * @param state Posture state
 * @return true if posture contributes to pain risk
 */
bool posture_is_poor(posture_state_t state);

#endif // POSTURE_CLASSIFIER_H