/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : BOLT wheel speed board: two Hall sensor inputs to CAN.
  ******************************************************************************
  * What it does
  *  - TIM2 timestamps every edge from both TLE4922 sensors (input capture,
  *    1 us resolution, 32-bit counter).
  *  - Every 10 ms it turns those timestamps into front and rear wheel speed
  *    (wheel_speed.c) and sends WHEEL_SPEED on CAN (can_msgs.c).
  *  - Every 100 ms it also sends WHEEL_SPEED_DIAG with raw edge frequency and
  *    edge counts, for bench testing the target ring.
  *  - Recovers from CAN bus-off on its own, and the independent watchdog
  *    resets the chip if the main loop ever stops.
  *
  * Layout follows STM32CubeMX (init functions, USER CODE markers) so it reads
  * like the team's other STM32 projects. Settings live in app_config.h.
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "app_config.h"
#include "can_msgs.h"
#include "wheel_speed.h"

/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define KMH_TO_CKMH(kmh)  ((kmh) * 100u)

/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
FDCAN_HandleTypeDef hfdcan1;

IWDG_HandleTypeDef hiwdg;

TIM_HandleTypeDef htim2;

/* USER CODE BEGIN PV */
static ws_channel_t ws[WS_NUM_SENSORS];
static ws_suspect_t ws_suspect;

static uint8_t  tx_counter;          /* WHEEL_SPEED rolling counter */
static uint8_t  diag_divider;
static uint32_t tx_dropped;          /* frames not queued because the Tx FIFO was full */
static uint32_t busoff_count;        /* bus-off events since boot */
static uint32_t busoff_seen_ms;
static uint8_t  busoff_waiting;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_IWDG_Init(void);
static void MX_FDCAN1_Init(void);
static void MX_TIM2_Init(void);
/* USER CODE BEGIN PFP */
static void wheel_speed_init(void);
static void periodic_10ms(void);
static void can_send(uint32_t id, const uint8_t data[8]);
static void can_busoff_service(uint32_t now_ms);

