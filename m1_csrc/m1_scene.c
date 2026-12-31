/* See COPYING.txt for license details. */

/**
 * @file   m1_scene.c
 * @brief  Generic Scene Manager — stack-based scene dispatch engine.
 *
 * Shared implementation for all M1 modules that use scene-based architecture
 * (everything except Sub-GHz, which has its own radio-specific event loop).
 * Provides push/pop/replace, button-event translation, a generic blocking
 * event loop, and a standard Flipper-style menu draw helper.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_tasks.h"
#include "m1_system.h"
#include "m1_scene.h"
#include "m1_display.h"
#include "m1_lcd.h"
#include "m1_lib.h"
#include "m1_button_bar.h"
#include "text_scroll.h"

typedef struct {
    const char *label;
    const uint8_t *font;
    uint32_t counter;
    uint32_t last_tick;
    uint8_t selected;
    uint8_t width;
    bool active;
} menu_text_scroll_state_t;

static menu_text_scroll_state_t s_menu_text_scroll;

/*============================================================================*/
/* Scene Manager API                                                          */
/*============================================================================*/

void m1_scene_init(M1SceneApp *app,
                   const M1SceneHandlers *const *registry,
                   uint8_t scene_count)
{
    memset(app, 0, sizeof(*app));
    app->registry    = registry;
    app->scene_count = scene_count;
    app->running     = true;
}

static const M1SceneHandlers *get_handlers(const M1SceneApp *app, uint8_t id)
{
    if (id < app->scene_count && app->registry[id])
        return app->registry[id];
    return NULL;
}

uint8_t m1_scene_current(const M1SceneApp *app)
{
    if (app->scene_depth == 0)
        return 0;  /* fallback to menu scene */
    return app->scene_stack[app->scene_depth - 1];
}

void m1_scene_push(M1SceneApp *app, uint8_t scene)
{
    /* Exit current scene if any */
    if (app->scene_depth > 0)
    {
        const M1SceneHandlers *cur = get_handlers(app, m1_scene_current(app));
        if (cur && cur->on_exit)
            cur->on_exit(app);
    }

    /* Push new scene */
    if (app->scene_depth < M1_SCENE_STACK_MAX)
        app->scene_stack[app->scene_depth++] = scene;

    /* Enter new scene */
    const M1SceneHandlers *next = get_handlers(app, scene);
    if (next && next->on_enter)
        next->on_enter(app);

    app->need_redraw = true;
}

void m1_scene_pop(M1SceneApp *app)
{
    if (app->scene_depth == 0)
    {
        app->running = false;
        return;
    }

    /* Exit current scene */
    const M1SceneHandlers *cur = get_handlers(app, m1_scene_current(app));
    if (cur && cur->on_exit)
        cur->on_exit(app);

    app->scene_depth--;

    if (app->scene_depth == 0)
    {
        app->running = false;
        return;
    }

    /* Re-enter the scene that's now on top */
    const M1SceneHandlers *prev = get_handlers(app, m1_scene_current(app));
    if (prev && prev->on_enter)
        prev->on_enter(app);

    app->need_redraw = true;
}

void m1_scene_replace(M1SceneApp *app, uint8_t scene)
{
    /* Exit current scene */
    if (app->scene_depth > 0)
    {
        const M1SceneHandlers *cur = get_handlers(app, m1_scene_current(app));
        if (cur && cur->on_exit)
            cur->on_exit(app);
        app->scene_stack[app->scene_depth - 1] = scene;
    }
    else
    {
        app->scene_stack[app->scene_depth++] = scene;
    }

    /* Enter replacement scene */
    const M1SceneHandlers *next = get_handlers(app, scene);
    if (next && next->on_enter)
        next->on_enter(app);

    app->need_redraw = true;
}

bool m1_scene_send_event(M1SceneApp *app, M1SceneEvent event)
{
    const M1SceneHandlers *cur = get_handlers(app, m1_scene_current(app));
    if (cur && cur->on_event)
        return cur->on_event(app, event);
    return false;
}

void m1_scene_draw(M1SceneApp *app)
{
    const M1SceneHandlers *cur = get_handlers(app, m1_scene_current(app));
    m1_menu_text_scroll_begin();
    if (cur && cur->draw)
        cur->draw(app);
}

