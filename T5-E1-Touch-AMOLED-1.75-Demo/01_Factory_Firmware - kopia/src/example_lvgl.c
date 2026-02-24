/**
 * @file example_lvgl.c
 * @brief LVGL (Light and Versatile Graphics Library) example for SDK.
 *
 * This file provides an example implementation of using the LVGL library with the Tuya SDK.
 * It demonstrates the initialization and usage of LVGL for graphical user interface (GUI) development.
 * The example covers setting up the display port, initializing LVGL, and running a demo application.
 *
 * The LVGL example aims to help developers understand how to integrate LVGL into their Tuya IoT projects for
 * creating graphical user interfaces on embedded devices. It includes detailed examples of setting up LVGL,
 * handling display updates, and integrating these functionalities within a multitasking environment.
 *
 * @note This example is designed to be adaptable to various Tuya IoT devices and platforms, showcasing fundamental LVGL
 * operations critical for GUI development on embedded systems.
 *
 * @copyright Copyright (c) 2021-2024 Tuya Inc. All Rights Reserved.
 *
 */

#include "tuya_cloud_types.h"

#include "tal_api.h"
#include "tal_event_info.h"
#include "tkl_output.h"
#include "tkl_spi.h"
#include "tkl_system.h"

#include "lvgl.h"
#include "demos/lv_demos.h"
#include "examples/lv_examples.h"

#include "ui/ui.h"
#include "mqtt_client_interface.h"
#include "core_mqtt_config.h"
#include "tuya_config_defaults.h"
#include "netmgr.h"
#if defined(ENABLE_WIFI) && (ENABLE_WIFI == 1)
#include "netconn_wifi.h"
#endif
#if defined(ENABLE_LIBLWIP) && (ENABLE_LIBLWIP == 1)
#include "lwip/lwip_init.h"
#endif
#include <string.h>
#include <stdio.h>
/***********************************************************
*************************micro define***********************
***********************************************************/
#define TASK_GPIO_PRIORITY THREAD_PRIO_2
#define TASK_GPIO_SIZE     8192  // Increased from 4096 to prevent stack overflow during MQTT connection

// WiFi credentials - hardcoded from MQTT example
#if defined(ENABLE_WIFI) && (ENABLE_WIFI == 1)
#define DEFAULT_WIFI_SSID "itburnswhenipslow"
#define DEFAULT_WIFI_PSWD "seeadoctor"
#endif

// MQTT configuration - Update with your laptop's IP address
#define MQTT_BROKER_HOST "192.168.137.151"  // Change to your laptop IP
#define MQTT_BROKER_PORT 1883
#define MQTT_TOPIC "device/boolean_status"  // MQTT topic for GIF switching
#define MQTT_PUBLISH_TOPIC "device/pendant_stream"  // MQTT topic for counter publishing
#define MQTT_CLIENT_ID "t5e1_device"

/***********************************************************
***********************typedef define***********************
***********************************************************/

/***********************************************************
***********************variable define**********************
***********************************************************/
static THREAD_HANDLE sg_example_handle;
static THREAD_HANDLE sg_wifi_ble_handle;
static void *sg_mqtt_client = NULL;  // MQTT client handle (opaque pointer)
static bool sg_mqtt_initialized = false;
static bool sg_mqtt_connect_pending = false;  // Flag to defer connection attempt
static uint32_t sg_mqtt_connect_delay_counter = 0;  // Counter to delay connection
static netmgr_status_e sg_netmgr_status = NETMGR_LINK_DOWN;

/***********************************************************
***********************function define**********************
***********************************************************/

// Filesystem driver callbacks for SD card access
static void * fs_sdcard_open(lv_fs_drv_t * drv, const char * path, lv_fs_mode_t mode)
{
    (void)drv;
    const char *flags = NULL;
    
    if(mode == LV_FS_MODE_WR) flags = "w";
    else if(mode == LV_FS_MODE_RD) flags = "r";
    else if(mode == (LV_FS_MODE_WR | LV_FS_MODE_RD)) flags = "r+";
    
    // Convert "S:/image/gif3.gif" to "/sdcard/image/gif3.gif"
    char full_path[256];
    if (strncmp(path, "S:", 2) == 0) {
        snprintf(full_path, sizeof(full_path), "/sdcard%s", path + 2);
    } else {
        strncpy(full_path, path, sizeof(full_path) - 1);
        full_path[sizeof(full_path) - 1] = '\0';
    }
    
    TUYA_FILE file = tkl_fopen(full_path, flags);
    return (void *)file;
}

