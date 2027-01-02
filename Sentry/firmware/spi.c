#include "stm32f407xx.h"
#include "imu.h"

static void alternate(GPIO_TypeDef *g,unsigned n) {
    g->AFR[0]=(g->AFR[0]&~(15u<<(4*n)))|(5u<<(4*n));
    g->OSPEEDR|=3u<<(2*n);
    g->MODER=(g->MODER&~(3u<<(2*n)))|(2u<<(2*n));
}
void imu_bus_init(void) {
    RCC->AHB1ENR|=RCC_AHB1ENR_GPIOAEN|RCC_AHB1ENR_GPIOBEN;
    RCC->APB2ENR|=RCC_APB2ENR_SPI1EN;
    (void)RCC->APB2ENR;
    GPIOA->BSRR=1u<<4; GPIOB->BSRR=1;
    GPIOA->MODER=(GPIOA->MODER&~(3u<<8))|(1u<<8);
    GPIOB->MODER=(GPIOB->MODER&~3u)|1u;
    alternate(GPIOB,3); alternate(GPIOB,4); alternate(GPIOA,7);
    // Mode 3, APB2 / 16 = 3 MHz.
    SPI1->CR1=SPI_CR1_MSTR|SPI_CR1_SSM|SPI_CR1_SSI|SPI_CR1_CPOL|SPI_CR1_CPHA|
              SPI_CR1_BR_1|SPI_CR1_BR_0|SPI_CR1_SPE;
}
static bool byte(uint8_t out,uint8_t *in) {
    unsigned n=2048;
    while (!(SPI1->SR&SPI_SR_TXE)) if (!--n) return false;
    SPI1->DR=out;
    while (!(SPI1->SR&SPI_SR_RXNE)) if (!--n) return false;
    *in=(uint8_t)SPI1->DR;
    return true;
}
bool imu_io(unsigned gyro,uint8_t address,uint8_t *data,unsigned size,bool read) {
    GPIO_TypeDef *cs=gyro?GPIOB:GPIOA;
    uint32_t mask=gyro?1u:16u;
    uint8_t dummy;
    cs->BSRR=mask<<16;
    bool ok=byte(address|(read?128:0),&dummy);
    if (ok && read && !gyro) ok=byte(0,&dummy);
    for (unsigned i=0;ok && i<size;i++)
        ok=read?byte(0,data+i):byte(data[i],&dummy);
    unsigned n=2048;
    while (SPI1->SR&SPI_SR_BSY) if (!--n) {ok=false;break;}
    cs->BSRR=mask;
    for (volatile unsigned i=0;i<32;i++) __NOP();
    if (!ok) {
        RCC->APB2RSTR|=RCC_APB2RSTR_SPI1RST;
        RCC->APB2RSTR&=~RCC_APB2RSTR_SPI1RST;
        imu_bus_init();
    }
    return ok;
}
