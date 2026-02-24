#ifndef __BUZZ_H__
#define __BUZZ_H__

#define VIB_MOTOR 47
#define PULSE_TIME_MS 400

void tuya_pulse_init();
void pulse(int count, int duration_ms);
void pulse_stop(void);
void buzz_brief(int duration_ms);  // Brief haptic feedback (auto-stops)

#endif /* __BUZZ_H__ */
