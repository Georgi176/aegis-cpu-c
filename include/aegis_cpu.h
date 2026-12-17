#ifndef AEGIS_CPU_H
#define AEGIS_CPU_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define AEGIS_MEM_SIZE       4096U
#define AEGIS_NUM_REGS       8U
#define AEGIS_CAP_TABLE_SIZE 32U
#define AEGIS_SHADOW_DEPTH   64U
#define AEGIS_DATA_STACK_TOP (AEGIS_MEM_SIZE - 4U)

/* RFLAGS bitmasks */
#define AEGIS_FLAG_ZF (1U << 0) /* Zero Flag */
#define AEGIS_FLAG_CF (1U << 1) /* Carry Flag */
#define AEGIS_FLAG_SF (1U << 2) /* Sign Flag */
#define AEGIS_FLAG_OF (1U << 3) /* Overflow Flag */
#define AEGIS_FLAG_PF (1U << 4) /* Parity Flag (even parity of low byte) */

/* Capability permission bits */
#define AEGIS_PERM_READ  (1U << 0)
#define AEGIS_PERM_WRITE (1U << 1)

/* Hardware trap codes */
typedef enum {
    AEGIS_TRAP_NONE = 0,
    AEGIS_TRAP_HALT,
    AEGIS_TRAP_INVALID_OP,
    AEGIS_TRAP_CAP_INVALID,
    AEGIS_TRAP_CAP_BOUNDS,
    AEGIS_TRAP_CAP_PERM,
    AEGIS_TRAP_CAP_UAF,
    AEGIS_TRAP_SHADOW_OVERFLOW,
    AEGIS_TRAP_SHADOW_UNDERFLOW,
    AEGIS_TRAP_STACK_FAULT,
    AEGIS_TRAP_STEP_LIMIT
} AegisTrap;

/* Instruction opcodes */
typedef enum {
    OP_NOP = 0,
    OP_MOVI,     /* reg[rd] = imm */
    OP_MOV,      /* reg[rd] = reg[rs] */
    OP_ADD,      /* reg[rd] = alu_add(reg[rd], reg[rs]), updates RFLAGS */
    OP_SUB,      /* reg[rd] = alu_sub(reg[rd], reg[rs]), updates RFLAGS */
    OP_XOR,      /* reg[rd] = reg[rd] ^ reg[rs], updates RFLAGS */
    OP_CMP,      /* alu_sub(reg[rd], reg[rs]), updates RFLAGS only */
    OP_JMP,      /* rip = imm */
    OP_JZ,       /* if (ZF) rip = imm */
    OP_JNZ,      /* if (!ZF) rip = imm */
    OP_CALL,     /* push return addr to hardware shadow stack, rip = imm */
    OP_RET,      /* pop return addr from hardware shadow stack -> rip */
    OP_PUSH,     /* push reg[rd] to data stack */
    OP_POP,      /* pop from data stack -> reg[rd] */
    OP_CAP_ALLOC,/* reg[rd] = cap_id for memory [base=imm, len=rs_imm] with RW */
    OP_CAP_FREE, /* revoke capability in reg[rd] (increments epoch) */
    OP_CAP_STORE,/* mem[cap(rd) + offset(imm)] = reg[rs] (hardware-checked) */
    OP_CAP_LOAD, /* reg[rd] = mem[cap(rs) + offset(imm)] (hardware-checked) */
    OP_HALT
} AegisOpcode;

typedef struct {
    AegisOpcode op;
    uint8_t rd;
    uint8_t rs;
    int32_t imm;
    uint32_t aux;
} AegisInstr;

typedef struct {
    bool active;
    uint32_t base;
    uint32_t limit;
    uint8_t perms;
    uint32_t epoch;
} AegisCapability;

typedef struct {
    uint32_t regs[AEGIS_NUM_REGS];
    uint32_t rip;
    uint32_t rsp;
    uint32_t rflags;

    /* Hardware-isolated Shadow Return Stack (prevents ROP/stack smashing) */
    uint32_t shadow_stack[AEGIS_SHADOW_DEPTH];
    uint32_t shadow_sp;

    /* Hardware Capability Table + Epoch Revocation */
    AegisCapability caps[AEGIS_CAP_TABLE_SIZE];
    uint32_t next_epoch;

    /* Flat byte-addressable RAM */
    uint8_t mem[AEGIS_MEM_SIZE];

    /* Execution stats & fault state */
    uint64_t cycles;
    AegisTrap trap;
} AegisCPU;

/* Gate-level Digital Logic ALU (Half Adder -> Full Adder -> 32-bit Ripple ALU) */
void aegis_half_adder(uint8_t a, uint8_t b, uint8_t *sum, uint8_t *carry);
void aegis_full_adder(uint8_t a, uint8_t b, uint8_t cin, uint8_t *sum, uint8_t *cout);
uint32_t aegis_alu_addsub(uint32_t a, uint32_t b, bool sub, uint32_t *flags_out);

/* CPU lifecycle & execution */
void aegis_cpu_init(AegisCPU *cpu);
AegisTrap aegis_cpu_step(AegisCPU *cpu, const AegisInstr *prog, size_t prog_len);
AegisTrap aegis_cpu_run(AegisCPU *cpu, const AegisInstr *prog, size_t prog_len, uint64_t max_cycles);
const char *aegis_trap_name(AegisTrap trap);

/* Handle encoding: lower 16 bits = slot index, upper 16 bits = epoch tag */
uint32_t aegis_pack_cap(uint16_t slot, uint16_t epoch);
uint16_t aegis_cap_slot(uint32_t handle);
uint16_t aegis_cap_epoch(uint32_t handle);

#endif /* AEGIS_CPU_H */
