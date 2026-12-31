#include "monitor.h"
#include <string.h>
// Board code owns clocks, pins, filter banks and start. No CAN TX or actuator GPIO.
bool monitor_init(Monitor *m, const Profile *p, CAN_HandleTypeDef *a, CAN_HandleTypeDef *b,
                  UART_HandleTypeDef *u) {
    memset(m, 0, sizeof *m);
    if (!a || !b || !u || a->Instance != CAN1 || b->Instance != CAN2 || !u->Instance ||
        a->Init.Mode != CAN_MODE_SILENT || b->Init.Mode != CAN_MODE_SILENT)
        return false;
    if (!robot_init(&m->robot, p))
        return false;
    m->can[0] = a;
    m->can[1] = b;
    m->uart = u;
    return true;
}
void monitor_poll(Monitor *m) {
    if (!m->uart)
        return;
    for (unsigned b = 0; b < 2; b++) {
        CAN_HandleTypeDef *h = m->can[b];
        bool fault = (h->Instance->ESR & (CAN_ESR_BOFF | CAN_ESR_EPVF)) != 0 ||
                     HAL_CAN_GetState(h) != HAL_CAN_STATE_LISTENING;
        if (__HAL_CAN_GET_FLAG(h, CAN_FLAG_FOV0)) {
            __HAL_CAN_CLEAR_FLAG(h, CAN_FLAG_FOV0);
            fault = true;
        }
        for (int k = 0; k < 3 && HAL_CAN_GetRxFifoFillLevel(h, CAN_RX_FIFO0); k++) {
            CAN_RxHeaderTypeDef hdr;
            Frame f = {.bus = b + 1};
            if (HAL_CAN_GetRxMessage(h, CAN_RX_FIFO0, &hdr, f.data) != HAL_OK) {
                fault = true;
                break;
            }
            if (hdr.IDE != CAN_ID_STD || hdr.RTR != CAN_RTR_DATA)
                continue;
            f.id = hdr.StdId;
            f.len = hdr.DLC;
            receive(&m->robot, &f, HAL_GetTick());
        }
        bus_status(&m->robot, b + 1, fault);
    }
    tick(&m->robot, HAL_GetTick());
    USART_TypeDef *u = m->uart->Instance;
    uint32_t sr = u->SR;
    if (sr & (USART_SR_ORE | USART_SR_FE | USART_SR_NE | USART_SR_PE)) {
        (void)u->DR;
        m->debug.used = 0;
        m->uart_errors++;
    } else if (sr & USART_SR_RXNE) {
        uint8_t b = (uint8_t)u->DR;
        if (!m->remaining && debug_byte(&m->debug, &m->robot, HAL_GetTick(), b, m->reply))
            m->remaining = REPLY_SIZE;
    }
    if (m->remaining && (sr & USART_SR_TXE)) {
        u->DR = m->reply[REPLY_SIZE - m->remaining];
        m->remaining--;
    }
}
