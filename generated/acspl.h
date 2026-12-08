#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define ACSPL_VAR_READY 0u
#define ACSPL_VAR_SAMPLE 1u
#define ACSPL_VAR_GAIN 2u
#define ACSPL_VAR_FEEDBACK 3u
#define ACSPL_VAR_TARGET 4u

/* 单周期执行状态。 */
typedef enum {
    ACSPL_RUNNING, /* 可继续执行下一周期。 */
    ACSPL_WAITING, /* TILL 条件尚未满足或 WAIT 延时中。 */
    ACSPL_DONE,    /* 程序已结束。 */
    ACSPL_FAULT    /* 故障已锁存。 */
} ACSPL_Status;
/* 原生运行时错误码。 */
typedef enum {
    ACSPL_OK,       /* 无错误。 */
    ACSPL_NUMERIC,  /* 除零、非有限值或 INT 越界。 */
    ACSPL_OVERRUN,  /* 超出配置的周期预算。 */
    ACSPL_BAD_STATE, /* 上下文状态或计时配置无效。 */
    ACSPL_CALL_STACK, /* CALL 栈溢出或 RET 没有对应的 CALL。 */
    ACSPL_DIRECT_AUTOROUTINE = 1117, /* 正常执行流到达 ON。 */
    ACSPL_FAST_NO_RETURN = 1208, /* FASTCALL 没有执行 RET。 */
    ACSPL_FAST_DIRECT_ENTRY = 1209, /* 正常执行流到达 FASTCALL 定义。 */
    ACSPL_MISSING_STOP = 3114 /* 执行到程序末尾而没有 STOP。 */
} ACSPL_Error;
/* 宿主可选提供的单调纳秒时钟，须能在实时线程中调用。 */
typedef uint64_t (*ACSPL_Clock)(void);
/* 一个独立的程序实例，由宿主初始化并串行调用。 */
typedef struct {
    /* 本周期的点到点运动请求。 */
    struct {
        uint32_t axis; /* 轴编号。 */
        double target; /* 目标位置，单位由宿主定义。 */
        uint32_t relative; /* /r 相对位移标志。 */
        uint32_t has_velocity; /* /v 指定速度标志。 */
        double velocity; /* has_velocity 有效时的速度。 */
    } move;
    uint32_t move_count; /* 本次调用生成的请求数，为 0 或 1。 */
    uint32_t interrupt_count; /* 本次调用生成的 INTERRUPT 次数。 */
    double vars[5]; /* 变量槽位，使用生成的 ACSPL_VAR_* 常量索引。 */

    uint32_t pc;          /* 执行单元索引，由运行时维护。 */
    uint32_t command;     /* 单元内恢复位置，由运行时维护。 */
    uint32_t source_line; /* 最近运行的单元首行，数值故障时为出错语句行。 */
    ACSPL_Status status;  /* 当前状态。 */
    ACSPL_Error error;    /* 锁存错误码。 */
    ACSPL_Clock clock_ns; /* 可选单调时钟。 */
    uint64_t budget_ns;   /* 周期预算，0 表示不检查预算。 */
    uint64_t last_ns;     /* 最近一次实际执行的耗时。 */
    uint64_t peak_ns;     /* 初始化以来的最大耗时。 */
    uint64_t wait_start_ns;    /* WAIT 或 TILL 超时计时的开始时间。 */
    uint64_t wait_duration_ns; /* 等待时长，0 表示没有进行中的计时。 */
    uint64_t epoch_ns; /* TIME 的时钟原点。 */
    double time_ms; /* 本周期缓存的 TIME 值。 */
    uint32_t time_sampled; /* 本周期是否已经读取 TIME。 */
    uint32_t call_depth; /* 已保存的子程序返回地址数。 */
    struct {
        uint32_t pc; /* 返回时的执行单元。 */
        uint32_t command; /* 返回时在执行单元内的命令索引。 */
    } returns[32];
} ACSPL_Context;
/* 初始化或复位上下文。budget_ns 非零时必须提供时钟。 */
void ACSPL_Init(ACSPL_Context *c, ACSPL_Clock clock_ns, uint64_t budget_ns);
/* 执行一个调度周期，返回执行状态。 */
ACSPL_Status ACSPL_RT(ACSPL_Context *c);
#ifdef __cplusplus
}
#endif
