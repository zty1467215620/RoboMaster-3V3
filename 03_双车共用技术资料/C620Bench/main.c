#include "can.h"
#include "feedback.h"

#ifdef M2006_CHASSIS
#include "chassis.h"
static Chassis chassis;
#endif
#ifdef C620_BENCH_REMOTE
#include "remote.h"
#endif

#ifdef C620_BENCH_JOG
#include "jog.h"
#define JOG_FEEDBACK_LIMIT_MS 20U
#define JOG_TX_PERIOD_MS 5U
#define JOG_CAN_ERROR_FLAGS (CAN_ESR_BOFF | CAN_ESR_EPVF | CAN_ESR_EWGF)
static uint8_t jog_id;
static bool jog_tx_fault;
#endif

#define FIRST_FEEDBACK_ID 0x201U
#define C620_ID_COUNT 8U
#define LED_PINS (LED_R_Pin | LED_G_Pin | LED_B_Pin)

// Debugger watch variables. Array index 0 corresponds to C620 ID 1.
volatile C620Feedback c620_feedback[C620_ID_COUNT];
volatile uint32_t c620_active_ids;
volatile uint32_t c620_can_esr;
volatile uint32_t c620_rx_overruns;

static void InitClock(void)
{
    RCC_OscInitTypeDef oscillator = {0};
    RCC_ClkInitTypeDef clock = {0};

    // C board: 12 MHz HSE -> 168 MHz SYSCLK -> 42 MHz APB1 for CAN.
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    oscillator.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    oscillator.HSEState = RCC_HSE_ON;
    oscillator.PLL.PLLState = RCC_PLL_ON;
    oscillator.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    oscillator.PLL.PLLM = 6;
    oscillator.PLL.PLLN = 168;
    oscillator.PLL.PLLP = RCC_PLLP_DIV2;
    oscillator.PLL.PLLQ = 7;
    if (HAL_RCC_OscConfig(&oscillator) != HAL_OK) {
        Error_Handler();
    }

    clock.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                      RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clock.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clock.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clock.APB1CLKDivider = RCC_HCLK_DIV4;
    clock.APB2CLKDivider = RCC_HCLK_DIV2;
    if (HAL_RCC_ClockConfig(&clock, FLASH_LATENCY_5) != HAL_OK) {
        Error_Handler();
    }
}

#ifdef M2006_CHASSIS
static CAN_HandleTypeDef *const motor_can = &hcan2;
#else
static CAN_HandleTypeDef *const motor_can = &hcan1;
#endif

static void InitCan(void)
{
    CAN_FilterTypeDef filter = {0};

    // Normal mode acknowledges received CAN frames. RX FIFO0 is polled.
    // CAN1 and CAN2 share the filter banks. Banks 14 through 27 belong to CAN2.
    filter.SlaveStartFilterBank = 14;
#ifdef M2006_CHASSIS
    MX_CAN2_Init();
    HAL_NVIC_DisableIRQ(CAN2_RX0_IRQn);
    filter.FilterBank = filter.SlaveStartFilterBank;
#else
    MX_CAN1_Init();
    HAL_NVIC_DisableIRQ(CAN1_RX0_IRQn);
    filter.FilterBank = 0;
#endif
    filter.FilterMode = CAN_FILTERMODE_IDMASK;
    filter.FilterScale = CAN_FILTERSCALE_32BIT;
    filter.FilterIdHigh = 0x200U << 5;
    filter.FilterMaskIdHigh = 0x7F0U << 5;
    filter.FilterMaskIdLow = CAN_ID_EXT | CAN_RTR_REMOTE;
    filter.FilterFIFOAssignment = CAN_RX_FIFO0;
    filter.FilterActivation = ENABLE;
    if (HAL_CAN_ConfigFilter(motor_can, &filter) != HAL_OK || HAL_CAN_Start(motor_can) != HAL_OK) {
        Error_Handler();
    }
}

