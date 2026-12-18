//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2005-2014 Simon Howard
// Copyright(C) 2021-2022 Graham Sanderson
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// DESCRIPTION:
//     SDL implementation of system-specific input interface.
//

#include <stdio.h>
#include <stdlib.h>
#include <doom/sounds.h>
#include <doom/s_sound.h>
#include "pico.h"
#include "doomkeys.h"
#include "doomtype.h"
#include "d_event.h"
#include "i_input.h"
#include "i_system.h"
#include "i_video.h"
#include "m_argv.h"
#include "m_config.h"
#include "hardware/uart.h"
#include "hardware/gpio.h"
#if USB_SUPPORT
#include "pico/binary_info.h"
#include "tusb.h"
#include "hardware/irq.h"
#endif

static const int scancode_translate_table[] = SCANCODE_TO_KEYS_ARRAY;

static const char shiftxform[] =
        {
                0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10,
                11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
                21, 22, 23, 24, 25, 26, 27, 28, 29, 30,
                31, ' ', '!', '"', '#', '$', '%', '&',
                '"',
                '(', ')', '*', '+',
                '<',
                '_',
                '>',
                '?',
                ')',
                '!',
                '@',
                '#',
                '$',
                '%',
                '^',
                '&',
                '*',
                '(',
                ':',
                ':',
                '<',
                '+',
                '>', '?', '@',
                'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N',
                'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z',
                '[',
                '!',
                ']',
                '"', '_',
                '\'',
                'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N',
                'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z',
                '{', '|', '}', '~', 127
        };

static boolean text_input_enabled = true;
static unsigned int mouse_button_state = 0;
int novert = 0;

#if !USE_VANILLA_KEYBOARD_MAPPING_ONLY
int vanilla_keyboard_mapping = true;
#endif

#if !NO_USE_MOUSE
float mouse_acceleration = 2.0;
int mouse_threshold = 10;
#endif

enum {
    SDL_SCANCODE_SPACE = 44,
    SDL_SCANCODE_LCTRL = 224,
    SDL_SCANCODE_LSHIFT = 225,
    SDL_SCANCODE_LALT = 226,
    SDL_SCANCODE_LGUI = 227,
    SDL_SCANCODE_RCTRL = 228,
    SDL_SCANCODE_RSHIFT = 229,
    SDL_SCANCODE_RALT = 230,
    SDL_SCANCODE_RGUI = 231,
    SDL_SCANCODE_RIGHT = 79,
    SDL_SCANCODE_LEFT = 80,
    SDL_SCANCODE_DOWN = 81,
    SDL_SCANCODE_UP = 82,
    SDL_SCANCODE_RETURN = 40,
    SDL_SCANCODE_GRAVE = 35,
    SDL_SCANCODE_TAB = 43,
    SDL_SCANCODE_KP_PLUS = 87,
    SDL_SCANCODE_ESCAPE = 41,
};

int TranslateKey(int scancode)
{
    switch (scancode)
    {
        case SDL_SCANCODE_LCTRL:
        case SDL_SCANCODE_RCTRL:
            return KEY_RCTRL;

        case SDL_SCANCODE_LSHIFT:
        case SDL_SCANCODE_RSHIFT:
            return KEY_RSHIFT;

        case SDL_SCANCODE_LALT:
            return KEY_LALT;

        case SDL_SCANCODE_RALT:
            return KEY_RALT;

        default:
            if (scancode >= 0 && scancode < arrlen(scancode_translate_table))
            {
                return scancode_translate_table[scancode];
            }
            else
            {
                return 0;
            }
    }
}

static int GetLocalizedKey(int scancode)
{
    if (vanilla_keyboard_mapping)
    {
        return TranslateKey(scancode);
    }
    else
    {
        assert(false);
        return 0;
    }
}

int GetTypedChar(int scancode, boolean shiftdown)
{
    if (!text_input_enabled)
    {
        return 0;
    }

    if (vanilla_keyboard_mapping)
    {
        int result = TranslateKey(scancode);

        if (shiftdown && result >= 0 && result < arrlen(shiftxform))
        {
            result = shiftxform[result];
        }

        return result;
    }
    else
    {
        assert(false);
        return 0;
    }
}

void I_StartTextInput(int x1, int y1, int x2, int y2)
{
    text_input_enabled = true;
}

void I_StopTextInput(void)
{
    text_input_enabled = false;
}