static lv_fs_res_t fs_sdcard_close(lv_fs_drv_t * drv, void * file_p)
{
    (void)drv;
    TUYA_FILE file = (TUYA_FILE)file_p;
    if (file != NULL) {
        tkl_fclose(file);
    }
    return LV_FS_RES_OK;
}

static lv_fs_res_t fs_sdcard_read(lv_fs_drv_t * drv, void * file_p, void * buf, uint32_t btr, uint32_t * br)
{
    (void)drv;
    TUYA_FILE file = (TUYA_FILE)file_p;
    *br = tkl_fread((uint8_t *)buf, btr, file);
    return (int32_t)(*br) < 0 ? LV_FS_RES_UNKNOWN : LV_FS_RES_OK;
}

static lv_fs_res_t fs_sdcard_seek(lv_fs_drv_t * drv, void * file_p, uint32_t pos, lv_fs_whence_t whence)
{
    (void)drv;
    TUYA_FILE file = (TUYA_FILE)file_p;
    int w = (whence == LV_FS_SEEK_SET) ? 0 : ((whence == LV_FS_SEEK_CUR) ? 1 : 2);
    int32_t result = tkl_fseek(file, pos, w);
    return (result == 0) ? LV_FS_RES_OK : LV_FS_RES_UNKNOWN;
}

static lv_fs_res_t fs_sdcard_tell(lv_fs_drv_t * drv, void * file_p, uint32_t * pos_p)
{
    (void)drv;
    TUYA_FILE file = (TUYA_FILE)file_p;
    *pos_p = tkl_ftell(file);
    return LV_FS_RES_OK;
}

/**
 * @brief Initialize LVGL filesystem driver for SD card access
 */
static void lv_fs_sdcard_init(void)
{
    static lv_fs_drv_t fs_drv;
    lv_fs_drv_init(&fs_drv);
    
    fs_drv.letter = 'S';  // Use 'S' drive letter for SD card
    fs_drv.cache_size = 0;
    
    fs_drv.open_cb = fs_sdcard_open;
    fs_drv.close_cb = fs_sdcard_close;
    fs_drv.read_cb = fs_sdcard_read;
    fs_drv.seek_cb = fs_sdcard_seek;
    fs_drv.tell_cb = fs_sdcard_tell;
    
    lv_fs_drv_register(&fs_drv);
    PR_INFO("LVGL filesystem driver 'S' registered for SD card");
}

/**
 * @brief Network link status change callback
 * NOTE: This callback may be called from interrupt context - keep it lightweight!
 */
static OPERATE_RET __link_status_cb(void *data)
{
    netmgr_status_e new_status = (netmgr_status_e)data;
    PR_INFO("Network link status changed: %d (NETMGR_LINK_UP=%d)", new_status, NETMGR_LINK_UP);
    
    if (sg_netmgr_status == new_status && NETMGR_LINK_UP == new_status) {
        return OPRT_OK;
    }
    
    sg_netmgr_status = new_status;
    
    // Keep callback lightweight - just set flags, no heavy operations like snprintf
    if (new_status == NETMGR_LINK_UP) {
        PR_NOTICE("WiFi is now CONNECTED!");
        wifi_reached = true;  // Update UI status (will be displayed by UI timer)
    } else {
        PR_WARN("WiFi is now DISCONNECTED!");
        wifi_reached = false;  // Update UI status (will be displayed by UI timer)
        mqtt_connected = false;  // Clear MQTT connection flag if network disconnects
        // Don't do snprintf here - it will be updated in the main task loop
    }
    
    return OPRT_OK;
}

/**
 * @brief MQTT client connected callback
 */