static void ReadFeedback(void)
{
    const uint32_t pending = HAL_CAN_GetRxFifoFillLevel(motor_can, CAN_RX_FIFO0);
    for (uint32_t n = 0; n < pending; ++n) {
        CAN_RxHeaderTypeDef frame;
        uint8_t data[8];
#ifdef C620_BENCH_REMOTE
        const CAN_FIFOMailBox_TypeDef *mailbox = &motor_can->Instance->sFIFOMailBox[0];
        const uint32_t identifier = mailbox->RIR;
        frame.IDE = identifier & CAN_RI0R_IDE;
        frame.RTR = identifier & CAN_RI0R_RTR;
        frame.StdId = identifier >> 21;
        frame.DLC = mailbox->RDTR & CAN_RDT0R_DLC;
        const uint32_t low = mailbox->RDLR;
        const uint32_t high = mailbox->RDHR;
        for (unsigned i = 0; i < 4; ++i) {
            data[i] = (uint8_t)(low >> (8 * i));
            data[i + 4] = (uint8_t)(high >> (8 * i));
        }
        // Store only RFOM. A read-modify-write also clears the W1C overrun flag.
        motor_can->Instance->RF0R = CAN_RF0R_RFOM0;
#else
        if (HAL_CAN_GetRxMessage(motor_can, CAN_RX_FIFO0, &frame, data) != HAL_OK) {
            return;
        }
#endif
        if (frame.IDE == CAN_ID_STD && frame.RTR == CAN_RTR_DATA && frame.DLC == sizeof(data) &&
            frame.StdId >= FIRST_FEEDBACK_ID && frame.StdId < FIRST_FEEDBACK_ID + C620_ID_COUNT) {
            C620Feedback_Update(&c620_feedback[frame.StdId - FIRST_FEEDBACK_ID], data, HAL_GetTick());
        }
    }
}

static void ShowStatus(void)
{
    const uint32_t now = HAL_GetTick();
    uint32_t active = 0;
    uint32_t seen = 0;

    for (uint32_t n = 0; n < C620_ID_COUNT; ++n) {
        if (c620_feedback[n].frame_count != 0) {
            seen |= 1U << n;
        }
        if (C620Feedback_IsFresh(&c620_feedback[n], now)) {
            active |= 1U << n;
        }
    }
    c620_active_ids = active;
    c620_can_esr = motor_can->Instance->ESR;
    if (__HAL_CAN_GET_FLAG(motor_can, CAN_FLAG_FOV0)) {
        ++c620_rx_overruns;
        __HAL_CAN_CLEAR_FLAG(motor_can, CAN_FLAG_FOV0);
    }

    uint32_t color = LED_B_Pin;
    if ((c620_can_esr & (CAN_ESR_BOFF | CAN_ESR_EPVF)) || (seen != 0 && active == 0)) {
        color = LED_R_Pin;
    } else if (active == 1U) {
        color = LED_G_Pin;
    } else if (active != 0) {
        color = LED_R_Pin | LED_G_Pin;
    }
#ifdef C620_BENCH_JOG
    jog_id = C620Jog_SelectId(seen, active);
    if (jog_tx_fault || c620_rx_overruns != 0 || (c620_can_esr & JOG_CAN_ERROR_FLAGS)) {
        color = LED_R_Pin;
    } else if (active != 0) {
        color = jog_id != 0 ? LED_G_Pin : LED_R_Pin | LED_G_Pin;
    }
#endif
    GPIOH->BSRR = ((LED_PINS & ~color) << 16) | color;
}

#ifdef C620_BENCH_JOG
static void InitJogKey(void)
{
    GPIO_InitTypeDef key = {0};
    __HAL_RCC_GPIOA_CLK_ENABLE();
    key.Pin = KEY_Pin;
    key.Mode = GPIO_MODE_INPUT;
    key.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(KEY_GPIO_Port, &key);
}

static void UpdateJog(void)
{
    static C620Jog jog;
    static bool last_command_drove;
    static uint32_t last_tx_ms;
    const uint32_t now = HAL_GetTick();
    const volatile C620Feedback *feedback = jog_id != 0 ? &c620_feedback[jog_id - 1] : NULL;
    const bool fresh = feedback && (uint32_t)(now - feedback->last_rx_ms) < JOG_FEEDBACK_LIMIT_MS;
    const bool link_ok = fresh && c620_rx_overruns == 0 &&
                         (c620_can_esr & JOG_CAN_ERROR_FLAGS) == 0;
    const bool key_pressed = HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin) == GPIO_PIN_RESET;
    const bool drive = C620Jog_Step(&jog, now, key_pressed, link_ok && !jog_tx_fault,
                                    feedback ? feedback->rotor_rpm : 0);

    // A silent bus at power-up may have no peer to acknowledge a frame yet.
    if (!fresh && !last_command_drove) {
        return;
    }
    if (drive == last_command_drove && now - last_tx_ms < JOG_TX_PERIOD_MS) {
        return;
    }

    // Keep at most one frame pending and cancel any queued torque on release.
    if (HAL_CAN_GetTxMailboxesFreeLevel(motor_can) != 3) {
        if (!drive && last_command_drove) {
            HAL_CAN_AbortTxRequest(motor_can, CAN_TX_MAILBOX0 | CAN_TX_MAILBOX1 | CAN_TX_MAILBOX2);
        } else {
            jog_tx_fault = true;
        }
        return;
    }

    CAN_TxHeaderTypeDef frame = {0};
    uint32_t mailbox;
    uint8_t data[8];
    frame.StdId = 0x200;
    frame.IDE = CAN_ID_STD;
    frame.RTR = CAN_RTR_DATA;
    frame.DLC = sizeof(data);
    C620Jog_Encode(jog_id, drive, data);
    if (HAL_CAN_AddTxMessage(motor_can, &frame, data, &mailbox) != HAL_OK) {
        jog_tx_fault = true;
        return;
    }
    last_command_drove = drive;
    last_tx_ms = now;
}
#endif

