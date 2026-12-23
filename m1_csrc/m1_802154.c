/*
 * m1_802154.c
 *
 * IEEE 802.15.4 (Zigbee/Thread) scanning for M1
 *
 * Sends AT+ZIGSNIFF commands to ESP32-C6 and parses +ZIGFRAME responses.
 * Builds a deduplicated device list and displays it on the LCD.
 * Two scan entry points: zigbee_scan() and thread_scan() — same logic,
 * different protocol filter ('Z' vs 'T').  ieee802154_flood() transmits
 * 802.15.4 frames across channels 11-26 until BACK is pressed.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_802154.h"
#include "m1_esp32_hal.h"
#include "m1_esp32_rpc.h"
#include "m1_esp32_rpc_features.h"
#include "esp_app_main.h"
#include "m1_compile_cfg.h"
#include "m1_display.h"
#include "m1_lcd.h"
#include "m1_button_bar.h"
#include "m1_system.h"
#include "m1_scene.h"

/*************************** D E F I N E S ************************************/

#define SCAN_DWELL_TIME_MS      2000   /* Time per channel in ms */
#define SCAN_POLL_INTERVAL_MS   50     /* How often to poll SPI for frames */
#define AT_RESP_BUF_SIZE        512    /* Buffer for AT responses */

#define LIST_START_Y            13
#define LIST_VISIBLE            ((uint8_t)(39 / m1_menu_item_h()))


/************************** S T A T I C S ************************************/

static ieee802154_device_t s_devices[IEEE802154_MAX_DEVICES];
static int s_device_count = 0;

/********************* H E L P E R S ****************************************/

static void draw_title_bar(const char *title)
{
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_DrawStr(&m1_u8g2, 2, 10, title);
    u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);
}

static void draw_list_item(uint8_t vis_idx, const char *text, bool selected)
{
    const uint8_t item_h = m1_menu_item_h();
    uint8_t y = LIST_START_Y + vis_idx * item_h;

    if (selected)
    {
        u8g2_SetDrawColor(&m1_u8g2, 1);
        u8g2_DrawRBox(&m1_u8g2, 1, y, M1_MENU_TEXT_W, item_h, 2);
        u8g2_SetDrawColor(&m1_u8g2, 0);
    }

    char buf[22];
    strncpy(buf, text, 21);
    buf[21] = '\0';
    u8g2_DrawStr(&m1_u8g2, 2, y + item_h - 1, buf);

    if (selected)
        u8g2_SetDrawColor(&m1_u8g2, 1);
}

static void show_message(const char *title, const char *line1, const char *line2, uint16_t delay_ms)
{
    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
    draw_title_bar(title);
    if (line1)
        u8g2_DrawStr(&m1_u8g2, 2, 28, line1);
    if (line2)
        u8g2_DrawStr(&m1_u8g2, 2, 40, line2);
    m1_u8g2_nextpage();
    if (delay_ms)
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
}

/*
 * Parse a +ZIGFRAME line and add/update device list.
 * Format: +ZIGFRAME:<proto>,<ftype>,<len>,<ch>,<rssi>,<lqi>,<dst_pan>,<dst_addr>,<src_pan>,<src_addr>,<hex>
 */
/*
 * Insert or update a device in the deduplicated list, keyed on
 * (src_pan, src_addr).  Shared by the AT +ZIGFRAME text parser and the
 * M1_RPC (brain CD3) binary device decoder so both transports feed the same
 * display list.
 */
