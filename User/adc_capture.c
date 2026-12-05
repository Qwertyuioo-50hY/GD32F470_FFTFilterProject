#include "gd32f4xx.h"
#include "adc_capture.h"
#include "systick.h"

uint16_t g_adc_buf[ADC_N] __attribute__((aligned(4)));
static volatile bool s_done;

uint32_t timer_apb1_clock(void)
{
    uint32_t ahb  = rcu_clock_freq_get(CK_AHB);
    uint32_t apb1 = rcu_clock_freq_get(CK_APB1);
    return (apb1 == ahb) ? apb1 : apb1 * 2U;
}

void adc_capture_init(void)
{
    timer_parameter_struct tp;
    dma_single_data_parameter_struct dp;

    rcu_periph_clock_enable(ADC_GPIO_RCU);
    rcu_periph_clock_enable(RCU_ADC0);
    rcu_periph_clock_enable(RCU_DMA1);
    rcu_periph_clock_enable(RCU_TIMER2);

    gpio_mode_set(ADC_GPIO_PORT, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, ADC_GPIO_PIN);

    adc_deinit();
    adc_clock_config(ADC_ADCCK_HCLK_DIV6);
    adc_sync_mode_config(ADC_SYNC_MODE_INDEPENDENT);
    adc_special_function_config(ADC0, ADC_SCAN_MODE, DISABLE);
    adc_special_function_config(ADC0, ADC_CONTINUOUS_MODE, DISABLE);
    adc_resolution_config(ADC0, ADC_RESOLUTION_12B);
    adc_data_alignment_config(ADC0, ADC_DATAALIGN_RIGHT);
    adc_channel_length_config(ADC0, ADC_ROUTINE_CHANNEL, 1U);
    adc_routine_channel_config(ADC0, 0U, ADC_CHANNEL, ADC_SAMPLE_TIME);
    adc_external_trigger_source_config(ADC0, ADC_ROUTINE_CHANNEL, ADC_EXTTRIG_ROUTINE_T2_TRGO);
    adc_external_trigger_config(ADC0, ADC_ROUTINE_CHANNEL, EXTERNAL_TRIGGER_RISING);
    adc_dma_request_after_last_disable(ADC0);
    adc_dma_mode_enable(ADC0);

    adc_enable(ADC0);
    delay_1ms(1);
    adc_calibration_enable(ADC0);

    timer_deinit(TIMER2);
    timer_struct_para_init(&tp);
    tp.period = timer_apb1_clock() / ADC_FS_HZ - 1U;
    timer_init(TIMER2, &tp);
    timer_master_output_trigger_source_select(TIMER2, TIMER_TRI_OUT_SRC_UPDATE);

    dma_deinit(DMA1, DMA_CH0);
    dma_single_data_para_struct_init(&dp);
    dp.periph_addr         = (uint32_t)&ADC_RDATA(ADC0);
    dp.periph_inc          = DMA_PERIPH_INCREASE_DISABLE;
    dp.memory0_addr        = (uint32_t)g_adc_buf;
    dp.memory_inc          = DMA_MEMORY_INCREASE_ENABLE;
    dp.periph_memory_width = DMA_PERIPH_WIDTH_16BIT;
    dp.circular_mode       = DMA_CIRCULAR_MODE_DISABLE;
    dp.direction           = DMA_PERIPH_TO_MEMORY;
    dp.number              = ADC_N;
    dp.priority            = DMA_PRIORITY_ULTRA_HIGH;
    dma_single_data_mode_init(DMA1, DMA_CH0, &dp);
    dma_channel_subperipheral_select(DMA1, DMA_CH0, DMA_SUBPERI0);
    dma_interrupt_enable(DMA1, DMA_CH0, DMA_CHXCTL_FTFIE);
    nvic_irq_enable(DMA1_Channel0_IRQn, 1U, 0U);
}

bool adc_capture_blocking(uint32_t timeout_ms)
{
    uint32_t t0 = millis();

    timer_disable(TIMER2);
    s_done = false;

    dma_channel_disable(DMA1, DMA_CH0);
    dma_flag_clear(DMA1, DMA_CH0, DMA_FLAG_FTF | DMA_FLAG_HTF);
    dma_memory_address_config(DMA1, DMA_CH0, DMA_MEMORY_0, (uint32_t)g_adc_buf);
    dma_transfer_number_config(DMA1, DMA_CH0, ADC_N);
    dma_channel_enable(DMA1, DMA_CH0);

    adc_dma_mode_disable(ADC0);
    adc_flag_clear(ADC0, ADC_FLAG_ROVF | ADC_FLAG_EOC);
    adc_dma_mode_enable(ADC0);

    timer_counter_value_config(TIMER2, 0U);
    timer_enable(TIMER2);

    while(!s_done) {
        if((millis() - t0) > timeout_ms) {
            timer_disable(TIMER2);
            return false;
        }
    }
    return true;
}

void DMA1_Channel0_IRQHandler(void)
{
    if(SET == dma_interrupt_flag_get(DMA1, DMA_CH0, DMA_INT_FLAG_FTF)) {
        dma_interrupt_flag_clear(DMA1, DMA_CH0, DMA_INT_FLAG_FTF);
        timer_disable(TIMER2);
        s_done = true;
    }
}
