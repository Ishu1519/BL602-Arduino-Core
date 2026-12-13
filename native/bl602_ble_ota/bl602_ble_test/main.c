#include <FreeRTOS.h>
#include <task.h>
#include <timers.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include <vfs.h>
#include <aos/kernel.h>
#include <aos/yloop.h>
#include <event_device.h>
#include <cli.h>

#include <bl602_glb.h>
#include <bl602_hbn.h>
#include <bl_sys.h>
#include <bl_uart.h>
#include <bl_chip.h>
#include <bl_sec.h>
#include <bl_irq.h>
#include <bl_dma.h>
#include <bl_rtc.h>
#include <bl_timer.h>
#include <hal_uart.h>
#include <hal_sys.h>
#include <hal_gpio.h>
#include <hal_boot2.h>
#include <hal_board.h>
#include <looprt.h>
#include <loopset.h>
#include <fdt.h>
#include <libfdt.h>
#include <easyflash.h>
#include <blog.h>

#include "bluetooth.h"
#include "conn.h"
#include "gatt.h"
#include "hci_core.h"
#include "hci_driver.h"
#include "uuid.h"
#include "ble_lib_api.h"
#include "ble_cli_cmds.h"
#include "ble_ota.h"

#ifndef FW_VERSION_STR
#define FW_VERSION_STR "1.0.0-ble-ota"
#endif

#define UART_BAUD_RATE 115200
#define BLE_DEV_NAME   "BL602_BLE_TEST"

#define BT_UUID_CUSTOM_SVC   BT_UUID_DECLARE_16(0xFFF0)
#define BT_UUID_CUSTOM_RW    BT_UUID_DECLARE_16(0xFFF1)
#define BT_UUID_CUSTOM_NTF   BT_UUID_DECLARE_16(0xFFF2)
#define BT_UUID_OTA_RX       BT_UUID_DECLARE_16(0xFFF3)
#define BT_UUID_OTA_STATUS   BT_UUID_DECLARE_16(0xFFF4)

extern uint8_t _heap_start;
extern uint8_t _heap_size;
extern uint8_t _heap_wifi_start;
extern uint8_t _heap_wifi_size;

static HeapRegion_t xHeapRegions[] = {
    { &_heap_start, (unsigned int)&_heap_size },
    { &_heap_wifi_start, (unsigned int)&_heap_wifi_size },
    { NULL, 0 },
    { NULL, 0 }
};

static struct bt_conn *g_conn = NULL;
static volatile bool g_notify_enabled = false;
static volatile bool g_ble_ready = false;
static volatile bool g_low_power_adv = false;
static uint32_t g_notify_seq = 0;
static char g_rw_buf[64] = "BL602_BLE_OK";
static uint16_t g_rw_len = 12;
static char g_ntf_buf[64] = "READY";
static uint16_t g_ntf_len = 5;

static const struct bt_data ad[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
    BT_DATA(BT_DATA_NAME_COMPLETE, BLE_DEV_NAME, sizeof(BLE_DEV_NAME) - 1),
};

static const struct bt_data sd[] = {
    BT_DATA_BYTES(BT_DATA_UUID16_ALL, 0xF0, 0xFF),
};

static ssize_t read_rw_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                          void *buf, u16_t len, u16_t offset)
{
    printf("[BLE_GATT] Read FFF1 (len=%u)\r\n", g_rw_len);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, g_rw_buf, g_rw_len);
}

