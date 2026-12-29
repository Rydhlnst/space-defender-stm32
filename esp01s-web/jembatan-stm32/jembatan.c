// Jembatan ST-Link <-> USART2 <-> ESP-01S, jalan dari RAM STM32F411 (flash tidak ditulis).
// OpenOCD meneruskan kanal RTT 0 ke TCP, jadi esptool bisa memakai socket://localhost:9090
#include <stdint.h>
#define R(a) (*(volatile uint32_t *)(a))
typedef struct { const char *nama; uint8_t *buf; uint32_t ukuran; volatile uint32_t wr, rd; uint32_t mode; } kanal_t;
static uint8_t naik[16384], turun[65536];
struct { char id[16]; int32_t nnaik, nturun; kanal_t up, down; } rtt;
void mulai(void) {
    R(0x40023830) |= 1;                                   // GPIOA
    R(0x40023840) |= 1 << 17;                             // USART2
    (void)R(0x40023840);
    R(0x40020000) = (R(0x40020000) & ~0xF0U) | 0xA0U;     // PA2, PA3: AF
    R(0x4002000C) = (R(0x4002000C) & ~0xF0U) | 0x40U;     // PA3 pull-up
    R(0x40020020) = (R(0x40020020) & ~0xFF00U) | 0x7700U; // AF7
    R(0x4000440C) = 0;
    R(0x40004408) = 139;                                  // 16 MHz (HSI) / 115200
    R(0x4000440C) = (1 << 13) | (1 << 3) | (1 << 2);
    rtt.nnaik = rtt.nturun = 1;
    rtt.up = (kanal_t){ "esp", naik, sizeof naik, 0, 0, 0 };
    rtt.down = (kanal_t){ "esp", turun, sizeof turun, 0, 0, 0 };
    static const char id[] = "SEGGER RTT";
    for (int i = 0; i < 10; i++) rtt.id[i] = id[i];
    for (;;) {
        uint32_t sr = R(0x40004400);
        if (sr & (1 << 5 | 1 << 3)) {                     // RXNE atau overrun
            uint8_t c = R(0x40004404);
            uint32_t n = (rtt.up.wr + 1) % sizeof naik;
            if ((sr & (1 << 5)) && n != rtt.up.rd) { naik[rtt.up.wr] = c; rtt.up.wr = n; }
        }
        if ((sr & (1 << 7)) && rtt.down.rd != rtt.down.wr) {
            R(0x40004404) = turun[rtt.down.rd];
            rtt.down.rd = (rtt.down.rd + 1) % sizeof turun;
        }
    }
}
