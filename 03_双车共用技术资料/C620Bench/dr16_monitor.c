#include "main.h"
#include "dr16.h"

volatile Dr16State dr16;

void Dr16Init(void)
{
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_USART3_CLK_ENABLE();
    GPIO_InitTypeDef pin = {
        .Pin = GPIO_PIN_11, .Mode = GPIO_MODE_AF_PP,
        .Pull = GPIO_PULLUP, .Alternate = GPIO_AF7_USART3
    };
    HAL_GPIO_Init(GPIOC, &pin);
    USART3->BRR = HAL_RCC_GetPCLK1Freq() / 100000U;
    // STM32F4 includes the parity bit in its word length.
    USART3->CR1 = USART_CR1_M | USART_CR1_PCE | USART_CR1_RE | USART_CR1_UE;
}

void Dr16Poll(void)
{
    static uint8_t frame[18];
    static unsigned count;
    uint32_t sr = USART3->SR;
    uint32_t now = HAL_GetTick();
    if (sr & (USART_SR_ORE | USART_SR_FE | USART_SR_NE | USART_SR_PE)) {
        (void)USART3->DR;
        ++dr16.errors;
        count = 0;
    } else if (sr & (USART_SR_RXNE | USART_SR_IDLE)) {
        uint8_t byte = USART3->DR;
        if (sr & USART_SR_IDLE) {
            int32_t channels[6];
            if (count == sizeof(frame) && dr16_decode(frame, channels)) {
                for (unsigned i = 0; i < 6; ++i) dr16.channels[i] = channels[i];
                dr16.last_ms = now;
                dr16.online = 1;
                ++dr16.valid;
            } else if (count) {
                ++dr16.rejected;
            }
            count = 0;
        }
        if (sr & USART_SR_RXNE) {
            if (count < sizeof(frame)) frame[count] = byte;
            if (count <= sizeof(frame)) ++count;
        }
    }
    if (now - dr16.last_ms >= 100) dr16.online = 0;
}

void MonitorDR16(void)
{
    Dr16Init();
    for (;;) Dr16Poll();
}