static ssize_t write_rw_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                           const void *buf, u16_t len, u16_t offset, u8_t flags)
{
    u16_t copy_len = (len < sizeof(g_rw_buf) - 1) ? len : (sizeof(g_rw_buf) - 1);
    if (offset != 0) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }
    memcpy(g_rw_buf, buf, copy_len);
    g_rw_buf[copy_len] = '\0';
    g_rw_len = copy_len;
    printf("[BLE_GATT] Write FFF1 (%u bytes): '%s'\r\n", copy_len, g_rw_buf);

    if (strcmp(g_rw_buf, "VER?") == 0) {
        snprintf(g_rw_buf, sizeof(g_rw_buf), "VER:%s", FW_VERSION_STR);
        g_rw_len = strlen(g_rw_buf);
    }

    if (g_conn && g_notify_enabled) {
        snprintf(g_ntf_buf, sizeof(g_ntf_buf), "ECHO:%s", g_rw_buf);
        g_ntf_len = strlen(g_ntf_buf);
        extern struct bt_gatt_attr custom_attrs[];
        bt_gatt_notify(g_conn, &custom_attrs[4], g_ntf_buf, g_ntf_len);
    }
    return len;
}

static ssize_t read_ntf_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                           void *buf, u16_t len, u16_t offset)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset, g_ntf_buf, g_ntf_len);
}

static void ntf_ccc_changed(const struct bt_gatt_attr *attr, u16_t value)
{
    g_notify_enabled = (value == BT_GATT_CCC_NOTIFY);
    printf("[BLE_GATT] FFF2 Notifications %s\r\n", g_notify_enabled ? "ENABLED" : "DISABLED");
}

static ssize_t write_ota_rx_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                               const void *buf, u16_t len, u16_t offset, u8_t flags)
{
    return ble_ota_on_rx(conn, buf, len);
}

static ssize_t read_ota_status_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                  void *buf, u16_t len, u16_t offset)
{
    char status[96];
    ble_ota_get_status_str(status, sizeof(status));
    return bt_gatt_attr_read(conn, attr, buf, len, offset, status, strlen(status));
}

static void ota_status_ccc_changed(const struct bt_gatt_attr *attr, u16_t value)
{
    ble_ota_set_notify_enabled(value == BT_GATT_CCC_NOTIFY);
}

