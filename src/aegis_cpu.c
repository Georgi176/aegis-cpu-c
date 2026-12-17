#include "aegis_cpu.h"

#include <string.h>

void aegis_half_adder(uint8_t a, uint8_t b, uint8_t *sum, uint8_t *carry) {
    const uint8_t ba = (uint8_t)(a & 1U);
    const uint8_t bb = (uint8_t)(b & 1U);
    *sum = (uint8_t)(ba ^ bb);
    *carry = (uint8_t)(ba & bb);
}

void aegis_full_adder(uint8_t a, uint8_t b, uint8_t cin, uint8_t *sum, uint8_t *cout) {
    uint8_t s1 = 0, c1 = 0, s2 = 0, c2 = 0;
    aegis_half_adder(a, b, &s1, &c1);
    aegis_half_adder(s1, cin, &s2, &c2);
    *sum = s2;
    *cout = (uint8_t)(c1 | c2);
}

static bool calc_even_parity(uint8_t low_byte) {
    uint8_t count = 0;
    for (uint8_t i = 0; i < 8U; ++i) {
        count = (uint8_t)(count + ((low_byte >> i) & 1U));
    }
    return (count & 1U) == 0U;
}

uint32_t aegis_alu_addsub(uint32_t a, uint32_t b, bool sub, uint32_t *flags_out) {
    /* Two's complement subtraction: a + (~b) + 1 when sub == true */
    const uint32_t b_eff = sub ? ~b : b;
    uint8_t carry = sub ? 1U : 0U;
    uint8_t carry_into_msb = 0U;
    uint32_t result = 0U;

    for (uint32_t bit = 0; bit < 32U; ++bit) {
        if (bit == 31U) {
            carry_into_msb = carry;
        }
        uint8_t s = 0U;
        uint8_t cout = 0U;
        aegis_full_adder(
            (uint8_t)((a >> bit) & 1U),
            (uint8_t)((b_eff >> bit) & 1U),
            carry,
            &s,
            &cout
        );
        result |= ((uint32_t)s << bit);
        carry = cout;
    }

    if (flags_out != NULL) {
        uint32_t flags = 0U;
        if (result == 0U) {
            flags |= AEGIS_FLAG_ZF;
        }
        /* For subtraction, CF=1 indicates borrow (unsigned a < b) */
        if (sub ? (carry == 0U) : (carry == 1U)) {
            flags |= AEGIS_FLAG_CF;
        }
        if ((result & 0x80000000U) != 0U) {
            flags |= AEGIS_FLAG_SF;
        }
        if ((carry_into_msb ^ carry) != 0U) {
            flags |= AEGIS_FLAG_OF;
        }
        if (calc_even_parity((uint8_t)(result & 0xFFU))) {
            flags |= AEGIS_FLAG_PF;
        }
        *flags_out = flags;
    }
    return result;
}

uint32_t aegis_pack_cap(uint16_t slot, uint16_t epoch) {
    return ((uint32_t)epoch << 16) | (uint32_t)slot;
}

uint16_t aegis_cap_slot(uint32_t handle) {
    return (uint16_t)(handle & 0xFFFFU);
}

uint16_t aegis_cap_epoch(uint32_t handle) {
    return (uint16_t)((handle >> 16) & 0xFFFFU);
}

void aegis_cpu_init(AegisCPU *cpu) {
    memset(cpu, 0, sizeof(*cpu));
    cpu->rsp = AEGIS_DATA_STACK_TOP;
    cpu->next_epoch = 1U;
}

static AegisTrap validate_capability(
    const AegisCPU *cpu,
    uint32_t handle,
    int32_t offset,
    uint8_t req_perm,
    uint32_t *phys_addr_out
) {
    const uint16_t slot = aegis_cap_slot(handle);
    const uint16_t epoch = aegis_cap_epoch(handle);

    if (slot >= AEGIS_CAP_TABLE_SIZE) {
        return AEGIS_TRAP_CAP_INVALID;
    }
    const AegisCapability *cap = &cpu->caps[slot];
    if (!cap->active || cap->epoch != (uint32_t)epoch) {
        return AEGIS_TRAP_CAP_UAF;
    }
    if ((cap->perms & req_perm) != req_perm) {
        return AEGIS_TRAP_CAP_PERM;
    }
    if (offset < 0) {
        return AEGIS_TRAP_CAP_BOUNDS;
    }
    const uint32_t uoff = (uint32_t)offset;
    /* 4-byte aligned word access check within [base, base + limit) */
    if (uoff + 4U > cap->limit || uoff + 4U < uoff) {
        return AEGIS_TRAP_CAP_BOUNDS;
    }
    const uint32_t addr = cap->base + uoff;
    if (addr + 4U > AEGIS_MEM_SIZE || addr < cap->base) {
        return AEGIS_TRAP_CAP_BOUNDS;
    }
    *phys_addr_out = addr;
    return AEGIS_TRAP_NONE;
}

