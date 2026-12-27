#!/usr/bin/env python3
"""Surgical GT911 fix for vendor/guition-bsp/src/board_p4.c — run from repo root."""
from pathlib import Path
p = Path("vendor/guition-bsp/src/board_p4.c")
t = p.read_text()
if "rst_gpio_num = -1" in t and "touch already initialised" in t:
    print("already applied"); raise SystemExit(0)
old_head = '''esp_err_t board_p4_touch_init(void)
{
    ESP_LOGI(TAG, "=== touch init: GT911 (SDA=%d SCL=%d RST=%d INT=%d) ===",
             BOARD_P4_TOUCH_SDA, BOARD_P4_TOUCH_SCL, BOARD_P4_TOUCH_RST, BOARD_P4_TOUCH_INT);

    // --- 1. New I2C master bus ---
    i2c_master_bus_config_t bus_cfg = {
        .clk_source                   = I2C_CLK_SRC_DEFAULT,
        .i2c_port                     = I2C_NUM_0,
        .sda_io_num                   = BOARD_P4_TOUCH_SDA,
        .scl_io_num                   = BOARD_P4_TOUCH_SCL,
        .glitch_ignore_cnt            = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &s_i2c_bus), TAG, "i2c_new_master_bus failed");
'''
new_head = '''esp_err_t board_p4_touch_init(void)
{
    if (s_touch) {
        ESP_LOGI(TAG, "touch already initialised");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "=== touch init: GT911 (SDA=%d SCL=%d RST=%d INT=%d) ===",
             BOARD_P4_TOUCH_SDA, BOARD_P4_TOUCH_SCL, BOARD_P4_TOUCH_RST, BOARD_P4_TOUCH_INT);

    // --- 1. New I2C master bus (once) ---
    if (!s_i2c_bus) {
        i2c_master_bus_config_t bus_cfg = {
            .clk_source                   = I2C_CLK_SRC_DEFAULT,
            .i2c_port                     = I2C_NUM_0,
            .sda_io_num                   = BOARD_P4_TOUCH_SDA,
            .scl_io_num                   = BOARD_P4_TOUCH_SCL,
            .glitch_ignore_cnt            = 7,
            .flags.enable_internal_pullup = true,
        };
        ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &s_i2c_bus), TAG, "i2c_new_master_bus failed");
    }
'''
if old_head not in t:
    raise SystemExit("board_p4.c touch_init head not found — wrong tree?")
t = t.replace(old_head, new_head, 1)
if ".rst_gpio_num = BOARD_P4_TOUCH_RST," not in t:
    raise SystemExit("rst line not found")
t = t.replace(".rst_gpio_num = BOARD_P4_TOUCH_RST,",
              ".rst_gpio_num = -1,  /* manual RST pulse above; avoid second driver reset */", 1)
p.write_text(t)
print(f"patched {p} ({p.stat().st_size} bytes)")