struct bt_gatt_attr custom_attrs[] = {
    /* [0] Primary Service 0xFFF0 */
    BT_GATT_PRIMARY_SERVICE(BT_UUID_CUSTOM_SVC),
    /* [1,2] Characteristic 0xFFF1 (Read + Write + WriteWithoutResp) */
    BT_GATT_CHARACTERISTIC(BT_UUID_CUSTOM_RW,
                           BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
                           BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
                           read_rw_cb, write_rw_cb, NULL),
    /* [3,4] Characteristic 0xFFF2 (Read + Notify) */
    BT_GATT_CHARACTERISTIC(BT_UUID_CUSTOM_NTF,
                           BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_READ,
                           read_ntf_cb, NULL, NULL),
    /* [5] CCCD for 0xFFF2 */
    BT_GATT_CCC(ntf_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
    /* [6,7] Characteristic 0xFFF3 (BLE OTA Ctrl/Data RX) */
    BT_GATT_CHARACTERISTIC(BT_UUID_OTA_RX,
                           BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
                           BT_GATT_PERM_WRITE,
                           NULL, write_ota_rx_cb, NULL),
    /* [8,9] Characteristic 0xFFF4 (BLE OTA Status Read/Notify) */
    BT_GATT_CHARACTERISTIC(BT_UUID_OTA_STATUS,
                           BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_READ,
                           read_ota_status_cb, NULL, NULL),
    /* [10] CCCD for 0xFFF4 */
    BT_GATT_CCC(ota_status_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
};

static struct bt_gatt_service custom_svc = BT_GATT_SERVICE(custom_attrs);

static int start_advertising(void)
{
    struct bt_le_adv_param param = {
        .id = 0,
        .options = BT_LE_ADV_OPT_CONNECTABLE,
        .interval_min = g_low_power_adv ? 0x0640 : 0x00A0, /* 1000 ms vs 100 ms */
        .interval_max = g_low_power_adv ? 0x0780 : 0x00F0, /* 1200 ms vs 150 ms */
    };
    int ret = bt_le_adv_start(&param, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
    printf("[BLE] Advertising '%s' (%s mode) -> ret=%d\r\n",
           BLE_DEV_NAME, g_low_power_adv ? "LOW_POWER_1000ms" : "FAST_100ms", ret);
    return ret;
}

static void on_connected(struct bt_conn *conn, u8_t err)
{
    char addr[BT_ADDR_LE_STR_LEN];
    bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
    if (err) {
        printf("[BLE] Connection failed (%s), err=0x%02x\r\n", addr, err);
        return;
    }
    g_conn = bt_conn_ref(conn);
    printf("[BLE] Connected to %s\r\n", addr);
}

static void on_disconnected(struct bt_conn *conn, u8_t reason)
{
    char addr[BT_ADDR_LE_STR_LEN];
    bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
    printf("[BLE] Disconnected from %s (reason=0x%02x)\r\n", addr, reason);
    g_notify_enabled = false;
    ble_ota_set_notify_enabled(false);
    ble_ota_on_disconnect();
    if (g_conn) {
        bt_conn_unref(g_conn);
        g_conn = NULL;
    }
    start_advertising();
}

static struct bt_conn_cb conn_callbacks = {
    .connected = on_connected,
    .disconnected = on_disconnected,
};

static void ble_heartbeat_task(void *pvParameters)
{
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (g_conn && g_notify_enabled && !ble_ota_is_active()) {
            g_notify_seq++;
            snprintf(g_ntf_buf, sizeof(g_ntf_buf), "TICK_%lu", (unsigned long)g_notify_seq);
            g_ntf_len = strlen(g_ntf_buf);
            int err = bt_gatt_notify(g_conn, &custom_attrs[4], g_ntf_buf, g_ntf_len);
            printf("[BLE_NTF] Sent '%s' (err=%d)\r\n", g_ntf_buf, err);
        }
    }
}

static void bt_enable_cb(int err)
{
    printf("[BLE] bt_enable_cb(err=%d)\r\n", err);
    if (err) {
        printf("[BLE] ERROR: bt_enable failed (%d)\r\n", err);
        return;
    }

    ble_cli_register();

    bt_addr_le_t bt_addr;
    bt_get_local_public_address(&bt_addr);
    printf("[BLE] Local Public BD_ADDR: %02X:%02X:%02X:%02X:%02X:%02X\r\n",
           bt_addr.a.val[5], bt_addr.a.val[4], bt_addr.a.val[3],
           bt_addr.a.val[2], bt_addr.a.val[1], bt_addr.a.val[0]);

    bt_set_name(BLE_DEV_NAME);
    bt_conn_cb_register(&conn_callbacks);
    int svc_ret = bt_gatt_service_register(&custom_svc);
    printf("[BLE] Custom GATT service 0xFFF0 (with BLE OTA FFF3/FFF4) registered (ret=%d)\r\n", svc_ret);

    ble_ota_init(&custom_attrs[9]);
    start_advertising();
    g_ble_ready = true;

    xTaskCreate(ble_heartbeat_task, "ble_hb", 512, NULL, 10, NULL);
}

static void cmd_ble_info(char *buf, int len, int argc, char **argv)
{
    bt_addr_le_t bt_addr;
    uint32_t act_addr = 0, act_size = 0, inact_addr = 0, inact_size = 0;
    uint8_t act_slot = hal_boot2_get_active_partition();
    char ota_str[96];

    bt_get_local_public_address(&bt_addr);
    hal_boot2_partition_addr_active("FW", &act_addr, &act_size);
    hal_boot2_partition_addr_inactive("FW", &inact_addr, &inact_size);
    ble_ota_get_status_str(ota_str, sizeof(ota_str));

    printf("=== BL602 BLE Status ===\r\n");
    printf("FW Version  : %s\r\n", FW_VERSION_STR);
    printf("BLE Ready   : %s\r\n", g_ble_ready ? "YES" : "NO");
    printf("Device Name : %s\r\n", BLE_DEV_NAME);
    printf("BD_ADDR     : %02X:%02X:%02X:%02X:%02X:%02X\r\n",
           bt_addr.a.val[5], bt_addr.a.val[4], bt_addr.a.val[3],
           bt_addr.a.val[2], bt_addr.a.val[1], bt_addr.a.val[0]);
    printf("Adv Mode    : %s\r\n", g_low_power_adv ? "LOW_POWER (1000ms)" : "FAST (100ms)");
    printf("Connected   : %s\r\n", g_conn ? "YES" : "NO");
    printf("Notify Sub  : %s\r\n", g_notify_enabled ? "YES" : "NO");
    printf("FFF1 Value  : '%s'\r\n", g_rw_buf);
    printf("Active Slot : Slot %u (0x%08lX, %lu KB)\r\n",
           act_slot, (unsigned long)act_addr, (unsigned long)(act_size / 1024));
    printf("Backup Slot : Slot %u (0x%08lX, %lu KB)\r\n",
           act_slot ^ 1, (unsigned long)inact_addr, (unsigned long)(inact_size / 1024));
    printf("BLE OTA     : %s\r\n", ota_str);
    printf("Free Heap   : %u bytes\r\n", (unsigned int)xPortGetFreeHeapSize());
    printf("========================\r\n");
}

static void cmd_ble_adv(char *buf, int len, int argc, char **argv)
{
    start_advertising();
}

static void cmd_ble_pwr(char *buf, int len, int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: ble_pwr <fast|low>\r\n");
        return;
    }
    if (strcmp(argv[1], "low") == 0) {
        g_low_power_adv = true;
    } else {
        g_low_power_adv = false;
    }
    bt_le_adv_stop();
    start_advertising();
}

static void cmd_ble_notify(char *buf, int len, int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: ble_notify <text>\r\n");
        return;
    }
    if (!g_conn || !g_notify_enabled) {
        printf("[BLE] Not connected or notifications not subscribed.\r\n");
        return;
    }
    snprintf(g_ntf_buf, sizeof(g_ntf_buf), "%s", argv[1]);
    g_ntf_len = strlen(g_ntf_buf);
    int err = bt_gatt_notify(g_conn, &custom_attrs[4], g_ntf_buf, g_ntf_len);
    printf("[BLE] Notify '%s' -> err=%d\r\n", g_ntf_buf, err);
}