/*============================================================================*/
/* Button-event translation                                                   */
/*============================================================================*/

static M1SceneEvent translate_button(void)
{
    S_M1_Buttons_Status btn;
    BaseType_t ret = xQueueReceive(button_events_q_hdl, &btn, 0);
    if (ret != pdTRUE)
        return M1SceneEventNone;

    if (btn.event[BUTTON_OK_KP_ID]    == BUTTON_EVENT_CLICK) return M1SceneEventOk;
    if (btn.event[BUTTON_BACK_KP_ID]  == BUTTON_EVENT_CLICK) return M1SceneEventBack;
    if (btn.event[BUTTON_LEFT_KP_ID]  == BUTTON_EVENT_CLICK) return M1SceneEventLeft;
    if (btn.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK) return M1SceneEventRight;
    if (btn.event[BUTTON_UP_KP_ID]    == BUTTON_EVENT_CLICK) return M1SceneEventUp;
    if (btn.event[BUTTON_DOWN_KP_ID]  == BUTTON_EVENT_CLICK) return M1SceneEventDown;

    return M1SceneEventNone;
}

/*============================================================================*/
/* Generic event loop                                                         */
/*============================================================================*/

void m1_scene_run(const M1SceneHandlers *const *registry,
                  uint8_t scene_count,
                  void (*hw_init)(void),
                  void (*hw_deinit)(void))
{
    M1SceneApp app;
    S_M1_Main_Q_t q_item;
    BaseType_t ret;

    /* Initialize scene manager */
    m1_scene_init(&app, registry, scene_count);

    /* Hardware init (optional) */
    if (hw_init)
        hw_init();

    /* Push initial scene (scene 0 = module menu) */
    m1_scene_push(&app, 0);
    m1_scene_draw(&app);
    app.need_redraw = false;

    /* Main event loop — button events plus periodic M1SceneEventNone ticks.
     * ESP-NOW scenes poll the coprocessor on these ticks so receive/status
     * frames are processed without requiring a button press. */
    while (app.running)
    {
        ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(50));

        if (ret == pdTRUE)
        {
            M1SceneEvent evt = M1SceneEventNone;

            if (q_item.q_evt_type == Q_EVENT_KEYPAD)
                evt = translate_button();
            else if (q_item.q_evt_type == Q_EVENT_SUBGHZ_TX)
                evt = M1SceneEventSubghzTx;
            else if (q_item.q_evt_type == Q_EVENT_IRRED_TX)
                evt = M1SceneEventInfraredTx;
            else if (q_item.q_evt_type == Q_EVENT_BLE_SCAN_COMPLETE)
                evt = M1SceneEventBleScanComplete;

            m1_scene_send_event(&app, evt);
        }
        else
        {
            m1_scene_send_event(&app, M1SceneEventNone);
        }

        if (m1_menu_text_scroll_tick())
            app.need_redraw = true;

        if (app.need_redraw)
        {
            m1_scene_draw(&app);
            app.need_redraw = false;
        }
    }

    /* Hardware deinit (optional) */
    if (hw_deinit)
        hw_deinit();

    /* Drain any stale button events so the main menu handler does not
     * process a leftover press from the module that just exited. */
    xQueueReset(button_events_q_hdl);
    xQueueReset(main_q_hdl);
}

/*============================================================================*/
/* Menu layout helpers                                                        */
/*============================================================================*/

uint8_t m1_menu_item_h(void)
{
    switch (m1_menu_style)
    {
    case 1:  return M1_MENU_ITEM_H_MEDIUM;
    case 2:  return M1_MENU_ITEM_H_LARGE;
    default: return M1_MENU_ITEM_H_SMALL;
    }
}

uint8_t m1_menu_max_visible(void)
{
    u8g2_uint_t disp_h = u8g2_GetDisplayHeight(&m1_u8g2);
    uint8_t area_h = M1_MENU_AREA_H + disp_h - M1_LCD_DISPLAY_HEIGHT;
    return area_h / m1_menu_item_h();
}

