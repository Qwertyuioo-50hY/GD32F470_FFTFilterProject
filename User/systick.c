#include "gd32f4xx.h"
#include "systick.h"

static volatile uint32_t s_ms;

void systick_config(void)
{
    if(SysTick_Config(SystemCoreClock / 1000U)) {
        while(1) {}
    }
    NVIC_SetPriority(SysTick_IRQn, 0x00U);
}

uint32_t millis(void) { return s_ms; }

void delay_1ms(uint32_t count)
{
    uint32_t t0 = s_ms;
    while((s_ms - t0) < count) {}
}

void delay_decrement(void) { s_ms++; }
