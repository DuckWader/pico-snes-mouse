/**
 * @file main_test.c
 * @brief Pico SNES Mouse - Interactive Test Firmware
 * 
 * Тестовая прошивка для проверки работы с SNES через COM порт.
 * USB Host отключен - используется только USB CDC для команд.
 * 
 * Подключитесь к COM порту (115200 baud) и отправляйте команды:
 *   L - нажать левую кнопку
 *   l - отпустить левую кнопку
 *   R - нажать правую кнопку
 *   r - отпустить правую кнопку
 *   M - нажать среднюю кнопку (переключает скорость)
 *   m - отпустить среднюю кнопку
 *   
 *   w - движение вверх (Y-)
 *   s - движение вниз (Y+)
 *   a - движение влево (X-)
 *   d - движение вправо (X+)
 *   W/S/A/D - большое движение (50 пикселей)
 *   
 *   0 - сбросить всё (отпустить кнопки, обнулить движение)
 *   ? - показать текущее состояние и статистику
 *   h - показать справку
 */

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "ws2812_status.h"

// Pin definitions (passed via CMake compile definitions)
// If not defined, use defaults
#ifndef SNES_DATA_PIN
#define SNES_DATA_PIN   8
#endif
#ifndef SNES_LATCH_PIN
#define SNES_LATCH_PIN  9
#endif
#ifndef SNES_CLOCK_PIN
#define SNES_CLOCK_PIN  10
#endif

// =============================================================================
// STATE
// =============================================================================

// Adapter mode
typedef enum {
    TEST_MODE_MOUSE,
    TEST_MODE_GAMEPAD
} test_mode_t;

static volatile test_mode_t g_mode = TEST_MODE_MOUSE;

// Эмулируемое состояние мыши
static volatile bool g_left_btn = false;
static volatile bool g_right_btn = false;
static volatile bool g_middle_btn = false;
static volatile int32_t g_dx = 0;
static volatile int32_t g_dy = 0;
static volatile uint8_t g_speed = 0;  // 0=slow, 1=medium, 2=fast - start with SLOW

// Scroll wheel
static volatile int8_t g_wheel = 0;  // +up, -down

// Gamepad buttons (for gamepad mode)
static volatile bool g_btn_a = false;
static volatile bool g_btn_b = false;
static volatile bool g_btn_x = false;
static volatile bool g_btn_y = false;
static volatile bool g_btn_start = false;
static volatile bool g_btn_select = false;
static volatile bool g_btn_l = false;
static volatile bool g_btn_r = false;
static volatile bool g_dpad_up = false;
static volatile bool g_dpad_down = false;
static volatile bool g_dpad_left = false;
static volatile bool g_dpad_right = false;

// SNES shift register (32 bits for mouse, 16 for gamepad)
static volatile uint32_t g_shift_reg = 0xFFFFFFFF;
static volatile uint8_t g_bit_index = 0;
static volatile uint8_t g_bits_to_send = 32;  // 32 for mouse, 16 for gamepad

// Statistics
static volatile uint32_t g_latch_count = 0;
static volatile uint32_t g_clock_count = 0;
static volatile uint32_t g_frame_count = 0;
static volatile uint32_t g_clocks_this_frame = 0;
static volatile uint32_t g_last_clocks_per_frame = 0;

// LATCH state tracking
static volatile bool g_latch_high = false;
static volatile uint32_t g_clocks_while_latch_high = 0;

// Mode switch timing
static volatile uint32_t g_middle_press_start = 0;
static volatile bool g_middle_held_for_switch = false;
#define MODE_SWITCH_TIME_MS 3000

// =============================================================================
// SNES MOUSE PACKET BUILDING (Correct format!)
// =============================================================================
// 
// Byte 0: Always 0x00
// Byte 1: [RBtn][LBtn][Sens1][Sens0][0][0][0][1]  <- Signature = 0001!
//         Bit 7: Right button (1=pressed)
//         Bit 6: Left button (1=pressed)  
//         Bits 5-4: Sensitivity (0=low, 1=medium, 2=high)
//         Bits 3-0: Signature = 0001
// Byte 2: [Dir][magnitude 6:0] - Y movement (Dir: 1=up, 0=down)
// Byte 3: [Dir][magnitude 6:0] - X movement (Dir: 1=left, 0=right)
//
// IMPORTANT: Buttons are ACTIVE HIGH (1=pressed), NOT active low!