/* USER CODE END PFP */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */
  /* Stop the watchdog while the core is halted in the debugger, so stepping
   * through code does not reset the chip. */
  __HAL_RCC_DBGMCU_CLK_ENABLE();
  __HAL_DBGMCU_FREEZE_IWDG();

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_IWDG_Init();
  MX_FDCAN1_Init();
  MX_TIM2_Init();
  /* USER CODE BEGIN 2 */
  wheel_speed_init();

  /* Nothing on the bus is addressed to this board: reject every frame so the
   * Rx FIFOs never fill. */
  if (HAL_FDCAN_ConfigGlobalFilter(&hfdcan1, FDCAN_REJECT, FDCAN_REJECT,
                                   FDCAN_REJECT_REMOTE, FDCAN_REJECT_REMOTE) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_FDCAN_Start(&hfdcan1) != HAL_OK)
  {
    Error_Handler();
  }

  if ((HAL_TIM_IC_Start_IT(&htim2, TIM_CHANNEL_1) != HAL_OK) ||
      (HAL_TIM_IC_Start_IT(&htim2, TIM_CHANNEL_2) != HAL_OK))
  {
    Error_Handler();
  }

  uint32_t next_tick_ms = HAL_GetTick() + CAN_WHEEL_SPEED_PERIOD_MS;

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    (void)HAL_IWDG_Refresh(&hiwdg);

    uint32_t now_ms = HAL_GetTick();
    if ((int32_t)(now_ms - next_tick_ms) >= 0)
    {
      next_tick_ms += CAN_WHEEL_SPEED_PERIOD_MS;
      if ((int32_t)(now_ms - next_tick_ms) >= 0)
      {
        /* Fell more than a period behind (debugger halt): resync, do not
         * burst out the missed frames. */
        next_tick_ms = now_ms + CAN_WHEEL_SPEED_PERIOD_MS;
      }
      periodic_10ms();
    }

    can_busoff_service(now_ms);
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration: HSI48, no prescaling, 48 MHz everywhere.
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_FLASH_SET_LATENCY(FLASH_LATENCY_1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_LSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSIDiv = RCC_HSI_DIV1;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.LSIState = RCC_LSI_ON;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.SYSCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief FDCAN1 Initialization Function: classic CAN, 500 kbit/s.
  * @param None
  * @retval None
  */
static void MX_FDCAN1_Init(void)
{
  hfdcan1.Instance = FDCAN1;
  hfdcan1.Init.ClockDivider = FDCAN_CLOCK_DIV1;
  hfdcan1.Init.FrameFormat = FDCAN_FRAME_CLASSIC;
  hfdcan1.Init.Mode = FDCAN_MODE_NORMAL;
  hfdcan1.Init.AutoRetransmission = ENABLE;
  hfdcan1.Init.TransmitPause = DISABLE;
  hfdcan1.Init.ProtocolException = DISABLE;
  hfdcan1.Init.NominalPrescaler = CAN_NOMINAL_PRESCALER;
  hfdcan1.Init.NominalSyncJumpWidth = CAN_NOMINAL_SJW;
  hfdcan1.Init.NominalTimeSeg1 = CAN_NOMINAL_TSEG1;
  hfdcan1.Init.NominalTimeSeg2 = CAN_NOMINAL_TSEG2;
  /* Data phase is unused in classic mode; HAL still checks the ranges. */
  hfdcan1.Init.DataPrescaler = 1;
  hfdcan1.Init.DataSyncJumpWidth = 1;
  hfdcan1.Init.DataTimeSeg1 = 1;
  hfdcan1.Init.DataTimeSeg2 = 1;
  hfdcan1.Init.StdFiltersNbr = 0;
  hfdcan1.Init.ExtFiltersNbr = 0;
  hfdcan1.Init.TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION;
  if (HAL_FDCAN_Init(&hfdcan1) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief IWDG Initialization Function
  * @param None
  * @retval None
  */
static void MX_IWDG_Init(void)
{
  hiwdg.Instance = IWDG;
  hiwdg.Init.Prescaler = IWDG_PRESCALER_32;
  hiwdg.Init.Window = IWDG_WINDOW_DISABLE;
  hiwdg.Init.Reload = IWDG_RELOAD_MS;
  if (HAL_IWDG_Init(&hiwdg) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief TIM2 Initialization Function: free-running 32-bit counter at
  *        WS_TIMER_HZ, input capture on CH1 (PA0) and CH2 (PA1).
  * @param None
  * @retval None
  */
static void MX_TIM2_Init(void)
{
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_IC_InitTypeDef sConfigIC = {0};

  htim2.Instance = TIM2;
  htim2.Init.Prescaler = (HAL_RCC_GetPCLK1Freq() / WS_TIMER_HZ) - 1u;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 0xFFFFFFFFu;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_IC_Init(&htim2) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* One edge per slot. The period is the same whichever edge is used, so
   * an inverting buffer in front of the pin does not matter.
   * Filter 15: the pin must hold for 8 samples at 48 MHz / 32, about 5.3 us,
   * before an edge counts. The TLE4922 tops out at 8 kHz (62 us half
   * period), so real edges always pass. */
  sConfigIC.ICPolarity = TIM_INPUTCHANNELPOLARITY_RISING;
  sConfigIC.ICSelection = TIM_ICSELECTION_DIRECTTI;
  sConfigIC.ICPrescaler = TIM_ICPSC_DIV1;
  sConfigIC.ICFilter = 15;
  if (HAL_TIM_IC_ConfigChannel(&htim2, &sConfigIC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_IC_ConfigChannel(&htim2, &sConfigIC, TIM_CHANNEL_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOA_CLK_ENABLE();
}

/* USER CODE BEGIN 4 */

static void wheel_speed_init(void)
{
  static const uint32_t circumference_mm[WS_NUM_SENSORS] = {
    WS_S1_CIRCUMFERENCE_MM, WS_S2_CIRCUMFERENCE_MM
  };
  static const uint32_t pulses_per_rev[WS_NUM_SENSORS] = {
    WS_S1_PULSES_PER_REV, WS_S2_PULSES_PER_REV
  };

  for (uint32_t i = 0u; i < WS_NUM_SENSORS; i++)
  {
    ws_params_t p = {
      .circumference_mm = circumference_mm[i],
      .pulses_per_rev = pulses_per_rev[i],
      .timer_hz = WS_TIMER_HZ,
      .avg_window_ticks = WS_AVG_WINDOW_US,
      .stop_timeout_ticks = WS_STOP_TIMEOUT_US,
      .max_speed_kmh = WS_MAX_SPEED_KMH,
    };
    ws_init(&ws[i], &p);
  }
}

/* Runs every CAN_WHEEL_SPEED_PERIOD_MS from the main loop. */
static void periodic_10ms(void)
{
  ws_result_t r[WS_NUM_SENSORS];
  uint16_t edges[WS_NUM_SENSORS];
  uint8_t data[8];

  /* Mask only the capture interrupt while reading the shared state. The
   * timer still latches edges in hardware, so nothing is lost; the
   * interrupt just runs a few microseconds later. */
  NVIC_DisableIRQ(TIM2_IRQn);
  __DSB();
  __ISB();
  uint32_t now = __HAL_TIM_GET_COUNTER(&htim2);
  for (uint32_t i = 0u; i < WS_NUM_SENSORS; i++)
  {
    ws_update(&ws[i], now, &r[i]);
    edges[i] = ws[i].edge_count;
  }
  NVIC_EnableIRQ(TIM2_IRQn);

  uint16_t speeds[WS_NUM_SENSORS] = { r[0].speed_ckmh, r[1].speed_ckmh };
  uint8_t suspect = ws_suspect_update(&ws_suspect, speeds, CAN_WHEEL_SPEED_PERIOD_MS,
                                      (uint16_t)KMH_TO_CKMH(WS_SUSPECT_OTHER_KMH),
                                      WS_SUSPECT_TIME_MS);

  msg_wheel_speed_t msg = {
    .front_ckmh = r[WS_FRONT_SENSOR].speed_ckmh,
    .rear_ckmh = r[WS_REAR_SENSOR].speed_ckmh,
    .status = 0u,
    .counter = tx_counter,
  };
  if ((suspect & (1u << WS_FRONT_SENSOR)) != 0u) { msg.status |= WS_STATUS_FRONT_SUSPECT; }
  if ((suspect & (1u << WS_REAR_SENSOR)) != 0u)  { msg.status |= WS_STATUS_REAR_SUSPECT; }
  if (r[WS_FRONT_SENSOR].glitch)                 { msg.status |= WS_STATUS_FRONT_GLITCH; }
  if (r[WS_REAR_SENSOR].glitch)                  { msg.status |= WS_STATUS_REAR_GLITCH; }
  if (busoff_count != 0u)                        { msg.status |= WS_STATUS_CAN_RECOVERED; }
#if WS_PARAMS_ARE_PLACEHOLDERS
  msg.status |= WS_STATUS_UNCALIBRATED;
#endif

  can_pack_wheel_speed(&msg, data);
  can_send(CAN_ID_WHEEL_SPEED, data);

  if (++diag_divider >= CAN_DIAG_EVERY_N_FRAMES)
  {
    diag_divider = 0u;
    msg_wheel_speed_diag_t diag = {
      .s1_freq_dhz = r[WS_SENSOR_1].freq_dhz,
      .s2_freq_dhz = r[WS_SENSOR_2].freq_dhz,
      .s1_edges = edges[WS_SENSOR_1],
      .s2_edges = edges[WS_SENSOR_2],
    };
    can_pack_wheel_speed_diag(&diag, data);
    can_send(CAN_ID_WHEEL_SPEED_DIAG, data);
  }

  tx_counter++;
}

static void can_send(uint32_t id, const uint8_t data[8])
{
  if (HAL_FDCAN_GetTxFifoFreeLevel(&hfdcan1) == 0u)
  {
    /* Nobody is acknowledging (bus unplugged) or the bus is saturated.
     * Drop this frame; the next one is only 10 ms away. */
    tx_dropped++;
    return;
  }

  FDCAN_TxHeaderTypeDef header = {
    .Identifier = id,
    .IdType = FDCAN_STANDARD_ID,
    .TxFrameType = FDCAN_DATA_FRAME,
    .DataLength = FDCAN_DLC_BYTES_8,
    .ErrorStateIndicator = FDCAN_ESI_ACTIVE,
    .BitRateSwitch = FDCAN_BRS_OFF,
    .FDFormat = FDCAN_CLASSIC_CAN,
    .TxEventFifoControl = FDCAN_NO_TX_EVENTS,
    .MessageMarker = 0u,
  };
  if (HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &header, data) != HAL_OK)
  {
    tx_dropped++;
  }
}

/* On bus-off the FDCAN sets CCCR.INIT and stops. Clearing INIT starts the
 * standard recovery (129 x 11 recessive bits). Wait CAN_BUSOFF_RETRY_MS
 * first so a broken bus is not hammered. */
static void can_busoff_service(uint32_t now_ms)
{
  if (READ_BIT(hfdcan1.Instance->CCCR, FDCAN_CCCR_INIT) == 0u)
  {
    busoff_waiting = 0u;
    return;
  }

  if (busoff_waiting == 0u)
  {
    busoff_waiting = 1u;
    busoff_seen_ms = now_ms;
    busoff_count++;
  }
  else if ((now_ms - busoff_seen_ms) >= CAN_BUSOFF_RETRY_MS)
  {
    CLEAR_BIT(hfdcan1.Instance->CCCR, FDCAN_CCCR_INIT);
    busoff_waiting = 0u;
  }
}

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance != TIM2)
  {
    return;
  }
  if (htim->Channel == HAL_TIM_ACTIVE_CHANNEL_1)
  {
    ws_on_edge(&ws[WS_SENSOR_1], HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_1));
  }
  else if (htim->Channel == HAL_TIM_ACTIVE_CHANNEL_2)
  {
    ws_on_edge(&ws[WS_SENSOR_2], HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_2));
  }
  else
  {
    /* not used */
  }
}

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* On the bike a reboot beats sitting dead. Put a breakpoint here when
   * debugging. */
  NVIC_SystemReset();
  /* USER CODE END Error_Handler_Debug */
}

#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  (void)file;
  (void)line;
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