static void mqtt_client_connected_cb(void *client, void *userdata)
{
    (void)userdata;
    PR_NOTICE("========================================");
    PR_NOTICE("MQTT CLIENT CONNECTED SUCCESSFULLY!");
    PR_NOTICE("  Broker: %s:%d", MQTT_BROKER_HOST, MQTT_BROKER_PORT);
    PR_NOTICE("  Client ID: %s", MQTT_CLIENT_ID);
    PR_NOTICE("  Subscribing to topic: %s", MQTT_TOPIC);
    PR_NOTICE("========================================");
    
    mqtt_connected = true;  // Set connected flag first
    
    // Update MQTT debug info
    snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, 
             "MQTT: Connected to %s:%d\nSubscribing to: %s", 
             MQTT_BROKER_HOST, MQTT_BROKER_PORT, MQTT_TOPIC);
    
    uint16_t msgid = mqtt_client_subscribe(client, MQTT_TOPIC, MQTT_QOS_0);
    if (msgid <= 0) {
        PR_ERR("MQTT Subscribe failed! (msgid=%d)", msgid);
        snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, 
                 "MQTT: Connected, Subscribe FAILED (msgid=%d)", msgid);
    } else {
        PR_INFO("MQTT Subscribe successful - Topic: %s, Message ID: %d", MQTT_TOPIC, msgid);
        snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, 
                 "MQTT: Connected ✓\nSubscribed to: %s\nMsgID: %d\nWaiting for messages...", 
                 MQTT_TOPIC, msgid);
    }
}

/**
 * @brief MQTT client disconnected callback
 */
static void mqtt_client_disconnected_cb(void *client, void *userdata)
{
    (void)client;
    (void)userdata;
    PR_WARN("========================================");
    PR_WARN("MQTT CLIENT DISCONNECTED!");
    PR_WARN("========================================");
    mqtt_connected = false;  // Clear connected flag
    
    // Update MQTT debug info
    snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: DISCONNECTED");
}

/**
 * @brief MQTT message received callback
 */
static void mqtt_client_message_cb(void *client, uint16_t msgid, const mqtt_client_message_t *msg, void *userdata)
{
    (void)client;
    (void)msgid;
    (void)userdata;
    
    PR_DEBUG("MQTT message received - Topic: %s, Payload: %.*s", msg->topic, (int)msg->length, msg->payload);
    
    // Parse boolean value from payload
    // Accept: "true", "True", "TRUE", "1", or "false", "False", "FALSE", "0"
    if (msg->length > 0) {
        char payload_str[64] = {0};
        int len = (msg->length < sizeof(payload_str) - 1) ? msg->length : sizeof(payload_str) - 1;
        memcpy(payload_str, msg->payload, len);
        payload_str[len] = '\0';
        
        // Trim whitespace
        char *trimmed = payload_str;
        while (*trimmed == ' ' || *trimmed == '\t' || *trimmed == '\r' || *trimmed == '\n') {
            trimmed++;
        }
        
        // Check for true values
        if (strcmp(trimmed, "true") == 0 || strcmp(trimmed, "True") == 0 || 
            strcmp(trimmed, "TRUE") == 0 || strcmp(trimmed, "1") == 0) {
            mqtt_boolean_value = true;
            PR_DEBUG("MQTT boolean value set to TRUE");
            // Update MQTT debug info
            snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, 
                     "MQTT: Connected ✓\nTopic: %s\nReceived: TRUE\nMsgID: %d", 
                     msg->topic, msgid);
        }
        // Check for false values
        else if (strcmp(trimmed, "false") == 0 || strcmp(trimmed, "False") == 0 || 
                 strcmp(trimmed, "FALSE") == 0 || strcmp(trimmed, "0") == 0) {
            mqtt_boolean_value = false;
            PR_DEBUG("MQTT boolean value set to FALSE");
            // Update MQTT debug info
            snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, 
                     "MQTT: Connected ✓\nTopic: %s\nReceived: FALSE\nMsgID: %d", 
                     msg->topic, msgid);
        } else {
            PR_WARN("MQTT received unknown boolean value: %s", payload_str);
            // Update MQTT debug info with received value
            snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, 
                     "MQTT: Connected ✓\nTopic: %s\nReceived: %.*s\n(Unknown format)", 
                     msg->topic, len, payload_str);
        }
    }
}

/**
 * @brief MQTT subscribed callback
 */
static void mqtt_client_subscribed_cb(void *client, uint16_t msgid, void *userdata)
{
    (void)client;
    (void)userdata;
    PR_DEBUG("MQTT Subscribe acknowledged ID:%d", msgid);
    // Debug info is already updated in connected callback after subscription
}

/**
 * @brief Check if network is connected
 */
