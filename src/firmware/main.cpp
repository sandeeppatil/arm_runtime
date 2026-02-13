#include <cstdint>

#include "simple_math.h"

namespace {

/* CMSDK APB DualTimer (Timer 1) at 0x40002000 — fully emulated by QEMU.
 * 32-bit free-running countdown timer clocked at SYSCLK (25 MHz).
 * With  qemu -icount shift=0  each tick ≈ 40 instructions.
 */
constexpr std::uint32_t DUALTIMER_BASE  = 0x40002000u;
constexpr std::uint32_t TIMER1LOAD      = DUALTIMER_BASE + 0x00u;
constexpr std::uint32_t TIMER1VALUE     = DUALTIMER_BASE + 0x04u;
constexpr std::uint32_t TIMER1CONTROL   = DUALTIMER_BASE + 0x08u;
constexpr std::uint32_t TIMER1INTCLR    = DUALTIMER_BASE + 0x0Cu;
constexpr std::uint32_t TIMER1BGLOAD    = DUALTIMER_BASE + 0x18u;

/* TIMER1CONTROL bits */
constexpr std::uint32_t CTRL_EN         = (1u << 7);   /* TimerEn        */
constexpr std::uint32_t CTRL_PERIODIC   = (1u << 6);   /* Mode: periodic */
constexpr std::uint32_t CTRL_SIZE32     = (1u << 1);   /* 32-bit counter */

constexpr std::uint32_t SYSCLK_HZ       = 25000000u;   /* 25 MHz         */

inline void mmio_write(std::uint32_t addr, std::uint32_t val) {
    *reinterpret_cast<volatile std::uint32_t *>(addr) = val;
}

inline std::uint32_t mmio_read(std::uint32_t addr) {
    return *reinterpret_cast<volatile std::uint32_t *>(addr);
}

void semihost_write0(const char *s) {
    asm volatile(
        "mov r0, #0x04\n\t"
        "mov r1, %0\n\t"
        "bkpt 0xAB\n\t"
        :
        : "r"(s)
        : "r0", "r1", "memory"
    );
}

[[noreturn]] void semihost_exit() {
    asm volatile(
        "mov r0, #0x18\n\t"     /* SYS_EXIT (angel_SWIreason_ReportException) */
        "ldr r1, =0x20026\n\t"  /* ADP_Stopped_ApplicationExit */
        "bkpt 0xAB\n\t"
        :
        :
        : "r0", "r1"
    );
    __builtin_unreachable();
}

void out_str(const char *s) {
    semihost_write0(s);
}

/* Static buffer so the address is stable for semihost reads */
char g_num_buf[11];

__attribute__((noinline))
void out_u32(std::uint32_t value) {
    char *p = g_num_buf + 10;
    *p = '\0';

    do {
        --p;
        *p = static_cast<char>('0' + (value % 10u));
        value /= 10u;
    } while (value != 0u);

    semihost_write0(p);
}

void timer_init() {
    mmio_write(TIMER1CONTROL, 0);                        /* disable first  */
    mmio_write(TIMER1LOAD,    0xFFFFFFFFu);              /* max reload     */
    mmio_write(TIMER1INTCLR,  1);                        /* clear pending  */
    mmio_write(TIMER1CONTROL, CTRL_EN | CTRL_SIZE32 |    /* 32-bit, free-  */
                              CTRL_PERIODIC);            /* running, on    */
}

/* Timer counts DOWN — returns elapsed ticks since last read of LOAD */
std::uint32_t timer_read() {
    return mmio_read(TIMER1VALUE);
}

} // namespace

int main() {
    out_str("ARM M7 benchmark start\n");

    timer_init();

    constexpr std::uint32_t iterations = 10000;
    volatile std::uint32_t sink = 0;

    /* DualTimer counts DOWN — start > end */
    std::uint32_t t_start = timer_read();
    for (std::uint32_t i = 0; i < iterations; ++i) {
        sink ^= simple_math::mix_accumulate(i + sink);
    }
    std::uint32_t t_end = timer_read();

    std::uint32_t total_ticks = t_start - t_end;        /* countdown       */
    std::uint32_t ticks_per_call = total_ticks / iterations;
    /* Convert ticks to nanoseconds:  ns = ticks * (1e9 / SYSCLK_HZ)
     *                                   = ticks * 40   for 25 MHz       */
    std::uint32_t ns_per_tick = 1000000000u / SYSCLK_HZ; /* 40 */
    std::uint32_t total_ns = total_ticks * ns_per_tick;
    std::uint32_t ns_per_call = total_ns / iterations;

    out_str("iterations=");
    out_u32(iterations);
    out_str(" total_ticks=");
    out_u32(total_ticks);
    out_str(" ticks_per_call=");
    out_u32(ticks_per_call);
    out_str(" total_ns=");
    out_u32(total_ns);
    out_str(" ns_per_call=");
    out_u32(ns_per_call);
    out_str(" sink=");
    out_u32(sink);
    out_str("\n");

    semihost_exit();
}