static inline uint8_t encode_y_movement(int32_t value) {
    // Y: positive = down, negative = up
    // Dir bit: 1 = up (negative), 0 = down (positive)
    if (value == 0) {
        return 0x00;
    } else if (value < 0) {
        // Moving UP - set direction bit
        int32_t mag = -value;
        if (mag > 127) mag = 127;
        return (uint8_t)(0x80 | (mag & 0x7F));
    } else {
        // Moving DOWN - clear direction bit
        int32_t mag = value;
        if (mag > 127) mag = 127;
        return (uint8_t)(mag & 0x7F);
    }
}

static inline uint8_t encode_x_movement(int32_t value) {
    // X: positive = right, negative = left
    // Dir bit: 1 = left (negative), 0 = right (positive)
    if (value == 0) {
        return 0x00;
    } else if (value < 0) {
        // Moving LEFT - set direction bit
        int32_t mag = -value;
        if (mag > 127) mag = 127;
        return (uint8_t)(0x80 | (mag & 0x7F));
    } else {
        // Moving RIGHT - clear direction bit
        int32_t mag = value;
        if (mag > 127) mag = 127;
        return (uint8_t)(mag & 0x7F);
    }
}

static uint32_t build_mouse_packet(void) {
    // Byte 0: Always 0x00
    uint8_t byte0 = 0x00;
    
    // Byte 1: Buttons + Sensitivity + Signature
    // Bits 3-0: Signature = 0001 (REQUIRED!)
    // Bits 5-4: Sensitivity
    // Bit 6: Left button (1=pressed) - ACTIVE HIGH!
    // Bit 7: Right button (1=pressed) - ACTIVE HIGH!
    uint8_t byte1 = 0x01;  // Signature = 0001
    byte1 |= ((g_speed & 0x03) << 4);  // Sensitivity in bits 5-4
    if (g_left_btn)  byte1 |= 0x40;    // Bit 6 = Left (1=pressed)
    if (g_right_btn) byte1 |= 0x80;    // Bit 7 = Right (1=pressed)
    
    // Byte 2: Y movement
    uint8_t byte2 = encode_y_movement(g_dy);
    
    // Byte 3: X movement  
    uint8_t byte3 = encode_x_movement(g_dx);
    
    // Pack into 32-bit for MSB-first transmission
    // bit31 = Byte0 bit7 (first bit on DATA line)
    // bit0  = Byte3 bit0 (last bit on DATA line)
    uint32_t packet = 
        ((uint32_t)byte0 << 24) |
        ((uint32_t)byte1 << 16) |
        ((uint32_t)byte2 <<  8) |
        ((uint32_t)byte3 <<  0);
    
    return packet;
}

/**
 * @brief Build SNES Gamepad 16-bit packet
 * 
 * Format (active LOW - 0=pressed):
 * Bit 0: B, Bit 1: Y, Bit 2: Select, Bit 3: Start
 * Bit 4: Up, Bit 5: Down, Bit 6: Left, Bit 7: Right
 * Bit 8: A, Bit 9: X, Bit 10: L, Bit 11: R
 * Bits 12-15: 1111 (unused)
 */
static uint16_t build_gamepad_packet(void) {
    uint16_t packet = 0xFFFF;  // All released (active LOW)
    
    if (g_btn_b)      packet &= ~(1 << 0);
    if (g_btn_y)      packet &= ~(1 << 1);
    if (g_btn_select) packet &= ~(1 << 2);
    if (g_btn_start)  packet &= ~(1 << 3);
    if (g_dpad_up)    packet &= ~(1 << 4);
    if (g_dpad_down)  packet &= ~(1 << 5);
    if (g_dpad_left)  packet &= ~(1 << 6);
    if (g_dpad_right) packet &= ~(1 << 7);
    if (g_btn_a)      packet &= ~(1 << 8);
    if (g_btn_x)      packet &= ~(1 << 9);
    if (g_btn_l)      packet &= ~(1 << 10);
    if (g_btn_r)      packet &= ~(1 << 11);
    
    return packet;
}

