#include "app_log.h"
#include "bsp_pump.h"
#include <string.h>

extern UART_HandleTypeDef huart1;
static uint8_t rx;
static volatile uint8_t command, restart;
static char queue[8][192];
static uint8_t head, tail;
static volatile uint8_t sending;
static uint32_t lost;

void Log_Init(void)
{
  if (HAL_UART_Receive_IT(&huart1, &rx, 1) != HAL_OK) Error_Handler();
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *port)
{
  uint8_t ch = rx;
  if (port != &huart1) return;
  if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
  if (ch == 'S') {
    Pump_Trip();
    command = 0;
  } else if (ch > ' ' && !command) command = ch;
  if (HAL_UART_Receive_IT(port, &rx, 1) != HAL_OK) restart = 1;
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *port)
{
  if (port == &huart1) {
    Pump_Trip();
    command = 0;
    restart = 1;
  }
}

uint8_t Log_Command(void)
{
  uint8_t ch;
  uint32_t mask = __get_PRIMASK();
  __disable_irq();
  ch = command;
  command = 0;
  __set_PRIMASK(mask);
  return ch;
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *port)
{
  if (port == &huart1) sending = 0;
}

/* 发送中的缓冲区留到下一次发送才释放，队列满时丢日志，不阻塞停泵。 */
void Log_Put(const char *text)
{
  uint8_t next = (head + 1U) % 8U;
  if (next == tail || strlen(text) >= sizeof(queue[0])) {
    ++lost;
    return;
  }
  strcpy(queue[head], text);
  head = next;
}

void Log_Task(void)
{
  static uint8_t pending;
  if (restart) {
    restart = 0;
    HAL_UART_AbortReceive(&huart1);
    if (HAL_UART_Receive_IT(&huart1, &rx, 1) != HAL_OK) restart = 1;
  }
  if (sending) return;
  if (pending) {
    tail = (tail + 1U) % 8U;
    pending = 0;
  }
  if (lost && head == tail) {
    lost = 0;
    Log_Put("# LOG LOST\r\n");
  }
  if (head == tail) return;
  sending = 1;
  if (HAL_UART_Transmit_IT(&huart1, (uint8_t *)queue[tail],
                           (uint16_t)strlen(queue[tail])) == HAL_OK) pending = 1;
  else sending = 0;
}
