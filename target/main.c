/* DCC decoder firmware for FreelyRC AM32 ESCs (AT32F421, 120MHz). */
#include "board.h"
#include "../core/cvstore.h"
#include "../core/throttle.h"

#define PWM_TOP 5000                 /* 24kHz */
#define PWM_MAX (PWM_TOP * 95 / 100) /* the high-side driver needs off time */

const char file_name[32] __attribute__((section(".file_name"), used)) = TARGET_NAME;

static decoder_t dec;
static cvstore_t store;
static throttle_t throttle;
static volatile uint32_t ms;

void SysTick_Handler(void) { ms++; }
void _init(void) {} /* called by the startup file */

/* Any fault: all FETs off, then let the watchdog restart us. */
void HardFault_Handler(void)
{
    TMR1->brk_bit.oen = FALSE;
    A_LOW_PORT->clr = A_LOW_PIN;
    B_LOW_PORT->clr = B_LOW_PIN;
    C_LOW_PORT->clr = C_LOW_PIN;
    for (;;) {}
}

static void delay_us(uint32_t us)
{
    uint32_t start = DWT->CYCCNT;
    while (DWT->CYCCNT - start < us * 120) {}
}

/* ---- DCC input: every edge is time-stamped by a 1MHz timer ---- */

#define QUEUE 8
static dcc_rx_t rx;
static dcc_packet_t queue[QUEUE];
static volatile uint8_t q_in, q_out;

void DCC_IRQHandler(void)
{
    static uint16_t last;
    if (DCC_TMR->ists & TMR_C1_FLAG) {
        uint16_t t = (uint16_t)DCC_TMR->c1dt;
        DCC_TMR->ists = ~TMR_C1_FLAG;
        if (dcc_rx_edge(&rx, (uint16_t)(t - last))) {
            uint8_t next = (q_in + 1) % QUEUE;
            if (next != q_out) {
                queue[q_in] = rx.pkt;
                q_in = next;
            }
        }
        last = t;
    }
}

static void dcc_init(void)
{
    gpio_init_type g;
    tmr_input_config_type c;

    dcc_rx_init(&rx);
    crm_periph_clock_enable(DCC_TMR_CLOCK, TRUE);
    tmr_reset(DCC_TMR);
    gpio_default_para_init(&g);
    g.gpio_pins = DCC_PIN;
    g.gpio_mode = GPIO_MODE_MUX;
    g.gpio_pull = GPIO_PULL_NONE;
    gpio_init(DCC_PORT, &g);
    gpio_pin_mux_config(DCC_PORT, DCC_PIN_SOURCE, DCC_MUX);

    tmr_base_init(DCC_TMR, 0xFFFF, 119);
    tmr_input_default_para_init(&c);
    c.input_channel_select = TMR_SELECT_CHANNEL_1;
    c.input_mapped_select = TMR_CC_CHANNEL_MAPPED_DIRECT;
    c.input_polarity_select = TMR_INPUT_BOTH_EDGE;
    c.input_filter_value = 0xF; /* about 2us at 120MHz */
    tmr_input_channel_init(DCC_TMR, &c, TMR_CHANNEL_INPUT_DIV_1);
    DCC_TMR->ists = 0;
    tmr_interrupt_enable(DCC_TMR, TMR_C1_INT, TRUE);
    NVIC_SetPriority(DCC_IRQn, 0);
    NVIC_EnableIRQ(DCC_IRQn);
    tmr_counter_enable(DCC_TMR, TRUE);
}

/* ---- Motor bridge ----
 * The high FET of one leg is PWMed while the low FET of the other is held on.
 * A leg's low FET is only ever on while its own high FET has zero duty. */

static int8_t bridge_dir;

static void bridge_off(void)
{
    A_HIGH_CCR = 0;
    B_HIGH_CCR = 0;
    delay_us(100); /* the compare registers load at the next PWM period */
    A_LOW_PORT->clr = A_LOW_PIN;
    B_LOW_PORT->clr = B_LOW_PIN;
    delay_us(5);
    bridge_dir = 0;
}

static void bridge_set(int32_t duty) /* -FULL_SCALE..FULL_SCALE */
{
    int8_t dir = (int8_t)((duty > 0) - (duty < 0));
    uint32_t ccr = (uint32_t)(duty < 0 ? -duty : duty) * PWM_TOP / FULL_SCALE;
    if (ccr > PWM_MAX) ccr = PWM_MAX;
    if (dir == 0) {
        if (bridge_dir) bridge_off();
        return;
    }
    if (dir != bridge_dir) {
        bridge_off();
        if (dir > 0) B_LOW_PORT->scr = B_LOW_PIN;
        else A_LOW_PORT->scr = A_LOW_PIN;
        delay_us(5);
        bridge_dir = dir;
    }
    if (dir > 0) A_HIGH_CCR = ccr;
    else B_HIGH_CCR = ccr;
}

