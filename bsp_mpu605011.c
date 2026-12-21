#include "bsp_mpu6050.h"
#include "bsp_systick.h"

/* MPU6050 寄存器 */
#define MPU_REG_SMPLRT_DIV   0x19U
#define MPU_REG_CONFIG       0x1AU
#define MPU_REG_GYRO_CONFIG  0x1BU
#define MPU_REG_ACCEL_CONFIG 0x1CU
#define MPU_REG_PWR_MGMT_1   0x6BU
#define MPU_REG_WHO_AM_I     0x75U
#define MPU_REG_ACCEL_XOUT_H 0x3BU

/* 计步采样周期 */
#define STEP_SAMPLE_MS       20U

static uint32_t s_steps = 0U;
static uint32_t s_last_step_ms = 0U;
static uint32_t s_last_sample_ms = 0U;
static uint8_t  s_armed = 1U;
static int16_t  s_prev_ax = 0, s_prev_ay = 0, s_prev_az = 0;
static uint8_t  s_has_prev = 0U;

/* ---------------- 软件 I2C 底层 ---------------- */
static void MPU_SDA_Out(void)
{
    GPIO_InitTypeDef gpio;
    gpio.GPIO_Pin = MPU_I2C_SDA_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(MPU_I2C_PORT, &gpio);
}

static void MPU_SDA_In(void)
{
    GPIO_InitTypeDef gpio;
    gpio.GPIO_Pin = MPU_I2C_SDA_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(MPU_I2C_PORT, &gpio);
}

#define MPU_SCL_H()  GPIO_SetBits(MPU_I2C_PORT, MPU_I2C_SCL_PIN)
#define MPU_SCL_L()  GPIO_ResetBits(MPU_I2C_PORT, MPU_I2C_SCL_PIN)
#define MPU_SDA_H()  GPIO_SetBits(MPU_I2C_PORT, MPU_I2C_SDA_PIN)
#define MPU_SDA_L()  GPIO_ResetBits(MPU_I2C_PORT, MPU_I2C_SDA_PIN)
#define MPU_SDA_RD() GPIO_ReadInputDataBit(MPU_I2C_PORT, MPU_I2C_SDA_PIN)

static void MPU_I2C_Delay(void)
{
    Delay_us(3U);
}

static void MPU_I2C_Start(void)
{
    MPU_SDA_Out();
    MPU_SDA_H();
    MPU_SCL_H();
    MPU_I2C_Delay();
    MPU_SDA_L();
    MPU_I2C_Delay();
    MPU_SCL_L();
}

static void MPU_I2C_Stop(void)
{
    MPU_SDA_Out();
    MPU_SCL_L();
    MPU_SDA_L();
    MPU_I2C_Delay();
    MPU_SCL_H();
    MPU_I2C_Delay();
    MPU_SDA_H();
    MPU_I2C_Delay();
}

static uint8_t MPU_I2C_WaitAck(void)
{
    uint8_t ack = 0U;
    uint16_t timeout = 0U;

    MPU_SDA_In();
    MPU_I2C_Delay();
    MPU_SCL_H();
    MPU_I2C_Delay();
    while (MPU_SDA_RD() != 0U)
    {
        timeout++;
        if (timeout > 200U)
        {
            break;
        }
    }
    if (MPU_SDA_RD() == 0U)
    {
        ack = 1U;
    }
    MPU_SCL_L();
    MPU_I2C_Delay();
    MPU_SDA_Out();
    return ack;
}

static void MPU_I2C_SendByte(uint8_t byte)
{
    uint8_t i;
    MPU_SDA_Out();
    for (i = 0U; i < 8U; i++)
    {
        if ((byte & 0x80U) != 0U)
        {
            MPU_SDA_H();
        }
        else
        {
            MPU_SDA_L();
        }
        byte <<= 1;
        MPU_I2C_Delay();
        MPU_SCL_H();
        MPU_I2C_Delay();
        MPU_SCL_L();
        MPU_I2C_Delay();
    }
}

static uint8_t MPU_I2C_ReadByte(uint8_t ack)
{
    uint8_t i;
    uint8_t byte = 0U;

    MPU_SDA_In();
    for (i = 0U; i < 8U; i++)
    {
        byte <<= 1;
        MPU_SCL_H();
        MPU_I2C_Delay();
        if (MPU_SDA_RD() != 0U)
        {
            byte |= 0x01U;
        }
        MPU_SCL_L();
        MPU_I2C_Delay();
    }
    MPU_SDA_Out();
    if (ack != 0U)
    {
        MPU_SDA_L();
    }
    else
    {
        MPU_SDA_H();
    }
    MPU_I2C_Delay();
    MPU_SCL_H();
    MPU_I2C_Delay();
    MPU_SCL_L();
    MPU_I2C_Delay();
    return byte;
}

static void MPU_WriteReg(uint8_t reg, uint8_t value)
{
    MPU_I2C_Start();
    MPU_I2C_SendByte(MPU6050_ADDR_W);
    (void)MPU_I2C_WaitAck();
    MPU_I2C_SendByte(reg);
    (void)MPU_I2C_WaitAck();
    MPU_I2C_SendByte(value);
    (void)MPU_I2C_WaitAck();
    MPU_I2C_Stop();
}

