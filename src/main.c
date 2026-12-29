
#include "stm32f4xx.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* =========================================
   SMART BUZZER QUIZ GAME
   STM32F411CEU6 - CMSIS
   ========================================= */

#define LCD_ADDR       0x27U
#define LCD_BL         0x08U
#define LCD_EN         0x04U
#define LCD_RS         0x01U

#define ANSWER_TIME    10000U
#define RESET_HOLD     2000U
#define DEBOUNCE       20U

#define CORRECT_POINT  10
#define WRONG_POINT    5

#define PLAYER_MASK    0x0FU

#define LED_MASK ((1U << 0)  | \
                  (1U << 1)  | \
                  (1U << 12) | \
                  (1U << 13))

static const uint8_t led_pins[4] = {
    0, 1, 12, 13
};

/* =========================================
   GAME STATE
   ========================================= */

typedef enum
{
    WAIT_RELEASE,
    READY,
    ANSWERING,
    CORRECT,
    WRONG,
    TIMEOUT
} GameState;

static volatile GameState state = WAIT_RELEASE;

static volatile uint32_t tick_ms = 0;
static volatile int8_t player = -1;

static volatile uint32_t ready_time = 0;
static volatile uint32_t press_time = 0;

static uint32_t reaction_time = 0;
static uint32_t round_number = 1;
static uint32_t result_time = 0;

static int32_t scores[4] = {0};

static uint8_t announced = 0;

static uint8_t buzzer_active = 0;
static uint32_t buzzer_start = 0;
static uint32_t buzzer_duration = 0;

static uint8_t lcd_error = 0;

static char lcd_cache[2][17];

static uint32_t last_lcd = 0;
static uint32_t release_since = 0;

/* =========================================
   SYSTEM CLOCK
   HSI 16 MHz
   ========================================= */

static void Clock_Init(void)
{
    RCC->CR |= RCC_CR_HSION;

    while (!(RCC->CR & RCC_CR_HSIRDY));

    RCC->CFGR &= ~RCC_CFGR_SW;

    while (RCC->CFGR & RCC_CFGR_SWS);

    RCC->CFGR &= ~(RCC_CFGR_HPRE |
                   RCC_CFGR_PPRE1 |
                   RCC_CFGR_PPRE2);

    SystemCoreClockUpdate();
}

/* =========================================
   TIM2 - 1 ms INTERRUPT
   CORRECTED TIMER CONFIGURATION
   ========================================= */

static void Timer2_Init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;

    TIM2->CR1 = 0;

    // 16 MHz / 16 = 1 MHz
    TIM2->PSC = 15;

    // 1 MHz / 1000 = 1000 Hz
    TIM2->ARR = 999;

    TIM2->CNT = 0;

    TIM2->EGR = TIM_EGR_UG;

    TIM2->SR = 0;

    TIM2->DIER = TIM_DIER_UIE;

    NVIC_ClearPendingIRQ(TIM2_IRQn);

    NVIC_SetPriority(TIM2_IRQn, 0);

    NVIC_EnableIRQ(TIM2_IRQn);

    TIM2->CR1 = TIM_CR1_CEN;
}

void TIM2_IRQHandler(void)
{
    if (TIM2->SR & TIM_SR_UIF)
    {
        TIM2->SR = 0;

        tick_ms++;
    }
}

/* =========================================
   DELAY FUNCTIONS
   ========================================= */

static void delay_ms(uint32_t ms)
{
    uint32_t start = tick_ms;

    while ((uint32_t)
           (tick_ms - start) < ms);
}

// Short delay for LCD only
static void delay_us(uint32_t us)
{
    uint32_t start = TIM2->CNT;

    uint32_t elapsed = 0;
    uint32_t previous = start;

    while (elapsed < us)
    {
        uint32_t current = TIM2->CNT;

        if (current >= previous)
        {
            elapsed += current - previous;
        }
        else
        {
            elapsed +=
                (1000U - previous) + current;
        }

        previous = current;
    }
}

/* =========================================
   GPIO INITIALIZATION
   ========================================= */

