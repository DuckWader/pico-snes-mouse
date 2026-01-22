/**
 * @file snes_gamepad.c
 * @brief SNES Gamepad emulation implementation
 * 
 * This implementation uses GPIO interrupts for SNES gamepad protocol.
 * Gamepad sends 16 bits (vs 32 bits for mouse).
 * 
 * Data format (active LOW - 0=pressed, 1=released):
 * Bit 0: B, Bit 1: Y, Bit 2: Select, Bit 3: Start
 * Bit 4: Up, Bit 5: Down, Bit 6: Left, Bit 7: Right
 * Bit 8: A, Bit 9: X, Bit 10: L, Bit 11: R
 * Bits 12-15: unused (1111)
 */

#include "snes_gamepad.h"
#include "config.h"

#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/sync.h"

// =============================================================================
// PRIVATE DATA
// =============================================================================

// Current gamepad state (updated from main loop)
static volatile gamepad_buttons_t g_pending_buttons = {0};

// Shift register for SNES Gamepad transmission (16 bits)
static volatile uint16_t g_shift_reg = 0xFFFF;  // All 1s = idle/no buttons
static volatile uint8_t g_bit_index = 0;

// Last transmitted packet (for debugging)
static volatile uint16_t g_last_packet = 0xFFFF;

// Statistics
static volatile gamepad_stats_t g_gamepad_stats = {0};

// Latch event flag (for LED indication)
static volatile bool g_latch_flag = false;

// Spinlock for atomic access
static spin_lock_t *g_gamepad_lock;

// =============================================================================
// HELPER FUNCTIONS
// =============================================================================

/**
 * @brief Build SNES Gamepad 16-bit packet
 * 
 * Packet format (active LOW - 0=pressed):
 * Bit 0: B, Bit 1: Y, Bit 2: Select, Bit 3: Start
 * Bit 4: Up, Bit 5: Down, Bit 6: Left, Bit 7: Right
 * Bit 8: A, Bit 9: X, Bit 10: L, Bit 11: R
 * Bits 12-15: 1111 (unused)
 * 
 * @param buttons Button state
 * @return 16-bit value ready for shift-out (bit0 = first bit on DATA)
 */
static uint16_t build_packet(gamepad_buttons_t buttons) {
    uint16_t packet = 0xFFFF;  // All released (active LOW)
    
    // Set buttons (active LOW: clear bit if pressed)
    if (buttons.b)      packet &= ~(1 << 0);
    if (buttons.y)      packet &= ~(1 << 1);
    if (buttons.select) packet &= ~(1 << 2);
    if (buttons.start)  packet &= ~(1 << 3);
    if (buttons.up)     packet &= ~(1 << 4);
    if (buttons.down)   packet &= ~(1 << 5);
    if (buttons.left)   packet &= ~(1 << 6);
    if (buttons.right)  packet &= ~(1 << 7);
    if (buttons.a)      packet &= ~(1 << 8);
    if (buttons.x)      packet &= ~(1 << 9);
    if (buttons.l)      packet &= ~(1 << 10);
    if (buttons.r)      packet &= ~(1 << 11);
    // Bits 12-15 stay 1 (unused)
    
    return packet;
}

/**
 * @brief Set DATA pin to specified bit value
 */
static inline void set_data_bit(bool bit) {
    #if SNES_DATA_INVERT
    bit = !bit;
    #endif
    
    #if SNES_OPEN_DRAIN
    if (bit) {
        gpio_set_dir(SNES_DATA_PIN, GPIO_IN);
    } else {
        gpio_set_dir(SNES_DATA_PIN, GPIO_OUT);
        gpio_put(SNES_DATA_PIN, 0);
    }
    #else
    gpio_put(SNES_DATA_PIN, bit);
    #endif
}

// =============================================================================
// INTERRUPT HANDLERS
// =============================================================================

/**
 * @brief GPIO interrupt handler for LATCH and CLOCK
 * 
 * SNES Gamepad protocol:
 * - LATCH rising: Snapshot button state
 * - LATCH falling: Output first bit (bit0) on DATA line
 * - CLOCK rising: Advance to next bit
 * - CLOCK falling: SNES samples DATA
 */
