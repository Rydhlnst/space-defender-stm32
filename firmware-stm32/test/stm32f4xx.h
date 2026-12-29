// Register tiruan untuk menguji src/main.c di laptop. Nilai bit dari stm32f411xe.h.
#include <stdint.h>
typedef volatile uint32_t R;
typedef struct { R CR, PLLCFGR, CFGR, AHB1ENR, APB1ENR, APB2ENR; } RCC_T;
typedef struct { R CR, ACR; } REG1_T;   // PWR->CR, FLASH->ACR, DBGMCU->CR
typedef struct { R MODER, OSPEEDR, PUPDR, IDR, BSRR, AFR[2]; } GPIO_T;
typedef struct { R CR1, CR2, SR, DR; } SPI_T;
typedef struct { R CR, NDTR, PAR, M0AR; } DMAS_T;
typedef struct { R LIFCR, LISR; } DMA_T;
typedef struct { R SR, DR, BRR, CR1; } US_T;
typedef struct { R CR1, DIER, SR, EGR, CCMR2, CCER, PSC, ARR, CCR4; } TIM_T;
typedef struct { R EXTICR[4]; } SYS_T;
typedef struct { R IMR, FTSR, PR; } EX_T;
extern RCC_T rcc; extern REG1_T pwr, fl, dbg; extern GPIO_T ga, gb; extern SPI_T spi;
extern DMAS_T ds; extern DMA_T dma; extern US_T us; extern TIM_T t2, t3; extern SYS_T sys; extern EX_T ex;
void flush(void); void w1c(void); void tick_1ms(void);
#define RCC (&rcc)
#define PWR (&pwr)
#define FLASH (&fl)
#define DBGMCU (&dbg)
#define GPIOA (flush(), &ga)
#define GPIOB (flush(), &gb)
#define SPI1 (flush(), &spi)
#define DMA2_Stream3 (flush(), &ds)
#define DMA2 (&dma)
#define USART2 (flush(), &us)
#define TIM2 (&t2)
#define TIM3 (&t3)
#define SYSCFG (&sys)
#define EXTI (w1c(), &ex)
#define __WFI() tick_1ms()          // satu kali tidur = maju 1 ms
#define B(n) (1U << (n))
#define RCC_CR_HSEON B(16)
#define RCC_CR_HSERDY B(17)
#define RCC_CR_PLLON B(24)
#define RCC_CR_PLLRDY B(25)
#define RCC_PLLCFGR_PLLSRC_HSE B(22)
#define RCC_CFGR_SW_PLL 2U
#define RCC_CFGR_SWS (3U << 2)
#define RCC_CFGR_SWS_PLL (2U << 2)
#define RCC_CFGR_PPRE1_DIV2 (4U << 10)
#define PWR_CR_VOS (3U << 14)
#define DBGMCU_CR_DBG_SLEEP B(0)
#define FLASH_ACR_LATENCY_3WS 3U
#define FLASH_ACR_PRFTEN B(8)
#define FLASH_ACR_ICEN B(9)
#define FLASH_ACR_DCEN B(10)
#define RCC_AHB1ENR_GPIOAEN B(0)
#define RCC_AHB1ENR_GPIOBEN B(1)
#define RCC_AHB1ENR_DMA2EN B(22)
#define RCC_APB1ENR_TIM2EN B(0)
#define RCC_APB1ENR_TIM3EN B(1)
#define RCC_APB1ENR_USART2EN B(17)
#define RCC_APB1ENR_PWREN B(28)
#define RCC_APB2ENR_SPI1EN B(12)
#define RCC_APB2ENR_SYSCFGEN B(14)
#define SPI_CR1_MSTR B(2)
#define SPI_CR1_BR_Pos 3
#define SPI_CR1_SPE B(6)
#define SPI_CR1_SSI B(8)
#define SPI_CR1_SSM B(9)
#define SPI_CR1_DFF B(11)
#define SPI_CR2_TXDMAEN B(1)
#define SPI_SR_TXE B(1)
#define SPI_SR_BSY B(7)
#define DMA_SxCR_EN B(0)
#define DMA_SxCR_TEIE B(2)
#define DMA_SxCR_TCIE B(4)
#define DMA_LISR_TEIF3 B(25)
#define __DMB() ((void)0)
#define DMA_SxCR_DIR_0 B(6)
#define DMA_SxCR_MINC B(10)
#define DMA_SxCR_PSIZE_0 B(11)
#define DMA_SxCR_MSIZE_0 B(13)
#define DMA_SxCR_CHSEL_Pos 25
#define USART_CR1_RE B(2)
#define USART_CR1_TE B(3)
#define USART_CR1_UE B(13)
#define USART_SR_TXE B(7)
#define TIM_EGR_UG 1U
#define TIM_SR_UIF 1U
#define TIM_DIER_UIE 1U
#define TIM_CR1_CEN 1U
#define TIM_CR1_ARPE B(7)
#define TIM_CCMR2_OC4M_Pos 12
#define TIM_CCMR2_OC4PE B(11)
#define TIM_CCER_CC4E B(12)
#define EXTI_PR_PR0 B(0)
#define EXTI_PR_PR1 B(1)
enum { TIM2_IRQn, EXTI0_IRQn, EXTI1_IRQn, EXTI9_5_IRQn, DMA2_Stream3_IRQn };
extern int prio[5], irq_on[5];
#define NVIC_SetPriority(i, p) (prio[i] = (p))
#define NVIC_EnableIRQ(i) (irq_on[i] = 1)
extern uint32_t SystemCoreClock;