static void ieee802154_store_device(char proto,
                                    const char *src_pan, const char *src_addr,
                                    const char *dst_pan, const char *ftype,
                                    uint8_t channel, int8_t rssi, uint8_t lqi)
{
    if (!src_pan)  src_pan = "";
    if (!dst_pan)  dst_pan = "";
    if (!ftype)    ftype = "";

    /* Skip frames with no source address (ACKs) */
    if (!src_addr || src_addr[0] == '\0')
        return;

    /* Dedup: find existing device by (src_pan, src_addr) */
    for (int i = 0; i < s_device_count; i++)
    {
        if (strcmp(s_devices[i].src_pan, src_pan) == 0 &&
            strcmp(s_devices[i].src_addr, src_addr) == 0)
        {
            /* Update existing entry */
            s_devices[i].frame_count++;
            if (rssi > s_devices[i].rssi) s_devices[i].rssi = rssi;
            if (lqi > s_devices[i].lqi) s_devices[i].lqi = lqi;
            s_devices[i].channel = channel;
            /* Append frame type if not already present */
            if (ftype[0] && !strstr(s_devices[i].frame_types, ftype))
            {
                if (s_devices[i].frame_types[0])
                    strncat(s_devices[i].frame_types, ",", sizeof(s_devices[i].frame_types) - strlen(s_devices[i].frame_types) - 1);
                strncat(s_devices[i].frame_types, ftype, sizeof(s_devices[i].frame_types) - strlen(s_devices[i].frame_types) - 1);
            }
            return;
        }
    }

    /* Add new device */
    if (s_device_count >= IEEE802154_MAX_DEVICES) return;

    ieee802154_device_t *dev = &s_devices[s_device_count];
    memset(dev, 0, sizeof(*dev));
    dev->proto = proto;
    strncpy(dev->src_pan, src_pan, sizeof(dev->src_pan) - 1);
    strncpy(dev->src_addr, src_addr, sizeof(dev->src_addr) - 1);
    strncpy(dev->dst_pan, dst_pan, sizeof(dev->dst_pan) - 1);
    dev->rssi = rssi;
    dev->lqi = lqi;
    dev->channel = channel;
    dev->frame_count = 1;
    strncpy(dev->frame_types, ftype, sizeof(dev->frame_types) - 1);
    s_device_count++;
}

/*
 * Fold one M1_RPC (brain CD3) 802.15.4 device record into the display list.
 * Formats the binary address / PAN into the same hex-string representation the
 * AT +ZIGFRAME parser produces, then reuses ieee802154_store_device().
 */
static void ieee802154_add_rpc_device(const m1_esp32_rpc_zb_device_t *d,
                                      char filter_proto)
{
    if (!d) return;

    char proto = (d->proto == IEEE802154_PROTO_ZIGBEE ||
                  d->proto == IEEE802154_PROTO_THREAD) ? d->proto
                                                       : IEEE802154_PROTO_UNKNOWN;
    /* Accept target protocol + unknown ('U') — mirrors parse_zigframe(). */
    if (proto != filter_proto && proto != IEEE802154_PROTO_UNKNOWN)
        return;

    /* Source address: 8 hex chars for extended (mode 3), 4 for short. */
    char src_addr[IEEE802154_ADDR_STR_SIZE] = {0};
    uint8_t alen = (d->addr_mode == 3) ? 8u : 2u;
    for (uint8_t i = 0; i < alen; i++)
        snprintf(src_addr + i * 2, 3, "%02X", d->addr[i]);

    char src_pan[IEEE802154_PAN_STR_SIZE] = {0};
    snprintf(src_pan, sizeof(src_pan), "%04X", d->panid);

    /* Frame type from flags: bit0=beacon bit1=data bit2=cmd. */
    const char *ftype = "DATA";
    if (d->flags & 0x01u)      ftype = "BCN";
    else if (d->flags & 0x04u) ftype = "CMD";

    ieee802154_store_device(proto, src_pan, src_addr, "", ftype,
                            d->channel, d->rssi, d->lqi);
}