void I_BindInputVariables(void)
{
#if !NO_USE_MOUSE
    M_BindFloatVariable("mouse_acceleration",      &mouse_acceleration);
    M_BindIntVariable("mouse_threshold",           &mouse_threshold);
#endif
#if !USE_VANILLA_KEYBOARD_MAPPING_ONLY
    M_BindIntVariable("vanilla_keyboard_mapping",  &vanilla_keyboard_mapping);
#endif
    M_BindIntVariable("novert",                    &novert);
}

#if PICO_NO_HARDWARE
#include "pico/scanvideo.h"
#else
#define WITH_SHIFT 0x8000
#endif

static void pico_key_down(int scancode, int keysym, int modifiers) {
    event_t event;
    event.type = ev_keydown;
    event.data1 = TranslateKey(scancode);
    event.data2 = GetLocalizedKey(scancode);
    event.data3 = GetTypedChar(scancode, modifiers & WITH_SHIFT ? 1 : 0);

    if (at_exit_screen) {
        handle_exit_key_down(scancode, modifiers & WITH_SHIFT ? 1 : 0, exit_screen_kb_buffer_80, 80);
        return;
    }
    if (event.data1 != 0)
    {
        D_PostEvent(&event);
    }
}

static void pico_key_up(int scancode, int keysym, int modifiers) {
    event_t event;
    event.type = ev_keyup;
    event.data1 = TranslateKey(scancode);
    event.data2 = 0;
    event.data3 = 0;
    if (event.data1 != 0)
    {
        D_PostEvent(&event);
    }
}

#if PICO_NO_HARDWARE
static void pico_quit(void) {
    exit(0);
}
#endif

// Custom pinout: GPIO7 is reserved for PICO_AUDIO_I2S_DATA_PIN=7, MENU moved off GPIO26 to GPIO11
#define PIN_A     2
#define PIN_B     3
#define PIN_MAP   4
#define PIN_DN    5
#define PIN_RT    6
#define PIN_MENU  11
#define PIN_LT    8
#define PIN_UP    9

#define DEBOUNCE_SAMPLES 3

typedef struct {
    uint pin;
    const char *name;
    int stable_state;   // 1 = released, 0 = pressed
    int raw_prev;
    int same_count;
} button_state_t;

static button_state_t buttons[] = {
    { PIN_A,    "A",    1, 1, 0 },
    { PIN_B,    "B",    1, 1, 0 },
    { PIN_MAP,  "MAP",  1, 1, 0 },
    { PIN_MENU, "MENU", 1, 1, 0 },
    { PIN_UP,   "UP",   1, 1, 0 },
    { PIN_DN,   "DN",   1, 1, 0 },
    { PIN_LT,   "LT",   1, 1, 0 },
    { PIN_RT,   "RT",   1, 1, 0 },
};

static void send_button_event(uint pin, bool pressed) {
    switch (pin) {
        case PIN_A:
            if (pressed) {
                pico_key_down(SDL_SCANCODE_SPACE, 0, 0);
                pico_key_down(SDL_SCANCODE_LSHIFT, 0, 0);
                pico_key_down(SDL_SCANCODE_RETURN, 0, 0);
            } else {
                pico_key_up(SDL_SCANCODE_SPACE, 0, 0);
                pico_key_up(SDL_SCANCODE_LSHIFT, 0, 0);
                pico_key_up(SDL_SCANCODE_RETURN, 0, 0);
            }
            break;
        case PIN_B:
            if (pressed) pico_key_down(SDL_SCANCODE_RCTRL, 0, 0);
            else         pico_key_up(SDL_SCANCODE_RCTRL, 0, 0);
            break;
        case PIN_MAP:
            if (pressed) pico_key_down(SDL_SCANCODE_TAB, 0, 0);
            else         pico_key_up(SDL_SCANCODE_TAB, 0, 0);
            break;
        case PIN_MENU:
            if (pressed) {
                pico_key_down(SDL_SCANCODE_ESCAPE, 0, 0);
                pico_key_down(SDL_SCANCODE_RETURN, 0, 0);
            } else {
                pico_key_up(SDL_SCANCODE_ESCAPE, 0, 0);
                pico_key_up(SDL_SCANCODE_RETURN, 0, 0);
            }
            break;
        case PIN_UP:
            if (pressed) pico_key_down(SDL_SCANCODE_UP, 0, 0);
            else         pico_key_up(SDL_SCANCODE_UP, 0, 0);
            break;
        case PIN_DN:
            if (pressed) pico_key_down(SDL_SCANCODE_DOWN, 0, 0);
            else         pico_key_up(SDL_SCANCODE_DOWN, 0, 0);
            break;
        case PIN_LT:
            if (pressed) pico_key_down(SDL_SCANCODE_LEFT, 0, 0);
            else         pico_key_up(SDL_SCANCODE_LEFT, 0, 0);
            break;
        case PIN_RT:
            if (pressed) pico_key_down(SDL_SCANCODE_RIGHT, 0, 0);
            else         pico_key_up(SDL_SCANCODE_RIGHT, 0, 0);
            break;
        default:
            break;
    }
}