static uint8_t MPU_ReadReg(uint8_t reg)
{
    uint8_t value = 0U;

    MPU_I2C_Start();
    MPU_I2C_SendByte(MPU6050_ADDR_W);
    (void)MPU_I2C_WaitAck();
    MPU_I2C_SendByte(reg);
    (void)MPU_I2C_WaitAck();
    MPU_I2C_Start();
    MPU_I2C_SendByte(MPU6050_ADDR_R);
    (void)MPU_I2C_WaitAck();
    value = MPU_I2C_ReadByte(0U);
    MPU_I2C_Stop();
    return value;
}

static void MPU_ReadRegs(uint8_t reg, uint8_t *buf, uint8_t len)
{
    uint8_t i;
    MPU_I2C_Start();
    MPU_I2C_SendByte(MPU6050_ADDR_W);
    (void)MPU_I2C_WaitAck();
    MPU_I2C_SendByte(reg);
    (void)MPU_I2C_WaitAck();
    MPU_I2C_Start();
    MPU_I2C_SendByte(MPU6050_ADDR_R);
    (void)MPU_I2C_WaitAck();
    for (i = 0U; i < len; i++)
    {
        buf[i] = MPU_I2C_ReadByte((uint8_t)((i + 1U) < len ? 1U : 0U));
    }
    MPU_I2C_Stop();
}

/* ---------------- 对外接口 ---------------- */

void MPU6050_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(MPU_I2C_CLK, ENABLE);

    gpio.GPIO_Pin = MPU_I2C_SCL_PIN | MPU_I2C_SDA_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(MPU_I2C_PORT, &gpio);

    MPU_SCL_H();
    MPU_SDA_H();
    Delay_ms(50U);

    /* 唤醒：关闭睡眠模式，时钟选内部 8MHz 振荡器 */
    MPU_WriteReg(MPU_REG_PWR_MGMT_1, 0x00U);
    Delay_ms(10U);
    /* 采样率分频：1kHz/(1+9)=100Hz */
    MPU_WriteReg(MPU_REG_SMPLRT_DIV, 0x09U);
    /* DLPF 配置 */
    MPU_WriteReg(MPU_REG_CONFIG, 0x06U);
    /* 陀螺仪量程 +/-250 dps */
    MPU_WriteReg(MPU_REG_GYRO_CONFIG, 0x00U);
    /* 加速度量程 +/-2g */
    MPU_WriteReg(MPU_REG_ACCEL_CONFIG, 0x00U);

    s_last_step_ms = 0U;
    s_last_sample_ms = 0U;
    s_armed = 1U;
    s_has_prev = 0U;
    s_steps = 0U;
}

uint8_t MPU6050_ReadId(void)
{
    return MPU_ReadReg(MPU_REG_WHO_AM_I);
}

void MPU6050_ReadAccel(int16_t *ax, int16_t *ay, int16_t *az)
{
    uint8_t buf[6U];

    MPU_ReadRegs(MPU_REG_ACCEL_XOUT_H, buf, 6U);
    *ax = (int16_t)(((uint16_t)buf[0] << 8) | buf[1]);
    *ay = (int16_t)(((uint16_t)buf[2] << 8) | buf[3]);
    *az = (int16_t)(((uint16_t)buf[4] << 8) | buf[5]);
}

uint32_t MPU6050_StepPoll(uint32_t now_ms)
{
    int16_t ax, ay, az;
    uint32_t delta;

    if ((now_ms - s_last_sample_ms) < STEP_SAMPLE_MS)
    {
        return s_steps;
    }
    s_last_sample_ms = now_ms;

    MPU6050_ReadAccel(&ax, &ay, &az);

    if (s_has_prev != 0U)
    {
        /* 相邻采样三轴绝对变化量之和，作为晃动强度 */
        int32_t dx = (int32_t)ax - (int32_t)s_prev_ax;
        int32_t dy = (int32_t)ay - (int32_t)s_prev_ay;
        int32_t dz = (int32_t)az - (int32_t)s_prev_az;
        if (dx < 0) { dx = -dx; }
        if (dy < 0) { dy = -dy; }
        if (dz < 0) { dz = -dz; }
        delta = (uint32_t)(dx + dy + dz);

        if (delta < STEP_REARM_THRESHOLD)
        {
            s_armed = 1U;   /* 静止，重新武装 */
        }

        if ((s_armed != 0U) && (delta > STEP_SHAKE_THRESHOLD) &&
            ((now_ms - s_last_step_ms) >= STEP_COOLDOWN_MS))
        {
            s_steps++;
            s_last_step_ms = now_ms;
            s_armed = 0U;   /* 触发后上锁，等静止再武装 */
        }
    }

    s_prev_ax = ax;
    s_prev_ay = ay;
    s_prev_az = az;
    s_has_prev = 1U;

    return s_steps;
}

uint32_t MPU6050_GetSteps(void)
{
    return s_steps;
}

void MPU6050_ResetSteps(void)
{
    s_steps = 0U;
    s_last_step_ms = 0U;
    s_armed = 1U;
    s_has_prev = 0U;
}