static void mem_write_u32(uint8_t *mem, uint32_t addr, uint32_t val) {
    mem[addr]     = (uint8_t)(val & 0xFFU);
    mem[addr + 1] = (uint8_t)((val >> 8) & 0xFFU);
    mem[addr + 2] = (uint8_t)((val >> 16) & 0xFFU);
    mem[addr + 3] = (uint8_t)((val >> 24) & 0xFFU);
}

static uint32_t mem_read_u32(const uint8_t *mem, uint32_t addr) {
    return ((uint32_t)mem[addr]) |
           ((uint32_t)mem[addr + 1] << 8) |
           ((uint32_t)mem[addr + 2] << 16) |
           ((uint32_t)mem[addr + 3] << 24);
}

AegisTrap aegis_cpu_step(AegisCPU *cpu, const AegisInstr *prog, size_t prog_len) {
    if (cpu->trap != AEGIS_TRAP_NONE) {
        return cpu->trap;
    }
    if (cpu->rip >= prog_len) {
        cpu->trap = AEGIS_TRAP_INVALID_OP;
        return cpu->trap;
    }

    /* 1. FETCH */
    const AegisInstr ins = prog[cpu->rip];
    cpu->rip += 1U;
    cpu->cycles += 1U;

    if (ins.rd >= AEGIS_NUM_REGS || ins.rs >= AEGIS_NUM_REGS) {
        cpu->trap = AEGIS_TRAP_INVALID_OP;
        return cpu->trap;
    }

    /* 2. DECODE & 3. EXECUTE / 4. MEM / 5. WRITEBACK */
    switch (ins.op) {
        case OP_NOP:
            break;

        case OP_MOVI:
            cpu->regs[ins.rd] = (uint32_t)ins.imm;
            break;

        case OP_MOV:
            cpu->regs[ins.rd] = cpu->regs[ins.rs];
            break;

        case OP_ADD:
            cpu->regs[ins.rd] = aegis_alu_addsub(
                cpu->regs[ins.rd], cpu->regs[ins.rs], false, &cpu->rflags
            );
            break;

        case OP_SUB:
            cpu->regs[ins.rd] = aegis_alu_addsub(
                cpu->regs[ins.rd], cpu->regs[ins.rs], true, &cpu->rflags
            );
            break;

        case OP_XOR: {
            const uint32_t res = cpu->regs[ins.rd] ^ cpu->regs[ins.rs];
            cpu->regs[ins.rd] = res;
            uint32_t f = 0U;
            if (res == 0U) f |= AEGIS_FLAG_ZF;
            if ((res & 0x80000000U) != 0U) f |= AEGIS_FLAG_SF;
            if (calc_even_parity((uint8_t)(res & 0xFFU))) f |= AEGIS_FLAG_PF;
            cpu->rflags = f;
            break;
        }

        case OP_CMP:
            (void)aegis_alu_addsub(
                cpu->regs[ins.rd], cpu->regs[ins.rs], true, &cpu->rflags
            );
            break;

        case OP_JMP:
            cpu->rip = (uint32_t)ins.imm;
            break;

        case OP_JZ:
            if ((cpu->rflags & AEGIS_FLAG_ZF) != 0U) {
                cpu->rip = (uint32_t)ins.imm;
            }
            break;

        case OP_JNZ:
            if ((cpu->rflags & AEGIS_FLAG_ZF) == 0U) {
                cpu->rip = (uint32_t)ins.imm;
            }
            break;

        case OP_CALL:
            if (cpu->shadow_sp >= AEGIS_SHADOW_DEPTH) {
                cpu->trap = AEGIS_TRAP_SHADOW_OVERFLOW;
                return cpu->trap;
            }
            /* Return address stored ONLY in hardware shadow stack, never in RAM */
            cpu->shadow_stack[cpu->shadow_sp++] = cpu->rip;
            cpu->rip = (uint32_t)ins.imm;
            break;

        case OP_RET:
            if (cpu->shadow_sp == 0U) {
                cpu->trap = AEGIS_TRAP_SHADOW_UNDERFLOW;
                return cpu->trap;
            }
            cpu->rip = cpu->shadow_stack[--cpu->shadow_sp];
            break;

        case OP_PUSH:
            if (cpu->rsp < 4U) {
                cpu->trap = AEGIS_TRAP_STACK_FAULT;
                return cpu->trap;
            }
            cpu->rsp -= 4U;
            mem_write_u32(cpu->mem, cpu->rsp, cpu->regs[ins.rd]);
            break;

        case OP_POP:
            if (cpu->rsp + 4U > AEGIS_MEM_SIZE) {
                cpu->trap = AEGIS_TRAP_STACK_FAULT;
                return cpu->trap;
            }
            cpu->regs[ins.rd] = mem_read_u32(cpu->mem, cpu->rsp);
            cpu->rsp += 4U;
            break;

        case OP_CAP_ALLOC: {
            const uint32_t base = (uint32_t)ins.imm;
            const uint32_t limit = ins.aux;
            if (limit == 0U || base + limit > AEGIS_MEM_SIZE || base + limit < base) {
                cpu->trap = AEGIS_TRAP_CAP_BOUNDS;
                return cpu->trap;
            }
            uint16_t slot = AEGIS_CAP_TABLE_SIZE;
            for (uint16_t i = 0; i < AEGIS_CAP_TABLE_SIZE; ++i) {
                if (!cpu->caps[i].active) {
                    slot = i;
                    break;
                }
            }
            if (slot == AEGIS_CAP_TABLE_SIZE) {
                cpu->trap = AEGIS_TRAP_CAP_INVALID;
                return cpu->trap;
            }
            const uint16_t epoch = (uint16_t)(cpu->next_epoch++ & 0xFFFFU);
            cpu->caps[slot].active = true;
            cpu->caps[slot].base = base;
            cpu->caps[slot].limit = limit;
            cpu->caps[slot].perms = (uint8_t)(AEGIS_PERM_READ | AEGIS_PERM_WRITE);
            cpu->caps[slot].epoch = epoch;
            cpu->regs[ins.rd] = aegis_pack_cap(slot, epoch);
            break;
        }

        case OP_CAP_FREE: {
            const uint32_t handle = cpu->regs[ins.rd];
            const uint16_t slot = aegis_cap_slot(handle);
            const uint16_t epoch = aegis_cap_epoch(handle);
            if (slot >= AEGIS_CAP_TABLE_SIZE || !cpu->caps[slot].active ||
                cpu->caps[slot].epoch != (uint32_t)epoch) {
                cpu->trap = AEGIS_TRAP_CAP_UAF;
                return cpu->trap;
            }
            cpu->caps[slot].active = false;
            cpu->caps[slot].epoch = cpu->next_epoch++;
            break;
        }

        case OP_CAP_STORE: {
            uint32_t addr = 0U;
            const AegisTrap t = validate_capability(
                cpu, cpu->regs[ins.rd], ins.imm, AEGIS_PERM_WRITE, &addr
            );
            if (t != AEGIS_TRAP_NONE) {
                cpu->trap = t;
                return cpu->trap;
            }
            mem_write_u32(cpu->mem, addr, cpu->regs[ins.rs]);
            break;
        }

        case OP_CAP_LOAD: {
            uint32_t addr = 0U;
            const AegisTrap t = validate_capability(
                cpu, cpu->regs[ins.rs], ins.imm, AEGIS_PERM_READ, &addr
            );
            if (t != AEGIS_TRAP_NONE) {
                cpu->trap = t;
                return cpu->trap;
            }
            cpu->regs[ins.rd] = mem_read_u32(cpu->mem, addr);
            break;
        }

        case OP_HALT:
            cpu->trap = AEGIS_TRAP_HALT;
            return cpu->trap;

        default:
            cpu->trap = AEGIS_TRAP_INVALID_OP;
            return cpu->trap;
    }
    return AEGIS_TRAP_NONE;
}

