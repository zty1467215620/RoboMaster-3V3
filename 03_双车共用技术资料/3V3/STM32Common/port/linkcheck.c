#include "monitor.h"
// Link validation only; no oscillator, external pins, UART or CAN configured.
volatile uint32_t check;
static Monitor monitor;
void Error_Handler(void) {
    for (;;) {
    }
}
void SysTick_Handler(void) { HAL_IncTick(); }
int main(void) {
#ifdef SENTRY
    const Profile *p = &sentry;
#else
    const Profile *p = &heavy;
#endif
    check = robot_init(&monitor.robot, p);
    tick(&monitor.robot, 0);
    check += monitor.robot.p->count;
    for (;;)
        __WFI();
}