static void output_pin(gpio_type *port, uint32_t pin)
{
    gpio_init_type g;
    port->clr = pin;
    gpio_default_para_init(&g);
    g.gpio_pins = pin;
    g.gpio_mode = GPIO_MODE_OUTPUT;
    g.gpio_pull = GPIO_PULL_DOWN;
    gpio_init(port, &g);
}

static void bridge_init(void)
{
    gpio_init_type g;

    output_pin(A_LOW_PORT, A_LOW_PIN);
    output_pin(B_LOW_PORT, B_LOW_PIN);
    output_pin(C_LOW_PORT, C_LOW_PIN);
    output_pin(GPIOA, GPIO_PINS_8 | GPIO_PINS_9 | GPIO_PINS_10);
    output_pin(GPIOB, LED_PAD | TELEMETRY_PIN);

    crm_periph_clock_enable(CRM_TMR1_PERIPH_CLOCK, TRUE);
    tmr_reset(TMR1);
    tmr_base_init(TMR1, PWM_TOP - 1, 0);
    TMR1->cm1 = 0x6800; /* channel 2: PWM mode 1, buffered */
    TMR1->cm2 = 0x0068; /* channel 3: same */
    A_HIGH_CCR = 0;
    B_HIGH_CCR = 0;
    tmr_period_buffer_enable(TMR1, TRUE);
    TMR1->swevt = TMR_OVERFLOW_SWTRIG;
    tmr_channel_enable(TMR1, TMR_SELECT_CHANNEL_2, TRUE);
    tmr_channel_enable(TMR1, TMR_SELECT_CHANNEL_3, TRUE);
    tmr_output_enable(TMR1, TRUE);
    tmr_counter_enable(TMR1, TRUE);

    /* Hand the A and B high FETs to the timer. C high stays off for good. */
    gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE9, GPIO_MUX_2);
    gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE10, GPIO_MUX_2);
    gpio_default_para_init(&g);
    g.gpio_pins = GPIO_PINS_9 | GPIO_PINS_10;
    g.gpio_mode = GPIO_MODE_MUX;
    g.gpio_pull = GPIO_PULL_DOWN;
    gpio_init(GPIOA, &g);
}

/* ---- Analogue ---- */

static void adc_init(void)
{
    gpio_init_type g;
    adc_base_config_type a;

    gpio_default_para_init(&g);
    g.gpio_pins = GPIO_PINS_0 | GPIO_PINS_4 | GPIO_PINS_5 | GPIO_PINS_6;
    g.gpio_mode = GPIO_MODE_ANALOG;
    gpio_init(GPIOA, &g);

    crm_periph_clock_enable(CRM_ADC1_PERIPH_CLOCK, TRUE);
    crm_adc_clock_div_set(CRM_ADC_DIV_16);
    adc_reset(ADC1);
    adc_base_default_para_init(&a);
    a.sequence_mode = FALSE;
    a.repeat_mode = FALSE;
    a.data_align = ADC_RIGHT_ALIGNMENT;
    a.ordinary_channel_length = 1;
    adc_base_config(ADC1, &a);
    adc_ordinary_conversion_trigger_set(ADC1, ADC12_ORDINARY_TRIG_SOFTWARE, TRUE);
    adc_enable(ADC1, TRUE);
    delay_us(20);
    adc_calibration_init(ADC1);
    while (adc_calibration_init_status_get(ADC1)) {}
    adc_calibration_start(ADC1);
    while (adc_calibration_status_get(ADC1)) {}
}

/* Mean of n samples, about 6us each */
static int32_t adc_read(adc_channel_select_type ch, int n)
{
    int32_t sum = 0;
    adc_ordinary_channel_set(ADC1, ch, 1, ADC_SAMPLETIME_28_5);
    for (int i = 0; i < n; i++) {
        adc_flag_clear(ADC1, ADC_CCE_FLAG);
        adc_ordinary_software_trigger_enable(ADC1, TRUE);
        while (!adc_flag_get(ADC1, ADC_CCE_FLAG)) {}
        sum += (int32_t)(ADC1->odt & 0xFFFF);
    }
    return sum / n;
}

static int32_t rail_counts;   /* supply voltage as seen by a phase sense pin */
static int32_t current_zero;

/* With B floating no motor current can flow, so driving A high shows what the
 * unknown phase divider makes of the full supply voltage. */
static void sense_calibrate(void)
{
    bridge_off();
    current_zero = adc_read(CURRENT_SENSE, 16);
    A_LOW_PORT->scr = A_LOW_PIN; /* charge the high-side driver */
    delay_us(50);
    A_LOW_PORT->clr = A_LOW_PIN;
    delay_us(5);
    A_HIGH_CCR = PWM_TOP; /* fully on, briefly */
    delay_us(100);
    rail_counts = adc_read(A_SENSE, 8);
    bridge_off();
    if (rail_counts < 200) rail_counts = 1600; /* implausible: assume 11:1 at 14V */
}