// =============================================================================
// GPIO HANDLING
// =============================================================================

// Invert DATA if needed (e.g. level shifter inverts signal)
#ifndef SNES_DATA_INVERT
#define SNES_DATA_INVERT 1  // Enable for testing
#endif

static inline void set_data_bit(bool bit) {
    #if SNES_DATA_INVERT
    bit = !bit;
    #endif
    gpio_put(SNES_DATA_PIN, bit);
}

static void gpio_irq_handler(uint gpio, uint32_t events) {
    if (gpio == SNES_LATCH_PIN) {
        // LATCH handling - both edges
        if (events & GPIO_IRQ_EDGE_RISE) {
            // LATCH rising: prepare packet
            g_latch_high = true;
            g_latch_count++;
            
            // Save previous frame stats
            if (g_clocks_this_frame > 0) {
                g_last_clocks_per_frame = g_clocks_this_frame;
            }
            g_clocks_this_frame = 0;
            g_bit_index = 0;
            
            // Build packet based on mode
            if (g_mode == TEST_MODE_MOUSE) {
                g_shift_reg = build_mouse_packet();
                g_bits_to_send = 32;
            } else {
                uint16_t packet = build_gamepad_packet();
                // Gamepad uses ACTIVE LOW logic (0=pressed, 1=released)
                // But SNES_DATA_INVERT inverts the line, so we need to compensate
                #if SNES_DATA_INVERT
                packet = ~packet;  // Pre-invert so double inversion gives correct result
                #endif
                g_shift_reg = (uint32_t)packet;
                g_bits_to_send = 16;
            }
            
            // Clear movement after consumption
            g_dx = 0;
            g_dy = 0;
            g_wheel = 0;
            
            // Do NOT output first bit yet - wait for LATCH falling
        }
        
        if (events & GPIO_IRQ_EDGE_FALL) {
            // LATCH falling: output first bit now
            g_latch_high = false;
            
            if (g_mode == TEST_MODE_MOUSE) {
                // Mouse mode: MSB first (bit31)
                set_data_bit((g_shift_reg >> 31) & 0x01);
            } else {
                // Gamepad mode: LSB first (bit0)
                set_data_bit(g_shift_reg & 0x01);
            }
        }
    }
    
    if (gpio == SNES_CLOCK_PIN && (events & GPIO_IRQ_EDGE_RISE)) {
        // CLOCK rising edge - we update DATA here, SNES samples on falling
        g_clock_count++;
        g_clocks_this_frame++;
        
        // If LATCH is still HIGH (mouse mode only: sensitivity cycle)
        if (g_latch_high && g_mode == TEST_MODE_MOUSE) {
            g_clocks_while_latch_high++;
            g_speed = (g_speed + 1) % 3;
            ws2812_set_speed_color(g_speed);
            return;
        }
        
        // Normal: advance to next bit
        g_bit_index++;
        
        if (g_mode == TEST_MODE_MOUSE) {
            // Mouse mode: 32 bits, MSB first
            if (g_bit_index < 32) {
                set_data_bit((g_shift_reg >> (31 - g_bit_index)) & 0x01);
            } else if (g_bit_index == 32) {
                g_frame_count++;
                set_data_bit(1);  // Idle high
            } else {
                set_data_bit(1);
            }
        } else {
            // Gamepad mode: 16 bits, LSB first
            if (g_bit_index < 16) {
                set_data_bit((g_shift_reg >> g_bit_index) & 0x01);
            } else if (g_bit_index == 16) {
                g_frame_count++;
                set_data_bit(1);  // Idle high
            } else {
                set_data_bit(1);
            }
        }
    }
}

// =============================================================================
// COMMAND PROCESSING
// =============================================================================