const uint8_t *m1_menu_font(void)
{
    switch (m1_menu_style)
    {
    case 1:  return M1_DISP_FUNC_MENU_FONT_N;
    case 2:  return M1_DISP_FUNC_MENU_FONT_N2;
    default: return M1_DISP_SUB_MENU_FONT_N;
    }
}

bool m1_menu_text_scroll_active(void)
{
    return s_menu_text_scroll.active;
}

void m1_menu_text_scroll_begin(void)
{
    s_menu_text_scroll.active = false;
}

bool m1_menu_text_scroll_tick(void)
{
    if (!s_menu_text_scroll.active)
        return false;

    uint32_t now = HAL_GetTick();
    uint32_t elapsed = now - s_menu_text_scroll.last_tick;
    if (elapsed < TEXT_SCROLL_INTERVAL_MS)
        return false;

    s_menu_text_scroll.counter = text_scroll_advance(s_menu_text_scroll.counter, elapsed);
    s_menu_text_scroll.last_tick +=
        (elapsed / TEXT_SCROLL_INTERVAL_MS) * TEXT_SCROLL_INTERVAL_MS;
    return true;
}

static size_t scene_menu_text_width(const char *text, void *context)
{
    return u8g2_GetStrWidth((u8g2_t *)context, text);
}

static void scene_menu_text_scroll_prepare(const char *const *labels, uint8_t count,
                                           uint8_t selected, uint8_t width)
{
    if (!labels || selected >= count ||
        u8g2_GetStrWidth(&m1_u8g2, labels[selected]) <= width)
        return;

    const char *label = labels[selected];
    const uint8_t *font = m1_menu_font();
    if (s_menu_text_scroll.label != label ||
        s_menu_text_scroll.selected != selected ||
        s_menu_text_scroll.font != font || s_menu_text_scroll.width != width)
    {
        s_menu_text_scroll.label = label;
        s_menu_text_scroll.selected = selected;
        s_menu_text_scroll.font = font;
        s_menu_text_scroll.width = width;
        s_menu_text_scroll.counter = 0;
        s_menu_text_scroll.last_tick = HAL_GetTick();
    }
    s_menu_text_scroll.active = true;
}

/*============================================================================*/
/* Menu drawing helper                                                        */
/*============================================================================*/

static void scene_draw_menu_content(const char *title,
                                    const char *const *labels,
                                    uint8_t count,
                                    uint8_t sel,
                                    uint8_t scroll,
                                    uint8_t visible)
{
    const uint8_t item_h = m1_menu_item_h();
    const u8g2_uint_t disp_w = u8g2_GetDisplayWidth(&m1_u8g2);
    const u8g2_uint_t text_w = M1_MENU_TEXT_W + disp_w - M1_LCD_DISPLAY_WIDTH;
    const u8g2_uint_t scrollbar_x = M1_MENU_SCROLLBAR_X + disp_w - M1_LCD_DISPLAY_WIDTH;

    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);

    /* Title */
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    m1_draw_text(&m1_u8g2, 2, 9, 120 + disp_w - M1_LCD_DISPLAY_WIDTH,
                 title, TEXT_ALIGN_CENTER);

    /* Separator line */
    u8g2_DrawHLine(&m1_u8g2, 0, 10, disp_w);

    /* Menu items */
    u8g2_SetFont(&m1_u8g2, m1_menu_font());
    const uint8_t text_ofs = m1_menu_text_baseline(item_h,
        u8g2_GetAscent(&m1_u8g2), u8g2_GetDescent(&m1_u8g2));
    const uint8_t label_w = (uint8_t)(text_w - 6U);
    scene_menu_text_scroll_prepare(labels, count, sel, label_w);
    for (uint8_t i = 0; i < visible && (scroll + i) < count; i++)
    {
        uint8_t idx = scroll + i;
        uint8_t y = M1_MENU_AREA_TOP + i * item_h;
        const char *label = labels[idx];

        if (idx == sel)
        {
            /* Highlight selected item — rounded corners, leave room for scrollbar */
            u8g2_DrawRBox(&m1_u8g2, M1_MENU_HIGHLIGHT_X, y, text_w, item_h, 2);
            u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
            if (s_menu_text_scroll.active)
            {
                size_t hidden = text_scroll_hidden(label, label_w,
                                                   scene_menu_text_width, &m1_u8g2);
                label += text_scroll_offset(s_menu_text_scroll.counter, hidden,
                                            text_scroll_marquee());
            }
        }

        u8g2_SetClipWindow(&m1_u8g2, M1_MENU_HIGHLIGHT_X, y,
                           M1_MENU_HIGHLIGHT_X + text_w, y + item_h);
        u8g2_DrawStr(&m1_u8g2, 4, y + text_ofs, label);
        u8g2_SetMaxClipWindow(&m1_u8g2);
        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    }

    /* Scrollbar — proportional position indicator on the right edge */
    if (count > 0)
    {
        uint8_t sb_area_h   = visible * item_h;
        uint8_t sb_handle_h = sb_area_h / count;
        if (sb_handle_h < 6)
            sb_handle_h = 6;
        uint8_t sb_travel_h = (sb_area_h > sb_handle_h) ? (sb_area_h - sb_handle_h) : 0;
        uint8_t sb_handle_y = M1_MENU_AREA_TOP;
        if (count > 1)
            sb_handle_y += (uint8_t)((uint16_t)sb_travel_h * sel / (count - 1));

        /* Track — single centerline pixel */
        u8g2_DrawVLine(&m1_u8g2, scrollbar_x + M1_MENU_SCROLLBAR_W / 2,
                       M1_MENU_AREA_TOP, sb_area_h);
        /* Handle — filled rounded rectangle */
        u8g2_DrawRBox(&m1_u8g2, scrollbar_x, sb_handle_y,
                      M1_MENU_SCROLLBAR_W, sb_handle_h, 1);
    }

}

