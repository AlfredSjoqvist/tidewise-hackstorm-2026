/**
* @file buzz.c
* @brief Control a vibration motor to pulse a specified number of times.
* This file provides functions to initialize the motor and trigger pulsing.
* The motor is connected to GPIO pin 47.
*
* To use:
*
* call tuya_pulse_init() once to initialize the motor and timers.
* call pulse(count) to make the motor pulse 'count' times.
*
* Each pulse lasts 400ms on and 400ms off and can be changed
*/
#include "buzz.h"
#include "tkl_gpio.h"
#include "tkl_system.h"

// do I need to include these...?
#include "tal_api.h"
#include "tkl_output.h"
#include "tal_sw_timer.h"

static void _tuya_pulse_on(TIMER_ID timer_id, void *arg);
static void _tuya_pulse_off(TIMER_ID timer_id, void *arg);
static void _brief_buzz_off_callback(void *user_data, void *timer_id);

int pulse_count = 0;
int global_duration_ms = 100;

TIMER_ID  pulse_on_timer_id = NULL;
TIMER_ID pulse_off_timer_id = NULL;
static TIMER_ID brief_buzz_timer_id = NULL;

void tuya_pulse_init() {
  TUYA_GPIO_BASE_CFG_T pin_cfg = {
    .mode = TUYA_GPIO_PUSH_PULL,
    .direct = TUYA_GPIO_OUTPUT,
    .level = TUYA_GPIO_LEVEL_LOW
  };
  tkl_gpio_init(VIB_MOTOR, &pin_cfg);
  tal_sw_timer_create(_tuya_pulse_on, NULL,  &pulse_on_timer_id);
  tal_sw_timer_create(_tuya_pulse_off, NULL, &pulse_off_timer_id);
}

void _tuya_pulse_off(TIMER_ID timer_id, void *arg) {
  (void)timer_id;
  (void)arg;
  tal_sw_timer_stop(pulse_off_timer_id);
  tkl_gpio_write(VIB_MOTOR, TUYA_GPIO_LEVEL_LOW);
  // Only start next cycle if pulse_count > 0, otherwise stop
  if (pulse_count > 0) {
    tal_sw_timer_start(pulse_on_timer_id, global_duration_ms, TAL_TIMER_CYCLE);
  } else {
    // Stop the cycle - all pulses are done
    tal_sw_timer_stop(pulse_on_timer_id);
  }
}

void _tuya_pulse_on(TIMER_ID timer_id, void *arg) {
  (void)timer_id;
  (void)arg;
  tal_sw_timer_stop(pulse_on_timer_id);
  if (pulse_count <= 0) {
    return;
  } else {
    pulse_count -= 1;
  }
  tkl_gpio_write(VIB_MOTOR, TUYA_GPIO_LEVEL_HIGH);
  tal_sw_timer_start(pulse_off_timer_id, global_duration_ms, TAL_TIMER_CYCLE);
}

void pulse(int count, int duration_ms) {
  if (pulse_count != 0) {
    return;
  }
  pulse_count = count;
  global_duration_ms = duration_ms;
  _tuya_pulse_on(NULL, NULL);  // Call directly to start the pulse sequence
}

void pulse_stop(void) {
  // Stop both timers to prevent continuous buzzing
  tal_sw_timer_stop(pulse_on_timer_id);
  tal_sw_timer_stop(pulse_off_timer_id);
  // Reset pulse count and turn off motor
  pulse_count = 0;
  tkl_gpio_write(VIB_MOTOR, TUYA_GPIO_LEVEL_LOW);
}

// Timer callback to turn off brief buzz
static void _brief_buzz_off_callback(void *user_data, void *timer_id) {
  (void)user_data;
  (void)timer_id;
  // Turn off the motor
  tkl_gpio_write(VIB_MOTOR, TUYA_GPIO_LEVEL_LOW);
  // Stop the timer (one-shot, so this should be called once)
  if (brief_buzz_timer_id != NULL) {
    tal_sw_timer_stop(brief_buzz_timer_id);
  }
}

// Brief haptic feedback - turns motor on for a short duration then automatically off
void buzz_brief(int duration_ms) {
  // Stop any existing brief buzz timer
  if (brief_buzz_timer_id != NULL) {
    tal_sw_timer_stop(brief_buzz_timer_id);
  } else {
    // Create timer if it doesn't exist
    tal_sw_timer_create(_brief_buzz_off_callback, NULL, &brief_buzz_timer_id);
  }
  
  // Turn motor on
  tkl_gpio_write(VIB_MOTOR, TUYA_GPIO_LEVEL_HIGH);
  
  // Start timer to turn it off after duration_ms (one-shot)
  tal_sw_timer_start(brief_buzz_timer_id, duration_ms, TAL_TIMER_ONCE);
}