static void init_pullup_button(uint pin) {
    gpio_deinit(pin);
    gpio_init(pin);
    gpio_pull_up(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_set_input_hysteresis_enabled(pin, true);
}

void magc_key_init(void) {
    for (size_t i = 0; i < count_of(buttons); i++) {
        init_pullup_button(buttons[i].pin);
    }
    gpio_deinit(27);
}

void magc_key_scan(void) {
    for (size_t i = 0; i < count_of(buttons); i++) {
        button_state_t *btn = &buttons[i];
        int raw = (gpio_get(btn->pin) == 0) ? 0 : 1;

        if (raw == btn->raw_prev) {
            if (btn->same_count < DEBOUNCE_SAMPLES) {
                btn->same_count++;
            }
        } else {
            btn->raw_prev = raw;
            btn->same_count = 1;
        }

        if (btn->same_count >= DEBOUNCE_SAMPLES && raw != btn->stable_state) {
            btn->stable_state = raw;
            bool pressed = (raw == 0);
            printf("KEY %s (GPIO%u): %s\n", btn->name, btn->pin, pressed ? "DOWN" : "UP");
            send_button_event(btn->pin, pressed);
        }
    }
}

void I_InputInit(void) {
#if PICO_NO_HARDWARE
    platform_key_down = pico_key_down;
    platform_key_up = pico_key_up;
    platform_quit = pico_quit;
#elif USB_SUPPORT
    tusb_init();
    irq_set_priority(USBCTRL_IRQ, 0xc0);
#endif
    magc_key_init();
}

void I_GetEvent() {
#if USB_SUPPORT
    tuh_task();
#endif
    magc_key_scan();

    return I_GetEventTimeout(50);
}

void I_GetEventTimeout(int key_timeout) {
    (void)key_timeout;
}

#if USB_SUPPORT

#define MAX_REPORT  4
#define debug_printf(fmt,...) ((void)0)

static struct
{
    uint8_t report_count;
    tuh_hid_report_info_t report_info[MAX_REPORT];
}hid_info[CFG_TUH_HID];

static void process_kbd_report(hid_keyboard_report_t const *report);
static void process_mouse_report(hid_mouse_report_t const * report);
static void process_generic_report(uint8_t dev_addr, uint8_t instance, uint8_t const* report, uint16_t len);

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const* desc_report, uint16_t desc_len)
{
    debug_printf("HID device address = %d, instance = %d is mounted\r\n", dev_addr, instance);

    const char* protocol_str[] = { "None", "Keyboard", "Mouse" };
    uint8_t const itf_protocol = tuh_hid_interface_protocol(dev_addr, instance);
    debug_printf("HID Interface Protocol = %s\r\n", protocol_str[itf_protocol]);

    if ( itf_protocol == HID_ITF_PROTOCOL_NONE )
    {
        hid_info[instance].report_count = tuh_hid_parse_report_descriptor(hid_info[instance].report_info, MAX_REPORT, desc_report, desc_len);
        debug_printf("HID has %u reports \r\n", hid_info[instance].report_count);
    }

    if ( !tuh_hid_receive_report(dev_addr, instance) )
    {
        debug_printf("Error: cannot request to receive report\r\n");
    }
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance)
{
    debug_printf("HID device address = %d, instance = %d is unmounted\r\n", dev_addr, instance);
    printf("USB: device %d disconnected\n", dev_addr);
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, uint8_t const* report, uint16_t len)
{
    uint8_t const itf_protocol = tuh_hid_interface_protocol(dev_addr, instance);

    switch (itf_protocol)
    {
        case HID_ITF_PROTOCOL_KEYBOARD:
            TU_LOG2("HID receive boot keyboard report\r\n");
            process_kbd_report( (hid_keyboard_report_t const*) report );
            break;

#if !NO_USE_MOUSE
        case HID_ITF_PROTOCOL_MOUSE:
            TU_LOG2("HID receive boot mouse report\r\n");
            process_mouse_report( (hid_mouse_report_t const*) report );
            break;
#endif

        default:
            process_generic_report(dev_addr, instance, report, len);
            break;
    }

    if ( !tuh_hid_receive_report(dev_addr, instance) )
    {
        debug_printf("Error: cannot request to receive report\r\n");
    }
}

