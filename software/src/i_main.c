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
//	Main program, simply calls D_DoomMain high level loop.
//

#include "config.h"

#include <stdlib.h>
#include <stdio.h>

#if !LIB_PICO_STDLIB
#include "SDL.h"
#else
#include "pico/stdlib.h"
#include "pico/stdio_uart.h"
#include "hardware/gpio.h"
#include "hardware/uart.h"
#include "pico/sem.h"
#include "pico/multicore.h"
#if PICO_ON_DEVICE
#include "hardware/vreg.h"
//dahai SDK 2.x 的 pico/stdlib.h 不再自動包含 hardware/clocks.h，
// 底下的 set_sys_clock_khz() 需要它。
#include "hardware/clocks.h"
#endif
#endif
#if USE_PICO_NET
#include "piconet.h"
#endif
#include "doomtype.h"
#include "i_system.h"
#include "m_argv.h"

void D_DoomMain (void);

#if PICO_ON_DEVICE
#include "pico/binary_info.h"
//dahai
bi_decl(bi_3pins_with_names(PICO_AUDIO_I2S_DATA_PIN, "I2S DIN", PICO_AUDIO_I2S_CLOCK_PIN_BASE, "I2S BCK", PICO_AUDIO_I2S_CLOCK_PIN_BASE+1, "I2S LRCK"));
#endif

static void sync_uart_baud(uint baud)
{
#if PICO_ON_DEVICE && LIB_PICO_STDIO && !NO_USE_UART
    stdio_uart_init_full(uart_default, baud, PICO_DEFAULT_UART_TX_PIN, PICO_DEFAULT_UART_RX_PIN);
    uart_set_baudrate(uart_default, baud);
#else
    (void)baud;
#endif
}

int main(int argc, char **argv)
{
#if !NO_USE_ARGS
    myargc = argc;
    myargv = argv;
#endif
#if PICO_ON_DEVICE
    sleep_ms(500);
    vreg_set_voltage(VREG_VOLTAGE_DEFAULT);
    set_sys_clock_khz(125000, true);
#ifdef PICO_SMPS_MODE_PIN
    gpio_init(PICO_SMPS_MODE_PIN);
    gpio_set_dir(PICO_SMPS_MODE_PIN, GPIO_OUT);
    gpio_put(PICO_SMPS_MODE_PIN, 1);
#endif
#endif
#if LIB_PICO_STDIO
    stdio_init_all();
    sync_uart_baud(115200);
#endif
#if PICO_BUILD
    I_Init();
    sync_uart_baud(115200);
#endif
#if USE_PICO_NET
    piconet_init();
#endif

    if (M_ParmExists("-version") || M_ParmExists("--version")) {
        puts(PACKAGE_STRING);
        exit(0);
    }

#if !NO_USE_ARGS
    M_FindResponseFile();
#endif

#ifdef SDL_HINT_NO_SIGNAL_HANDLERS
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
#endif

    D_DoomMain ();

    return 0;
}
