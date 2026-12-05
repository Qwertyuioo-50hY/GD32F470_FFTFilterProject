#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "gd32f4xx.h"
#include "app_config.h"
#include "systick.h"
#include "uart_port.h"

#define TJC_UART   USART1
#define DBG_UART   USART0
#define RX_BUF_SZ  256U

static volatile uint8_t  s_rx[RX_BUF_SZ];
static volatile uint16_t s_rx_w, s_rx_r;

static void delay_us_approx(uint32_t us)
{
    volatile uint32_t n = us * (SystemCoreClock / 6000000U);
    while(n--) {}
}

static void uart_setup(uint32_t uart, uint32_t baud)
{
    usart_deinit(uart);
    usart_baudrate_set(uart, baud);
    usart_word_length_set(uart, USART_WL_8BIT);
    usart_stop_bit_set(uart, USART_STB_1BIT);
    usart_parity_config(uart, USART_PM_NONE);
    usart_receive_config(uart, USART_RECEIVE_ENABLE);
    usart_transmit_config(uart, USART_TRANSMIT_ENABLE);
    usart_enable(uart);
}

static void tjc_set_baud_clean(uint32_t baud)
{
    while(RESET == usart_flag_get(TJC_UART, USART_FLAG_TC)) {}
    usart_interrupt_disable(TJC_UART, USART_INT_RBNE);
    usart_disable(TJC_UART);
    usart_baudrate_set(TJC_UART, baud);
    (void)usart_data_receive(TJC_UART);
    s_rx_r = s_rx_w = 0U;
    usart_enable(TJC_UART);
    usart_interrupt_enable(TJC_UART, USART_INT_RBNE);
}

static void uart_write(uint32_t uart, const uint8_t *d, uint32_t len)
{
    while(len--) {
        while(RESET == usart_flag_get(uart, USART_FLAG_TBE)) {}
        usart_data_transmit(uart, *d++);
    }
    while(RESET == usart_flag_get(uart, USART_FLAG_TC)) {}
}

void tjc_init(void)
{
    rcu_periph_clock_enable(RCU_GPIOA);
    rcu_periph_clock_enable(RCU_USART1);

    gpio_bit_set(GPIOA, GPIO_PIN_2);
    uart_setup(TJC_UART, TJC_BAUD);
    gpio_af_set(GPIOA, GPIO_AF_7, GPIO_PIN_2 | GPIO_PIN_3);
    gpio_mode_set(GPIOA, GPIO_MODE_AF, GPIO_PUPD_PULLUP, GPIO_PIN_2 | GPIO_PIN_3);
    gpio_output_options_set(GPIOA, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_2);

    (void)usart_data_receive(TJC_UART);
    s_rx_r = s_rx_w = 0U;
    usart_interrupt_enable(TJC_UART, USART_INT_RBNE);
    nvic_irq_enable(USART1_IRQn, 2U, 0U);
}

/* 检测返回值：1=收到屏幕 comok，-1=检测到 TX/RX 短接回环，0=无响应 */
static int tjc_probe_once(uint32_t baud, uint32_t wait_ms)
{
    static const uint8_t pkt[] = "\xff\xff\xff" "connect" "\xff\xff\xff";
    char resp[64];
    uint32_t n = 0U;

    tjc_set_baud_clean(baud);
    delay_1ms(3);
    uart_write(TJC_UART, pkt, sizeof(pkt) - 1U);

    uint32_t t0 = millis();
    while((millis() - t0) < wait_ms) {
        while(s_rx_r != s_rx_w) {
            uint8_t b = s_rx[s_rx_r];
            s_rx_r = (uint16_t)((s_rx_r + 1U) % RX_BUF_SZ);
            if(b >= 0x20U && b < 0x7FU && n < sizeof(resp) - 1U) {
                resp[n++] = (char)b;
                resp[n] = '\0';
                if(strstr(resp, "comok") != NULL) {
                    delay_1ms(15);
                    s_rx_r = s_rx_w = 0U;
                    return 1;
                }
                if(strstr(resp, "connect") != NULL) {
                    return -1;
                }
            }
        }
    }
    return 0;
}

uint32_t tjc_connect(uint32_t target_baud)
{
    static const uint32_t bauds[] = { 9600U, 115200U, 38400U, 57600U };
    uint32_t cur_baud = 0U;

    for(uint32_t i = 0U; i < 4U; i++) {
        int r = tjc_probe_once(bauds[i], (bauds[i] <= 9600U) ? 80U : 40U);
        if(r == 1) {
            cur_baud = bauds[i];
            break;
        }
        if(r == -1) {
            /* PA2 与 PA3 处于回环短接测试状态：直接切到目标波特率，不重复发探测包 */
            break;
        }
    }

    if(cur_baud == 0U) {
        tjc_set_baud_clean(TJC_BAUD);
        delay_1ms(5);
        tjc_cmdf("baud=%lu", (unsigned long)target_baud);
        delay_1ms(30);
        tjc_set_baud_clean(target_baud);
        cur_baud = target_baud;
    } else if(cur_baud != target_baud) {
        tjc_cmdf("baud=%lu", (unsigned long)target_baud);
        delay_1ms(40);
        if(tjc_probe_once(target_baud, 45U) == 1) {
            cur_baud = target_baud;
        } else {
            tjc_set_baud_clean(cur_baud);
        }
    }

    tjc_cmd("bkcmd=0");
    tjc_cmd("sendxy=1");
    delay_1ms(5);
    s_rx_r = s_rx_w = 0U;
    return cur_baud;
}