static void GPIO_Init(void)
{
    RCC->AHB1ENR |=
        RCC_AHB1ENR_GPIOAEN |
        RCC_AHB1ENR_GPIOBEN |
        RCC_AHB1ENR_GPIOCEN;

    // PA0 - PA6: Input
    GPIOA->MODER &= ~0x3FFFU;

    // Internal pull-up
    GPIOA->PUPDR &= ~0x3FFFU;
    GPIOA->PUPDR |= 0x1555U;

    // PB0 PB1 PB12 PB13: Output
    GPIOB->MODER &= ~(
        (3U << 0)  |
        (3U << 2)  |
        (3U << 24) |
        (3U << 26));

    GPIOB->MODER |=
        (1U << 0)  |
        (1U << 2)  |
        (1U << 24) |
        (1U << 26);

    GPIOB->OTYPER &= ~LED_MASK;

    GPIOB->BSRR = LED_MASK << 16;

    // PC13 onboard LED
    GPIOC->MODER &= ~(3U << 26);
    GPIOC->MODER |= (1U << 26);

    GPIOC->BSRR = 1U << 13;
}

/* =========================================
   LED CONTROL
   ========================================= */

static void LED_AllOff(void)
{
    GPIOB->BSRR = LED_MASK << 16;
}

static void LED_On(uint8_t p)
{
    LED_AllOff();

    if (p < 4)
    {
        GPIOB->BSRR = 1U << led_pins[p];
    }
}

/* =========================================
   BUZZER - TIM1 PWM PA8
   ========================================= */

static void Buzzer_Init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;

    GPIOA->MODER &= ~(3U << 16);
    GPIOA->MODER |= (2U << 16);

    GPIOA->AFR[1] &= ~0xFU;
    GPIOA->AFR[1] |= 1U;

    GPIOA->OTYPER &= ~(1U << 8);

    TIM1->CR1 = 0;

    TIM1->PSC = 15;
    TIM1->ARR = 499;
    TIM1->CCR1 = 0;

    TIM1->CCMR1 =
        (6U << 4) | (1U << 3);

    TIM1->CCER = TIM_CCER_CC1E;

    TIM1->BDTR = TIM_BDTR_MOE;

    TIM1->EGR = TIM_EGR_UG;

    TIM1->CR1 =
        TIM_CR1_ARPE |
        TIM_CR1_CEN;
}

static void Buzzer_Stop(void)
{
    TIM1->CCR1 = 0;

    TIM1->EGR = TIM_EGR_UG;

    buzzer_active = 0;
}

static void Buzzer_Play(
    uint32_t frequency,
    uint32_t duration)
{
    if (frequency == 0)
    {
        Buzzer_Stop();
        return;
    }

    uint32_t period =
        1000000U / frequency;

    TIM1->ARR = period - 1U;

    TIM1->CCR1 = period / 2U;

    TIM1->EGR = TIM_EGR_UG;

    buzzer_start = tick_ms;

    buzzer_duration = duration;

    buzzer_active = 1;
}

static void Buzzer_Update(void)
{
    if (buzzer_active &&
        (uint32_t)
        (tick_ms - buzzer_start)
        >= buzzer_duration)
    {
        Buzzer_Stop();
    }
}

/* =========================================
   I2C1
   PB6 = SCL
   PB7 = SDA
   ========================================= */

static void I2C_Init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;

    GPIOB->MODER &= ~(
        (3U << 12) |
        (3U << 14));

    GPIOB->MODER |=
        (2U << 12) |
        (2U << 14);

    GPIOB->OTYPER |=
        (1U << 6) |
        (1U << 7);

    GPIOB->PUPDR &= ~(
        (3U << 12) |
        (3U << 14));

    GPIOB->OSPEEDR |=
        (3U << 12) |
        (3U << 14);

    GPIOB->AFR[0] &= ~(
        (15U << 24) |
        (15U << 28));

    GPIOB->AFR[0] |=
        (4U << 24) |
        (4U << 28);

    RCC->APB1RSTR |=
        RCC_APB1RSTR_I2C1RST;

    RCC->APB1RSTR &=
        ~RCC_APB1RSTR_I2C1RST;

    I2C1->CR1 = 0;

    I2C1->CR2 = 16;

    I2C1->CCR = 80;

    I2C1->TRISE = 17;

    I2C1->OAR1 = 1U << 14;

    I2C1->CR1 = I2C_CR1_PE;
}

/* =========================================
   I2C WITH TIMEOUT
   ========================================= */

static uint8_t I2C_Wait(uint32_t flag)
{
    uint32_t start = tick_ms;

    uint32_t guard = 30000U;

    while (!(I2C1->SR1 & flag))
    {
        if (I2C1->SR1 &
            (I2C_SR1_AF |
             I2C_SR1_BERR |
             I2C_SR1_ARLO))
        {
            return 0;
        }

        if ((uint32_t)
            (tick_ms - start) >= 3U)
        {
            return 0;
        }

        if (--guard == 0)
        {
            return 0;
        }
    }

    return 1;
}

