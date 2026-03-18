/**
 * @file    Soft_uart.h
 * @brief   软件UART头文件
 * @details 使用TIM6定时器和GPIO模拟UART通信
 * @note    波特率: 9600, 数据位: 8, 停止位: 1, 无校验
 *          TX引脚: PD3 (GPIO输出)
 *          RX引脚: PD2 (EXTI中断检测起始位)
 */

#ifndef __SOFT_UART_H
#define __SOFT_UART_H

#include "main.h"
#include "stm32f407xx.h"
#include "stm32f4xx_hal_conf.h"
#include "stm32f4xx_hal_cortex.h"
#include "stm32f4xx_hal_gpio.h"
#include "tim.h"

/* ==================== 基础函数 ==================== */

/**
 * @brief  软件UART初始化
 * @retval None
 */
void Soft_UART_Init(void);

/**
 * @brief  发送字节数据(阻塞)
 * @param  data 数据指针
 * @param  len  数据长度
 * @retval None
 */
void Soft_UART_SendBytes(uint8_t* data, uint8_t len);

/**
 * @brief  从接收缓冲区读取一个字节(非阻塞)
 * @param  ch  读取的字符存储地址
 * @retval 1: 读取成功, 0: 缓冲区为空
 */
uint8_t Soft_UART_GetChar(uint8_t* ch);

/* ==================== 字符串打印函数 ==================== */

/**
 * @brief  发送字符串
 * @param  str 字符串指针
 * @retval None
 */
void Soft_UART_PrintString(const char* str);

/**
 * @brief  发送字符串并换行
 * @param  str 字符串指针
 * @retval None
 */
void Soft_UART_Println(const char* str);

/**
 * @brief  发送单个字符
 * @param  ch 字符
 * @retval None
 */
void Soft_UART_PutChar(char ch);

/* ==================== 数字打印函数 ==================== */

/**
 * @brief  发送无符号整数
 * @param  num 数字
 * @retval None
 */
void Soft_UART_PrintUint(uint32_t num);

/**
 * @brief  发送有符号整数
 * @param  num 数字
 * @retval None
 */
void Soft_UART_PrintInt(int32_t num);

/**
 * @brief  发送十六进制数(无前缀)
 * @param  num  数字
 * @param  len  显示位数(2=8bit, 4=16bit, 8=32bit)
 * @retval None
 */
void Soft_UART_PrintHex(uint32_t num, uint8_t len);

/**
 * @brief  发送带0x前缀的十六进制数
 * @param  num  数字
 * @param  len  显示位数
 * @retval None
 */
void Soft_UART_PrintHexEx(uint32_t num, uint8_t len);

/**
 * @brief  简易printf实现
 * @param  fmt 格式化字符串
 * @retval None
 * @note   支持: %d, %u, %x, %X, %c, %s, %%
 */
void Soft_UART_Printf(const char* fmt, ...);

/* ==================== 接收辅助函数 ==================== */

/**
 * @brief  获取接收缓冲区中的数据长度
 * @retval 缓冲区中的字节数
 */
uint8_t Soft_UART_Available(void);

/**
 * @brief  清空接收缓冲区
 * @retval None
 */
void Soft_UART_Flush(void);

/**
 * @brief  等待接收一个字节(阻塞)
 * @retval 接收到的字节
 */
uint8_t Soft_UART_WaitChar(void);

/**
 * @brief  读取一行数据(阻塞)
 * @param  line   行数据存储缓冲区
 * @param  maxlen 最大读取长度(含结束符)
 * @retval 实际读取的字符数
 * @note   遇到\r\n或\n时结束
 */
uint8_t Soft_UART_Gets(char* line, uint8_t maxlen);

#endif /* __SOFT_UART_H */
