#include "aegis_cpu.h"

#include <stdio.h>
#include <string.h>

static void run_demo_safe_sum(void) {
    AegisCPU cpu;
    aegis_cpu_init(&cpu);

    /* Allocate 16-byte buffer via capability, store 2 values, sum via subroutine */
    const AegisInstr prog[] = {
        {OP_CAP_ALLOC, 0, 0, 128, 16},  /* r0 = cap(base=128, len=16) */
        {OP_MOVI,      1, 0, 42,  0},   /* r1 = 42 */
        {OP_MOVI,      2, 0, 58,  0},   /* r2 = 58 */
        {OP_CAP_STORE, 0, 1, 0,   0},   /* cap[r0 + 0] = 42 */
        {OP_CAP_STORE, 0, 2, 4,   0},   /* cap[r0 + 4] = 58 */
        {OP_CALL,      0, 0, 8,   0},   /* call sum_subroutine (index 8) */
        {OP_CAP_FREE,  0, 0, 0,   0},   /* revoke capability r0 */
        {OP_HALT,      0, 0, 0,   0},
        /* Subroutine at index 8 */
        {OP_CAP_LOAD,  3, 0, 0,   0},   /* r3 = cap[r0 + 0] */
        {OP_CAP_LOAD,  4, 0, 4,   0},   /* r4 = cap[r0 + 4] */
        {OP_ADD,       3, 4, 0,   0},   /* r3 = r3 + r4 (gate-level ALU) */
        {OP_RET,       0, 0, 0,   0}    /* return via hardware shadow stack */
    };

    const AegisTrap t = aegis_cpu_run(&cpu, prog, sizeof(prog) / sizeof(prog[0]), 100);
    printf("[1] Safe Capability + Shadow Stack Demo:\n");
    printf("    Trap=%s | Cycles=%llu | R3(sum)=%u | RFLAGS=0x%02X\n",
           aegis_trap_name(t), (unsigned long long)cpu.cycles, cpu.regs[3], cpu.rflags);
}

static void run_demo_oob_trap(void) {
    AegisCPU cpu;
    aegis_cpu_init(&cpu);

    const AegisInstr prog[] = {
        {OP_CAP_ALLOC, 0, 0, 256, 8},   /* 8-byte buffer */
        {OP_MOVI,      1, 0, 0xDEAD, 0},
        {OP_CAP_STORE, 0, 1, 8,   0},   /* Out-of-bounds write at offset 8 */
        {OP_HALT,      0, 0, 0,   0}
    };

    const AegisTrap t = aegis_cpu_run(&cpu, prog, sizeof(prog) / sizeof(prog[0]), 100);
    printf("[2] Hardware Buffer-Overflow Defense:\n");
    printf("    Attempted OOB write -> Trapped in silicon: %s (Cycles=%llu)\n",
           aegis_trap_name(t), (unsigned long long)cpu.cycles);
}

static void run_demo_uaf_trap(void) {
    AegisCPU cpu;
    aegis_cpu_init(&cpu);

    const AegisInstr prog[] = {
        {OP_CAP_ALLOC, 0, 0, 512, 16},
        {OP_CAP_FREE,  0, 0, 0,   0},   /* Revoke epoch */
        {OP_CAP_LOAD,  1, 0, 0,   0},   /* Use-after-free attempt */
        {OP_HALT,      0, 0, 0,   0}
    };

    const AegisTrap t = aegis_cpu_run(&cpu, prog, sizeof(prog) / sizeof(prog[0]), 100);
    printf("[3] Hardware Use-After-Free Defense:\n");
    printf("    Attempted UAF read  -> Trapped in silicon: %s (Cycles=%llu)\n",
           aegis_trap_name(t), (unsigned long long)cpu.cycles);
}

int main(void) {
    printf("Aegis-CPU: Dual-Stack Capability-Tagged Microarchitecture Simulator\n");
    printf("===================================================================\n");
    run_demo_safe_sum();
    run_demo_oob_trap();
    run_demo_uaf_trap();
    return 0;
}
