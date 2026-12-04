#include "axp2101_power.h"

#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "axp2101";

#define AXP2101_ADDR                 0x34
#define AXP2101_REG_IC_TYPE          0x03
#define AXP2101_REG_LDO_ONOFF_CTRL0  0x90
#define AXP2101_REG_LDO_ONOFF_CTRL1  0x91
#define AXP2101_REG_ALDO1_VOLTAGE    0x92
#define AXP2101_REG_ALDO2_VOLTAGE    0x93
#define AXP2101_REG_ALDO3_VOLTAGE    0x94
#define AXP2101_REG_ALDO4_VOLTAGE    0x95
#define AXP2101_REG_BLDO1_VOLTAGE    0x96
#define AXP2101_REG_BLDO2_VOLTAGE    0x97

/* ALDOx: 0.5V + n*100mV; 3.3V => n=28 */
#define AXP_VOLTAGE_3V3  28

static esp_err_t axp_write(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(dev, buf, sizeof(buf), 100);
}

static esp_err_t axp_read(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *val)
{
    return i2c_master_transmit_receive(dev, &reg, 1, val, 1, 100);
}

esp_err_t axp2101_enable_board_rails(i2c_master_bus_handle_t bus)
{
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP2101_ADDR,
        .scl_speed_hz = 400000,
    };
    i2c_master_dev_handle_t dev = NULL;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &cfg, &dev), TAG, "add device");

    uint8_t chip_id = 0;
    esp_err_t err = axp_read(dev, AXP2101_REG_IC_TYPE, &chip_id);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "AXP2101 not responding (%s)", esp_err_to_name(err));
        i2c_master_bus_rm_device(dev);
        return err;
    }
    ESP_LOGI(TAG, "AXP2101 chip id=0x%02X", chip_id);

    /* Set ALDO1..4 and BLDO1..2 to 3.3V */
    ESP_RETURN_ON_ERROR(axp_write(dev, AXP2101_REG_ALDO1_VOLTAGE, AXP_VOLTAGE_3V3), TAG, "aldo1");
    ESP_RETURN_ON_ERROR(axp_write(dev, AXP2101_REG_ALDO2_VOLTAGE, AXP_VOLTAGE_3V3), TAG, "aldo2");
    ESP_RETURN_ON_ERROR(axp_write(dev, AXP2101_REG_ALDO3_VOLTAGE, AXP_VOLTAGE_3V3), TAG, "aldo3");
    ESP_RETURN_ON_ERROR(axp_write(dev, AXP2101_REG_ALDO4_VOLTAGE, AXP_VOLTAGE_3V3), TAG, "aldo4");
    ESP_RETURN_ON_ERROR(axp_write(dev, AXP2101_REG_BLDO1_VOLTAGE, AXP_VOLTAGE_3V3), TAG, "bldo1");
    ESP_RETURN_ON_ERROR(axp_write(dev, AXP2101_REG_BLDO2_VOLTAGE, AXP_VOLTAGE_3V3), TAG, "bldo2");

    /*
     * REG 0x90 bits (AXP2101):
     * 0 ALDO1, 1 ALDO2, 2 ALDO3, 3 ALDO4, 4 BLDO1, 5 BLDO2, 6 CPUSLDO, 7 DLDO1
     * Enable ALDO1-4 + BLDO1-2 for LCD/touch/mic rails.
     */
    ESP_RETURN_ON_ERROR(axp_write(dev, AXP2101_REG_LDO_ONOFF_CTRL0, 0x3F), TAG, "ldo onoff0");
    ESP_RETURN_ON_ERROR(axp_write(dev, AXP2101_REG_LDO_ONOFF_CTRL1, 0x00), TAG, "ldo onoff1");

    uint8_t onoff = 0;
    axp_read(dev, AXP2101_REG_LDO_ONOFF_CTRL0, &onoff);
    ESP_LOGI(TAG, "LDO_ONOFF_CTRL0=0x%02X (LCD/touch rails enabled)", onoff);

    i2c_master_bus_rm_device(dev);
    return ESP_OK;
}
