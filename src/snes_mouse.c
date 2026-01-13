/**
 * @file snes_mouse.c
 * @brief SNES Mouse emulation implementation
 * 
 * This implementation uses GPIO interrupts for reliable timing.
 * 
 * The approach:
 * 1. On LATCH rising edge: Snapshot current mouse state into shift register
 * 2. On CLOCK falling edge: Shift out next bit to DATA line
 * 
 * Why GPIO interrupts instead of PIO:
 * - Simpler to debug and verify timing
 * - More flexible for handling edge cases
 * - RP2040 has fast GPIO access (single cycle)
 * - Interrupt latency is acceptable for SNES timing (~6µs per clock)
 * 
 * The interrupt handlers are kept minimal:
 * - No function calls except inline/macro
 * - Direct register access where possible
 * - No printf/malloc/blocking calls
 */

#include "snes_mouse.h"
#include "config.h"

#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/sync.h"

// =============================================================================
// PRIVATE DATA
// =============================================================================

// Current mouse state (updated from USB reports)
static volatile mouse_buttons_t g_pending_buttons = {false, false, false};
static volatile int32_t g_pending_dx = 0;
static volatile int32_t g_pending_dy = 0;

// Current speed setting
static volatile snes_speed_t g_speed = DEFAULT_SPEED;

// Shift register for SNES Mouse transmission
// 32 bits, transmitted MSB first (bit31 -> bit0)
// Byte order: Byte0[7:0] -> Byte1[7:0] -> Byte2[7:0] -> Byte3[7:0]
static volatile uint32_t g_shift_reg = 0xFFFFFFFF;  // All 1s = idle/no buttons
static volatile uint8_t g_bit_index = 0;

// Last transmitted packet (for debugging)
static volatile snes_mouse_packet_t g_last_packet = {0};

// Statistics
static volatile snes_stats_t g_snes_stats = {0};

// Latch event flag (for LED indication)
static volatile bool g_latch_flag = false;

// LATCH state tracking for sensitivity cycle detection
// When LATCH is HIGH and CLOCK pulses arrive, it's a sensitivity cycle command
static volatile bool g_latch_high = false;

// Spinlock for atomic access
static spin_lock_t *g_snes_lock;

// =============================================================================
// HELPER FUNCTIONS
// =============================================================================

/**
 * @brief Encode Y movement to SNES format
 * 
 * Y: positive = down, negative = up
 * Dir bit (bit 7): 1 = up (negative), 0 = down (positive)
 * Bits 6-0: magnitude (0-127)
 */