const static struct cli_command cmds_user[] STATIC_CLI_CMD_ATTRIBUTE = {
    { "ble_info", "Print BLE, Slot & OTA status", cmd_ble_info },
    { "ble_adv", "Start BLE advertising", cmd_ble_adv },
    { "ble_pwr", "Set adv power mode: ble_pwr <fast|low>", cmd_ble_pwr },
    { "ble_notify", "Send custom GATT notification", cmd_ble_notify },
};

static int get_dts_addr(const char *name, uint32_t *start, uint32_t *off)
{
    uint32_t addr = hal_board_get_factory_addr();
    const void *fdt = (const void *)addr;
    int offset;
    if (!fdt) return -1;
    offset = fdt_subnode_offset(fdt, 0, name);
    if (offset <= 0) return -1;
    *start = (uint32_t)fdt;
    *off = offset;
    return 0;
}

static void aos_loop_proc(void *pvParameters)
{
    int fd_console;
    uint32_t fdt = 0, offset = 0;
    static StackType_t proc_stack_looprt[512];
    static StaticTask_t proc_task_looprt;

    looprt_start(proc_stack_looprt, 512, &proc_task_looprt);
    loopset_led_hook_on_looprt();

    easyflash_init();
    vfs_init();
    vfs_device_init();

    vfs_uart_init_simple_mode(0, 16, 7, UART_BAUD_RATE, "/dev/ttyS0");

    if (0 == get_dts_addr("gpio", &fdt, &offset)) {
        hal_gpio_init_from_dts(fdt, offset);
    }

    aos_loop_init();

    fd_console = aos_open("/dev/ttyS0", 0);
    if (fd_console >= 0) {
        aos_cli_init(0);
        aos_poll_read_fd(fd_console, aos_cli_event_cb_read_get(), (void*)0x12345678);
    }

    printf("[BLE] Firmware %s starting BLE controller & host stack (Wi-Fi OFF for battery efficiency)...\r\n",
           FW_VERSION_STR);
    ble_controller_init(configMAX_PRIORITIES - 1);
    hci_driver_init();
    bt_enable(bt_enable_cb);

    aos_loop_run();

    puts("Loop exit unexpected\r\n");
    vTaskDelete(NULL);
}