void m1_scene_draw_menu(const char *title,
                        const char *const *labels,
                        uint8_t count,
                        uint8_t sel,
                        uint8_t scroll,
                        uint8_t visible)
{
    m1_menu_text_scroll_begin();
    m1_u8g2_firstpage();
    scene_draw_menu_content(title, labels, count, sel, scroll, visible);
    m1_u8g2_nextpage();
}

void m1_scene_draw_menu_with_bar(const char *title,
                                 const char *const *labels,
                                 uint8_t count,
                                 uint8_t sel,
                                 uint8_t scroll,
                                 uint8_t visible,
                                 const uint8_t *left_icon,
                                 const char *left_text,
                                 const uint8_t *center_icon,
                                 const char *center_text,
                                 const uint8_t *right_icon,
                                 const char *right_text)
{
    m1_menu_text_scroll_begin();
    m1_u8g2_firstpage();
    scene_draw_menu_content(title, labels, count, sel, scroll, visible);
    m1_button_bar_draw(left_icon, left_text, center_icon, center_text,
                       right_icon, right_text);
    m1_u8g2_nextpage();
}

/*============================================================================*/
/* Generic menu event handler                                                 */
/*============================================================================*/

bool m1_scene_menu_event(M1SceneApp *app,
                         M1SceneEvent event,
                         uint8_t *sel,
                         uint8_t *scroll,
                         uint8_t count,
                         uint8_t visible,
                         const uint8_t *targets)
{
    switch (event)
    {
        case M1SceneEventBack:
            m1_scene_pop(app);
            return true;

        case M1SceneEventUp:
            *sel = (*sel > 0) ? *sel - 1 : count - 1;
            /* Adjust scroll window */
            if (*sel < *scroll)
                *scroll = *sel;
            else if (*sel >= *scroll + visible)
                *scroll = *sel - visible + 1;
            app->need_redraw = true;
            return true;

        case M1SceneEventDown:
            *sel = (*sel + 1) % count;
            /* Adjust scroll window */
            if (*sel >= *scroll + visible)
                *scroll = *sel - visible + 1;
            /* Handle wrap-around */
            if (*sel == 0)
                *scroll = 0;
            app->need_redraw = true;
            return true;

        case M1SceneEventOk:
            if (targets && targets[*sel] < app->scene_count)
                m1_scene_push(app, targets[*sel]);
            return true;

        default:
            break;
    }
    return false;
}