static bool is_network_connected(void)
{
    netmgr_status_e status = NETMGR_LINK_DOWN;
    OPERATE_RET ret = netmgr_conn_get(NETCONN_AUTO, NETCONN_CMD_STATUS, &status);
    
    if (ret != OPRT_OK) {
        PR_DEBUG("Failed to get network status: %d", ret);
        // Use cached status if query fails
        return (sg_netmgr_status == NETMGR_LINK_UP);
    }
    
    // Update cached status
    sg_netmgr_status = status;
    PR_DEBUG("Network status: %d (NETMGR_LINK_UP=%d)", status, NETMGR_LINK_UP);
    return (status == NETMGR_LINK_UP);
}

/**
 * @brief Wait for network to be connected
 * @param timeout_ms Maximum time to wait in milliseconds (0 = wait forever)
 * @return true if connected, false if timeout
 */
static bool wait_for_network(uint32_t timeout_ms)
{
    uint32_t elapsed = 0;
    uint32_t check_interval = 500;  // Check every 500ms
    
    PR_INFO("Waiting for network connection...");
    while (!is_network_connected()) {
        if (timeout_ms > 0 && elapsed >= timeout_ms) {
            PR_WARN("Network connection timeout after %d ms", timeout_ms);
            return false;
        }
        tal_system_sleep(check_interval);
        elapsed += check_interval;
        
        if (elapsed % 5000 == 0) {  // Log every 5 seconds
            PR_INFO("Still waiting for network... (%d ms elapsed)", elapsed);
        }
    }
    
    PR_INFO("Network is connected! (waited %d ms)", elapsed);
    return true;
}

/**
 * @brief Initialize and connect MQTT client
 */
static OPERATE_RET mqtt_client_init_connect(void)
{
    mqtt_client_status_t mqtt_status;
    
    // Check network connectivity first (but don't fail if check fails)
    bool network_ok = is_network_connected();
    if (!network_ok) {
        PR_WARN("Network status check indicates not connected. MQTT will attempt connection anyway...");
        PR_WARN("  (This may fail if WiFi is not actually connected)");
    } else {
        PR_INFO("Network status check: Connected ✓");
    }
    
    // If already initialized, clean up first
    if (sg_mqtt_client != NULL) {
        if (sg_mqtt_initialized) {
            mqtt_client_disconnect(sg_mqtt_client);
            mqtt_client_deinit(sg_mqtt_client);
        }
        mqtt_client_free(sg_mqtt_client);
        sg_mqtt_client = NULL;
        sg_mqtt_initialized = false;
    }
    
    PR_INFO("Creating MQTT client...");
    PR_INFO("Free heap before MQTT client creation: %d bytes", tal_system_get_free_heap_size());
    
    // Create new MQTT client handle
    sg_mqtt_client = mqtt_client_new();
    if (sg_mqtt_client == NULL) {
        PR_ERR("MQTT client new failed - out of memory");
        PR_ERR("Free heap: %d bytes", tal_system_get_free_heap_size());
        snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: Out of memory\nHeap: %d bytes", 
                 tal_system_get_free_heap_size());
        return OPRT_MALLOC_FAILED;
    }
    
    PR_INFO("MQTT client created, free heap: %d bytes", tal_system_get_free_heap_size());
    
    // Configure MQTT client
    // IMPORTANT: Use empty strings instead of NULL for username/password
    // The MQTT library calls strlen() on these, which will crash if NULL!
    const mqtt_client_config_t mqtt_config = {
        .cacert = NULL,
        .cacert_len = 0,
        .host = MQTT_BROKER_HOST,
        .port = MQTT_BROKER_PORT,
        .keepalive = 60,  // 60 second keepalive interval
        .timeout_ms = 0,  // 0ms = non-blocking, single iteration only - fastest option
        .clientid = MQTT_CLIENT_ID,
        .username = "",  // Empty string (NOT NULL) - Mosquitto accepts empty username/password
        .password = "",  // Empty string (NOT NULL) - strlen("") returns 0, which is safe
        .on_connected = mqtt_client_connected_cb,
        .on_disconnected = mqtt_client_disconnected_cb,
        .on_message = mqtt_client_message_cb,
        .on_subscribed = mqtt_client_subscribed_cb,
        .on_published = NULL,
        .on_unsubscribed = NULL,
        .userdata = NULL
    };
    
    PR_INFO("Initializing MQTT client for %s:%d...", MQTT_BROKER_HOST, MQTT_BROKER_PORT);
    // Update MQTT debug info
    snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: Initializing...\nBroker: %s:%d", 
             MQTT_BROKER_HOST, MQTT_BROKER_PORT);
    
    // Initialize MQTT client
    mqtt_status = mqtt_client_init(sg_mqtt_client, &mqtt_config);
    if (mqtt_status != MQTT_STATUS_SUCCESS) {
        PR_ERR("MQTT init failed: Status = %d", mqtt_status);
        snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: Init FAILED\nError: %d", mqtt_status);
        mqtt_client_free(sg_mqtt_client);
        sg_mqtt_client = NULL;
        return OPRT_COM_ERROR;
    }
    
    sg_mqtt_initialized = true;
    
    PR_INFO("Connecting to MQTT broker %s:%d...", MQTT_BROKER_HOST, MQTT_BROKER_PORT);
    PR_INFO("  Client ID: %s", MQTT_CLIENT_ID);
    PR_INFO("  Topic: %s", MQTT_TOPIC);
    
    // Don't connect immediately - set flag to connect later in main loop
    // This prevents stack overflow and allows system to stabilize
    PR_INFO("MQTT client initialized, deferring connection to main loop...");
    sg_mqtt_connect_pending = true;
    sg_mqtt_connect_delay_counter = 10;  // Wait 1 second (10 * 100ms) before connecting - short delay for stability
    
    snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: Init OK\nConnecting in 1s...");
    
    return OPRT_OK;
}