static inline bool find_key_in_report(hid_keyboard_report_t const *report, uint8_t keycode)
{
    for(uint8_t i=0; i<6; i++)
    {
        if (report->keycode[i] == keycode)  return true;
    }

    return false;
}

static void check_mod(int mod, int prev_mod, int mask, int scancode) {
    if ((mod^prev_mod)&mask) {
        if (mod & mask)
            pico_key_down(scancode, 0, 0);
        else
            pico_key_up(scancode, 0, 0);
    }
}

static void process_kbd_report(hid_keyboard_report_t const *report)
{
    static hid_keyboard_report_t prev_report = { 0, 0, {0} };

    for(uint8_t i=0; i<6; i++)
    {
        if ( report->keycode[i] )
        {
            if ( find_key_in_report(&prev_report, report->keycode[i]) )
            {
            }else
            {
                bool const is_shift = report->modifier & (KEYBOARD_MODIFIER_LEFTSHIFT | KEYBOARD_MODIFIER_RIGHTSHIFT);
                pico_key_down(report->keycode[i], 0, is_shift ? WITH_SHIFT : 0);
            }
        }
        if (prev_report.keycode[i]) {
            if (!find_key_in_report(report, prev_report.keycode[i]))
            {
                bool const is_shift = report->modifier & (KEYBOARD_MODIFIER_LEFTSHIFT | KEYBOARD_MODIFIER_RIGHTSHIFT);
                pico_key_up(prev_report.keycode[i], 0, is_shift ? WITH_SHIFT : 0);
            }
        }
    }
    static const uint8_t mods[] = {
            KEYBOARD_MODIFIER_LEFTCTRL, SDL_SCANCODE_LCTRL,
            KEYBOARD_MODIFIER_RIGHTCTRL, SDL_SCANCODE_RCTRL,
            KEYBOARD_MODIFIER_LEFTALT, SDL_SCANCODE_LALT,
            KEYBOARD_MODIFIER_RIGHTALT, SDL_SCANCODE_RALT,
            KEYBOARD_MODIFIER_LEFTSHIFT, SDL_SCANCODE_LSHIFT,
            KEYBOARD_MODIFIER_RIGHTSHIFT, SDL_SCANCODE_RSHIFT,
    };
    for(int i=0;i<count_of(mods); i+= 2) {
        check_mod(report->modifier, prev_report.modifier, mods[i], mods[i+1]);
    }
    prev_report = *report;
}

#if !NO_USE_MOUSE
static void process_mouse_report(hid_mouse_report_t const * report)
{
    static hid_mouse_report_t prev_report = { 0 };

    uint8_t button_changed_mask = report->buttons ^ prev_report.buttons;
    if ( button_changed_mask & report->buttons)
    {
        debug_printf(" %c%c%c ",
                     report->buttons & MOUSE_BUTTON_LEFT   ? 'L' : '-',
                     report->buttons & MOUSE_BUTTON_MIDDLE ? 'M' : '-',
                     report->buttons & MOUSE_BUTTON_RIGHT  ? 'R' : '-');
    }
}
#endif

static void process_generic_report(uint8_t dev_addr, uint8_t instance, uint8_t const* report, uint16_t len)
{
    (void) dev_addr;

    uint8_t const rpt_count = hid_info[instance].report_count;
    tuh_hid_report_info_t* rpt_info_arr = hid_info[instance].report_info;
    tuh_hid_report_info_t* rpt_info = NULL;

    if ( rpt_count == 1 && rpt_info_arr[0].report_id == 0)
    {
        rpt_info = &rpt_info_arr[0];
    }else
    {
        uint8_t const rpt_id = report[0];

        for(uint8_t i=0; i<rpt_count; i++)
        {
            if (rpt_id == rpt_info_arr[i].report_id )
            {
                rpt_info = &rpt_info_arr[i];
                break;
            }
        }

        report++;
        len--;
    }

    if (!rpt_info)
    {
        debug_printf("Couldn't find the report info for this report !\r\n");
        return;
    }

    if ( rpt_info->usage_page == HID_USAGE_PAGE_DESKTOP )
    {
        switch (rpt_info->usage)
        {
            case HID_USAGE_DESKTOP_KEYBOARD:
                TU_LOG1("HID receive keyboard report\r\n");
                process_kbd_report( (hid_keyboard_report_t const*) report );
                break;

#if !NO_USE_MOUSE
            case HID_USAGE_DESKTOP_MOUSE:
                TU_LOG1("HID receive mouse report\r\n");
                process_mouse_report( (hid_mouse_report_t const*) report );
                break;
#endif

            default: break;
        }
    }
}

#endif
