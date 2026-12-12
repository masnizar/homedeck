// HomeDeck — home dashboard firmware for the Guition JC1060F570C (ESP32-S31, 7" 1024x600).
// The screens are in components/homedeck_ui and are shared with the simulator (sim/).
#include "core.h"
#include "device.h"
#include "display.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "ui.h"

void svc_init(void);

static const char *TAG = "homedeck";

// At each prayer time with azan on: the chosen recording (softer for Subuh), or a chime when the SD card
// has none. A short reminder chime azan_pre_min minutes before.
static void adhan_task(void *arg) {
    int last = -1;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (!svc_time_valid()) continue;
        const settings_t *s = svc_settings();
        dt_t n = now_local();
        int t[PR_N], now = n.h * 60 + n.mi;
        if (now == last) continue;
        prayer_times(n.y, n.m, n.d, t);
        for (int i = 0; i < PR_N; i++) {
            if (i == PR_SUNRISE || !s->adhan[i] || t[i] < 0) continue;
            if (now == t[i]) {
                char names[8][32];
                int nf = sound_azan_list(names, 8);
                ESP_LOGI(TAG, "azan %s", PRAYER[i]);
                if (nf) sound_play_azan(s->azan_file < nf ? s->azan_file : 0, i == PR_FAJR ? s->azan_subuh_vol : s->azan_vol);
                else sound_play(2);
                last = now;
            } else if (s->azan_pre_min && now == t[i] - s->azan_pre_min) {
                sound_play(1);
                last = now;
            }
        }
    }
}

void app_main(void) {
    esp_err_t r = nvs_flash_init();
    if (r == ESP_ERR_NVS_NO_FREE_PAGES || r == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    svc_init();
    ESP_ERROR_CHECK(display_init());
    display_set_brightness(svc_settings()->brightness);
    if (display_lock(-1)) {
        ui_start();
        display_unlock();
    }
    sound_init();     // also mounts the SD card
    photo_start();
    quran_start();
    net_start();
    voice_start();    // microphones, wake word, offline commands (after sound_init: shares the codec bus)
    family_start();   // web page needs the network stack
    xTaskCreatePinnedToCore(adhan_task, "adhan", 4096, NULL, 2, NULL, 1);
    ESP_LOGI(TAG, "running");
}
