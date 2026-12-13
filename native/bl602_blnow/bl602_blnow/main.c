#include <FreeRTOS.h>
#include <task.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <vfs.h>
#include <aos/kernel.h>
#include <aos/yloop.h>
#include <event_device.h>
#include <cli.h>
#include <lwip/tcpip.h>

#include <bl_sys.h>
#include <bl_uart.h>
#include <bl_sec.h>
#include <bl_irq.h>
#include <bl_dma.h>
#include <bl_rtc.h>
#include <hal_uart.h>
#include <hal_sys.h>
#include <hal_gpio.h>
#include <hal_boot2.h>
#include <hal_board.h>
#include <hal_wifi.h>
#include <looprt.h>
#include <loopset.h>
#include <fdt.h>
#include <libfdt.h>
#include <easyflash.h>
#include <blog.h>
#include <wifi_mgmr_ext.h>

#include "blnow.h"

#define UART_BAUD_RATE 115200
#define DEFAULT_CH     1

static wifi_conf_t conf = {
    .country_code = "US",
};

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

static const uint8_t BCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static volatile bool g_blnow_ready = false;

static void on_blnow_rx(const uint8_t src_mac[6], int8_t rssi, const uint8_t *data, uint8_t len)
{
    char text[BLNOW_MAX_PAYLOAD + 1];
    memcpy(text, data, len);
    text[len] = '\0';
    printf("[BLNOW_RX] from=%02X:%02X:%02X:%02X:%02X:%02X rssi=%ddBm len=%u data='%s'\r\n",
           src_mac[0], src_mac[1], src_mac[2], src_mac[3], src_mac[4], src_mac[5],
           (int)rssi, (unsigned int)len, text);
}

static void cmd_blnow_info(char *buf, int len, int argc, char **argv)
{
    uint8_t mac[6];
    uint32_t tx = 0, rx = 0;
    blnow_get_mac(mac);
    blnow_get_stats(&tx, &rx);
    printf("=== BL-NOW (ESP-NOW Compatible) ===\r\n");
    printf("Ready    : %s\r\n", g_blnow_ready ? "YES" : "NO");
    printf("MAC Addr : %02X:%02X:%02X:%02X:%02X:%02X\r\n",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    printf("Channel  : %u\r\n", blnow_get_channel());
    printf("PHY Rate : 802.11b 1 Mbps DSSS (Long Range)\r\n");
    printf("TX Count : %lu\r\n", (unsigned long)tx);
    printf("RX Count : %lu\r\n", (unsigned long)rx);
    printf("===================================\r\n");
}

static void cmd_blnow_chan(char *buf, int len, int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: blnow_chan <1-14>\r\n");
        return;
    }
    int ch = atoi(argv[1]);
    if (blnow_set_channel((uint8_t)ch) == 0) {
        printf("[BLNOW] Channel set to %d\r\n", ch);
    } else {
        printf("[BLNOW] Invalid channel %d\r\n", ch);
    }
}

static void cmd_blnow_send(char *buf, int len, int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: blnow_send <message>\r\n");
        return;
    }
    size_t plen = strlen(argv[1]);
    if (plen > BLNOW_MAX_PAYLOAD) plen = BLNOW_MAX_PAYLOAD;
    int ret = blnow_send(BCAST_MAC, (const uint8_t *)argv[1], (uint8_t)plen);
    printf("[BLNOW_TX] Broadcast '%s' (%u B) -> ret=%d\r\n", argv[1], (unsigned int)plen, ret);
}

static void cmd_blnow_sendto(char *buf, int len, int argc, char **argv)
{
    if (argc < 3) {
        printf("Usage: blnow_sendto <xx:xx:xx:xx:xx:xx> <message>\r\n");
        return;
    }
    unsigned int m[6];
    if (sscanf(argv[1], "%x:%x:%x:%x:%x:%x", &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) != 6) {
        printf("[BLNOW] Invalid MAC format.\r\n");
        return;
    }
    uint8_t dst[6] = {m[0], m[1], m[2], m[3], m[4], m[5]};
    size_t plen = strlen(argv[2]);
    if (plen > BLNOW_MAX_PAYLOAD) plen = BLNOW_MAX_PAYLOAD;
    int ret = blnow_send(dst, (const uint8_t *)argv[2], (uint8_t)plen);
    printf("[BLNOW_TX] Unicast to %s '%s' (%u B) -> ret=%d\r\n", argv[1], argv[2], (unsigned int)plen, ret);
}

static void cmd_blnow_ping(char *buf, int len, int argc, char **argv)
{
    int count = (argc >= 2) ? atoi(argv[1]) : 5;
    if (count < 1 || count > 50) count = 5;
    for (int i = 1; i <= count; i++) {
        char msg[32];
        snprintf(msg, sizeof(msg), "BLNOW_PING_%d", i);
        int ret = blnow_send(BCAST_MAC, (const uint8_t *)msg, (uint8_t)strlen(msg));
        printf("[BLNOW_TX] %s -> ret=%d\r\n", msg, ret);
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

const static struct cli_command cmds_user[] STATIC_CLI_CMD_ATTRIBUTE = {
    { "blnow_info", "Show BL-NOW MAC, channel & stats", cmd_blnow_info },
    { "blnow_chan", "Set BL-NOW Wi-Fi channel <1-14>", cmd_blnow_chan },
    { "blnow_send", "Broadcast ESP-NOW/BL-NOW message", cmd_blnow_send },
    { "blnow_sendto", "Unicast ESP-NOW/BL-NOW: blnow_sendto <mac> <msg>", cmd_blnow_sendto },
    { "blnow_ping", "Send burst test pings: blnow_ping [count]", cmd_blnow_ping },
};

static void event_cb_wifi_event(input_event_t *event, void *private_data)
{
    switch (event->code) {
        case CODE_WIFI_ON_INIT_DONE:
            wifi_mgmr_start_background(&conf);
            break;
        case CODE_WIFI_ON_MGMR_DONE:
            blnow_init(DEFAULT_CH, on_blnow_rx);
            g_blnow_ready = true;
            cmd_blnow_info(NULL, 0, 0, NULL);
            break;
        default:
            break;
    }
}

static int get_dts_addr(const char *name, uint32_t *start, uint32_t *off)
{
    uint32_t addr = hal_board_get_factory_addr();
    const void *fdt = (const void *)addr;
    if (!fdt) return -1;
    int offset = fdt_subnode_offset(fdt, 0, name);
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

    aos_register_event_filter(EV_WIFI, event_cb_wifi_event, NULL);
    hal_wifi_start_firmware_task();
    aos_post_event(EV_WIFI, CODE_WIFI_ON_INIT_DONE, 0);

    aos_loop_run();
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
    puts("\r\n[BOOT] BL602 BL-NOW (ESP-NOW Compatible) Booting @ 115200 baud...\r\n");

    bl_sys_init();
    vPortDefineHeapRegions(xHeapRegions);
    system_init();

    xTaskCreateStatic(aos_loop_proc, (char*)"event_loop", 1024, NULL, 15,
                      aos_loop_proc_stack, &aos_loop_proc_task);
    tcpip_init(NULL, NULL);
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

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) { while (1) {} }
void vApplicationMallocFailedHook(void) { while (1) {} }
void vApplicationIdleHook(void) { __asm volatile("wfi"); }
void user_vAssertCalled(void) __attribute__ ((weak, alias ("vAssertCalled")));
void vAssertCalled(void) { taskDISABLE_INTERRUPTS(); while (1) {} }