static void print_help(void) {
    printf("\n");
    printf("=== SNES Adapter Test Commands ===\n");
    printf("\n");
    printf("MODE: %s\n", g_mode == TEST_MODE_MOUSE ? "MOUSE (32-bit)" : "GAMEPAD (16-bit)");
    printf("  G - Switch to GAMEPAD mode\n");
    printf("  P - Switch to MOUSE mode\n");
    printf("\n");
    printf("=== MOUSE MODE ===\n");
    printf("BUTTONS:\n");
    printf("  L/l - Left button press/release\n");
    printf("  R/r - Right button press/release\n");
    printf("  M/m - Middle button press/release (changes speed)\n");
    printf("\n");
    printf("SCROLL WHEEL:\n");
    printf("  n - Scroll up\n");
    printf("  , - Scroll down (comma key)\n");
    printf("\n");
    printf("MOVEMENT (10 pixels):\n");
    printf("  w - Up      s - Down\n");
    printf("  a - Left    d - Right\n");
    printf("\n");
    printf("MOVEMENT (50 pixels):\n");
    printf("  W - Up      S - Down\n");
    printf("  A - Left    D - Right\n");
    printf("\n");
    printf("SPEED:\n");
    printf("  1/2/3 - Set speed (slow/medium/fast)\n");
    printf("\n");
    printf("=== GAMEPAD MODE ===\n");
    printf("D-PAD: w/a/s/d or W/A/S/D\n");
    printf("BUTTONS:\n");
    printf("  L/l - A button press/release\n");
    printf("  R/r - B button press/release\n");
    printf("  n   - X button (scroll up)\n");
    printf("  ,   - Y button (scroll down)\n");
    printf("  M/m - Start button press/release\n");
    printf("  E/e - Select press/release\n");
    printf("  [/] - L/R shoulder buttons\n");
    printf("\n");
    printf("=== COMMON ===\n");
    printf("  0 - Reset all\n");
    printf("  ? - Show status\n");
    printf("  h - This help\n");
    printf("\n");
}

static void print_status(void) {
    printf("\n");
    printf("=== Status ===\n");
    printf("MODE: %s\n", g_mode == TEST_MODE_MOUSE ? "MOUSE (32-bit)" : "GAMEPAD (16-bit)");
    printf("\n");
    
    if (g_mode == TEST_MODE_MOUSE) {
        printf("=== Mouse State ===\n");
        printf("Buttons: L=%d R=%d M=%d\n", g_left_btn, g_right_btn, g_middle_btn);
        printf("Movement: dX=%ld dY=%ld\n", g_dx, g_dy);
        printf("Wheel: %d\n", g_wheel);
        printf("Speed: %d (%s)\n", g_speed, 
               g_speed == 0 ? "slow" : g_speed == 1 ? "medium" : "fast");
        printf("\n");
        
        // Build and show current packet (MSB-first format)
        uint32_t packet = build_mouse_packet();
        uint8_t byte0 = (packet >> 24) & 0xFF;
        uint8_t byte1 = (packet >> 16) & 0xFF;
        uint8_t byte2 = (packet >>  8) & 0xFF;
        uint8_t byte3 = (packet >>  0) & 0xFF;
        
        printf("=== SNES Mouse Packet ===\n");
        printf("Bytes: 0x%02X 0x%02X 0x%02X 0x%02X\n", byte0, byte1, byte2, byte3);
        printf("Byte 1: R=%d L=%d Speed=%d Sig=%d%d%d%d\n",
               (byte1>>7)&1, (byte1>>6)&1, (byte1>>4)&3,
               (byte1>>3)&1, (byte1>>2)&1, (byte1>>1)&1, (byte1>>0)&1);
        printf("Byte 2: Y dir=%s mag=%d\n", 
               ((byte2>>7)&1) ? "UP" : "DOWN", byte2 & 0x7F);
        printf("Byte 3: X dir=%s mag=%d\n", 
               ((byte3>>7)&1) ? "LEFT" : "RIGHT", byte3 & 0x7F);
    } else {
        printf("=== Gamepad State ===\n");
        printf("D-Pad: U=%d D=%d L=%d R=%d\n", 
               g_dpad_up, g_dpad_down, g_dpad_left, g_dpad_right);
        printf("Buttons: A=%d B=%d X=%d Y=%d\n", 
               g_btn_a, g_btn_b, g_btn_x, g_btn_y);
        printf("Special: Start=%d Select=%d L=%d R=%d\n",
               g_btn_start, g_btn_select, g_btn_l, g_btn_r);
        printf("\n");
        
        // Build and show gamepad packet
        uint16_t packet = build_gamepad_packet();
        printf("=== SNES Gamepad Packet ===\n");
        printf("16-bit (LSB first): 0x%04X\n", packet);
        printf("Bits: B=%d Y=%d Sel=%d Sta=%d U=%d D=%d L=%d R=%d A=%d X=%d L=%d R=%d\n",
               (packet>>0)&1, (packet>>1)&1, (packet>>2)&1, (packet>>3)&1,
               (packet>>4)&1, (packet>>5)&1, (packet>>6)&1, (packet>>7)&1,
               (packet>>8)&1, (packet>>9)&1, (packet>>10)&1, (packet>>11)&1);
        printf("(0 = pressed, 1 = released)\n");
    }
    
    printf("\n");
    printf("=== SNES Stats ===\n");
    printf("  LATCH count: %lu\n", g_latch_count);
    printf("  CLOCK count: %lu\n", g_clock_count);
    printf("  Frames: %lu\n", g_frame_count);
    if (g_mode == TEST_MODE_MOUSE) {
        printf("  Clocks while LATCH HIGH: %lu (sensitivity cycles)\n", g_clocks_while_latch_high);
    }
    printf("  Clocks/frame: %lu", g_last_clocks_per_frame);
    if (g_last_clocks_per_frame == 16) {
        printf(" [16-bit GAMEPAD]");
    } else if (g_last_clocks_per_frame >= 31 && g_last_clocks_per_frame <= 33) {
        printf(" [32-bit MOUSE]");
    }
    printf("\n");
    printf("\n");
    printf("=== GPIO pins ===\n");
    printf("  DATA (out):  GPIO%d = %d\n", SNES_DATA_PIN, gpio_get(SNES_DATA_PIN));
    printf("  LATCH (in):  GPIO%d = %d\n", SNES_LATCH_PIN, gpio_get(SNES_LATCH_PIN));
    printf("  CLOCK (in):  GPIO%d = %d\n", SNES_CLOCK_PIN, gpio_get(SNES_CLOCK_PIN));
    printf("\n");
}