void USART1_IRQHandler(void)
{
    if(RESET != usart_interrupt_flag_get(TJC_UART, USART_INT_FLAG_RBNE)) {
        uint8_t b = (uint8_t)usart_data_receive(TJC_UART);
        uint16_t nw = (uint16_t)((s_rx_w + 1U) % RX_BUF_SZ);
        if(nw != s_rx_r) {
            s_rx[s_rx_w] = b;
            s_rx_w = nw;
        }
    }
    if(RESET != usart_flag_get(TJC_UART, USART_FLAG_ORERR | USART_FLAG_FERR | USART_FLAG_NERR)) {
        (void)usart_data_receive(TJC_UART);
    }
}

bool tjc_poll_touch(uint16_t *x, uint16_t *y)
{
    static uint8_t win[9];

    while(s_rx_r != s_rx_w) {
        memmove(win, win + 1, 8U);
        win[8] = s_rx[s_rx_r];
        s_rx_r = (uint16_t)((s_rx_r + 1U) % RX_BUF_SZ);

        if(win[0] == 0x67U && win[5] == 0x01U &&
           win[6] == 0xFFU && win[7] == 0xFFU && win[8] == 0xFFU) {
            *x = (uint16_t)(((uint16_t)win[1] << 8) | win[2]);
            *y = (uint16_t)(((uint16_t)win[3] << 8) | win[4]);
            memset(win, 0, sizeof(win));
            return true;
        }
    }
    return false;
}

void tjc_cmd(const char *cmd)
{
    static const uint8_t end[3] = { 0xFF, 0xFF, 0xFF };
    uart_write(TJC_UART, (const uint8_t *)cmd, (uint32_t)strlen(cmd));
    uart_write(TJC_UART, end, 3U);
    delay_us_approx(350U);
}

void tjc_cmdf(const char *fmt, ...)
{
    static const uint8_t end[3] = { 0xFF, 0xFF, 0xFF };
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if(n > 0) {
        uint32_t slen = (n < (int)sizeof(buf)) ? (uint32_t)n : (uint32_t)(sizeof(buf) - 1U);
        uart_write(TJC_UART, (const uint8_t *)buf, slen);
        uart_write(TJC_UART, end, 3U);
        delay_us_approx(350U);
    }
}

void dbg_init(void)
{
    rcu_periph_clock_enable(RCU_GPIOA);
    rcu_periph_clock_enable(RCU_USART0);
    gpio_bit_set(GPIOA, GPIO_PIN_9);
    uart_setup(DBG_UART, DEBUG_BAUD);
    gpio_af_set(GPIOA, GPIO_AF_7, GPIO_PIN_9 | GPIO_PIN_10);
    gpio_mode_set(GPIOA, GPIO_MODE_AF, GPIO_PUPD_PULLUP, GPIO_PIN_9 | GPIO_PIN_10);
    gpio_output_options_set(GPIOA, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_9);
}

void dbg_printf(const char *fmt, ...)
{
    char buf[192];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if(n > 0) {
        uart_write(DBG_UART, (const uint8_t *)buf, (n < (int)sizeof(buf)) ? (uint32_t)n : sizeof(buf) - 1U);
    }
}

int dbg_getc(void)
{
    if(RESET != usart_flag_get(DBG_UART, USART_FLAG_RBNE)) {
        return (int)(usart_data_receive(DBG_UART) & 0xFFU);
    }
    if(RESET != usart_flag_get(DBG_UART, USART_FLAG_ORERR)) {
        (void)usart_data_receive(DBG_UART);
    }
    return -1;
}

char *fmt_fixed(char *buf, float v, uint32_t decimals)
{
    uint32_t scale = 1U;
    for(uint32_t i = 0; i < decimals; i++) scale *= 10U;
    const char *sign = (v < 0.0f) ? "-" : "";
    if(v < 0.0f) v = -v;
    uint32_t t = (uint32_t)(v * (float)scale + 0.5f);
    if(decimals) sprintf(buf, "%s%lu.%0*lu", sign, (unsigned long)(t / scale), (int)decimals, (unsigned long)(t % scale));
    else         sprintf(buf, "%s%lu", sign, (unsigned long)t);
    return buf;
}