static inline uint8_t encode_y_movement(int32_t value) {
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

/**
 * @brief Encode X movement to SNES format
 * 
 * X: positive = right, negative = left
 * Dir bit (bit 7): 1 = left (negative), 0 = right (positive)
 * Bits 6-0: magnitude (0-127)
 */
static inline uint8_t encode_x_movement(int32_t value) {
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

/**
 * @brief Build SNES Mouse 32-bit packet
 * 
 * CORRECT Packet format:
 * Byte0: 0x00 (always zero)
 * Byte1: [RBtn][LBtn][Sens1][Sens0][0][0][0][1]
 *        Bit 7: Right button (1=pressed) - ACTIVE HIGH!
 *        Bit 6: Left button (1=pressed) - ACTIVE HIGH!
 *        Bits 5-4: Sensitivity (0=low, 1=medium, 2=high)
 *        Bits 3-0: Signature = 0001
 * Byte2: Y movement (bit7=dir: 1=up, 0=down)
 * Byte3: X movement (bit7=dir: 1=left, 0=right)
 * 
 * @param buttons Button state
 * @param dx X movement (signed)
 * @param dy Y movement (signed)
 * @return 32-bit value ready for shift-out (MSB first: bit31 = first bit on DATA)
 */
static uint32_t build_packet(mouse_buttons_t buttons, int32_t dx, int32_t dy) {
    snes_mouse_packet_t pkt;
    
    // Byte 0: Always 0x00
    pkt.byte0 = 0x00;
    
    // Byte 1: Buttons + Sensitivity + Signature
    // Bits 3-0: Signature = 0001 (REQUIRED for mouse detection!)
    // Bits 5-4: Sensitivity
    // Bit 6: Left button (1=pressed) - ACTIVE HIGH!
    // Bit 7: Right button (1=pressed) - ACTIVE HIGH!
    uint8_t btn_byte = 0x01;  // Signature = 0001
    btn_byte |= ((g_speed & 0x03) << 4);  // Sensitivity in bits 5-4
    if (buttons.left)  btn_byte |= 0x40;  // Bit 6 = Left (1=pressed)
    if (buttons.right) btn_byte |= 0x80;  // Bit 7 = Right (1=pressed)
    pkt.byte1 = btn_byte;
    
    // Apply axis inversion if configured
    #if INVERT_X
    dx = -dx;
    #endif
    #if INVERT_Y
    dy = -dy;
    #endif
    
    // Byte 2: Y movement
    pkt.byte2 = encode_y_movement(dy);
    
    // Byte 3: X movement
    pkt.byte3 = encode_x_movement(dx);
    
    // Store for debugging
    g_last_packet = pkt;
    
    // Pack into 32-bit value for MSB-first transmission
    // bit31 = Byte0 bit7 (first bit transmitted)
    // bit0  = Byte3 bit0 (last bit transmitted)
    uint32_t packet = 
        ((uint32_t)pkt.byte0 << 24) |
        ((uint32_t)pkt.byte1 << 16) |
        ((uint32_t)pkt.byte2 <<  8) |
        ((uint32_t)pkt.byte3 <<  0);
    
    return packet;
}

/**
 * @brief Set DATA pin to specified bit value
 * 
 * Handles both push-pull and open-drain modes.
 * Applies SNES_DATA_INVERT if level shifter inverts signal.
 */
static inline void set_data_bit(bool bit) {
    #if SNES_DATA_INVERT
    bit = !bit;
    #endif
    
    #if SNES_OPEN_DRAIN
    // Open-drain mode: 
    // For '1': Set as input (float), external pull-up pulls high
    // For '0': Set as output low, drive low
    if (bit) {
        gpio_set_dir(SNES_DATA_PIN, GPIO_IN);
    } else {
        gpio_set_dir(SNES_DATA_PIN, GPIO_OUT);
        gpio_put(SNES_DATA_PIN, 0);
    }
    #else
    // Push-pull mode: directly drive the pin
    gpio_put(SNES_DATA_PIN, bit);
    #endif
}

// =============================================================================
// INTERRUPT HANDLERS
// =============================================================================

/**
 * @brief GPIO interrupt handler for LATCH and CLOCK
 * 
 * SNES Mouse protocol timing:
 * - LATCH rising: Mark start of frame, prepare data
 * - LATCH falling: Output first bit (bit31) on DATA line
 * - CLOCK rising: Advance to next bit (we update DATA here)
 * - CLOCK falling: SNES samples DATA (must be stable!)
 * 
 * This ensures DATA is stable when SNES reads it on CLOCK falling edge.
 * 
 * Special case: If CLOCK pulses while LATCH is HIGH, it's a sensitivity
 * cycle command - we cycle speed instead of shifting data.
 * 
 * CRITICAL: This must be fast! No function calls except inline.
 */
static void gpio_irq_handler(uint gpio, uint32_t events) {
    if (gpio == SNES_LATCH_PIN) {
        // LATCH handling - both edges
        if (events & GPIO_IRQ_EDGE_RISE) {
            // LATCH rising edge: Mark LATCH high, prepare for transmission
            g_latch_high = true;
            g_snes_stats.latch_count++;
            g_latch_flag = true;
            
            // Atomic snapshot of pending state
            uint32_t save = spin_lock_blocking(g_snes_lock);
            mouse_buttons_t buttons = g_pending_buttons;
            int32_t dx = g_pending_dx;
            int32_t dy = g_pending_dy;
            g_pending_dx = 0;
            g_pending_dy = 0;
            spin_unlock(g_snes_lock, save);
            
            // Build packet from snapshot (MSB-first format)
            g_shift_reg = build_packet(buttons, dx, dy);
            g_bit_index = 0;
            
            // Do NOT output first bit yet - wait for LATCH falling
        }
        
        if (events & GPIO_IRQ_EDGE_FALL) {
            // LATCH falling edge: Output first bit now
            // This ensures DATA is stable before first CLOCK falling (when SNES samples)
            g_latch_high = false;
            
            // Output first bit (MSB first: bit31)
            set_data_bit((g_shift_reg >> 31) & 0x01);
        }
    }
    else if (gpio == SNES_CLOCK_PIN) {
        // CLOCK handling - rising edge
        // We update DATA on CLOCK rising so it's stable for SNES to sample on falling
        if (events & GPIO_IRQ_EDGE_RISE) {
            g_snes_stats.clock_count++;
            
            // Check if LATCH is still HIGH - this is sensitivity cycle command
            if (g_latch_high) {
                // CLOCK while LATCH=HIGH: cycle sensitivity setting
                g_snes_stats.clocks_while_latch_high++;
                snes_speed_t current = g_speed;
                current++;
                if (current > SNES_SPEED_FAST) {
                    current = SNES_SPEED_SLOW;
                }
                g_speed = current;
                // Don't shift data in this case
                return;
            }
            
            // Normal data transmission: advance to next bit
            g_bit_index++;
            
            if (g_bit_index < 32) {
                // Output next bit (MSB first: bit31, bit30, ..., bit0)
                set_data_bit((g_shift_reg >> (31 - g_bit_index)) & 0x01);
            } else if (g_bit_index == 32) {
                // Completed 32-bit transmission
                g_snes_stats.frame_count++;
                
                // Return DATA to idle state (high)
                set_data_bit(DATA_IDLE_HIGH);
            } else {
                // More than 32 clocks - shouldn't happen for mouse
                g_snes_stats.overrun_count++;
                
                // Keep outputting 1s (idle/released state)
                set_data_bit(1);
                
                // Safety: reset bit index if way too many clocks
                if (g_bit_index > MAX_CLOCKS_PER_FRAME) {
                    g_bit_index = 0;
                }
            }
        }
    }
}

// =============================================================================
// PUBLIC API IMPLEMENTATION
// =============================================================================

void snes_mouse_init(void) {
    // Initialize spinlock
    int lock_num = spin_lock_claim_unused(true);
    g_snes_lock = spin_lock_init(lock_num);
    
    // Configure LATCH pin (input with pull-down)
    gpio_init(SNES_LATCH_PIN);
    gpio_set_dir(SNES_LATCH_PIN, GPIO_IN);
    gpio_pull_down(SNES_LATCH_PIN);  // Idle low
    
    // Configure CLOCK pin (input with pull-up)
    // SNES CLOCK idles high between polling
    gpio_init(SNES_CLOCK_PIN);
    gpio_set_dir(SNES_CLOCK_PIN, GPIO_IN);
    gpio_pull_up(SNES_CLOCK_PIN);
    
    // Configure DATA pin (output, idle high)
    gpio_init(SNES_DATA_PIN);
    
    #if SNES_OPEN_DRAIN
    // Open-drain: start as input (high-Z, pulled high externally)
    gpio_set_dir(SNES_DATA_PIN, GPIO_IN);
    #else
    // Push-pull: start as output high
    gpio_set_dir(SNES_DATA_PIN, GPIO_OUT);
    gpio_put(SNES_DATA_PIN, DATA_IDLE_HIGH);
    #endif
    
    // Set up GPIO interrupts
    // LATCH: both edges (rising = prepare, falling = output first bit)
    // CLOCK: rising edge (we update DATA on rising, SNES samples on falling)
    gpio_set_irq_enabled_with_callback(SNES_LATCH_PIN, 
                                        GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, 
                                        true, 
                                        &gpio_irq_handler);
    gpio_set_irq_enabled(SNES_CLOCK_PIN, GPIO_IRQ_EDGE_RISE, true);
    
    // Initialize shift register to idle state (MSB-first format)
    // Idle packet: 0x00 0x01 0x00 0x00 (no buttons, signature present)
    // Packed MSB-first: (0x00 << 24) | (0x01 << 16) | (0x00 << 8) | 0x00
    g_shift_reg = 0x00010000;
    g_bit_index = 0;
    
    // Set initial DATA state
    set_data_bit(DATA_IDLE_HIGH);
}

void snes_mouse_update(mouse_buttons_t buttons, int32_t dx, int32_t dy) {
    uint32_t save = spin_lock_blocking(g_snes_lock);
    g_pending_buttons = buttons;
    g_pending_dx = dx;
    g_pending_dy = dy;
    spin_unlock(g_snes_lock, save);
}

void snes_mouse_set_speed(snes_speed_t speed) {
    if (speed > SNES_SPEED_FAST) speed = SNES_SPEED_FAST;
    g_speed = speed;
}

snes_speed_t snes_mouse_get_speed(void) {
    return g_speed;
}

void snes_mouse_cycle_speed(void) {
    snes_speed_t current = g_speed;
    current++;
    if (current > SNES_SPEED_FAST) {
        current = SNES_SPEED_SLOW;
    }
    g_speed = current;
}

snes_stats_t snes_get_stats(void) {
    snes_stats_t stats;
    uint32_t save = spin_lock_blocking(g_snes_lock);
    stats = g_snes_stats;
    spin_unlock(g_snes_lock, save);
    return stats;
}

bool snes_latch_occurred(void) {
    if (g_latch_flag) {
        g_latch_flag = false;
        return true;
    }
    return false;
}

snes_mouse_packet_t snes_get_last_packet(void) {
    snes_mouse_packet_t pkt;
    uint32_t save = spin_lock_blocking(g_snes_lock);
    pkt = g_last_packet;
    spin_unlock(g_snes_lock, save);
    return pkt;
}