static void process_command(char cmd) {
    switch (cmd) {
        // =====================================================================
        // MODE SWITCHING
        // =====================================================================
        case 'G':
            g_mode = TEST_MODE_GAMEPAD;
            g_bits_to_send = 16;
            // Set LED to blink green for gamepad mode
            ws2812_set_status(LED_STATUS_GAMEPAD);
            printf("Switched to GAMEPAD mode (16-bit)\n");
            break;
        case 'P':
            g_mode = TEST_MODE_MOUSE;
            g_bits_to_send = 32;
            g_speed = 0;  // Reset to SLOW
            ws2812_set_speed_color(g_speed);  // Green for slow
            printf("Switched to MOUSE mode (32-bit), speed=SLOW\n");
            break;
            
        // =====================================================================
        // BUTTONS (mode-dependent)
        // =====================================================================
        case 'L':
            if (g_mode == TEST_MODE_MOUSE) {
                g_left_btn = true;
                printf("Left button PRESSED\n");
            } else {
                g_btn_a = true;
                printf("A button PRESSED\n");
            }
            break;
        case 'l':
            if (g_mode == TEST_MODE_MOUSE) {
                g_left_btn = false;
                printf("Left button released\n");
            } else {
                g_btn_a = false;
                printf("A button released\n");
            }
            break;
        case 'R':
            if (g_mode == TEST_MODE_MOUSE) {
                g_right_btn = true;
                printf("Right button PRESSED\n");
            } else {
                g_btn_b = true;
                printf("B button PRESSED\n");
            }
            break;
        case 'r':
            if (g_mode == TEST_MODE_MOUSE) {
                g_right_btn = false;
                printf("Right button released\n");
            } else {
                g_btn_b = false;
                printf("B button released\n");
            }
            break;
        case 'M':
            if (g_mode == TEST_MODE_MOUSE) {
                g_middle_btn = true;
                g_speed = (g_speed + 1) % 3;
                ws2812_set_speed_color(g_speed);
                printf("Middle button PRESSED, speed=%d\n", g_speed);
            } else {
                g_btn_start = true;
                printf("Start button PRESSED\n");
            }
            break;
        case 'm':
            if (g_mode == TEST_MODE_MOUSE) {
                g_middle_btn = false;
                printf("Middle button released\n");
            } else {
                g_btn_start = false;
                printf("Start button released\n");
            }
            break;
            
        // =====================================================================
        // SCROLL WHEEL / X,Y BUTTONS
        // =====================================================================
        case 'n':
            if (g_mode == TEST_MODE_MOUSE) {
                g_wheel = 1;
                printf("Scroll UP\n");
            } else {
                g_btn_x = !g_btn_x;
                printf("X button %s\n", g_btn_x ? "PRESSED" : "released");
            }
            break;
        case ',':
            if (g_mode == TEST_MODE_MOUSE) {
                g_wheel = -1;
                printf("Scroll DOWN\n");
            } else {
                g_btn_y = !g_btn_y;
                printf("Y button %s\n", g_btn_y ? "PRESSED" : "released");
            }
            break;
            
        // =====================================================================
        // GAMEPAD-SPECIFIC BUTTONS
        // =====================================================================
        case 'E':
            g_btn_select = true;
            printf("Select button PRESSED\n");
            break;
        case 'e':
            g_btn_select = false;
            printf("Select button released\n");
            break;
        case '[':
            g_btn_l = !g_btn_l;
            printf("L shoulder %s\n", g_btn_l ? "PRESSED" : "released");
            break;
        case ']':
            g_btn_r = !g_btn_r;
            printf("R shoulder %s\n", g_btn_r ? "PRESSED" : "released");
            break;
            
        // =====================================================================
        // MOVEMENT / D-PAD
        // =====================================================================
        case 'w':
            if (g_mode == TEST_MODE_MOUSE) {
                g_dy -= 10;
                printf("Move UP 10 (dY=%ld)\n", g_dy);
            } else {
                g_dpad_up = true;
                g_dpad_down = false;
                printf("D-Pad UP\n");
            }
            break;
        case 's':
            if (g_mode == TEST_MODE_MOUSE) {
                g_dy += 10;
                printf("Move DOWN 10 (dY=%ld)\n", g_dy);
            } else {
                g_dpad_down = true;
                g_dpad_up = false;
                printf("D-Pad DOWN\n");
            }
            break;
        case 'a':
            if (g_mode == TEST_MODE_MOUSE) {
                g_dx -= 10;
                printf("Move LEFT 10 (dX=%ld)\n", g_dx);
            } else {
                g_dpad_left = true;
                g_dpad_right = false;
                printf("D-Pad LEFT\n");
            }
            break;
        case 'd':
            if (g_mode == TEST_MODE_MOUSE) {
                g_dx += 10;
                printf("Move RIGHT 10 (dX=%ld)\n", g_dx);
            } else {
                g_dpad_right = true;
                g_dpad_left = false;
                printf("D-Pad RIGHT\n");
            }
            break;
            
        // Large movement (mouse) / D-pad release (gamepad)
        case 'W':
            if (g_mode == TEST_MODE_MOUSE) {
                g_dy -= 50;
                printf("Move UP 50 (dY=%ld)\n", g_dy);
            } else {
                g_dpad_up = false;
                printf("D-Pad UP released\n");
            }
            break;
        case 'S':
            if (g_mode == TEST_MODE_MOUSE) {
                g_dy += 50;
                printf("Move DOWN 50 (dY=%ld)\n", g_dy);
            } else {
                g_dpad_down = false;
                printf("D-Pad DOWN released\n");
            }
            break;
        case 'A':
            if (g_mode == TEST_MODE_MOUSE) {
                g_dx -= 50;
                printf("Move LEFT 50 (dX=%ld)\n", g_dx);
            } else {
                g_dpad_left = false;
                printf("D-Pad LEFT released\n");
            }
            break;
        case 'D':
            if (g_mode == TEST_MODE_MOUSE) {
                g_dx += 50;
                printf("Move RIGHT 50 (dX=%ld)\n", g_dx);
            } else {
                g_dpad_right = false;
                printf("D-Pad RIGHT released\n");
            }
            break;
            
        // =====================================================================
        // SPEED (mouse mode only)
        // =====================================================================
        case '1':
            g_speed = 0;
            if (g_mode == TEST_MODE_MOUSE) ws2812_set_speed_color(g_speed);
            printf("Speed set to SLOW\n");
            break;
        case '2':
            g_speed = 1;
            if (g_mode == TEST_MODE_MOUSE) ws2812_set_speed_color(g_speed);
            printf("Speed set to MEDIUM\n");
            break;
        case '3':
            g_speed = 2;
            if (g_mode == TEST_MODE_MOUSE) ws2812_set_speed_color(g_speed);
            printf("Speed set to FAST\n");
            break;
            
        // =====================================================================
        // RESET
        // =====================================================================
        case '0':
            // Reset mouse state
            g_left_btn = false;
            g_right_btn = false;
            g_middle_btn = false;
            g_dx = 0;
            g_dy = 0;
            g_wheel = 0;
            // Reset gamepad state
            g_btn_a = false;
            g_btn_b = false;
            g_btn_x = false;
            g_btn_y = false;
            g_btn_start = false;
            g_btn_select = false;
            g_btn_l = false;
            g_btn_r = false;
            g_dpad_up = false;
            g_dpad_down = false;
            g_dpad_left = false;
            g_dpad_right = false;
            printf("All reset\n");
            break;
            
        // =====================================================================
        // STATUS / HELP
        // =====================================================================
        case '?':
            print_status();
            break;
            
        case 'h':
        case 'H':
            print_help();
            break;
            
        case '\n':
        case '\r':
            // Ignore newlines
            break;
            
        default:
            printf("Unknown command '%c'. Press 'h' for help.\n", cmd);
            break;
    }
}