AegisTrap aegis_cpu_run(AegisCPU *cpu, const AegisInstr *prog, size_t prog_len, uint64_t max_cycles) {
    while (cpu->cycles < max_cycles) {
        const AegisTrap t = aegis_cpu_step(cpu, prog, prog_len);
        if (t != AEGIS_TRAP_NONE) {
            return t;
        }
    }
    cpu->trap = AEGIS_TRAP_STEP_LIMIT;
    return cpu->trap;
}

const char *aegis_trap_name(AegisTrap trap) {
    switch (trap) {
        case AEGIS_TRAP_NONE:             return "NONE";
        case AEGIS_TRAP_HALT:             return "HALT";
        case AEGIS_TRAP_INVALID_OP:       return "INVALID_OP";
        case AEGIS_TRAP_CAP_INVALID:      return "CAP_INVALID";
        case AEGIS_TRAP_CAP_BOUNDS:       return "CAP_BOUNDS_VIOLATION";
        case AEGIS_TRAP_CAP_PERM:         return "CAP_PERMISSION_DENIED";
        case AEGIS_TRAP_CAP_UAF:          return "CAP_USE_AFTER_FREE";
        case AEGIS_TRAP_SHADOW_OVERFLOW:  return "SHADOW_STACK_OVERFLOW";
        case AEGIS_TRAP_SHADOW_UNDERFLOW: return "SHADOW_STACK_UNDERFLOW";
        case AEGIS_TRAP_STACK_FAULT:      return "DATA_STACK_FAULT";
        case AEGIS_TRAP_STEP_LIMIT:       return "STEP_LIMIT_EXCEEDED";
        default:                          return "UNKNOWN";
    }
}
