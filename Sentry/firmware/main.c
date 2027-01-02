#include "stm32f407xx.h"
#include "report.h"
static volatile uint32_t ms;
static Monitor mon;
static uint8_t buffer[MAX_PACKET];
void Error_Handler(void) { __disable_irq(); for (;;) __WFI(); }
void SysTick_Handler(void) { ms++; }
// Fresh reset, 12 MHz HSE. 96 MHz core, APB1 24 MHz, APB2 48 MHz.
void SystemInit(void) {
    RCC->CR |= RCC_CR_HSEON;
    unsigned timeout=4000000;
    while (!(RCC->CR & RCC_CR_HSERDY)) if (!--timeout) Error_Handler();
    FLASH->ACR=FLASH_ACR_LATENCY_3WS;
    RCC->PLLCFGR=12u|(192u<<6)|RCC_PLLCFGR_PLLSRC_HSE|(4u<<24);
    RCC->CR|=RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) if (!--timeout) Error_Handler();
    RCC->CFGR=RCC_CFGR_PPRE1_DIV4|RCC_CFGR_PPRE2_DIV2|RCC_CFGR_SW_PLL;
    while ((RCC->CFGR&RCC_CFGR_SWS)!=RCC_CFGR_SWS_PLL) if (!--timeout) Error_Handler();
}
static void pin(GPIO_TypeDef *g,unsigned i,unsigned af) {
    unsigned shift=4*(i%8);
    g->AFR[i/8]=(g->AFR[i/8]&~(15u<<shift))|(af<<shift);
    g->MODER=(g->MODER&~(3u<<(2*i)))|(2u<<(2*i));
}
static void listen(CAN_TypeDef *c) {
    c->MCR=CAN_MCR_INRQ;
    uint32_t start=ms;
    while (!(c->MSR&CAN_MSR_INAK)) if (ms-start>50) Error_Handler();
    // Prescaler 2, 1+9+2 TQ, 1 Mbit/s. TX pins remain inputs.
    c->BTR=CAN_BTR_SILM|(8u<<16)|(1u<<20)|1u;
    c->MCR=0;
    while (c->MSR&CAN_MSR_INAK) if (ms-start>50) Error_Handler();
}
static void poll(CAN_TypeDef *c,unsigned b) {
    if (c->ESR&(CAN_ESR_EPVF|CAN_ESR_BOFF)) mon.errors|=1u<<b;
    if (c->RF0R&CAN_RF0R_FOVR0) { mon.lost[b]++; c->RF0R=CAN_RF0R_FOVR0; }
    if (!(c->RF0R&CAN_RF0R_FMP0)) return;
    CAN_FIFOMailBox_TypeDef *r=&c->sFIFOMailBox[0];
    uint32_t id=r->RIR, len=r->RDTR&15, words[2]={r->RDLR,r->RDHR};
    c->RF0R=CAN_RF0R_RFOM0;
    if (!(id&(CAN_RI0R_IDE|CAN_RI0R_RTR)))
        capture(&mon,b+1,id>>21,len,(uint8_t*)words,ms);
}
int main(void) {
    SysTick_Config(96000);
    RCC->AHB1ENR|=RCC_AHB1ENR_GPIOBEN|RCC_AHB1ENR_GPIODEN|RCC_AHB1ENR_GPIOGEN;
    RCC->APB1ENR|=RCC_APB1ENR_CAN1EN|RCC_APB1ENR_CAN2EN;
    RCC->APB2ENR|=RCC_APB2ENR_USART6EN;
    (void)RCC->APB2ENR;
    pin(GPIOD,0,9); pin(GPIOB,5,9); pin(GPIOG,14,8);
    USART6->BRR=417;
    USART6->CR1=USART_CR1_TE|USART_CR1_UE;
    CAN1->FMR=CAN_FMR_FINIT|(14u<<8);
    CAN1->FA1R=0; CAN1->FM1R=0; CAN1->FFA1R=0;
    CAN1->FS1R=CAN1->FA1R=1u|(1u<<14);
    CAN1->FMR=14u<<8;
    imu_bus_init();
    listen(CAN1); listen(CAN2);
    uint32_t last=ms; unsigned pos=0,size=0;
    for (;;) {
        poll(CAN1,0); poll(CAN2,1);
        imu_step(&mon.imu,ms);
        uint32_t now=ms;
        if (pos==size && now-last>=100) {
            size=report(&mon,now,buffer); pos=0; last=now;
        }
        if (pos<size && (USART6->SR&USART_SR_TXE)) USART6->DR=buffer[pos++];
    }
}