// =============================================================================
// MAIN
// =============================================================================

int main(void) {
    // Initialize USB CDC
    stdio_init_all();
    
    // Wait for USB
    sleep_ms(2000);
    
    printf("\033[2J\033[H");  // Clear screen
    printf("=============================================\n");
    printf("  Pico SNES Mouse - INTERACTIVE TEST\n");
    printf("=============================================\n");
    printf("\n");
    printf("Pin configuration:\n");
    printf("  GPIO%d = DATA  -> SNES Pin 4\n", SNES_DATA_PIN);
    printf("  GPIO%d = LATCH <- SNES Pin 3\n", SNES_LATCH_PIN);
    printf("  GPIO%d = CLOCK <- SNES Pin 2\n", SNES_CLOCK_PIN);
    printf("\n");
    printf("Press 'h' for help, '?' for status\n");
    printf("\n");
    
    // Configure GPIO
    gpio_init(SNES_DATA_PIN);
    gpio_set_dir(SNES_DATA_PIN, GPIO_OUT);
    gpio_put(SNES_DATA_PIN, 1);  // Idle high
    
    gpio_init(SNES_LATCH_PIN);
    gpio_set_dir(SNES_LATCH_PIN, GPIO_IN);
    gpio_pull_down(SNES_LATCH_PIN);
    
    gpio_init(SNES_CLOCK_PIN);
    gpio_set_dir(SNES_CLOCK_PIN, GPIO_IN);
    gpio_pull_up(SNES_CLOCK_PIN);
    
    // Enable interrupts
    // LATCH: both edges (rising = prepare, falling = output first bit)
    // CLOCK: rising edge (we update DATA on rising, SNES samples on falling)
    gpio_set_irq_enabled_with_callback(SNES_LATCH_PIN, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true, &gpio_irq_handler);
    gpio_set_irq_enabled(SNES_CLOCK_PIN, GPIO_IRQ_EDGE_RISE, true);
    
    // Initialize WS2812 LED - start with green (SLOW speed)
    ws2812_init();
    g_speed = 0;  // SLOW
    ws2812_set_speed_color(g_speed);  // Green for slow
    
    printf("Ready! Waiting for commands...\n\n");
    
    // Main loop - read commands
    while (true) {
        int c = getchar_timeout_us(10000);  // 10ms timeout for faster LED updates
        if (c != PICO_ERROR_TIMEOUT && c != EOF) {
            process_command((char)c);
        }
        
        // Update LED animation (required for blinking modes)
        ws2812_update();
    }
    
    return 0;
}

