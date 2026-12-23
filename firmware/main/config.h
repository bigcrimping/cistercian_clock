#pragma once

#if !__has_include("secrets.h")
#error "main/secrets.h is missing: copy main/secrets.example.h to main/secrets.h and fill it in"
#endif
#include "secrets.h"

// Hours from UTC, fractions allowed (e.g. -5 for EST, 1 for CET, 5.5 for IST)
#define TIMEZONE_OFFSET 0

// Tried in turn until one answers (at most CONFIG_LWIP_SNTP_MAX_SERVERS)
#define NTP_SERVERS "pool.ntp.org", "time.google.com", "time.cloudflare.com"

// Network name of the clock, which is at http://HOSTNAME.local/
#define HOSTNAME "cistercian-clock"

// WiFi setup portal: name of its network, and how long after power-up it
// appears if the clock can't connect to the saved WiFi
#define SETUP_SSID    "Cistercian-Clock-Setup"
#define SETUP_DELAY_S 60

// Set to 1 to step through every LED mapping once at power-up
#define DEBUG_MAPPING_MODE 0

// ESP32-C3 pins
#define PIN_CLK  6
#define PIN_MOSI 7
#define PIN_SDA  4
#define PIN_SCL  5
#define PIN_OE   9                // PWM, active low, shared with the BOOT button
#define PINS_LE  { 10, 3, 1, 0 }  // CS0..CS3, one per MAX6969

// OE is active low: a LOWER duty (0-1023) gives a BRIGHTER display
#define DUTY_BRIGHTEST 200
#define DUTY_DIMMEST   1000

// Ambient light to brightness
#define LIGHT_GAIN       1.0f     // higher = more sensitive
#define LIGHT_OFFSET     0.0f     // lux
#define LIGHT_GAMMA      0.5f     // below 1.0 = more responsive in low light
#define BRIGHTNESS_LOG_K 30.0f
