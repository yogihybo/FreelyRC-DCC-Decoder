/* Pin maps from AM32 Inc/targets.h: FREELYRC_F421 and FREELYRC_V2_F421. */
#ifndef BOARD_H
#define BOARD_H
#include "at32f421.h"

/* Common to both: high FETs PA10/PA9/PA8 = TMR1 ch3/ch2/ch1 (active high),
 * low FETs PB1/PB0/PA7 (active high). Motor on A and B, light on C. */
#define A_HIGH_CCR TMR1->c3dt
#define B_HIGH_CCR TMR1->c2dt
#define A_LOW_PORT GPIOB
#define A_LOW_PIN GPIO_PINS_1
#define B_LOW_PORT GPIOB
#define B_LOW_PIN GPIO_PINS_0
#define C_LOW_PORT GPIOA
#define C_LOW_PIN GPIO_PINS_7
#define B_SENSE ADC_CHANNEL_4
#define CURRENT_SENSE ADC_CHANNEL_6
#define TELEMETRY_PIN GPIO_PINS_6 /* PB6 */

#if defined(FREELYRC_V1)
#define TARGET_NAME "FREELYRC_F421"
#define DCC_PORT GPIOB
#define DCC_PIN GPIO_PINS_4
#define DCC_PIN_SOURCE GPIO_PINS_SOURCE4
#define DCC_MUX GPIO_MUX_1
#define DCC_TMR TMR3
#define DCC_TMR_CLOCK CRM_TMR3_PERIPH_CLOCK
#define DCC_IRQn TMR3_GLOBAL_IRQn
#define DCC_IRQHandler TMR3_GLOBAL_IRQHandler
#define A_SENSE ADC_CHANNEL_0
#define LED_PAD GPIO_PINS_8 /* PB8 */
#elif defined(FREELYRC_V2)
#define TARGET_NAME "FREELYRC_V2_F421"
#define DCC_PORT GPIOA
#define DCC_PIN GPIO_PINS_2
#define DCC_PIN_SOURCE GPIO_PINS_SOURCE2
#define DCC_MUX GPIO_MUX_0
#define DCC_TMR TMR15
#define DCC_TMR_CLOCK CRM_TMR15_PERIPH_CLOCK
#define DCC_IRQn TMR15_GLOBAL_IRQn
#define DCC_IRQHandler TMR15_GLOBAL_IRQHandler
#define A_SENSE ADC_CHANNEL_5
#define LED_PAD GPIO_PINS_7 /* PB7 */
#else
#error "Define FREELYRC_V1 or FREELYRC_V2"
#endif

#define CV_PAGE0 0x08007000u /* keep in step with link.ld */
#define CV_PAGE1 0x08007400u
#endif
