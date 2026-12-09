#include "bsp_oled.h"

extern I2C_HandleTypeDef hi2c1;

/* 7位地址0x3C，HAL使用左移后的地址 */
#define OLED_ADDRESS  (0x3CU << 1)

/* 依次对应0~9、A~Z，每个字符5列 */
static const uint8_t font[38][5] =
{
  {0x3E,0x51,0x49,0x45,0x3E}, /* 0 */
  {0x00,0x42,0x7F,0x40,0x00}, /* 1 */
  {0x42,0x61,0x51,0x49,0x46}, /* 2 */
  {0x21,0x41,0x45,0x4B,0x31}, /* 3 */
  {0x18,0x14,0x12,0x7F,0x10}, /* 4 */
  {0x27,0x45,0x45,0x45,0x39}, /* 5 */
  {0x3C,0x4A,0x49,0x49,0x30}, /* 6 */
  {0x01,0x71,0x09,0x05,0x03}, /* 7 */
  {0x36,0x49,0x49,0x49,0x36}, /* 8 */
  {0x06,0x49,0x49,0x29,0x1E}, /* 9 */

  {0x7E,0x11,0x11,0x11,0x7E}, /* 字形 A */
  {0x7F,0x49,0x49,0x49,0x36}, /* 字形 B */
  {0x3E,0x41,0x41,0x41,0x22}, /* 字形 C */
  {0x7F,0x41,0x41,0x22,0x1C}, /* 字形 D */
  {0x7F,0x49,0x49,0x49,0x41}, /* 字形 E */
  {0x7F,0x09,0x09,0x09,0x01}, /* 字形 F */
  {0x3E,0x41,0x49,0x49,0x7A}, /* 字形 G */
  {0x7F,0x08,0x08,0x08,0x7F}, /* 字形 H */
  {0x00,0x41,0x7F,0x41,0x00}, /* 字形 I */
  {0x20,0x40,0x41,0x3F,0x01}, /* 字形 J */
  {0x7F,0x08,0x14,0x22,0x41}, /* 字形 K */
  {0x7F,0x40,0x40,0x40,0x40}, /* 字形 L */
  {0x7F,0x02,0x0C,0x02,0x7F}, /* 字形 M */
  {0x7F,0x04,0x08,0x10,0x7F}, /* 字形 N */
  {0x3E,0x41,0x41,0x41,0x3E}, /* 字形 O */
  {0x7F,0x09,0x09,0x09,0x06}, /* 字形 P */
  {0x3E,0x41,0x51,0x21,0x5E}, /* 字形 Q */
  {0x7F,0x09,0x19,0x29,0x46}, /* 字形 R */
  {0x46,0x49,0x49,0x49,0x31}, /* 字形 S */
  {0x01,0x01,0x7F,0x01,0x01}, /* 字形 T */
  {0x3F,0x40,0x40,0x40,0x3F}, /* 字形 U */
  {0x1F,0x20,0x40,0x20,0x1F}, /* 字形 V */
  {0x3F,0x40,0x38,0x40,0x3F}, /* 字形 W */
  {0x63,0x14,0x08,0x14,0x63}, /* 字形 X */
  {0x07,0x08,0x70,0x08,0x07}, /* 字形 Y */
  {0x61,0x51,0x49,0x45,0x43}, /* 字形 Z */
  {0x00,0x60,0x60,0x00,0x00}, /* . */
  {0x08,0x08,0x08,0x08,0x08}  /* - */
};


static HAL_StatusTypeDef OLED_Command(const uint8_t *data,
                                      uint16_t length)
{
  /* 0x00表示后续发送的是命令 */
  return HAL_I2C_Mem_Write(&hi2c1,
                           OLED_ADDRESS,
                           0x00,
                           I2C_MEMADD_SIZE_8BIT,
                           (uint8_t *)data,
                           length,
                           20);
}

static HAL_StatusTypeDef OLED_Data(const uint8_t *data,
                                   uint16_t length)
{
  /* 0x40表示后续发送的是显示数据 */
  return HAL_I2C_Mem_Write(&hi2c1,
                           OLED_ADDRESS,
                           0x40,
                           I2C_MEMADD_SIZE_8BIT,
                           (uint8_t *)data,
                           length,
                           20);
}

static HAL_StatusTypeDef OLED_Position(uint8_t page,
                                       uint8_t column)
{
  uint8_t command[3];

  command[0] = (uint8_t)(0xB0U | page);
  command[1] = (uint8_t)(column & 0x0FU);
  command[2] = (uint8_t)(0x10U | (column >> 4));

  return OLED_Command(command, sizeof(command));
}

HAL_StatusTypeDef OLED_Clear(void)
{
  uint8_t page;
  uint8_t empty[128] = {0};
  HAL_StatusTypeDef status;

  for (page = 0; page < 8U; page++)
  {
    status = OLED_Position(page, 0);

    if (status != HAL_OK)
    {
      return status;
    }

    status = OLED_Data(empty, sizeof(empty));

    if (status != HAL_OK)
    {
      return status;
    }
  }

  return HAL_OK;
}

HAL_StatusTypeDef OLED_Init(void)
{
  static const uint8_t command[] =
  {
    0xAE,             /* 关闭显示 */
    0xD5, 0x80,       /* 显示时钟 */
    0xA8, 0x3F,       /* 64行 */
    0xD3, 0x00,       /* 显示偏移 */
    0x40,             /* 起始行 */
    0x8D, 0x14,       /* 开启电荷泵 */
    0x20, 0x02,       /* 页寻址模式 */
    0xA1,             /* 列映射 */
    0xC8,             /* 行扫描方向 */
    0xDA, 0x12,       /* COM配置 */
    0x81, 0x7F,       /* 对比度 */
    0xD9, 0xF1,       /* 预充电 */
    0xDB, 0x40,       /* 设置公共端电压 */
    0xA4,             /* 按显存显示 */
    0xA6,             /* 正常显示 */
    0x2E              /* 关闭滚动 */
  };

  uint8_t display_on = 0xAF;
  HAL_StatusTypeDef status;

  HAL_Delay(100);

  status = OLED_Command(command, sizeof(command));

  if (status != HAL_OK)
  {
    return status;
  }

  status = OLED_Clear();

  if (status != HAL_OK)
  {
    return status;
  }

  return OLED_Command(&display_on, 1);
}

HAL_StatusTypeDef OLED_Text(uint8_t page,
                           uint8_t column,
                           const char *text)
{
  uint8_t data[128];
  uint16_t length = 0;
  uint8_t index;
  uint8_t i;
  char character;
  HAL_StatusTypeDef status;

  if ((page > 7U) || (column > 127U) || (text == NULL))
  {
    return HAL_ERROR;
  }

  while ((*text != '\0') &&
         ((uint16_t)column + length + 6U <= 128U))
  {
    character = *text++;

    if ((character >= '0') && (character <= '9'))
    {
      index = (uint8_t)(character - '0');
    }
    else if ((character >= 'A') && (character <= 'Z'))
    {
      index = (uint8_t)(character - 'A' + 10);
    }
    else if (character == '.')
    {
      index = 36;
    }
    else if (character == '-')
    {
      index = 37;
    }
    else
    {
      index = 0xFF;
    }

    for (i = 0; i < 5U; i++)
    {
      data[length++] = (index == 0xFF) ? 0 : font[index][i];
    }

    data[length++] = 0;  /* 字符间隔 */
  }

  if (length == 0U)
  {
    return HAL_OK;
  }

  status = OLED_Position(page, column);

  if (status != HAL_OK)
  {
    return status;
  }

  return OLED_Data(data, length);
}