static void parse_zigframe(const char *line, char filter_proto)
{
    const char *p = strstr(line, "+ZIGFRAME:");
    if (!p) return;
    p += 10; /* skip "+ZIGFRAME:" */

    /* Parse proto (single char) */
    char proto = *p;
    /* Accept target protocol + unknown ('U') — many encrypted frames can't be classified */
    if (proto != filter_proto && proto != 'U') return;
    if (*++p != ',') return;
    p++;

    /* Parse ftype (up to comma) */
    char ftype[8] = {0};
    const char *comma = strchr(p, ',');
    if (!comma || (comma - p) >= (int)sizeof(ftype)) return;
    memcpy(ftype, p, comma - p);
    ftype[comma - p] = '\0';
    p = comma + 1;

    /* Parse len */
    /* uint8_t frame_len = (uint8_t)strtol(p, NULL, 10); */ /* unused */
    comma = strchr(p, ',');
    if (!comma) return;
    p = comma + 1;

    /* Parse channel */
    uint8_t channel = (uint8_t)strtol(p, NULL, 10);
    comma = strchr(p, ',');
    if (!comma) return;
    p = comma + 1;

    /* Parse RSSI */
    int8_t rssi = (int8_t)strtol(p, NULL, 10);
    comma = strchr(p, ',');
    if (!comma) return;
    p = comma + 1;

    /* Parse LQI */
    uint8_t lqi = (uint8_t)strtol(p, NULL, 10);
    comma = strchr(p, ',');
    if (!comma) return;
    p = comma + 1;

    /* Parse dst_pan */
    char dst_pan[IEEE802154_PAN_STR_SIZE] = {0};
    comma = strchr(p, ',');
    if (!comma) return;
    int len = (comma - p < (int)sizeof(dst_pan) - 1) ? (int)(comma - p) : (int)sizeof(dst_pan) - 1;
    memcpy(dst_pan, p, len);
    dst_pan[len] = '\0';
    p = comma + 1;

    /* Parse dst_addr */
    comma = strchr(p, ',');
    if (!comma) return;
    /* skip dst_addr — we dedup on src_addr */
    p = comma + 1;

    /* Parse src_pan */
    char src_pan[IEEE802154_PAN_STR_SIZE] = {0};
    comma = strchr(p, ',');
    if (!comma) return;
    len = (comma - p < (int)sizeof(src_pan) - 1) ? (int)(comma - p) : (int)sizeof(src_pan) - 1;
    memcpy(src_pan, p, len);
    src_pan[len] = '\0';
    p = comma + 1;

    /* Parse src_addr */
    char src_addr[IEEE802154_ADDR_STR_SIZE] = {0};
    comma = strchr(p, ',');
    if (!comma) return;
    len = (comma - p < (int)sizeof(src_addr) - 1) ? (int)(comma - p) : (int)sizeof(src_addr) - 1;
    memcpy(src_addr, p, len);
    src_addr[len] = '\0';

    /* Skip frames with no source address (ACKs) */
    if (src_addr[0] == '\0')
        return;

    ieee802154_store_device(proto, src_pan, src_addr, dst_pan, ftype,
                            channel, rssi, lqi);
}

/*
 * Process a buffer that may contain multiple +ZIGFRAME lines.
 */
static void process_response_buffer(const char *buf, char filter_proto)
{
    const char *p = buf;
    while ((p = strstr(p, "+ZIGFRAME:")) != NULL)
    {
        /* Find end of this line */
        const char *eol = strchr(p, '\n');
        if (!eol) eol = p + strlen(p);

        /* Copy line for parsing */
        char line[400];
        int llen = (eol - p < (int)sizeof(line) - 1) ? (int)(eol - p) : (int)sizeof(line) - 1;
        memcpy(line, p, llen);
        line[llen] = '\0';

        parse_zigframe(line, filter_proto);
        p = eol;
    }
}

/********************* D E T A I L   S C R E E N *****************************/

static void device_detail_screen(const char *title, ieee802154_device_t *dev)
{
    S_M1_Buttons_Status this_button_status;
    S_M1_Main_Q_t q_item;
    BaseType_t ret;
    char prn_msg[25];
    bool redraw = true;

    while (1)
    {
        if (redraw)
        {
            redraw = false;
            m1_u8g2_firstpage();
            u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
            u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
            draw_title_bar(title);

            uint8_t y = 22;

            /* Source address */
            u8g2_DrawStr(&m1_u8g2, 2, y, dev->src_addr);
            y += 9;

            /* PAN ID + Channel */
            snprintf(prn_msg, sizeof(prn_msg), "PAN:%s Ch:%u", dev->src_pan, dev->channel);
            u8g2_DrawStr(&m1_u8g2, 2, y, prn_msg);
            y += 9;

            /* RSSI + LQI */
            snprintf(prn_msg, sizeof(prn_msg), "RSSI:%ddBm LQI:%u", dev->rssi, dev->lqi);
            u8g2_DrawStr(&m1_u8g2, 2, y, prn_msg);
            y += 9;

            /* Frame types + count */
            snprintf(prn_msg, sizeof(prn_msg), "%s (%u)", dev->frame_types, dev->frame_count);
            u8g2_DrawStr(&m1_u8g2, 2, y, prn_msg);

            m1_u8g2_nextpage();
        }

        ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
        if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
        {
            xQueueReceive(button_events_q_hdl, &this_button_status, 0);
            if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK
             || this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK
             || this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
             || this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
            {
                break;
            }
        }
    }
}