static void gpio_irq_handler(uint gpio, uint32_t events) {
    if (gpio == SNES_LATCH_PIN) {
        if (events & GPIO_IRQ_EDGE_RISE) {
            // LATCH rising edge: prepare packet
            g_gamepad_stats.latch_count++;
            g_latch_flag = true;
            
            // Atomic snapshot of pending state
            uint32_t save = spin_lock_blocking(g_gamepad_lock);
            gamepad_buttons_t buttons = g_pending_buttons;
            spin_unlock(g_gamepad_lock, save);
            
            // Build packet from snapshot
            uint16_t packet = build_packet(buttons);
            // Gamepad uses ACTIVE LOW logic (0=pressed, 1=released)
            // But SNES_DATA_INVERT inverts the line, so we need to compensate
            #if SNES_DATA_INVERT
            packet = ~packet;  // Pre-invert so double inversion gives correct result
            #endif
            g_shift_reg = packet;
            g_last_packet = packet;
            g_bit_index = 0;
            
            // Output first bit on LATCH rising edge (standard, LSB first: bit0)
            set_data_bit(g_shift_reg & 0x01);
        }
        
        if (events & GPIO_IRQ_EDGE_FALL) {
            // LATCH falling edge: mark as low
        }
    }
    else if (gpio == SNES_CLOCK_PIN) {
        if (events & GPIO_IRQ_EDGE_RISE) {
            g_gamepad_stats.clock_count++;
            
            // Advance to next bit
            g_bit_index++;
            
            if (g_bit_index < 16) {
                // Output next bit
                set_data_bit((g_shift_reg >> g_bit_index) & 0x01);
            } else if (g_bit_index == 16) {
                // Completed 16-bit transmission
                g_gamepad_stats.frame_count++;
                set_data_bit(1);  // Idle high
            } else {
                // Extra clocks - output 1s
                set_data_bit(1);
            }
        }
    }
}

// =============================================================================
// PUBLIC API IMPLEMENTATION
// =============================================================================

void snes_gamepad_init(void) {
    // Initialize spinlock
    int lock_num = spin_lock_claim_unused(true);
    g_gamepad_lock = spin_lock_init(lock_num);
    
    // Configure LATCH pin (input with pull-up)
    gpio_init(SNES_LATCH_PIN);
    gpio_set_dir(SNES_LATCH_PIN, GPIO_IN);
    gpio_pull_up(SNES_LATCH_PIN);
    
    // Configure CLOCK pin (input with pull-up)
    gpio_init(SNES_CLOCK_PIN);
    gpio_set_dir(SNES_CLOCK_PIN, GPIO_IN);
    gpio_pull_up(SNES_CLOCK_PIN);
    
    // Configure DATA pin (output, idle high)
    gpio_init(SNES_DATA_PIN);
    
    #if SNES_OPEN_DRAIN
    gpio_set_dir(SNES_DATA_PIN, GPIO_IN);
    #else
    gpio_set_dir(SNES_DATA_PIN, GPIO_OUT);
    gpio_put(SNES_DATA_PIN, DATA_IDLE_HIGH);
    #endif
    
    // Set up GPIO interrupts
    gpio_set_irq_enabled_with_callback(SNES_LATCH_PIN, 
                                        GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, 
                                        true, 
                                        &gpio_irq_handler);
    gpio_set_irq_enabled(SNES_CLOCK_PIN, GPIO_IRQ_EDGE_RISE, true);
    
    // Initialize shift register to idle state (all buttons released)
    g_shift_reg = 0xFFFF;
    g_bit_index = 0;
    
    // Set initial DATA state
    set_data_bit(DATA_IDLE_HIGH);
}

void snes_gamepad_update(gamepad_buttons_t buttons) {
    uint32_t save = spin_lock_blocking(g_gamepad_lock);
    g_pending_buttons = buttons;
    spin_unlock(g_gamepad_lock, save);
}

gamepad_stats_t snes_gamepad_get_stats(void) {
    gamepad_stats_t stats;
    uint32_t save = spin_lock_blocking(g_gamepad_lock);
    stats = g_gamepad_stats;
    spin_unlock(g_gamepad_lock, save);
    return stats;
}

bool snes_gamepad_latch_occurred(void) {
    if (g_latch_flag) {
        g_latch_flag = false;
        return true;
    }
    return false;
}

uint16_t snes_gamepad_get_last_packet(void) {
    return g_last_packet;
}