/**
 * @brief example task
 *
 * @param[in] param:Task parameters
 * @return none
 */
static void __wifi_ble_task(void *param)
{
    (void)param;
    //WIFI
    WIFI_Scan();

    //BLE
    // BLE_Scan();

    tal_thread_delete(sg_wifi_ble_handle);
    sg_wifi_ble_handle = NULL;
}

static void __example_task(void *param)
{
    (void)param;
    
    PR_INFO("=== __example_task STARTING ===");
    PR_NOTICE("Application information:");
    PR_NOTICE("Project name:        %s", PROJECT_NAME);
    PR_NOTICE("App version:         %s", PROJECT_VERSION);
    PR_NOTICE("Compile time:        %s", __DATE__);
    PR_NOTICE("TuyaOpen version:    %s", OPEN_VERSION);
    PR_NOTICE("TuyaOpen commit-id:  %s", OPEN_COMMIT);
    PR_NOTICE("Platform chip:       %s", PLATFORM_CHIP);
    PR_NOTICE("Platform board:      %s", PLATFORM_BOARD);
    PR_NOTICE("Platform commit-id:  %s", PLATFORM_COMMIT);

    
    //SD card is already initialized in user_main() before UI init
    // No need to update UI textarea since we're using simplified GIF-only interface
    
    //MIC SPK
    mic_spk_test();
    
    //RTC
    pcf85063a_init();

    //QMI
    qmi8658_dev_t qmi_dev;  
    qmi8658_init(&qmi_dev, QMI8658_ADDRESS_HIGH);
    qmi8658_set_accel_range(&qmi_dev, QMI8658_ACCEL_RANGE_8G);
    qmi8658_set_accel_odr(&qmi_dev, QMI8658_ACCEL_ODR_1000HZ);
    qmi8658_set_gyro_range(&qmi_dev, QMI8658_GYRO_RANGE_512DPS);
    qmi8658_set_gyro_odr(&qmi_dev, QMI8658_GYRO_ODR_1000HZ);
    
    qmi8658_set_accel_unit_mps2(&qmi_dev, true);
    qmi8658_set_gyro_unit_rads(&qmi_dev, true);
    
    qmi8658_set_display_precision(&qmi_dev, 4);

    //GPS
    // use 40/41 as uart2
    tkl_io_pinmux_config(TUYA_GPIO_NUM_40, TUYA_UART2_RX);
    tkl_io_pinmux_config(TUYA_GPIO_NUM_41, TUYA_UART2_TX);
    dev_uart_init(EXAMPLE_UART_PORT, EXAMPLE_UART_BAUDRATE);
    lc76g_init_uart(&lc76g_dev, EXAMPLE_UART_PORT, EXAMPLE_UART_BAUDRATE);

    //BAT
    dev_gpio_init(EXAMPLE_BAT_CHARGE_PIN, TUYA_GPIO_INPUT);
    dev_adc_init();

    //WIFI
    static THREAD_CFG_T thrd_param = {.priority = TASK_GPIO_PRIORITY, .stackDepth = TASK_GPIO_SIZE, .thrdname = "wifi_ble"};
    tal_thread_create_and_start(&sg_wifi_ble_handle, NULL, NULL, __wifi_ble_task, NULL, &thrd_param);

    //GPIO
    dev_sys_init();

    // Wait for network to be connected before initializing MQTT
    PR_INFO("=== Network Setup Starting ===");
    PR_INFO("Checking network status...");
    
    bool network_ready = wait_for_network(30000);  // Wait up to 30 seconds for network
    
    if (network_ready) {
        PR_INFO("Network is ready! Initializing MQTT...");
        wifi_reached = true;  // Update WiFi status for UI
        
        PR_INFO("Checking free heap before MQTT init: %d bytes", tal_system_get_free_heap_size());
        
        // Initialize MQTT client
        PR_INFO("=== MQTT Setup Starting ===");
        OPERATE_RET mqtt_ret = mqtt_client_init_connect();
        if (mqtt_ret != OPRT_OK) {
            PR_ERR("MQTT initialization failed (error: %d), will retry later", mqtt_ret);
            snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: Init failed\nError: %d\nWill retry...", mqtt_ret);
        } else {
            PR_INFO("MQTT initialization started, waiting for connection...");
        }
        PR_INFO("=== MQTT Setup Complete ===");
    } else {
        PR_WARN("Network not available after 30s timeout.");
        wifi_reached = false;  // Update WiFi status for UI
        PR_WARN("NOTE: If WiFi is not configured in factory firmware, MQTT will not connect.");
        PR_WARN("Attempting MQTT init anyway (may fail)...");
        snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: WiFi timeout\nAttempting anyway...");
        tal_system_sleep(2000);
        OPERATE_RET mqtt_ret = mqtt_client_init_connect();
        if (mqtt_ret != OPRT_OK) {
            PR_ERR("MQTT init failed without network, will retry later");
        }
    }
    PR_INFO("=== Network Setup Complete ===");

    uint8_t sec = 0;
    uint8_t mqtt_retry_counter = 0;
    
    // Counter for publishing to MQTT topic "device/pendant_stream"
    static uint32_t pendant_counter = 0;
    static uint8_t pendant_second_counter = 0;  // Counts 100ms cycles (10 = 1 second)
    
    // Debug counters to track loop performance
    static uint32_t loop_iteration_count = 0;
    static uint32_t last_debug_print = 0;
    
    PR_INFO("=== Main loop starting ===");
    PR_INFO("Starting main loop - expect debug output every 5 seconds");
    
    while (1) {
        loop_iteration_count++;
        
        // Print debug info every 50 iterations (5 seconds at 100ms per loop)
        if (loop_iteration_count - last_debug_print >= 50) {
            last_debug_print = loop_iteration_count;
            PR_INFO("[LOOP] Iteration: %lu (expected: ~5 sec)", (unsigned long)loop_iteration_count);
        }

        qmi8658_loop(&qmi_dev);

        dev_digital_read(EXAMPLE_BAT_CHARGE_PIN, &bat_charge);
        bat_v = dev_adc_read();
        if (bat_v > 4200) bat_v = 4200;

        // Handle deferred MQTT connection (connect after initialization delay)
        if (sg_mqtt_connect_pending && sg_mqtt_client != NULL && sg_mqtt_initialized) {
            if (sg_mqtt_connect_delay_counter > 0) {
                sg_mqtt_connect_delay_counter--;
                if (sg_mqtt_connect_delay_counter % 10 == 0) {  // Update debug every second
                    snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: Waiting...\n%u cycles left", 
                             (unsigned int)sg_mqtt_connect_delay_counter);
                }
            } else {
                // Time to attempt connection - do this carefully to avoid stack overflow
                PR_INFO("=== Attempting MQTT Connection (deferred) ===");
                PR_INFO("Free heap before connect: %d bytes", tal_system_get_free_heap_size());
                
                // Don't do snprintf here - it uses stack space we need for connection
                // Just set a simple status
                strncpy(mqtt_debug_info, "MQTT: Connecting...", MQTT_DEBUG_INFO_SIZE - 1);
                mqtt_debug_info[MQTT_DEBUG_INFO_SIZE - 1] = '\0';
                
                // Small delay to let system settle and free any temporary stack allocations
                tal_system_sleep(100);
                
                // Attempt connection - this is where crash happens, so be defensive
                mqtt_client_status_t mqtt_status = MQTT_STATUS_SUCCESS;
                {
                    // Call connect in a minimal stack frame
                    mqtt_status = mqtt_client_connect(sg_mqtt_client);
                }
                
                sg_mqtt_connect_pending = false;
                
                // Wait a bit before doing more work to let connection stabilize
                tal_system_sleep(50);
                
                if (mqtt_status != MQTT_STATUS_SUCCESS) {
                    PR_ERR("MQTT connect failed: Status = %d", mqtt_status);
                    PR_ERR("Free heap after failed connect: %d bytes", tal_system_get_free_heap_size());
                    snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: Connect FAILED\nError: %d", mqtt_status);
                    // Don't free client here - will retry later
                } else {
                    PR_INFO("MQTT connect() returned success, waiting for callback...");
                    PR_INFO("Free heap after connect: %d bytes", tal_system_get_free_heap_size());
                    // Update status after connection succeeds
                    strncpy(mqtt_debug_info, "MQTT: connect() OK\nWaiting...", MQTT_DEBUG_INFO_SIZE - 1);
                    mqtt_debug_info[MQTT_DEBUG_INFO_SIZE - 1] = '\0';
                }
            }
        }
        
        // Process MQTT messages periodically (only if initialized and connected)
        // TEMPORARILY DISABLED for debugging - comment out yield to test if it's the bottleneck
        // static uint8_t mqtt_yield_counter = 0;  // DISABLED - unused when yield is disabled
        if (sg_mqtt_client != NULL && sg_mqtt_initialized && !sg_mqtt_connect_pending) {
            // DISABLED: mqtt_client_yield() - testing if this is the bottleneck
            // mqtt_yield_counter++;
            // if (mqtt_yield_counter >= 50) {
            //     mqtt_yield_counter = 0;
            //     mqtt_client_yield(sg_mqtt_client);  // TEMPORARILY DISABLED
            // }
            
            // Publish counter to "device/pendant_stream" topic every second
            // Publishing is non-blocking, so we can do it every iteration
            if (mqtt_connected) {
                pendant_second_counter++;
                if (pendant_second_counter >= 10) {  // 10 * 100ms = 1 second
                    pendant_second_counter = 0;
                    
                    // Format counter as string
                    char counter_str[32];
                    int len = snprintf(counter_str, sizeof(counter_str), "%lu", (unsigned long)pendant_counter);
                    
                    if (len > 0 && (size_t)len < sizeof(counter_str)) {
                        // Publish counter value to MQTT topic (non-blocking)
                        uint16_t msgid = mqtt_client_publish(sg_mqtt_client, MQTT_PUBLISH_TOPIC, 
                                                            (const uint8_t *)counter_str, (size_t)len, MQTT_QOS_0);
                        if (msgid > 0) {
                            PR_INFO("Published counter %lu to %s (msgid=%d)", 
                                    (unsigned long)pendant_counter, MQTT_PUBLISH_TOPIC, msgid);
                        } else {
                            PR_WARN("Failed to publish counter to %s (msgid=%d)", MQTT_PUBLISH_TOPIC, msgid);
                        }
                    }
                    
                    // Increment counter for next second
                    pendant_counter++;
                }
            }
        }
        
        // Retry MQTT connection if disconnected (every 10 seconds)
        // Only retry if not already pending a connection attempt
        if (sec == 100) {  // Every 10 seconds (100 * 100ms)
            if (!mqtt_connected && !sg_mqtt_connect_pending && is_network_connected() && sg_mqtt_client == NULL) {
                mqtt_retry_counter++;
                PR_INFO("MQTT disconnected but network is up, attempting reconnect (attempt %d)...", mqtt_retry_counter);
                snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: Reinitializing...\nAttempt: %d", mqtt_retry_counter);
                OPERATE_RET mqtt_ret = mqtt_client_init_connect();
                if (mqtt_ret != OPRT_OK) {
                    PR_DEBUG("MQTT reconnect attempt %d failed, will retry later", mqtt_retry_counter);
                    snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: Reinit failed\nAttempt: %d\nError: %d", 
                             mqtt_retry_counter, mqtt_ret);
                } else {
                    mqtt_retry_counter = 0;  // Reset counter on successful init
                }
            } else if (!is_network_connected()) {
                PR_DEBUG("Network is down, cannot connect MQTT");
                wifi_reached = false;  // Update WiFi status
                mqtt_connected = false;  // Ensure flag reflects reality
                sg_mqtt_connect_pending = false;  // Cancel pending connection
                // Update debug info safely (we're in main task, not callback)
                snprintf(mqtt_debug_info, MQTT_DEBUG_INFO_SIZE, "MQTT: Network down\nCannot connect");
            }
        }

        if (sec == 10)
        {
            pcf85063a_loop();
            lc76g_get_data(&lc76g_dev);
            sec = 0;
        }
        sec++;
        tal_system_sleep(100);
    }
}
/**
 * @brief user_main
 *
 * @param[in] param:Task parameters
 * @return none
 */