static void system_init(void)
{
    blog_init();
    bl_irq_init();
    bl_sec_init();
    bl_sec_test();
    bl_dma_init();
    bl_rtc_init();
    hal_boot2_init();
    hal_board_cfg(0);
}

void bfl_main(void)
{
    static StackType_t aos_loop_proc_stack[1024];
    static StaticTask_t aos_loop_proc_task;

    bl_sys_early_init();
    bl_uart_init(0, 16, 7, 255, 255, UART_BAUD_RATE);
    printf("\r\n[BOOT] BL602 BLE+OTA Firmware (%s) Booting @ 115200 baud...\r\n", FW_VERSION_STR);

    bl_sys_init();
    vPortDefineHeapRegions(xHeapRegions);
    printf("[MEM] Heap %u@%p, %u@%p\r\n",
           (unsigned int)&_heap_size, &_heap_start,
           (unsigned int)&_heap_wifi_size, &_heap_wifi_start);

    system_init();

    xTaskCreateStatic(aos_loop_proc, (char*)"event_loop", 1024, NULL, 15,
                      aos_loop_proc_stack, &aos_loop_proc_task);

    puts("[OS] Starting FreeRTOS Scheduler...\r\n");
    vTaskStartScheduler();
}

void vApplicationGetIdleTaskMemory(StaticTask_t **ppxIdleTaskTCBBuffer,
                                   StackType_t **ppxIdleTaskStackBuffer,
                                   uint32_t *pulIdleTaskStackSize)
{
    static StaticTask_t xIdleTaskTCB;
    static StackType_t uxIdleTaskStack[512];
    *ppxIdleTaskTCBBuffer = &xIdleTaskTCB;
    *ppxIdleTaskStackBuffer = uxIdleTaskStack;
    *pulIdleTaskStackSize = 512;
}

void vApplicationGetTimerTaskMemory(StaticTask_t **ppxTimerTaskTCBBuffer,
                                    StackType_t **ppxTimerTaskStackBuffer,
                                    uint32_t *pulTimerTaskStackSize)
{
    static StaticTask_t xTimerTaskTCB;
    static StackType_t uxTimerTaskStack[configTIMER_TASK_STACK_DEPTH];
    *ppxTimerTaskTCBBuffer = &xTimerTaskTCB;
    *ppxTimerTaskStackBuffer = uxTimerTaskStack;
    *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    printf("[FATAL] Stack Overflow: %s\r\n", pcTaskName ? pcTaskName : "unknown");
    while (1) {}
}

void vApplicationMallocFailedHook(void)
{
    printf("[FATAL] Malloc Failed! Free=%u\r\n", (unsigned int)xPortGetFreeHeapSize());
    while (1) {}
}

void vApplicationIdleHook(void)
{
    __asm volatile("   wfi     ");
}

void user_vAssertCalled(void) __attribute__ ((weak, alias ("vAssertCalled")));
void vAssertCalled(void)
{
    volatile uint32_t ulSetTo1ToExitFunction = 0;
    taskDISABLE_INTERRUPTS();
    while (ulSetTo1ToExitFunction != 1) {
        __asm volatile("NOP");
    }
}
