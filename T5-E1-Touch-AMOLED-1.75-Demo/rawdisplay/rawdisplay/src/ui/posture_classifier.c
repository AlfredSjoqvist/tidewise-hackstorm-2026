#include "posture_classifier.h"
#include <math.h>
#include <string.h>

// ============================================================
// HELPERS
// ============================================================
static inline float rad_to_deg(float rad) {
    return rad * (180.0f / M_PI);
}

static inline float abs_f(float x) {
    return (x < 0.0f) ? -x : x;
}

static inline float clamp_f(float val, float min_val, float max_val) {
    if (val < min_val) return min_val;
    if (val > max_val) return max_val;
    return val;
}

static inline float map_range(float val, float in_min, float in_max, float out_min, float out_max) {
    val = clamp_f(val, in_min, in_max);
    return (val - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

// ============================================================
// STATE NAME LOOKUP
// ============================================================
static const char* state_names[] = {
    "Neutral",
    "Mild Forward",
    "Moderate Forward",
    "Severe Forward",
    "Extension",
    "Left Tilt",
    "Right Tilt",
    "Combined Risk",
    "Lying",
    "Unknown"
};

const char* posture_state_to_string(posture_state_t state) {
    if (state > POSTURE_UNKNOWN) {
        return "Invalid";
    }
    return state_names[state];
}

bool posture_is_poor(posture_state_t state) {
    return (state == POSTURE_MILD_FLEXION ||
            state == POSTURE_MODERATE_FLEXION ||
            state == POSTURE_SEVERE_FLEXION ||
            state == POSTURE_COMBINED_RISK);
}

// ============================================================
// INITIALIZATION
// ============================================================
void posture_clf_init(posture_classifier_t *clf) {
    memset(clf, 0, sizeof(posture_classifier_t));
    clf->current_state = POSTURE_UNKNOWN;
    clf->initialized = false;
}

void posture_clf_reset_session(posture_classifier_t *clf) {
    clf->session_start_sample = clf->sample_count;
    clf->flexion_samples = 0;
    clf->left_tilt_samples = 0;
    clf->right_tilt_samples = 0;
}

// ============================================================
// LYING DETECTION
// ============================================================
static bool detect_lying(float ax, float ay, float az) {
    float gravity_mag = sqrtf(ax*ax + ay*ay + az*az);
    if (gravity_mag < 0.1f) return false;
    
    float az_norm = abs_f(az) / gravity_mag;
    return (az_norm < 0.5f);
}

// ============================================================
// POSTURE CLASSIFICATION WITH HYSTERESIS
// ============================================================
static posture_state_t classify_posture(
    float pitch, 
    float roll, 
    posture_state_t prev_state,
    bool is_lying
) {
    if (is_lying) {
        return POSTURE_LYING;
    }
    
    float h = POSTURE_HYSTERESIS;
    float abs_roll = abs_f(roll);
    
    bool significant_forward = (pitch > THRESH_NEUTRAL_MAX);
    bool significant_tilt = (abs_roll > THRESH_ROLL_MILD);
    
    if (significant_forward && significant_tilt) {
        return POSTURE_COMBINED_RISK;
    }
    
    if (abs_roll > THRESH_ROLL_SIGNIFICANT) {
        return (roll > 0) ? POSTURE_RIGHT_TILT : POSTURE_LEFT_TILT;
    }
    
    float thresh_neutral = THRESH_NEUTRAL_MAX;
    float thresh_mild = THRESH_MILD_FLEX_MAX;
    float thresh_mod = THRESH_MOD_FLEX_MAX;
    float thresh_ext = THRESH_EXTENSION_MIN;
    
    switch (prev_state) {
        case POSTURE_NEUTRAL:
            thresh_neutral += h;
            break;
        case POSTURE_MILD_FLEXION:
            thresh_neutral -= h;
            thresh_mild += h;
            break;
        case POSTURE_MODERATE_FLEXION:
            thresh_mild -= h;
            thresh_mod += h;
            break;
        case POSTURE_SEVERE_FLEXION:
            thresh_mod -= h;
            break;
        case POSTURE_EXTENSION:
            thresh_ext += h;
            break;
        default:
            break;
    }
    
    if (pitch < thresh_ext) {
        return POSTURE_EXTENSION;
    } else if (pitch <= thresh_neutral) {
        return POSTURE_NEUTRAL;
    } else if (pitch <= thresh_mild) {
        return POSTURE_MILD_FLEXION;
    } else if (pitch <= thresh_mod) {
        return POSTURE_MODERATE_FLEXION;
    } else {
        return POSTURE_SEVERE_FLEXION;
    }
}

// ============================================================
// STRAIN LEVEL CALCULATION
// ============================================================
static uint8_t calculate_strain(
    float pitch,
    uint32_t hold_samples,
    float asymmetry
) {
    float angle_factor = map_range(pitch, THRESH_NEUTRAL_MAX, THRESH_MOD_FLEX_MAX, 0.0f, 100.0f);
    if (pitch < THRESH_NEUTRAL_MAX) angle_factor = 0.0f;
    
    float duration_factor = map_range(
        (float)hold_samples, 
        0.0f, 
        (float)STATIC_WARN_SAMPLES, 
        0.0f, 
        100.0f
    );
    
    float asymmetry_factor = abs_f(asymmetry) * 100.0f;
    
    float strain = (angle_factor * STRAIN_ANGLE_WEIGHT) +
                   (duration_factor * STRAIN_DURATION_WEIGHT) +
                   (asymmetry_factor * STRAIN_ASYMMETRY_WEIGHT);
    
    return (uint8_t)clamp_f(strain, 0.0f, 100.0f);
}

// ============================================================
// HAPTIC TRIGGER LOGIC
// ============================================================
static posture_haptic_t evaluate_haptics(
    posture_classifier_t *clf,
    posture_state_t state,
    uint8_t strain_level,
    uint32_t hold_samples,
    bool is_static
) {
    posture_haptic_t haptic = {false, false, false, false};
    
    uint32_t now = clf->sample_count;
    
    const uint32_t nudge_cooldown = 30 * POSTURE_SAMPLE_RATE_HZ;
    const uint32_t alert_cooldown = 60 * POSTURE_SAMPLE_RATE_HZ;
    
    if (state == POSTURE_SEVERE_FLEXION) {
        haptic.urgent = true;
    }
    
    if (posture_is_poor(state) && hold_samples > POOR_ALERT_SAMPLES) {
        if ((now - clf->last_alert_sample) > alert_cooldown) {
            haptic.alert = true;
            clf->last_alert_sample = now;
        }
    }
    
    if (strain_level > 30 && strain_level <= 60) {
        if ((now - clf->last_nudge_sample) > nudge_cooldown) {
            haptic.nudge = true;
            clf->last_nudge_sample = now;
        }
    }
    
    if (is_static && clf->static_samples > STATIC_WARN_SAMPLES) {
        haptic.break_time = true;
        clf->static_samples = 0;
    }
    
    return haptic;
}

// ============================================================
// MAIN UPDATE FUNCTION
// ============================================================
posture_result_t posture_clf_update(
    posture_classifier_t *clf,
    const posture_cal_data_t *cal,
    const qmi8658_data_t *data
) {
    posture_result_t result;
    memset(&result, 0, sizeof(result));
    
    if (!cal || !cal->is_valid) {
        result.state = POSTURE_UNKNOWN;
        result.state_name = "Uncalibrated";
        return result;
    }
    
    clf->sample_count++;
    
    // 1. Get angles from accelerometer
    float pitch_accel, roll_accel;
    posture_cal_get_angles(cal, 
                           data->accelX, data->accelY, data->accelZ,
                           &pitch_accel, &roll_accel);
    
    // 2. Get corrected gyro readings
    float gx, gy, gz;
    posture_cal_apply_gyro(cal, 
                           data->gyroX, data->gyroY, data->gyroZ,
                           &gx, &gy, &gz);
    
    float gx_dps = rad_to_deg(gx);
    float gy_dps = rad_to_deg(gy);
    
    // 3. Complementary filter fusion
    if (!clf->initialized) {
        clf->pitch_filtered = pitch_accel;
        clf->roll_filtered = roll_accel;
        clf->initialized = true;
    } else {
        float pitch_gyro = clf->pitch_filtered + (gx_dps * POSTURE_DT);
        float roll_gyro = clf->roll_filtered + (gy_dps * POSTURE_DT);
        
        clf->pitch_filtered = (POSTURE_FILTER_ALPHA * pitch_gyro) + 
                              ((1.0f - POSTURE_FILTER_ALPHA) * pitch_accel);
        clf->roll_filtered = (POSTURE_FILTER_ALPHA * roll_gyro) + 
                             ((1.0f - POSTURE_FILTER_ALPHA) * roll_accel);
    }
    
    clf->pitch_filtered = clamp_f(clf->pitch_filtered, -90.0f, 90.0f);
    clf->roll_filtered = clamp_f(clf->roll_filtered, -90.0f, 90.0f);
    
    // 4. Motion detection
    float pitch_delta = abs_f(clf->pitch_filtered - clf->prev_pitch);
    float roll_delta = abs_f(clf->roll_filtered - clf->prev_roll);
    
    bool is_static = (pitch_delta < 1.0f) && (roll_delta < 1.0f);
    
    if (is_static) {
        clf->static_samples++;
    } else {
        clf->static_samples = 0;
    }
    
    clf->prev_pitch = clf->pitch_filtered;
    clf->prev_roll = clf->roll_filtered;
    
    // 5. Lying detection
    bool is_lying = detect_lying(data->accelX, data->accelY, data->accelZ);
    
    // 6. Classify posture
    posture_state_t new_state = classify_posture(
        clf->pitch_filtered,
        clf->roll_filtered,
        clf->current_state,
        is_lying
    );
    
    // 7. Track state transitions
    if (new_state != clf->current_state) {
        clf->current_state = new_state;
        clf->state_start_sample = clf->sample_count;
    }
    
    uint32_t hold_samples = clf->sample_count - clf->state_start_sample;
    
    // 8. Accumulate temporal metrics
    if (posture_is_poor(new_state)) {
        clf->flexion_samples++;
    }
    
    if (clf->roll_filtered < -THRESH_ROLL_MILD) {
        clf->left_tilt_samples++;
    } else if (clf->roll_filtered > THRESH_ROLL_MILD) {
        clf->right_tilt_samples++;
    }
    
    uint32_t total_tilt = clf->left_tilt_samples + clf->right_tilt_samples;
    float asymmetry = 0.0f;
    if (total_tilt > 0) {
        asymmetry = (float)(clf->right_tilt_samples - clf->left_tilt_samples) / (float)total_tilt;
    }
    
    // 9. Calculate strain level
    uint8_t strain = calculate_strain(
        clf->pitch_filtered,
        hold_samples,
        asymmetry
    );
    
    // 10. Evaluate haptic triggers
    posture_haptic_t haptic = evaluate_haptics(
        clf, new_state, strain, hold_samples, is_static
    );
    
    // 11. Populate result
    result.pitch = clf->pitch_filtered;
    result.roll = clf->roll_filtered;
    result.state = new_state;
    result.state_name = posture_state_to_string(new_state);
    result.strain_level = strain;
    result.current_hold_ms = (hold_samples * 1000) / POSTURE_SAMPLE_RATE_HZ;
    result.flexion_total_ms = (clf->flexion_samples * 1000) / POSTURE_SAMPLE_RATE_HZ;
    result.asymmetry_ratio = asymmetry;
    result.haptic = haptic;
    result.is_static = is_static;
    result.is_lying = is_lying;
    
    return result;
}