void user_main(void)
{
    OPERATE_RET rt = OPRT_OK;
    /* basic init */
    tal_log_init(TAL_LOG_LEVEL_DEBUG, 4096, (TAL_LOG_OUTPUT_CB)tkl_log_output);
    tal_sw_timer_init();
    
    // Initialize KV storage and work queue (required for network manager)
    tal_kv_init(&(tal_kv_cfg_t){
        .seed = "vmlkasdh93dlvlcy",
        .key = "dflfuap134ddlduq",
    });
    tal_workq_init();

    // Subscribe to network status changes (before network init)
    tal_event_subscribe(EVENT_LINK_STATUS_CHG, "t5e1_mqtt", __link_status_cb, SUBSCRIBE_TYPE_NORMAL);
    PR_INFO("Subscribed to network status changes");

#if defined(ENABLE_LIBLWIP) && (ENABLE_LIBLWIP == 1)
    TUYA_LwIP_Init();
    PR_INFO("LWIP initialized");
#endif

    // Initialize network manager for WiFi
#if defined(ENABLE_WIFI) && (ENABLE_WIFI == 1)
    PR_INFO("Initializing WiFi network manager...");
    netmgr_type_e type = NETCONN_WIFI;
    netmgr_init(type);
    
    // Set WiFi credentials and connect
    netconn_wifi_info_t wifi_info = {0};
    strcpy(wifi_info.ssid, DEFAULT_WIFI_SSID);
    strcpy(wifi_info.pswd, DEFAULT_WIFI_PSWD);
    PR_INFO("Setting WiFi credentials - SSID: %s", DEFAULT_WIFI_SSID);
    netmgr_conn_set(NETCONN_WIFI, NETCONN_CMD_SSID_PSWD, &wifi_info);
    PR_INFO("WiFi connection initiated, waiting for connection...");
#else
    PR_WARN("WiFi is not enabled in this build!");
#endif

    /*hardware register*/
    board_register_hardware();

    lv_vendor_init(DISPLAY_NAME);

    // Initialize SD card filesystem for LVGL
    if (sd_init()) {
        PR_INFO("SD card mounted successfully");
        lv_fs_sdcard_init();  // Register LVGL filesystem driver for SD card
    } else {
        PR_WARN("SD card mount failed - GIFs may not load");
    }

    ui_init();
    // lv_demo_widgets();
    // lv_demo_benchmark();

    lv_vendor_start(THREAD_PRIO_0, 1024*8);

    static THREAD_CFG_T thrd_param = {.priority = TASK_GPIO_PRIORITY, .stackDepth = TASK_GPIO_SIZE, .thrdname = "example"};
    TUYA_CALL_ERR_LOG(tal_thread_create_and_start(&sg_example_handle, NULL, NULL, __example_task, NULL, &thrd_param));

}

/**
 * @brief main
 *
 * @param argc
 * @param argv
 * @return void
 */
#if OPERATING_SYSTEM == SYSTEM_LINUX
void main(int argc, char *argv[])
{
    user_main();
    
    while (1) {
        tal_system_sleep(500);
    }
}
#else

/* Tuya thread handle */
static THREAD_HANDLE ty_app_thread = NULL;

/**
 * @brief  task thread
 *
 * @param[in] arg:Parameters when creating a task
 * @return none
 */
static void tuya_app_thread(void *arg)
{
    (void) arg;

    user_main();

    tal_thread_delete(ty_app_thread);
    ty_app_thread = NULL;
}

void tuya_app_main(void)
{
    THREAD_CFG_T thrd_param = {0};
    thrd_param.stackDepth = 1024 * 4;
    thrd_param.priority = 4;
    thrd_param.thrdname = "tuya_app_main";
    tal_thread_create_and_start(&ty_app_thread, NULL, NULL, tuya_app_thread, NULL, &thrd_param);
}
#endif