static void I2C_Write(uint8_t data)
{
    if (lcd_error)
        return;

    uint32_t start = tick_ms;

    uint32_t guard = 30000U;

    while (I2C1->SR2 & I2C_SR2_BUSY)
    {
        if ((uint32_t)
            (tick_ms - start) >= 3U)
        {
            goto error;
        }

        if (--guard == 0)
            goto error;
    }

    I2C1->CR1 |= I2C_CR1_START;

    if (!I2C_Wait(I2C_SR1_SB))
        goto error;

    I2C1->DR = LCD_ADDR << 1;

    if (!I2C_Wait(I2C_SR1_ADDR))
        goto error;

    (void)I2C1->SR1;
    (void)I2C1->SR2;

    if (!I2C_Wait(I2C_SR1_TXE))
        goto error;

    I2C1->DR = data;

    if (!I2C_Wait(I2C_SR1_BTF))
        goto error;

    I2C1->CR1 |= I2C_CR1_STOP;

    return;

error:

    I2C1->CR1 |= I2C_CR1_STOP;

    I2C1->SR1 &= ~(
        I2C_SR1_AF |
        I2C_SR1_BERR |
        I2C_SR1_ARLO);

    lcd_error = 1;

    // Onboard LED indicates LCD error
    GPIOC->BSRR = 1U << 29;
}

/* =========================================
   LCD DRIVER
   ========================================= */

static void LCD_Nibble(
    uint8_t nibble,
    uint8_t rs)
{
    if (lcd_error)
        return;

    uint8_t data =
        (nibble & 0xF0U) | LCD_BL;

    if (rs)
        data |= LCD_RS;

    I2C_Write(data);

    I2C_Write(data | LCD_EN);

    delay_us(2);

    I2C_Write(data);

    delay_us(50);
}

static void LCD_Send(
    uint8_t value,
    uint8_t rs)
{
    LCD_Nibble(
        value & 0xF0U, rs);

    LCD_Nibble(
        (value << 4) & 0xF0U, rs);
}

static void LCD_Command(uint8_t command)
{
    if (lcd_error)
        return;

    LCD_Send(command, 0);

    if (command == 0x01 ||
        command == 0x02)
    {
        delay_ms(3);
    }
}

static void LCD_Init(void)
{
    memset(lcd_cache, 0,
           sizeof(lcd_cache));

    delay_ms(100);

    LCD_Nibble(0x30, 0);
    delay_ms(5);

    LCD_Nibble(0x30, 0);
    delay_ms(5);

    LCD_Nibble(0x30, 0);
    delay_ms(5);

    LCD_Nibble(0x20, 0);

    LCD_Command(0x28);
    LCD_Command(0x08);
    LCD_Command(0x01);
    LCD_Command(0x06);
    LCD_Command(0x0C);
}

static void LCD_Line(
    uint8_t row,
    const char *text)
{
    if (lcd_error)
        return;

    char buffer[17];

    memset(buffer, ' ', 16);

    buffer[16] = '\0';

    uint32_t length = strlen(text);

    if (length > 16)
        length = 16;

    memcpy(buffer, text, length);

    // Update changed characters only
    for (uint8_t i = 0; i < 16; i++)
    {
        if (buffer[i] != lcd_cache[row][i])
        {
            LCD_Command(
                (row == 0 ? 0x80 : 0xC0)
                + i);

            LCD_Send(buffer[i], 1);

            if (lcd_error)
                return;

            lcd_cache[row][i] = buffer[i];
        }
    }

    lcd_cache[row][16] = '\0';
}

static void LCD_Show(
    const char *line1,
    const char *line2)
{
    LCD_Line(0, line1);
    LCD_Line(1, line2);
}

/* =========================================
   EXTI - PLAYER BUTTONS
   PA0 PA1 PA2 PA3
   ========================================= */

static void EXTI_Init(void)
{
    RCC->APB2ENR |=
        RCC_APB2ENR_SYSCFGEN;

    SYSCFG->EXTICR[0] &= ~0xFFFFU;

    EXTI->IMR &= ~PLAYER_MASK;

    EXTI->RTSR &= ~PLAYER_MASK;

    EXTI->FTSR |= PLAYER_MASK;

    EXTI->PR = PLAYER_MASK;

    NVIC_SetPriority(EXTI0_IRQn, 1);
    NVIC_SetPriority(EXTI1_IRQn, 1);
    NVIC_SetPriority(EXTI2_IRQn, 1);
    NVIC_SetPriority(EXTI3_IRQn, 1);

    NVIC_EnableIRQ(EXTI0_IRQn);
    NVIC_EnableIRQ(EXTI1_IRQn);
    NVIC_EnableIRQ(EXTI2_IRQn);
    NVIC_EnableIRQ(EXTI3_IRQn);
}

