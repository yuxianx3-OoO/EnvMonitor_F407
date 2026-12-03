#include "main.h"
#include "env_image.h"

static volatile uint32_t recovery_reason;

static void Recover(uint32_t reason)
{
    recovery_reason = reason;
    for (;;) IWDG->KR = 0xAAAAU;
}

__attribute__((naked, noreturn)) static void Jump(uint32_t stack, uint32_t entry)
{
    __asm volatile("msr msp, r0\n"
                   "cpsie i\n"
                   "bx r1\n");
}

int main(void)
{
    HAL_Init();
    EnvImageState state = {0};
    if (!EnvImage_Load(&state))
    {
        if (!EnvImage_Vectors(ENV_APP_BASE, ENV_IMAGE_SIZE)) Recover(1);
    }
    else
    {
        if (state.state == IMAGE_TRIAL || state.state == IMAGE_RESTORE)
        {
            if (state.state == IMAGE_TRIAL)
            {
                state.failures++;
                state.state = IMAGE_RESTORE;
                if (!EnvImage_Save(&state)) Recover(2);
            }
            if (!EnvImage_Valid(ENV_BACKUP_BASE, state.current_size, state.current_crc) ||
                !EnvImage_Copy(ENV_APP_BASE, ENV_BACKUP_BASE, state.current_size))
                Recover(3);
            state.state = IMAGE_CONFIRMED;
            if (!EnvImage_Save(&state)) Recover(4);
        }
        else if (state.state == IMAGE_STAGED || state.state == IMAGE_COPYING)
        {
            if (!EnvImage_Valid(ENV_STAGE_BASE, state.next_size, state.next_crc))
            {
                if (state.state == IMAGE_COPYING)
                {
                    if (!EnvImage_Valid(ENV_BACKUP_BASE, state.current_size, state.current_crc) ||
                        !EnvImage_Copy(ENV_APP_BASE, ENV_BACKUP_BASE, state.current_size))
                        Recover(5);
                }
                state.state = IMAGE_CONFIRMED;
                state.failures++;
                if (!EnvImage_Save(&state)) Recover(6);
            }
            else
            {
                if (state.state == IMAGE_STAGED)
                {
                    if (!EnvImage_Valid(ENV_APP_BASE, state.current_size, state.current_crc) ||
                        !EnvImage_Copy(ENV_BACKUP_BASE, ENV_APP_BASE, state.current_size))
                        Recover(7);
                    state.state = IMAGE_COPYING;
                    if (!EnvImage_Save(&state)) Recover(8);
                }
                if (!EnvImage_Valid(ENV_BACKUP_BASE, state.current_size, state.current_crc) ||
                    !EnvImage_Copy(ENV_APP_BASE, ENV_STAGE_BASE, state.next_size) ||
                    !EnvImage_Valid(ENV_APP_BASE, state.next_size, state.next_crc))
                    Recover(9);
                state.state = IMAGE_TRIAL;
                if (!EnvImage_Save(&state)) Recover(10);
            }
        }
        bool trial = state.state == IMAGE_TRIAL;
        if (state.state == IMAGE_RECOVERY ||
            !EnvImage_Valid(ENV_APP_BASE, trial ? state.next_size : state.current_size,
                            trial ? state.next_crc : state.current_crc))
            Recover(11);
    }
    EnvImage_WatchdogStart();
    const uint32_t *vectors = (const void *)ENV_APP_BASE;
    __disable_irq();
    SysTick->CTRL = 0;
    SysTick->VAL = 0;
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
    for (unsigned index = 0; index < 8; index++)
    {
        NVIC->ICER[index] = UINT32_MAX;
        NVIC->ICPR[index] = UINT32_MAX;
    }
    SCB->VTOR = ENV_APP_BASE;
    __DSB();
    __ISB();
    Jump(vectors[0], vectors[1]);
}

void SysTick_Handler(void)
{
    HAL_IncTick();
}
