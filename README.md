# TideWise: Necklace with Haptic Feedback for Chronic Pain

**Hackathon submission, built 9–11 January 2026**

> What if pain could be managed without demanding attention, and communicated without requiring explanation?

TideWise is a necklace that tracks neck pain and corrects posture, translating bodily states into a visible tide — subtle in social settings, precise in clinical care.

🔗 [Project Page](https://tsingliu.info/work/tidewise)

## Problem

For office workers with chronic neck pain, the body becomes a constant negotiator. Pain remains invisible, yet it shapes how we participate in work and social presence. Existing wearables for chronic neck pain only correct posture and overlook its social ramifications.

## Solution

A wearable that tracks neck pain and corrects posture, but most importantly translates bodily states into varying tides across different scenarios:

- **Peaceful waves** = low pain
- **Gushing waves** = high pain

## Hardware

- **Board:** Tuya T5-E1 with a 1.75" AMOLED touch display (CO5300 driver, CST9217 touch controller)
- **Platform:** ESP32-S3 based (T5AI module) with WiFi & Bluetooth connectivity
- **Sensors:** IMU for posture tracking, touch input for pain logging
- **Feedback:** Haptic motor for posture correction alerts

## Software

Built on the [TuyaOpen](https://github.com/tuya/TuyaOpen) IoT/AI development framework.

- **Display:** LVGL-based GUI with real-time animated wave visualizations
- **UI Interaction:** Bottom 2/3 of the screen mapped for touch-based pain input; haptic feedback echoes pain level
- **AI Integration:** Voice-enabled chatbot interface powered by LLM backends (ChatGPT, Claude, Gemini, Deepseek, Qwen)
- **Connectivity:** Tuya Cloud for remote monitoring, OTA updates, and data logging
- **Language:** C (embedded), with CMake/Kconfig build system

### Project Structure

```
apps/tuya.ai/your_chat_bot/       # Main application
├── src/
│   ├── tuya_main.c                # Entry point & device initialization
│   ├── app_chat_bot.c             # Core chatbot & interaction logic
│   ├── display/ui/
│   │   ├── ui_chatbot.c           # Chat-style GUI (light/dark themes)
│   │   └── ui_wechat.c            # WeChat-style bubble interface
│   ├── display2/                   # Enhanced display with GIF animations
│   ├── battery/                    # Battery management
│   └── camera/                     # Camera module support
├── assets/                         # Localization (en-US, zh-CN)
└── config/                         # Board-specific build configs
```

### Building

```bash
# Set up environment
source export.sh

# Build for the T5-E1 1.75" AMOLED board
python tos.py build apps/tuya.ai/your_chat_bot
```

## User Flow

1. **Putting on** — Wear the necklace; device initializes and connects
2. **Posture correction** — Haptic feedback alerts when posture deviates
3. **Pain logging** — Touch the screen to log current pain level
4. **Calibration** — System calibrates to individual pain thresholds
5. **Outward display** — Animated tide communicates pain state to those around you

## Team

| Name | Role |
|------|------|
| **Tsing Liu** | Project lead, UI/UX & industrial design |
| **Muntaser Syed** | Hardware & embedded development |
| **Alfred Sjöqvist** | Software & firmware development |
| **Noah Sedlik** | Hardware & prototyping |

**Tools:** Fusion 360, Figma, TuyaOpen SDK, LVGL

## License

This project is built on TuyaOpen, licensed under [Apache License 2.0](LICENSE).
