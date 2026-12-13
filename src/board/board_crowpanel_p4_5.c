// Elecrow CrowPanel Advanced 5" ESP32-P4 (DHE04005D) board support. Compiled
// only for -DBOARD_CROWPANEL_P4_5 (set automatically by src/CMakeLists.txt
// when the IDF target is esp32p4).
//
// Verified against Elecrow's own P4 sources
// (Elecrow-RD/-CrowPanel-Advanced-5inch-ESP32-P4-HMI-AI-Display-800x480-IPS-
// Touch-Screen: factory_sourcecode/V1.0 and example/V1.0 IDF + Arduino):
//   * Housekeeping is an STC8H1K28 MCU at I2C 0x2F with a register model:
//       0x18 + n  write  GPIO out n  (0 TP_RST, 1 CSI_RST, 2 AUDIO_SD,
//                                     3 LCD_BL_POWER)
//       0x20 + n  write  PWM n       (0 = LCD backlight, duty 0..100)
//     Not the S3 Advance's 0x30 brightness-byte STC8 -- different firmware,
//     different address, different encoding (0 = OFF, 100 = full here).
//   * I2C on GPIO45/46, GT911 INT on GPIO42.
//   * The radio is an ESP32-C6 on SDIO (ESP-Hosted); nothing to do for it
//     here -- esp_wifi_remote makes wifi.c's esp_wifi_* calls go there.
#include "board.h"

#if defined(BOARD_CROWPANEL_P4_5)

#include <stdint.h>

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "board";

#define STC8_ADDR 0x2F
#define STC8_REG_SET_GPIO 0x18
#define STC8_REG_SET_PWM 0x20

#define STC8_OUT_TP_RST 0
#define STC8_OUT_AUDIO_SD 2
#define STC8_PWM_LCD_BL 0

#define BL_DUTY_MAX 100u

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_stc8;
static esp_ldo_channel_handle_t s_ldo_io;

static esp_err_t stc8_write(uint8_t reg, uint8_t val)
{
    if (s_stc8 == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    const uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(s_stc8, buf, sizeof(buf), 100);
}

static esp_err_t bl_duty(uint8_t duty)
{
    return stc8_write(STC8_REG_SET_PWM + STC8_PWM_LCD_BL, duty);
}

esp_err_t board_init(void)
{
    // IO power domain first (SD slot 0, I2C, TP_INT all sit on 39..48).
    // Elecrow's factory firmware does this before anything else; the lessons
    // skip it and get away with the bootloader's default, so failure here is
    // logged, not fatal.
    const esp_ldo_channel_config_t ldo_cfg = {
        .chan_id = BOARD_LDO_IO_CHAN,
        .voltage_mv = BOARD_LDO_IO_MV,
    };
    esp_err_t lerr = esp_ldo_acquire_channel(&ldo_cfg, &s_ldo_io);
    if (lerr != ESP_OK) {
        ESP_LOGW(TAG, "LDO%d -> %d mV: %s", BOARD_LDO_IO_CHAN, BOARD_LDO_IO_MV,
                 esp_err_to_name(lerr));
    }

    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = BOARD_I2C_GPIO_SDA,
        .scl_io_num = BOARD_I2C_GPIO_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &s_bus), TAG, "i2c bus");

    const bool has_stc8 = i2c_master_probe(s_bus, STC8_ADDR, 100) == ESP_OK;
    if (has_stc8) {
        const i2c_device_config_t cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = STC8_ADDR,
            .scl_speed_hz = 400000,
        };
        ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(s_bus, &cfg, &s_stc8), TAG, "stc8 dev");
    } else {
        // No backlight control without it, but the panel and touch still
        // work, so keep booting: a dark-but-alive board is easier to debug
        // over the console than a reboot loop.
        ESP_LOGE(TAG, "STC8 not found at 0x%02X on I2C %d/%d - no backlight control",
                 STC8_ADDR, BOARD_I2C_GPIO_SDA, BOARD_I2C_GPIO_SCL);
    }

    // Backlight OFF until app_main has drawn the first frame. Only the PWM is
    // touched -- Elecrow's code never writes LCD_BL_POWER, and its polarity
    // is undocumented, so the rail is left at the STC8's power-on state.
    (void)bl_duty(0);
    // Amp off (AUDIO_SD high = shutdown, per Elecrow's bsp_audio: it writes
    // !enable). This panel makes no sound.
    (void)stc8_write(STC8_REG_SET_GPIO + STC8_OUT_AUDIO_SD, 1);

    // GT911 address latch: INT low across the reset pulse selects 0x5D. RST
    // is driven through the STC8 AND on GPIO36 (Elecrow's examples name it);
    // display.c probes both addresses afterwards in case neither landed.
    const gpio_config_t out_cfg = {
        .pin_bit_mask = (1ULL << BOARD_GPIO_TP_IRQ) | (1ULL << BOARD_GPIO_TP_RST_ALT),
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&out_cfg), TAG, "tp pins");
    gpio_set_level(BOARD_GPIO_TP_IRQ, 0);
    gpio_set_level(BOARD_GPIO_TP_RST_ALT, 0);
    (void)stc8_write(STC8_REG_SET_GPIO + STC8_OUT_TP_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(BOARD_GPIO_TP_RST_ALT, 1);
    (void)stc8_write(STC8_REG_SET_GPIO + STC8_OUT_TP_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(60));

    // Release INT so the GT911 can drive it.
    const gpio_config_t in_cfg = {
        .pin_bit_mask = 1ULL << BOARD_GPIO_TP_IRQ,
        .mode = GPIO_MODE_INPUT,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&in_cfg), TAG, "tp int in");

    const bool at_5d = i2c_master_probe(s_bus, 0x5D, 50) == ESP_OK;
    const bool at_14 = !at_5d && i2c_master_probe(s_bus, 0x14, 50) == ESP_OK;
    ESP_LOGI(TAG, "board init done (I2C %d/%d, STC8 %s, GT911 %s)", BOARD_I2C_GPIO_SDA,
             BOARD_I2C_GPIO_SCL, has_stc8 ? "ok" : "MISSING",
             at_5d ? "at 0x5D" : at_14 ? "at 0x14" : "NOT FOUND");
    return ESP_OK;
}

i2c_master_bus_handle_t board_i2c_bus(void)
{
    return s_bus;
}

esp_err_t board_backlight(bool on)
{
    return bl_duty(on ? BL_DUTY_MAX : 0);
}

// 0..255 like the other boards' API; the STC8 takes 0..100.
esp_err_t board_backlight_level(uint8_t level)
{
    return bl_duty((uint8_t)(((uint32_t)level * BL_DUTY_MAX + 127) / 255));
}

// No panel reset line; a dumb RGB panel has no register state to lose.
esp_err_t board_lcd_reset(bool asserted)
{
    (void)asserted;
    return ESP_OK;
}

// SDMMC, no chip select.
esp_err_t board_sd_select(bool selected)
{
    (void)selected;
    return ESP_OK;
}

#endif  // BOARD_CROWPANEL_P4_5