#ifdef C620_BENCH_REMOTE
enum {
    REMOTE_FEEDBACK_MS = 20U,
    REMOTE_CONTROL_MS = 5U,
#ifdef C620_TUNE
    REMOTE_STATUS_MS = 25U,
#else
    REMOTE_STATUS_MS = 50U,
#endif
};

#ifndef M2006_CHASSIS
static void InitRemoteUart(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_RNG_CLK_ENABLE();
    RNG->CR = RNG_CR_RNGEN;
    GPIO_InitTypeDef pin = {
        .Pin = GPIO_PIN_9,
        .Mode = GPIO_MODE_AF_PP,
        .Pull = GPIO_PULLUP,
        .Speed = GPIO_SPEED_FREQ_HIGH,
        .Alternate = GPIO_AF7_USART1,
    };
    HAL_GPIO_Init(GPIOA, &pin);
    pin.Pin = GPIO_PIN_7;
    HAL_GPIO_Init(GPIOB, &pin);
    // C-board UART2 header uses USART1 on the 84 MHz APB2 bus.
    USART1->BRR = (HAL_RCC_GetPCLK2Freq() + 57600U) / 115200U;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
}

#endif

static void UpdateRemote(void)
{
    static uint32_t last_control_ms;
#ifdef M2006_CHASSIS
    C620Remote *controller = &chassis.motor;
#else
    static C620Remote remote;
    C620Remote *controller = &remote;
    static uint32_t last_status_ms;
#endif
    static bool tx_fault;
    static bool zero_required;
    static uint32_t previous_zero_tx_ok;
#ifndef M2006_CHASSIS
#ifdef C620_WEB_STATUS
#ifdef C620_TUNE
    enum { EXT_SIZE = 69 };
#else
    enum { EXT_SIZE = 29 };
#endif
    static uint32_t sequence;
#else
    enum { EXT_SIZE = 0 };
#endif
    static uint8_t status[EXT_SIZE + C620_REMOTE_STATUS_SIZE], status_position = sizeof(status);
    const uint32_t uart_status = USART1->SR;
    const uint32_t uart_errors = USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE;
#endif
    const uint32_t now = HAL_GetTick();
    const uint32_t can_errors = CAN_ESR_BOFF | CAN_ESR_EPVF | CAN_ESR_EWGF;
    uint8_t online = 0;
    int16_t rpm[4];
    for (unsigned i = 0; i < 4; ++i) {
        const volatile C620Feedback *feedback = &c620_feedback[i];
        if (feedback->frame_count != 0 && now - feedback->last_rx_ms < REMOTE_FEEDBACK_MS) {
            online |= (uint8_t)(1U << i);
        }
        rpm[i] = feedback->rotor_rpm;
    }
    const bool healthy = online == 0x0f && (c620_can_esr & can_errors) == 0 &&
                         c620_rx_overruns == 0 && !tx_fault;
#ifndef M2006_CHASSIS
    if ((uart_status & uart_errors) != 0) {
        (void)USART1->DR;
        remote.reason = 5;
        C620Remote_Disarm(controller);
    } else if ((uart_status & USART_SR_RXNE) != 0) {
        C620Remote_Byte(&remote, (uint8_t)USART1->DR, now, healthy, rpm);
    }

#endif
    if (now - last_control_ms >= REMOTE_CONTROL_MS) {
        int16_t current[4];
        last_control_ms = now;
#ifdef M2006_CHASSIS
        ChassisStep(&chassis, &dr16, now, healthy, rpm, current);
#else
        C620Remote_Tick(controller, now, healthy, rpm, current);
#endif

        if (previous_zero_tx_ok != 0 && (motor_can->Instance->TSR & previous_zero_tx_ok) != 0) {
            zero_required = false;
        }
        // Keep a single frame pending. A stalled mailbox may contain prior torque.
        if (HAL_CAN_GetTxMailboxesFreeLevel(motor_can) != 3) {
            HAL_CAN_AbortTxRequest(motor_can, CAN_TX_MAILBOX0 | CAN_TX_MAILBOX1 | CAN_TX_MAILBOX2);
            controller->reason = 6;
            C620Remote_Disarm(controller);
            tx_fault = true;
        } else if ((online != 0 || zero_required) && (c620_can_esr & CAN_ESR_BOFF) == 0) {
            CAN_TxHeaderTypeDef frame = {
                .StdId = 0x200,
                .IDE = CAN_ID_STD,
                .RTR = CAN_RTR_DATA,
                .DLC = 8,
            };
            uint32_t mailbox;
            uint8_t data[8];
            C620Remote_Can(current, data);
            tx_fault = HAL_CAN_AddTxMessage(motor_can, &frame, data, &mailbox) != HAL_OK;
            previous_zero_tx_ok = 0;
            if (tx_fault) {
                controller->reason = 6;
                C620Remote_Disarm(controller);
            } else if (current[0] || current[1] || current[2] || current[3]) {
                zero_required = true;
            } else if (zero_required) {
                previous_zero_tx_ok = mailbox == CAN_TX_MAILBOX0 ? CAN_TSR_TXOK0 :
                    mailbox == CAN_TX_MAILBOX1 ? CAN_TSR_TXOK1 : CAN_TSR_TXOK2;
            }
        }
    }
#ifndef M2006_CHASSIS
    if (status_position == sizeof(status) && now - last_status_ms >= REMOTE_STATUS_MS) {
        last_status_ms = now;
        const uint32_t rng_status = RNG->SR;
        const uint32_t offer = (rng_status & (RNG_SR_DRDY | RNG_SR_CECS | RNG_SR_SECS)) == RNG_SR_DRDY ?
            RNG->DR : 0;
        C620Remote_Offer(&remote, offer, now);
#ifdef C620_WEB_STATUS
        status[0] = 0xc6;
        status[1] = 0x22;
        ++sequence;
        for (unsigned j = 0; j < 4; ++j) {
            status[2+j] = (uint8_t)(offer >> (8*j));
            status[6+j] = (uint8_t)(now >> (8*j));
            status[10+j] = (uint8_t)(sequence >> (8*j));
            uint16_t raw = (uint16_t)c620_feedback[j].torque_current_raw;
            status[14+2*j] = (uint8_t)raw;
            status[15+2*j] = (uint8_t)(raw >> 8);
            status[22+j] = c620_feedback[j].temperature_c;
        }
        if (remote.reason == 2)
            remote.reason = online != 0x0f ? 7 : 6;
        status[26] = remote.reason;
        uint16_t crc = C620Remote_Crc(status, 27);
        status[27] = (uint8_t)crc;
        status[28] = (uint8_t)(crc >> 8);
#ifdef C620_TUNE
        C620Remote_Gains(&remote, status + 29);
#endif
#endif
        C620Remote_Status(&remote, online, healthy && !tx_fault, rpm, status + EXT_SIZE);
        status_position = 0;
    }
    if (status_position < sizeof(status) && (uart_status & USART_SR_TXE) != 0) {
        USART1->DR = status[status_position++];
    }
#endif
}
#endif