static void Player_Interrupt(uint8_t p)
{
    uint32_t mask = 1U << p;

    if (!(EXTI->PR & mask))
        return;

    EXTI->PR = mask;

    if (state == READY &&
        player == -1 &&
        !(GPIOA->IDR & mask))
    {
        player = p;

        press_time = tick_ms;

        EXTI->IMR &= ~PLAYER_MASK;

        state = ANSWERING;

        GPIOB->BSRR = LED_MASK << 16;

        GPIOB->BSRR =
            1U << led_pins[p];
    }
}

void EXTI0_IRQHandler(void)
{
    Player_Interrupt(0);
}

void EXTI1_IRQHandler(void)
{
    Player_Interrupt(1);
}

void EXTI2_IRQHandler(void)
{
    Player_Interrupt(2);
}

void EXTI3_IRQHandler(void)
{
    Player_Interrupt(3);
}

/* =========================================
   MODERATOR BUTTONS
   PA4 RESET
   PA5 CORRECT
   PA6 WRONG
   ========================================= */

typedef struct
{
    uint8_t raw;
    uint8_t stable;
    uint32_t changed;
} Button;

static Button buttons[3];

static void Buttons_Init(void)
{
    for (uint8_t i = 0; i < 3; i++)
    {
        buttons[i].raw = 1;

        buttons[i].stable = 1;

        buttons[i].changed = tick_ms;
    }
}

// 0 = no event
// 1 = pressed
// 2 = released
static uint8_t Button_Update(uint8_t index)
{
    uint8_t pin = index + 4;

    Button *b = &buttons[index];

    uint8_t current =
        (GPIOA->IDR & (1U << pin))
        ? 1U : 0U;

    if (current != b->raw)
    {
        b->raw = current;

        b->changed = tick_ms;
    }

    if ((uint32_t)
        (tick_ms - b->changed)
        >= DEBOUNCE)
    {
        if (current != b->stable)
        {
            b->stable = current;

            return current == 0 ? 1 : 2;
        }
    }

    return 0;
}

/* =========================================
   SCOREBOARD
   ========================================= */

static void Show_Scoreboard(void)
{
    char line1[32];
    char line2[32];

    snprintf(
        line1, sizeof(line1),
        "P1:%ld P2:%ld",
        (long)scores[0],
        (long)scores[1]);

    snprintf(
        line2, sizeof(line2),
        "P3:%ld P4:%ld",
        (long)scores[2],
        (long)scores[3]);

    LCD_Show(line1, line2);
}

static void Show_Leader(void)
{
    int32_t highest = scores[0];

    uint8_t leader = 0;
    uint8_t tie = 0;

    for (uint8_t i = 1; i < 4; i++)
    {
        if (scores[i] > highest)
        {
            highest = scores[i];

            leader = i;

            tie = 0;
        }
        else if (scores[i] == highest)
        {
            tie = 1;
        }
    }

    char line1[32];
    char line2[32];

    if (tie)
    {
        snprintf(
            line1, sizeof(line1),
            "LEADER: TIE");
    }
    else
    {
        snprintf(
            line1, sizeof(line1),
            "LEADER: P%u",
            (unsigned)(leader + 1));
    }

    snprintf(
        line2, sizeof(line2),
        "SCORE: %ld",
        (long)highest);

    LCD_Show(line1, line2);
}

/* =========================================
   RESET AND NEW ROUND
   ========================================= */

static void New_Round(uint8_t increment)
{
    __disable_irq();

    EXTI->IMR &= ~PLAYER_MASK;

    EXTI->PR = PLAYER_MASK;

    state = WAIT_RELEASE;

    player = -1;

    __enable_irq();

    LED_AllOff();

    Buzzer_Stop();

    announced = 0;

    if (increment)
        round_number++;

    release_since = tick_ms;

    last_lcd = tick_ms;
}

static void Reset_All(void)
{
    for (uint8_t i = 0; i < 4; i++)
    {
        scores[i] = 0;
    }

    round_number = 1;

    New_Round(0);

    LCD_Show(
        "SCORES RESET",
        "ALL PLAYERS: 0");
}