/********************* M A I N   S C A N   L O G I C *************************/

/*
 * Core scan function. filter_proto = 'Z' for Zigbee, 'T' for Thread.
 */
static void ieee802154_scan(char filter_proto)
{
    S_M1_Buttons_Status this_button_status;
    S_M1_Main_Q_t q_item;
    BaseType_t ret;
    int16_t selection = 0;
    int16_t scroll_offset = 0;
    bool redraw = true;
    bool scan_done = false;
    char page_info[20];
    char resp_buf[AT_RESP_BUF_SIZE];
    const char *title = (filter_proto == 'Z') ? "Zigbee Scan" : "Thread Scan";

    /* Brain CD3 speaks binary M1_RPC. Legacy ESP-AT scans are disabled with
     * M1_ESP32_AT_ENABLE=0 and rejected before touching the radio. */
    esp32_transport_t xport = m1_esp32_active_transport();
#if !M1_ESP32_AT_ENABLE
    if (xport != ESP32_TRANSPORT_RPC)
    {
        show_message(title, "Unsupported firmware", "Use native ESP32", 0);
        goto wait_exit;
    }
#endif

    s_device_count = 0;
    memset(s_devices, 0, sizeof(s_devices));

    /* Init ESP32 if needed */
    u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
    if (!m1_esp32_get_init_status())
    {
        m1_esp32_init();
    }
    if (!get_esp32_main_init_status())
    {
        show_message(title, "Initializing...", NULL, 0);
        esp32_main_init();
    }

    /* Drain stale button events accumulated during ESP32 init.
     * Check if BACK was pressed — if so, exit immediately. */
    while (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE)
    {
        if (q_item.q_evt_type == Q_EVENT_KEYPAD)
        {
            xQueueReceive(button_events_q_hdl, &this_button_status, 0);
            if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
            {
                xQueueReset(main_q_hdl);
                m1_esp32_deinit();
                return;
            }
        }
    }

    if (!get_esp32_main_init_status())
    {
        show_message(title, "ESP32 not ready!", "Press Back", 0);
        goto wait_exit;
    }

    int total_poll_bytes = 0;  /* diagnostic: total bytes received from polls */

    /* Scan all 16 channels (11-26) */
    for (uint8_t ch = 11; ch <= 26; ch++)
    {
        char cmd[24];
        snprintf(cmd, sizeof(cmd), "AT+ZIGSNIFF=1,%u\r\n", ch);

        /* Show scanning progress */
        m1_u8g2_firstpage();
        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
        u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
        draw_title_bar(title);
        snprintf(page_info, sizeof(page_info), "Channel %u (%u/16)", ch, ch - 10);
        u8g2_DrawStr(&m1_u8g2, 2, 26, page_info);
        snprintf(page_info, sizeof(page_info), "Found: %d", s_device_count);
        u8g2_DrawStr(&m1_u8g2, 2, 38, page_info);
        /* Progress bar: channels 11-26 = 16 steps */
        {
            uint8_t bar_x = 2, bar_y = 44, bar_w = 124, bar_h = 6;
            uint8_t fill = (uint8_t)((uint16_t)(ch - 11 + 1) * (bar_w - 2) / 16);
            u8g2_DrawFrame(&m1_u8g2, bar_x, bar_y, bar_w, bar_h);
            u8g2_DrawBox(&m1_u8g2, bar_x + 1, bar_y + 1, fill, bar_h - 2);
        }
        m1_u8g2_nextpage();

        /* Start/switch channel */
        if (xport == ESP32_TRANSPORT_RPC)
        {
            m1_esp32_rpc_status_t rpc_st = m1_esp32_rpc_zb_sniff_start(ch);
            if (ch == 11 && rpc_st != M1_ESP32_RPC_OK)
            {
                char err_msg[32];
                snprintf(err_msg, sizeof(err_msg), "RPC NAK %d", (int)rpc_st);
                show_message(title, "ZIGSNIFF error:", err_msg, 0);
                goto wait_exit;
            }
        }
        else
        {
            spi_AT_send_recv(cmd, resp_buf, sizeof(resp_buf), 5);

            /* Check first channel response for errors (AT text path only) */
            if (ch == 11)
            {
                if (strstr(resp_buf, "ERROR") || strstr(resp_buf, "TIMEOUT") || strstr(resp_buf, "SEND_ERR"))
                {
                    char err_msg[44];
                    strncpy(err_msg, resp_buf, 40);
                    err_msg[40] = '\0';
                    for (int i = 0; err_msg[i]; i++)
                        if (err_msg[i] == '\r' || err_msg[i] == '\n') err_msg[i] = ' ';
                    show_message(title, "ZIGSNIFF error:", err_msg, 0);
                    goto wait_exit;
                }
            }
        }

        /* Dwell on this channel and collect frames */
        uint32_t dwell_start = HAL_GetTick();
        while ((HAL_GetTick() - dwell_start) < SCAN_DWELL_TIME_MS)
        {
            /* Poll for discovered devices */
            if (xport == ESP32_TRANSPORT_RPC)
            {
                m1_esp32_rpc_zb_device_t rpc_devices[8];
                uint8_t rpc_n = 0u;
                if (m1_esp32_rpc_zb_sniff_get(rpc_devices,
                                              (uint8_t)(sizeof(rpc_devices) / sizeof(rpc_devices[0])),
                                              &rpc_n) == M1_ESP32_RPC_OK && rpc_n > 0u)
                {
                    total_poll_bytes += 1 + (int)rpc_n * (int)sizeof(m1_esp32_rpc_zb_device_t);
                    for (uint8_t i = 0; i < rpc_n; i++)
                        ieee802154_add_rpc_device(&rpc_devices[i], filter_proto);
                }
            }
            else
            {
                /* AT firmware: poll for unsolicited +ZIGFRAME text responses. */
                resp_buf[0] = '\0';
                spi_AT_send_recv("AT\r\n", resp_buf, sizeof(resp_buf), 1);
                if (resp_buf[0])
                {
                    total_poll_bytes += strlen(resp_buf);
                    process_response_buffer(resp_buf, filter_proto);
                }
            }
            vTaskDelay(pdMS_TO_TICKS(SCAN_POLL_INTERVAL_MS));

            /* Check for BACK press to abort scan */
            if (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE)
            {
                if (q_item.q_evt_type == Q_EVENT_KEYPAD)
                {
                    xQueueReceive(button_events_q_hdl, &this_button_status, 0);
                    if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK
                     || this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK
                     || this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
                     || this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
                    {
                        /* Stop sniffer and exit */
                        if (xport == ESP32_TRANSPORT_RPC)
                            m1_esp32_rpc_zb_sniff_stop();
                        else
                            spi_AT_send_recv("AT+ZIGSNIFF=0\r\n", resp_buf, sizeof(resp_buf), 5);
                        xQueueReset(main_q_hdl);
                        m1_esp32_deinit();
                        return;
                    }
                }
            }
        }
    }

    /* Stop sniffer */
    if (xport == ESP32_TRANSPORT_RPC)
        m1_esp32_rpc_zb_sniff_stop();
    else
        spi_AT_send_recv("AT+ZIGSNIFF=0\r\n", resp_buf, sizeof(resp_buf), 5);
    scan_done = true;

    if (!scan_done || s_device_count == 0)
    {
        char diag[32];
        snprintf(diag, sizeof(diag), "SPI data: %d bytes", total_poll_bytes);
        show_message(title, "No devices found", diag, 0);
        goto wait_exit;
    }

    /* Display scrollable device list */
    selection = 0;
    scroll_offset = 0;
    redraw = true;

    while (1)
    {
        if (redraw)
        {
            redraw = false;
            m1_u8g2_firstpage();
            u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
            u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);

            snprintf(page_info, sizeof(page_info), "%s (%d)", title, s_device_count);
            draw_title_bar(page_info);

            u8g2_SetFont(&m1_u8g2, m1_menu_font());

            /* Adjust scroll offset */
            if (selection < scroll_offset) scroll_offset = selection;
            if (selection >= scroll_offset + LIST_VISIBLE)
                scroll_offset = selection - LIST_VISIBLE + 1;

            /* Draw visible items */
            for (int i = 0; i < LIST_VISIBLE && scroll_offset + i < s_device_count; i++)
            {
                int idx = scroll_offset + i;
                char item_text[22];
                /* Show short addr + PAN + RSSI */
                snprintf(item_text, sizeof(item_text), "%s %sdB",
                    s_devices[idx].src_addr,
                    /* Format RSSI without snprintf sign issues */
                    "");
                /* Simpler: just show addr and RSSI */
                snprintf(item_text, sizeof(item_text), "%.12s %ddB",
                    s_devices[idx].src_addr, s_devices[idx].rssi);

                draw_list_item(i, item_text, (idx == selection));
            }

            snprintf(page_info, sizeof(page_info), "%d/%d", selection + 1, s_device_count);
            m1_button_bar_draw(NULL, page_info, ok_circle_8x8, "Info", NULL, NULL);
            m1_u8g2_nextpage();
        }

        ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
        if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
        {
            xQueueReceive(button_events_q_hdl, &this_button_status, 0);
            if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK
             || this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
            {
                break;
            }
            else if (this_button_status.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
            {
                if (selection > 0) selection--;
                else selection = s_device_count - 1;
                redraw = true;
            }
            else if (this_button_status.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
            {
                if (selection < s_device_count - 1) selection++;
                else selection = 0;
                redraw = true;
            }
            else if (this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
                  || this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
            {
                device_detail_screen(title, &s_devices[selection]);
                redraw = true;
            }
        }
    }

    xQueueReset(main_q_hdl);
    m1_esp32_deinit();
    return;

wait_exit:
    while (1)
    {
        ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
        if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
        {
            xQueueReceive(button_events_q_hdl, &this_button_status, 0);
            if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK
             || this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK
             || this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
             || this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
                break;
        }
    }
    /* Stop sniffer just in case */
    if (xport == ESP32_TRANSPORT_RPC)
        m1_esp32_rpc_zb_sniff_stop();
    else
        spi_AT_send_recv("AT+ZIGSNIFF=0\r\n", resp_buf, sizeof(resp_buf), 5);
    xQueueReset(main_q_hdl);
    m1_esp32_deinit();
}

/********************* P U B L I C   E N T R Y   P O I N T S *****************/

void zigbee_scan(void)
{
    ieee802154_scan(IEEE802154_PROTO_ZIGBEE);
}

void thread_scan(void)
{
    ieee802154_scan(IEEE802154_PROTO_THREAD);
}

/*
 * 802.15.4 Flood — continuously transmits 802.15.4 frames, cycling channels
 * 11-26, until BACK is pressed.  Sends AT+ZIGFLOOD=1,<ch> to start on a
 * channel and AT+ZIGFLOOD=0 to stop.  Capability-gated by the scene layer on
 * ESP32_FEATURE_802154, so firmwares without 802.15.4 support show the
 * standard "not supported" screen instead of reaching this function.
 */
void ieee802154_flood(void)
{
    S_M1_Buttons_Status this_button_status;
    S_M1_Main_Q_t q_item;
    BaseType_t ret;
    char resp_buf[AT_RESP_BUF_SIZE];
    const char *title = "802.15.4 Flood";
    uint8_t ch = 11;

    /* Brain CD3 uses binary M1_RPC; all other builds stay on AT+ZIGFLOOD. */
    esp32_transport_t xport = m1_esp32_active_transport();

    u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
    if (!m1_esp32_get_init_status())
    {
        m1_esp32_init();
    }
    if (!get_esp32_main_init_status())
    {
        show_message(title, "Initializing...", NULL, 0);
        esp32_main_init();
    }

    /* Drain stale button events accumulated during ESP32 init.
     * Check if BACK was pressed — if so, exit immediately. */
    while (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE)
    {
        if (q_item.q_evt_type == Q_EVENT_KEYPAD)
        {
            xQueueReceive(button_events_q_hdl, &this_button_status, 0);
            if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
            {
                xQueueReset(main_q_hdl);
                m1_esp32_deinit();
                return;
            }
        }
    }

    if (!get_esp32_main_init_status())
    {
        show_message(title, "ESP32 not ready!", "Press Back", 0);
        goto wait_exit;
    }

    for (;;)
    {
        char cmd[24];
        snprintf(cmd, sizeof(cmd), "AT+ZIGFLOOD=1,%u\r\n", ch);

        /* Show flooding progress */
        m1_u8g2_firstpage();
        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
        u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
        draw_title_bar(title);
        {
            char info[24];
            snprintf(info, sizeof(info), "Flooding ch %u", ch);
            u8g2_DrawStr(&m1_u8g2, 2, 26, info);
        }
        u8g2_DrawStr(&m1_u8g2, 2, 38, "Back to stop");
        m1_u8g2_nextpage();

        /* Start/switch flood channel */
        resp_buf[0] = '\0';
        if (xport == ESP32_TRANSPORT_RPC)
        {
            m1_esp32_rpc_status_t rpc_st = m1_esp32_rpc_zb_flood_start(ch);
            if (ch == 11 && rpc_st != M1_ESP32_RPC_OK)
            {
                char err_msg[32];
                snprintf(err_msg, sizeof(err_msg), "RPC NAK %d", (int)rpc_st);
                show_message(title, "ZIGFLOOD error:", err_msg, 0);
                goto wait_exit;
            }
        }
        else
        {
            spi_AT_send_recv(cmd, resp_buf, sizeof(resp_buf), 5);

            /* Check first channel response for errors (AT text path only) */
            if (ch == 11 && (strstr(resp_buf, "ERROR") || strstr(resp_buf, "TIMEOUT")
                          || strstr(resp_buf, "SEND_ERR")))
            {
                char err_msg[44];
                strncpy(err_msg, resp_buf, 40);
                err_msg[40] = '\0';
                for (int i = 0; err_msg[i]; i++)
                    if (err_msg[i] == '\r' || err_msg[i] == '\n') err_msg[i] = ' ';
                show_message(title, "ZIGFLOOD error:", err_msg, 0);
                goto wait_exit;
            }
        }

        /* Transmit on this channel for the dwell window, checking for BACK. */
        uint32_t dwell_start = HAL_GetTick();
        while ((HAL_GetTick() - dwell_start) < SCAN_DWELL_TIME_MS)
        {
            vTaskDelay(pdMS_TO_TICKS(SCAN_POLL_INTERVAL_MS));

            if (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE)
            {
                if (q_item.q_evt_type == Q_EVENT_KEYPAD)
                {
                    xQueueReceive(button_events_q_hdl, &this_button_status, 0);
                    if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK
                     || this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK
                     || this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
                     || this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
                    {
                        if (xport == ESP32_TRANSPORT_RPC)
                            m1_esp32_rpc_zb_flood_stop();
                        else
                            spi_AT_send_recv("AT+ZIGFLOOD=0\r\n", resp_buf, sizeof(resp_buf), 5);
                        xQueueReset(main_q_hdl);
                        m1_esp32_deinit();
                        return;
                    }
                }
            }
        }

        if (++ch > 26) ch = 11;
    }

wait_exit:
    while (1)
    {
        ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
        if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
        {
            xQueueReceive(button_events_q_hdl, &this_button_status, 0);
            if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK
             || this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK
             || this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
             || this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
                break;
        }
    }
    /* Stop flood just in case */
    if (xport == ESP32_TRANSPORT_RPC)
        m1_esp32_rpc_zb_flood_stop();
    else
        spi_AT_send_recv("AT+ZIGFLOOD=0\r\n", resp_buf, sizeof(resp_buf), 5);
    xQueueReset(main_q_hdl);
    m1_esp32_deinit();
}