void SysTick_Handler(void)
{
    HAL_IncTick();
}

void Error_Handler(void)
{
    GPIOH->BSRR = ((uint32_t)(LED_G_Pin | LED_B_Pin) << 16) | LED_R_Pin;
    for (;;) {
        __WFI();
    }
}

int main(void)
{
    GPIO_InitTypeDef leds = {0};
    __HAL_RCC_GPIOH_CLK_ENABLE();
    leds.Pin = LED_PINS;
    leds.Mode = GPIO_MODE_OUTPUT_PP;
    HAL_GPIO_Init(GPIOH, &leds);

    if (HAL_Init() != HAL_OK) {
        Error_Handler();
    }
    InitClock();
#ifdef DR16_MONITOR
    extern void MonitorDR16(void);
    MonitorDR16();
    return 0;
#endif
    InitCan();
#ifdef C620_BENCH_JOG
    InitJogKey();
#endif
#ifdef M2006_CHASSIS
    Dr16Init();
#elif defined(C620_BENCH_REMOTE)
    InitRemoteUart();
#endif

    for (;;) {
#ifdef M2006_CHASSIS
        Dr16Poll();
#endif
        ReadFeedback();
        ShowStatus();
#ifdef C620_BENCH_JOG
        UpdateJog();
#endif
#ifdef C620_BENCH_REMOTE
        UpdateRemote();
#endif
    }
}
