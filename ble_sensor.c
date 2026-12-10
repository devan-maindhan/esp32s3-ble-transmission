#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "os/os_mbuf.h"

#include "ble_sensor.h"

#define TAG "DHT11_BLE"
#define DEVICE_NAME "DHT11-S3"

/* Vendor-specific 16-bit UUIDs. In nRF Connect they appear as 0xFFF0/0xFFF1. */
static const ble_uuid16_t dht_service_uuid = BLE_UUID16_INIT(0xFFF0);
static const ble_uuid16_t dht_data_uuid = BLE_UUID16_INIT(0xFFF1);

static uint16_t dht_data_value_handle;
static uint8_t own_addr_type;
static SemaphoreHandle_t reading_mutex;
static char reading_value[32] = "T=--.-C;RH=--.-%";

static int dht_data_access(uint16_t conn_handle,
                           uint16_t attr_handle,
                           struct ble_gatt_access_ctxt *ctxt,
                           void *arg);
static int gap_event_handler(struct ble_gap_event *event, void *arg);
static void start_advertising(void);

static const struct ble_gatt_svc_def gatt_services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &dht_service_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &dht_data_uuid.u,
                .access_cb = dht_data_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &dht_data_value_handle,
            },
            {0},
        },
    },
    {0},
};

static int dht_data_access(uint16_t conn_handle,
                           uint16_t attr_handle,
                           struct ble_gatt_access_ctxt *ctxt,
                           void *arg)
{
    (void)conn_handle;
    (void)arg;

    if (ctxt->op != BLE_GATT_ACCESS_OP_READ_CHR ||
        attr_handle != dht_data_value_handle) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    if (xSemaphoreTake(reading_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    int rc = os_mbuf_append(ctxt->om, reading_value, strlen(reading_value));
    xSemaphoreGive(reading_mutex);

    return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static void start_advertising(void)
{
    struct ble_hs_adv_fields fields = {0};
    struct ble_gap_adv_params adv_params = {0};

    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (uint8_t *)DEVICE_NAME;
    fields.name_len = strlen(DEVICE_NAME);
    fields.name_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to set advertising data: %d", rc);
        return;
    }

    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER,
                           &adv_params, gap_event_handler, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to start advertising: %d", rc);
    } else {
        ESP_LOGI(TAG, "Advertising as %s", DEVICE_NAME);
    }
}

static int gap_event_handler(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            ESP_LOGI(TAG, "Phone connected");
        } else {
            ESP_LOGW(TAG, "Connection failed: %d", event->connect.status);
            start_advertising();
        }
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "Phone disconnected; restarting advertising");
        start_advertising();
        return 0;

    case BLE_GAP_EVENT_SUBSCRIBE:
        ESP_LOGI(TAG, "Data subscription changed: notifications=%d",
                 event->subscribe.cur_notify);
        return 0;

    default:
        return 0;
    }
}

static void nimble_on_reset(int reason)
{
    ESP_LOGW(TAG, "NimBLE reset: %d", reason);
}

static void nimble_on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(TAG, "No usable BLE address: %d", rc);
        return;
    }

    rc = ble_hs_id_infer_auto(0, &own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "Could not determine BLE address type: %d", rc);
        return;
    }

    start_advertising();
}

static void nimble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t ble_sensor_init(void)
{
    reading_mutex = xSemaphoreCreateMutex();
    if (reading_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        return ret;
    }

    ret = nimble_port_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "NimBLE initialization failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ble_hs_cfg.reset_cb = nimble_on_reset;
    ble_hs_cfg.sync_cb = nimble_on_sync;

    ble_svc_gap_init();
    ble_svc_gatt_init();

    ret = ble_svc_gap_device_name_set(DEVICE_NAME);
    if (ret != 0) {
        ESP_LOGE(TAG, "Could not set BLE device name: %d", ret);
        return ESP_FAIL;
    }

    int rc = ble_gatts_count_cfg(gatt_services);
    if (rc != 0) {
        ESP_LOGE(TAG, "Could not count GATT services: %d", rc);
        return ESP_FAIL;
    }

    rc = ble_gatts_add_svcs(gatt_services);
    if (rc != 0) {
        ESP_LOGE(TAG, "Could not add GATT services: %d", rc);
        return ESP_FAIL;
    }

    nimble_port_freertos_init(nimble_host_task);
    return ESP_OK;
}

void ble_sensor_update(const dht11_reading_t *reading)
{
    if (reading_mutex == NULL || reading == NULL) {
        return;
    }

    if (xSemaphoreTake(reading_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        ESP_LOGW(TAG, "Could not update BLE sensor value");
        return;
    }

    snprintf(reading_value, sizeof(reading_value), "T=%u.%uC;RH=%u.%u%%",
             reading->temperature_integer, reading->temperature_decimal,
             reading->humidity_integer, reading->humidity_decimal);
    xSemaphoreGive(reading_mutex);

    if (dht_data_value_handle != 0) {
        ble_gatts_chr_updated(dht_data_value_handle);
    }
}