/* =========================================
   ARM PLAYER BUTTONS
   ========================================= */

static void Game_Ready(void)
{
    char line1[32];

    snprintf(
        line1, sizeof(line1),
        "ROUND %02lu",
        (unsigned long)round_number);

    LCD_Show(
        line1,
        "READY TO PLAY");

    __disable_irq();

    EXTI->PR = PLAYER_MASK;

    NVIC_ClearPendingIRQ(EXTI0_IRQn);
    NVIC_ClearPendingIRQ(EXTI1_IRQn);
    NVIC_ClearPendingIRQ(EXTI2_IRQn);
    NVIC_ClearPendingIRQ(EXTI3_IRQn);

    // Recheck buttons before arming
    if ((GPIOA->IDR & PLAYER_MASK)
        == PLAYER_MASK)
    {
        player = -1;

        ready_time = tick_ms;

        state = READY;

        EXTI->IMR |= PLAYER_MASK;
    }

    __enable_irq();

    last_lcd = tick_ms;
}

/* =========================================
   PLAYER SELECTED
   ========================================= */

static void Start_Answer(void)
{
    if (player < 0 || player > 3)
        return;

    announced = 1;

    reaction_time =
        press_time - ready_time;

    // Buzzer before LCD update
    Buzzer_Play(2000, 1000);

    char line1[32];

    snprintf(
        line1, sizeof(line1),
        "PLAYER %d TURN",
        player + 1);

    LCD_Show(
        line1,
        "TIME LEFT: 10s");

    last_lcd = tick_ms;
}

/* =========================================
   CORRECT / WRONG
   ========================================= */

static void Judge_Answer(uint8_t correct)
{
    if (state != ANSWERING ||
        player < 0 ||
        player > 3)
    {
        return;
    }

    char line1[32];
    char line2[32];

    if (correct)
    {
        scores[player] += CORRECT_POINT;

        state = CORRECT;

        Buzzer_Play(3000, 250);

        snprintf(
            line1, sizeof(line1),
            "P%d CORRECT +10",
            player + 1);
    }
    else
    {
        scores[player] -= WRONG_POINT;

        state = WRONG;

        Buzzer_Play(700, 500);

        snprintf(
            line1, sizeof(line1),
            "P%d WRONG -5",
            player + 1);
    }

    result_time = tick_ms;

    last_lcd = tick_ms;

    snprintf(
        line2, sizeof(line2),
        "SCORE: %ld",
        (long)scores[player]);

    LCD_Show(line1, line2);
}

/* =========================================
   TIMEOUT
   ========================================= */

static void Game_Timeout(void)
{
    if (state != ANSWERING)
        return;

    state = TIMEOUT;

    result_time = tick_ms;

    last_lcd = tick_ms;

    Buzzer_Play(500, 800);

    char line1[32];

    snprintf(
        line1, sizeof(line1),
        "P%d TIME OUT",
        player + 1);

    LCD_Show(
        line1,
        "NO SCORE CHANGE");
}

/* =========================================
   COUNTDOWN AND REACTION TIME
   ========================================= */

static void Update_Answer_LCD(void)
{
    uint32_t elapsed =
        tick_ms - press_time;

    if (elapsed >= ANSWER_TIME)
    {
        Game_Timeout();

        return;
    }

    if ((uint32_t)
        (tick_ms - last_lcd) < 250U)
    {
        return;
    }

    last_lcd = tick_ms;

    uint32_t remaining =
        (ANSWER_TIME - elapsed + 999U)
        / 1000U;

    char line1[32];
    char line2[32];

    snprintf(
        line1, sizeof(line1),
        "PLAYER %d TURN",
        player + 1);

    if ((elapsed / 2000U) % 2U == 0)
    {
        snprintf(
            line2, sizeof(line2),
            "TIME LEFT: %lus",
            (unsigned long)remaining);
    }
    else
    {
        snprintf(
            line2, sizeof(line2),
            "REACT: %lums",
            (unsigned long)reaction_time);
    }

    LCD_Show(line1, line2);
}

/* =========================================
   RESULT LCD PAGES
   ========================================= */