static int32_t read_bemf(void)
{
    int32_t full = dec.cv[CV_EMF_SCALE - 1] * 16;
    if (!full) full = rail_counts * 7 / 8;
    if (bridge_dir == 0) return 0;
    A_HIGH_CCR = 0;
    B_HIGH_CCR = 0;
    delay_us(45 + dec.cv[CV_EMF_DELAY - 1] * 10u);
    int32_t v = adc_read(bridge_dir > 0 ? A_SENSE : B_SENSE, 8) * FULL_SCALE / full;
    return v > FULL_SCALE ? FULL_SCALE : v;
}

/* ---- CV storage ---- */

static uint32_t saved_ms;

static void fl_erase(int p)
{
    flash_unlock();
    flash_sector_erase(p ? CV_PAGE1 : CV_PAGE0);
    flash_lock();
}
static void fl_program(int p, unsigned word, uint32_t v)
{
    flash_unlock();
    flash_word_program((p ? CV_PAGE1 : CV_PAGE0) + word * 4, v);
    flash_lock();
}
static void cv_save(const uint8_t *cv)
{
    cvstore_save(&store, cv);
    saved_ms = ms;
}

/* Service-mode acknowledge: 6ms of motor current, both ways so it stays put */
static void ack(void)
{
    bridge_set(FULL_SCALE);
    delay_us(3000);
    bridge_set(-FULL_SCALE);
    delay_us(3000);
    bridge_off();
}

/* ---- Control ---- */

static void pin_set(gpio_type *port, uint32_t pin, bool on)
{
    if (on) port->scr = pin;
    else port->clr = pin;
}

static void control_step(void)
{
    static uint8_t over;
    static bool tripped;
    uint8_t limit = dec.cv[CV_TRIP - 1];

    if (bridge_dir && limit && adc_read(CURRENT_SENSE, 8) - current_zero > limit) {
        if (++over >= 10) tripped = true; /* 100ms */
    } else {
        over = 0;
    }
    if (dec.speed == 0) tripped = false; /* turn the throttle to zero to reset */

    if (tripped) {
        throttle.speed_q8 = throttle.integral = 0;
        bridge_set(0);
    } else {
        bridge_set(throttle_update(&throttle, &dec, read_bemf()));
    }

    pin_set(C_LOW_PORT, C_LOW_PIN, dec.functions & 1u << 0);
    pin_set(GPIOB, LED_PAD, dec.functions & 1u << 1);
    pin_set(GPIOB, TELEMETRY_PIN, dec.functions & 1u << 2);
}

static void clock_init(void)
{
    flash_psr_set(FLASH_WAIT_CYCLE_3);
    crm_reset();
    crm_clock_source_enable(CRM_CLOCK_SOURCE_HICK, TRUE);
    while (crm_flag_get(CRM_HICK_STABLE_FLAG) != SET) {}
    crm_pll_config(CRM_PLL_SOURCE_HICK, CRM_PLL_MULT_30); /* 4MHz x 30 */
    crm_clock_source_enable(CRM_CLOCK_SOURCE_PLL, TRUE);
    while (crm_flag_get(CRM_PLL_STABLE_FLAG) != SET) {}
    crm_ahb_div_set(CRM_AHB_DIV_1);
    crm_apb2_div_set(CRM_APB2_DIV_1);
    crm_apb1_div_set(CRM_APB1_DIV_1);
    crm_auto_step_mode_enable(TRUE);
    crm_sysclk_switch(CRM_SCLK_PLL);
    while (crm_sysclk_switch_status_get() != CRM_SCLK_PLL) {}
    crm_auto_step_mode_enable(FALSE);
    system_core_clock_update();
}

int main(void)
{
    clock_init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    crm_periph_clock_enable(CRM_GPIOA_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_GPIOB_PERIPH_CLOCK, TRUE);
    bridge_init();
    adc_init();

    store.page[0] = (const volatile uint32_t *)CV_PAGE0;
    store.page[1] = (const volatile uint32_t *)CV_PAGE1;
    store.erase = fl_erase;
    store.program = fl_program;
    if (!cvstore_load(&store, dec.cv)) {
        decoder_defaults(dec.cv);
        cvstore_save(&store, dec.cv);
    }
    dec.cv_save = cv_save;
    dec.ack = ack;
    decoder_init(&dec);
    sense_calibrate();

    SysTick_Config(120000);
    dcc_init();
    __enable_irq(); /* the bootloader jumps here with interrupts off */

    wdt_register_write_enable(TRUE);
    wdt_divider_set(WDT_CLK_DIV_32);
    wdt_reload_value_set(1250); /* about 1s */
    wdt_counter_reload();
    wdt_enable();

    uint32_t next = ms;
    for (;;) {
        wdt_counter_reload();
        while (q_out != q_in) {
            dcc_packet_t p = queue[q_out];
            q_out = (q_out + 1) % QUEUE;
            decoder_packet(&dec, &p, ms);
        }
        if ((int32_t)(ms - next) >= 0) {
            next = ms + THROTTLE_PERIOD_MS;
            decoder_tick(&dec, ms);
            control_step();
            if (bridge_dir == 0 && dec.speed == 0 && ms - saved_ms > 300)
                cvstore_prepare(&store);
        }
    }
}