static void Update_Result_LCD(void)
{
    if ((uint32_t)
        (tick_ms - last_lcd) < 500U)
    {
        return;
    }

    last_lcd = tick_ms;

    uint32_t page =
        ((tick_ms - result_time) / 2000U)
        % 3U;

    if (page == 1)
    {
        Show_Scoreboard();

        return;
    }

    if (page == 2)
    {
        Show_Leader();

        return;
    }

    if (player < 0 || player > 3)
        return;

    char line1[32];
    char line2[32];

    if (state == CORRECT)
    {
        snprintf(
            line1, sizeof(line1),
            "P%d CORRECT +10",
            player + 1);
    }
    else if (state == WRONG)
    {
        snprintf(
            line1, sizeof(line1),
            "P%d WRONG -5",
            player + 1);
    }
    else
    {
        snprintf(
            line1, sizeof(line1),
            "P%d TIME OUT",
            player + 1);
    }

    snprintf(
        line2, sizeof(line2),
        "SCORE: %ld",
        (long)scores[player]);

    LCD_Show(line1, line2);
}

/* =========================================
   STARTUP ANIMATION
   ========================================= */

static void Startup_Animation(void)
{
    LCD_Show(
        "BUZZER QUIZ GAME",
        "SYSTEM STARTING");

    for (uint8_t i = 0; i < 4; i++)
    {
        LED_On(i);

        Buzzer_Play(
            1500U + i * 300U,
            100U);

        delay_ms(100);

        Buzzer_Stop();

        delay_ms(50);
    }

    LED_AllOff();

    LCD_Show(
        "BUZZER QUIZ GAME",
        "READY TO PLAY");

    delay_ms(500);
}

/* =========================================
   MAIN PROGRAM
   ========================================= */

int main(void)
{
    Clock_Init();

    GPIO_Init();

    Timer2_Init();

    Buzzer_Init();

    I2C_Init();

    LCD_Init();

    EXTI_Init();

    Buttons_Init();

    Startup_Animation();

    New_Round(0);

    uint32_t reset_start = 0;

    uint8_t reset_held = 0;

    uint8_t reset_long_done = 0;

    while (1)
    {
        // Non-blocking buzzer
        Buzzer_Update();

        // Moderator buttons
        uint8_t reset_event =
            Button_Update(0);

        uint8_t correct_event =
            Button_Update(1);

        uint8_t wrong_event =
            Button_Update(2);

        /* =================================
           RESET PRESSED
           ================================= */

        if (reset_event == 1)
        {
            reset_start = tick_ms;

            reset_held = 1;

            reset_long_done = 0;

            __disable_irq();

            EXTI->IMR &= ~PLAYER_MASK;

            state = WAIT_RELEASE;

            player = -1;

            __enable_irq();

            // Immediate LED and buzzer off
            LED_AllOff();

            Buzzer_Stop();

            LCD_Show(
                "RESET PRESSED",
                "RELEASE FOR NEXT");
        }

        /* =================================
           LONG PRESS RESET
           ================================= */

        if (reset_held &&
            !reset_long_done)
        {
            if ((uint32_t)
                (tick_ms - reset_start)
                >= RESET_HOLD)
            {
                Reset_All();

                reset_long_done = 1;
            }
        }

        /* =================================
           RESET RELEASED
           ================================= */

        if (reset_event == 2)
        {
            if (reset_held)
            {
                New_Round(
                    reset_long_done ? 0 : 1);
            }

            reset_held = 0;

            reset_long_done = 0;
        }

        if (reset_held)
            continue;

        /* =================================
           WAIT ALL PLAYER BUTTONS RELEASED
           ================================= */

        if (state == WAIT_RELEASE)
        {
            if ((GPIOA->IDR & PLAYER_MASK)
                != PLAYER_MASK)
            {
                release_since = tick_ms;

                continue;
            }

            if ((uint32_t)
                (tick_ms - release_since)
                >= DEBOUNCE)
            {
                Game_Ready();
            }

            continue;
        }

        /* =================================
           READY
           ================================= */

        if (state == READY)
        {
            // Player input handled by EXTI
            continue;
        }

        /* =================================
           ANSWERING
           ================================= */

        if (state == ANSWERING)
        {
            if (!announced)
            {
                Start_Answer();
            }

            if ((uint32_t)
                (tick_ms - press_time)
                >= ANSWER_TIME)
            {
                Game_Timeout();

                continue;
            }

            if (correct_event == 1)
            {
                Judge_Answer(1);

                continue;
            }

            if (wrong_event == 1)
            {
                Judge_Answer(0);

                continue;
            }

            Update_Answer_LCD();

            continue;
        }

        /* =================================
           RESULT
           ================================= */

        if (state == CORRECT ||
            state == WRONG ||
            state == TIMEOUT)
        {
            Update_Result_LCD();
        }
    }
}
