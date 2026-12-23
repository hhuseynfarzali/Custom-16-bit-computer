#include "isa.h"
#include <stdint.h>
#include <stdio.h>

static uint32_t rom[65536];

struct Step
{
    uint8_t addr;
    uint8_t data;
    uint8_t dst;
    uint8_t alu;
    uint8_t mod;
    uint8_t acc;
    uint8_t cond;
    uint8_t inc_pc;
    uint8_t msv;
    uint8_t save_flg;
    uint8_t rst_mc;
    uint8_t clr_pid;
};

static uint32_t pack(struct Step s)
{
    return ((uint32_t)(s.addr     & 0xF)  << SHIFT_ADDR_SRC)
         | ((uint32_t)(s.data     & 0x1F) << SHIFT_DATA_SRC)
         | ((uint32_t)(s.dst      & 0x1F) << SHIFT_DATA_DST)
         | ((uint32_t)(s.alu      & 0xF)  << SHIFT_ALU_OP)
         | ((uint32_t)(s.mod      & 0x3)  << SHIFT_RAM_MOD)
         | ((uint32_t)(s.acc      & 0x3)  << SHIFT_VAT_ACC)
         | ((uint32_t)(s.inc_pc   & 1)    << BIT_PC_INC)
         | ((uint32_t)(s.msv      & 1)    << BIT_ALU_MSV)
         | ((uint32_t)(s.save_flg & 1)    << BIT_FLG_SAVE)
         | ((uint32_t)(s.rst_mc   & 1)    << BIT_MC_RESET)
         | ((uint32_t)(s.clr_pid  & 1)    << BIT_PID_CLEAR)
         | ((uint32_t)(s.cond     & 0x7)  << SHIFT_COND);
}

#define STEP(...) pack((struct Step){ .acc = IDLE, __VA_ARGS__})

static void set_seq(
    uint8_t op,
    uint8_t m1,
    uint8_t m2,
    const uint32_t* steps,
    int count)
{
    uint16_t ir_hi =
      ((op & 0b111111) << 6) 
    | ((m1 & 0b111) << 3)
    | ((m2 & 0b111));
    
    for (int i = 0; i < count; i++) {
        rom[ir_hi << 4 | (i + 1)] = steps[i];
    }
}

static void reg_alu_binary(uint8_t op, uint8_t alu_op, uint8_t save_flg) {
    const uint32_t imm_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_ALU1,
            .dst = DST_RS1,
            .alu = alu_op,

            .save_flg = save_flg,
            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(op, IMM, REG, imm_reg, 3);

    const uint32_t reg_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_ALU1,
            .dst = DST_RS1,
            .alu = alu_op,

            .save_flg = save_flg,
            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(op, REG, REG, reg_reg, 2);

    const uint32_t mem_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_ALU1,
            .dst = DST_RS1,
            .alu = alu_op,

            .save_flg = save_flg,
            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(op, MEM, REG, mem_reg, 4);

    const uint32_t freg_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_ALU1,
            .dst = DST_RS1,
            .alu = alu_op,

            .save_flg = save_flg,
            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(op, FREG, REG, freg_reg, 4);
}
static void reg_alu_unary(uint8_t op, uint8_t alu_op, uint8_t save_flg) {
    const uint32_t reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_ALU1,
            .dst = DST_RS1,
            .alu = alu_op,

            .save_flg = save_flg,
            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(op, REG, AMOD_NONE, reg, 2);
}
static void reg_cmp_op(uint8_t op, uint8_t alu_op) {
    const uint32_t imm_reg[] = {
        STEP(.addr = ADDR_PC, .data = DATA_RAM, .dst = DST_T1, .acc = FETCH, .inc_pc = 1),
        STEP(.addr = ADDR_PC, .data = DATA_RAM, .dst = DST_RS, .acc = FETCH),
        STEP(.dst = DST_NONE, .alu = alu_op, .save_flg = 1, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, IMM, REG, imm_reg, 3);

    const uint32_t reg_reg[] = {
        STEP(.addr = ADDR_PC, .data = DATA_RAM, .dst = DST_RS, .acc = FETCH),
        STEP(.dst = DST_NONE, .alu = alu_op, .save_flg = 1, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, REG, REG, reg_reg, 2);

    const uint32_t mem_reg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_ABR, .acc = FETCH, .inc_pc = 1),
        STEP(.addr = ADDR_ABR, .data = DATA_RAM, .dst = DST_T1,  .acc = READ),
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_RS,  .acc = FETCH),
        STEP(.dst = DST_NONE, .alu = alu_op, .save_flg = 1, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, MEM, REG, mem_reg, 4);

    const uint32_t freg_reg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_AGU, .acc = FETCH, .inc_pc = 1),
        STEP(.addr = ADDR_AGU, .data = DATA_RAM, .dst = DST_T1,  .acc = READ),
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_RS,  .acc = FETCH),
        STEP(.dst = DST_NONE, .alu = alu_op, .save_flg = 1, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, FREG, REG, freg_reg, 4);
}
static void reg_alu_mul(uint8_t op, uint8_t save_flg) {
    const uint32_t imm_reg[] = {
        STEP(.addr = ADDR_PC, .data = DATA_RAM, .dst = DST_T1, .acc = FETCH, .inc_pc = 1),
        STEP(.addr = ADDR_PC, .data = DATA_RAM, .dst = DST_RS, .acc = FETCH),
        STEP(.alu = MUL, .msv = 1),
        STEP(.alu = MUL, .data = DATA_ALU1, .dst = DST_RS1, .save_flg = save_flg, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, IMM, REG, imm_reg, 4);

    const uint32_t reg_reg[] = {
        STEP(.addr = ADDR_PC, .data = DATA_RAM, .dst = DST_RS, .acc = FETCH),
        STEP(.alu = MUL, .msv = 1),
        STEP(.alu = MUL, .data = DATA_ALU1, .dst = DST_RS1, .save_flg = save_flg, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, REG, REG, reg_reg, 3);

    const uint32_t mem_reg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_ABR, .acc = FETCH, .inc_pc = 1),
        STEP(.addr = ADDR_ABR, .data = DATA_RAM, .dst = DST_T1,  .acc = READ),
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_RS,  .acc = FETCH),
        STEP(.alu = MUL, .msv = 1),
        STEP(.alu = MUL, .data = DATA_ALU1, .dst = DST_RS1, .save_flg = save_flg, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, MEM, REG, mem_reg, 5);

    const uint32_t freg_reg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_AGU, .acc = FETCH, .inc_pc = 1),
        STEP(.addr = ADDR_AGU, .data = DATA_RAM, .dst = DST_T1,  .acc = READ),
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_RS,  .acc = FETCH),
        STEP(.alu = MUL, .msv = 1),
        STEP(.alu = MUL, .data = DATA_ALU1, .dst = DST_RS1, .save_flg = save_flg, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, FREG, REG, freg_reg, 5);
}
static void reg_alu_div_mod(uint8_t op, uint8_t data_src) {
    const uint32_t imm_reg[] = {
        STEP(.addr = ADDR_PC, .data = DATA_RAM, .dst = DST_T1, .acc = FETCH, .inc_pc = 1),
        STEP(.addr = ADDR_PC, .data = DATA_RAM, .dst = DST_RS, .acc = FETCH),
        STEP(.alu = DIV, .data = data_src, .dst = DST_RS1, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, IMM, REG, imm_reg, 3);

    const uint32_t reg_reg[] = {
        STEP(.addr = ADDR_PC, .data = DATA_RAM, .dst = DST_RS, .acc = FETCH),
        STEP(.alu = DIV, .data = data_src, .dst = DST_RS1, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, REG, REG, reg_reg, 2);

    const uint32_t mem_reg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_ABR, .acc = FETCH, .inc_pc = 1),
        STEP(.addr = ADDR_ABR, .data = DATA_RAM, .dst = DST_T1,  .acc = READ),
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_RS,  .acc = FETCH),
        STEP(.alu = DIV, .data = data_src, .dst = DST_RS1, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, MEM, REG, mem_reg, 4);

    const uint32_t freg_reg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_AGU, .acc = FETCH, .inc_pc = 1),
        STEP(.addr = ADDR_AGU, .data = DATA_RAM, .dst = DST_T1,  .acc = READ),
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_RS,  .acc = FETCH),
        STEP(.alu = DIV, .data = data_src, .dst = DST_RS1, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(op, FREG, REG, freg_reg, 4);
}
static void reg_jump(uint8_t op, uint8_t dst, uint8_t cond) {
    const uint32_t imm[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = dst,

            .acc = FETCH,
            .mod = FULL_WORD,

            .cond = cond,
            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(op, IMM, AMOD_NONE, imm, 1);

    const uint32_t reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_RS1,
            .dst = dst,

            .cond = cond,
            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(op, REG, AMOD_NONE, reg, 2);

    const uint32_t mem[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_RAM,
            .dst = dst,

            .acc = READ,
            .mod = FULL_WORD,

            .cond = cond,
            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(op, MEM, AMOD_NONE, mem, 2);

    const uint32_t freg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_AGU,
            .dst = dst,

            .cond = cond,
            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(op, FREG, AMOD_NONE, freg, 2);
}

// Registering macro-operations with their micro-instruction sequences one by one
static void register_instructions(void)
{
    // NOP
    const uint32_t nop[] = {
        STEP(.rst_mc = 1)
    };
    set_seq(OP_NOP, AMOD_NONE, AMOD_NONE, nop, 1);

    // SETPID
    const uint32_t setpid_imm[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_PID,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1
        )
    };
    set_seq(OP_SETPID, IMM, AMOD_NONE, setpid_imm, 1);

    const uint32_t setpid_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_RS1,
            .dst = DST_PID,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_SETPID, REG, AMOD_NONE, setpid_reg, 2);

    const uint32_t setpid_mem[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_RAM,
            .dst = DST_PID,

            .acc = READ,
            .mod = FULL_WORD,

            .rst_mc = 1,
        )
    };
    set_seq(OP_SETPID, MEM, AMOD_NONE, setpid_mem, 2);

    const uint32_t setpid_ireg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_RAM,
            .dst = DST_PID,

            .acc = READ,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1
        ),
    };
    set_seq(OP_SETPID, IREG, AMOD_NONE, setpid_ireg, 3);

    const uint32_t setpid_freg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_RAM,
            .dst = DST_PID,

            .acc = READ,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_SETPID, FREG, AMOD_NONE, setpid_freg, 2);

    // MAPPT
    const uint32_t mappt_imm_imm[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_T1,
            .dst = DST_VAT,

            .acc = IDLE,

            .inc_pc = 1,
            .rst_mc = 1
        )
    };
    set_seq(OP_MAPPT, IMM, IMM, mappt_imm_imm, 3);

    const uint32_t mappt_imm_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_RS1,
            .dst = DST_VAT,

            .acc = IDLE,

            .inc_pc = 1,
            .rst_mc = 1
        )
    };
    set_seq(OP_MAPPT, IMM, REG, mappt_imm_reg, 3);

    const uint32_t mappt_reg_imm[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_T1,
            .dst = DST_VAT,

            .acc = IDLE,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MAPPT, REG, IMM, mappt_reg_imm, 3);

    const uint32_t mappt_reg_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_RS2,
            .dst = DST_VAT,

            .acc = IDLE,
            
            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MAPPT, REG, REG, mappt_reg_reg, 2);

    // MOV
    const uint32_t mov_imm_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_T1,
            .dst = DST_RS1,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, IMM, REG, mov_imm_reg, 3);

    const uint32_t mov_reg_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_RS1,
            .dst = DST_RS2,

            .acc = IDLE,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, REG, REG, mov_reg_reg, 2);

    const uint32_t mov_mem_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_RAM,
            .dst = DST_RS1,

            .acc = READ,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, MEM, REG, mov_mem_reg, 3);

    const uint32_t mov_ireg_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_RAM,
            .dst = DST_RS2,
            
            .acc = READ,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, IREG, REG, mov_ireg_reg, 2);

    const uint32_t mov_freg_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_RAM,
            .dst = DST_RS1,

            .acc = READ,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, FREG, REG, mov_freg_reg, 3);

    const uint32_t mov_imm_mem[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_T1,
            .dst = DST_RAM,

            .acc = WRITE,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, IMM, MEM, mov_imm_mem, 3);

    const uint32_t mov_reg_mem[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_RS1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, REG, MEM, mov_reg_mem, 3);

    const uint32_t mov_mem_mem[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_T1,
            .data = DATA_RAM,
            .dst = DST_T2,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_T2,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, MEM, MEM, mov_mem_mem, 4);

    const uint32_t mov_ireg_mem[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_T1,
            .dst = DATA_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, IREG, MEM, mov_ireg_mem, 4);

    const uint32_t mov_freg_mem[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_T1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, FREG, MEM, mov_freg_mem, 4);

    const uint32_t mov_imm_ireg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_T1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, IMM, IREG, mov_imm_ireg, 3);

    const uint32_t mov_reg_ireg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD
        ),
        STEP(
            .addr = ADDR_RS2,
            .data = DATA_RS1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1
        )
    };
    set_seq(OP_MOV, REG, IREG, mov_reg_ireg, 2);

    const uint32_t mov_mem_ireg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_T1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1
        )
    };
    set_seq(OP_MOV, MEM, IREG, mov_mem_ireg, 4);

    const uint32_t mov_ireg_ireg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD
        ),
        STEP(
            .addr = ADDR_RS2,
            .data = DATA_T1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1
        )
    };
    set_seq(OP_MOV, IREG, IREG, mov_ireg_ireg, 3);

    const uint32_t mov_freg_ireg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_T1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1
        )
    };
    set_seq(OP_MOV, FREG, IREG, mov_freg_ireg, 4);

    const uint32_t mov_imm_freg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_T1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, IMM, FREG, mov_imm_freg, 3);

    const uint32_t mov_reg_freg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_RS1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, REG, FREG, mov_reg_freg, 3);

    const uint32_t mov_mem_freg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_T1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, MEM, FREG, mov_mem_freg, 4);

    const uint32_t mov_ireg_freg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_T1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, IREG, FREG, mov_ireg_freg, 4);

    const uint32_t mov_freg_freg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_T1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_MOV, FREG, FREG, mov_freg_freg, 4);

    // LEA
    const uint32_t freg_resolve_step = STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,
            
            .inc_pc = 1,
        );

    const uint32_t lea_freg_reg[] = {
        freg_resolve_step,
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_AGU,
            .dst = DST_RS1,
            
            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_LEA, FREG, REG, lea_freg_reg, 3);

    const uint32_t lea_freg_mem[] = {
        freg_resolve_step,
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_AGU,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_LEA, FREG, MEM, lea_freg_mem, 3);

    const uint32_t lea_freg_ireg[] = {
        freg_resolve_step,
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_AGU,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_LEA, FREG, IREG, lea_freg_ireg, 3);

    const uint32_t lea_freg_freg[] = {
        freg_resolve_step,
        STEP(
            .data = DATA_AGU,
            .dst = DST_T1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_T1,
            .dst = DST_RAM,

            .acc = WRITE,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_LEA, FREG, FREG, lea_freg_freg, 4);

    // Binary ALU macros
    reg_alu_binary(OP_ADD,  ADD, 0);  reg_alu_binary(OP_ADDF, ADD, 1);
    reg_alu_binary(OP_SUB,  SUB, 0);  reg_alu_binary(OP_SUBF, SUB, 1);
    reg_alu_binary(OP_AND,  AND, 0);  reg_alu_binary(OP_ANDF, AND, 1);
    reg_alu_binary(OP_OR,   OR,  0);  reg_alu_binary(OP_ORF,  OR,  1);
    reg_alu_binary(OP_XOR,  XOR, 0);  reg_alu_binary(OP_XORF, XOR, 1);
    reg_alu_binary(OP_SHL,  SHL, 0);  reg_alu_binary(OP_SHLF, SHL, 1);
    reg_alu_binary(OP_SHR,  SHR, 0);  reg_alu_binary(OP_SHRF, SHR, 1);
    reg_alu_binary(OP_SAR,  SAR, 0);  reg_alu_binary(OP_SARF, SAR, 1);

    // Unary ALU macros
    reg_alu_unary(OP_NOT,  NOT, 0);
    reg_alu_unary(OP_NEG,  NEG, 0);
    reg_alu_unary(OP_NEGF, NEG, 1);

    // Conditional ALU macros
    reg_cmp_op(OP_CMP,  SUB);
    reg_cmp_op(OP_TEST, AND);

    // MUL, DIV, MOD and complementary GETMULH
    reg_alu_mul(OP_MUL,  0);
    reg_alu_mul(OP_MULF, 1);
    reg_alu_div_mod(OP_DIV, DATA_ALU1);
    reg_alu_div_mod(OP_MOD, DATA_ALU2);

    const uint32_t getmulh_reg[] = {
        STEP(.addr = ADDR_PC, .data = DATA_RAM, .dst = DST_RS, .acc = FETCH),
        STEP(.alu = MUL, .data = DATA_ALU2, .dst = DST_RS1, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(OP_GETMULH, REG, AMOD_NONE, getmulh_reg, 2);

    // JUMP macros
    reg_jump(OP_JP,  DST_PC,   COND_NONE);
    reg_jump(OP_JZ,  DST_NONE, ZF);
    reg_jump(OP_JNZ, DST_NONE, nZF);
    reg_jump(OP_JC,  DST_NONE, CF);
    reg_jump(OP_JS,  DST_NONE, SF);
    reg_jump(OP_JO,  DST_NONE, OF);

    // OUT (terminal I/O)
    const uint32_t out_imm[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_OUT,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_OUT, IMM, AMOD_NONE, out_imm, 1);

    const uint32_t out_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_RS1,
            .dst = DST_OUT,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_OUT, REG, AMOD_NONE, out_reg, 2);

    const uint32_t out_mem[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_ABR,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_ABR,
            .data = DATA_RAM,
            .dst = DST_OUT,

            .acc = READ,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_OUT, MEM, AMOD_NONE, out_mem, 2);

    const uint32_t out_ireg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_RAM,
            .dst = DST_OUT,

            .acc = READ,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_OUT, IREG, AMOD_NONE, out_ireg, 2);

    const uint32_t out_freg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_RAM,
            .dst = DST_OUT,

            .acc = READ,
            .mod = FULL_WORD,

            .inc_pc = 1,
            .rst_mc = 1,
        )
    };
    set_seq(OP_OUT, FREG, AMOD_NONE, out_freg, 2);

    // SWPID
    const uint32_t swpid_imm_imm[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_PC,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_T1,
            .dst = DST_PID,

            .acc = IDLE,

            .rst_mc = 1,
        )
    };
    set_seq(OP_SWPID, IMM, IMM, swpid_imm_imm, 3);

    const uint32_t swpid_imm_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_RS1,
            .dst = DST_PC,
        ),
        STEP(
            .data = DATA_T1,
            .dst = DST_PID,

            .acc = IDLE,

            .rst_mc = 1,
        )
    };
    set_seq(OP_SWPID, IMM, REG, swpid_imm_reg, 4);

    const uint32_t swpid_reg_imm[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_PC,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_RS1,
            .dst = DST_PID,

            .acc = IDLE,

            .rst_mc = 1,
        )
    };
    set_seq(OP_SWPID, REG, IMM, swpid_reg_imm, 3);

    const uint32_t swpid_reg_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_RS2,
            .dst = DST_PC,
        ),
        STEP(
            .data = DATA_RS1,
            .dst = DST_PID,

            .acc = IDLE,

            .rst_mc = 1,
        )
    };
    set_seq(OP_SWPID, REG, REG, swpid_reg_reg, 3);

    const uint32_t swpid_ireg_reg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_RAM,
            .dst = DST_PID,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_RS2,
            .dst = DST_PC,

            .acc = IDLE,

            .rst_mc = 1,
        )
    };
    set_seq(OP_SWPID, IREG, REG, swpid_ireg_reg, 3);

    const uint32_t swpid_ireg_ireg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_RS2,
            .data = DATA_RAM,
            .dst = DST_PC,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_T1,
            .dst = DST_PID,

            .acc = IDLE,

            .rst_mc = 1,
        )
    };
    set_seq(OP_SWPID, IREG, IREG, swpid_ireg_ireg, 4);

    const uint32_t swpid_ireg_freg[] = {
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_RS,

            .acc = FETCH,
            .mod = FULL_WORD,

            .inc_pc = 1,
        ),
        STEP(
            .addr = ADDR_RS1,
            .data = DATA_RAM,
            .dst = DST_T1,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_PC,
            .data = DATA_RAM,
            .dst = DST_AGU,

            .acc = FETCH,
            .mod = FULL_WORD,
        ),
        STEP(
            .addr = ADDR_AGU,
            .data = DATA_RAM,
            .dst = DST_PC,

            .acc = READ,
            .mod = FULL_WORD,
        ),
        STEP(
            .data = DATA_T1,
            .dst = DST_PID,

            .acc = IDLE,

            .rst_mc = 1,
        )
    };
    set_seq(OP_SWPID, IREG, FREG, swpid_ireg_freg, 5);

    // RDISK
    const uint32_t rdisk_imm_reg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM,  .dst = DST_ABR, .acc = FETCH, .mod = FULL_WORD, .inc_pc = 1),
        STEP(.addr = ADDR_PC,  .data = DATA_RAM,  .dst = DST_RS,  .acc = FETCH, .mod = FULL_WORD),
        STEP(.addr = ADDR_ABR, .data = DATA_DISK, .dst = DST_RS1, .acc = IDLE,  .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(OP_RDISK, IMM, REG, rdisk_imm_reg, 3);

    const uint32_t rdisk_reg_reg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM,  .dst = DST_RS,  .acc = FETCH, .mod = FULL_WORD),
        STEP(.addr = ADDR_RS1, .data = DATA_DISK, .dst = DST_RS2, .acc = IDLE,  .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(OP_RDISK, REG, REG, rdisk_reg_reg, 2);

    const uint32_t rdisk_reg_ireg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM,  .dst = DST_RS,  .acc = FETCH, .mod = FULL_WORD),
        STEP(.addr = ADDR_RS1, .data = DATA_DISK, .dst = DST_T1,  .acc = IDLE),
        STEP(.addr = ADDR_RS2, .data = DATA_T1,   .dst = DST_RAM, .acc = WRITE, .mod = FULL_WORD, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(OP_RDISK, REG, IREG, rdisk_reg_ireg, 3);

    const uint32_t rdisk_imm_freg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM,  .dst = DST_ABR, .acc = FETCH, .mod = FULL_WORD, .inc_pc = 1),
        STEP(.addr = ADDR_ABR, .data = DATA_DISK, .dst = DST_T1,  .acc = IDLE),
        STEP(.addr = ADDR_PC,  .data = DATA_RAM,  .dst = DST_AGU, .acc = FETCH, .mod = FULL_WORD),
        STEP(.addr = ADDR_AGU, .data = DATA_T1,   .dst = DST_RAM, .acc = WRITE, .mod = FULL_WORD, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(OP_RDISK, IMM, FREG, rdisk_imm_freg, 4);

    const uint32_t rdisk_reg_freg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM,  .dst = DST_RS,  .acc = FETCH, .mod = FULL_WORD, .inc_pc = 1),
        STEP(.addr = ADDR_RS1, .data = DATA_DISK, .dst = DST_T1,  .acc = IDLE),
        STEP(.addr = ADDR_PC,  .data = DATA_RAM,  .dst = DST_AGU, .acc = FETCH, .mod = FULL_WORD),
        STEP(.addr = ADDR_AGU, .data = DATA_T1,   .dst = DST_RAM, .acc = WRITE, .mod = FULL_WORD, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(OP_RDISK, REG, FREG, rdisk_reg_freg, 4);

    // RKEY
    const uint32_t rkey_reg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_RS,  .acc = FETCH, .mod = FULL_WORD),
        STEP(.data = DATA_KEY, .dst = DST_RS1,  .acc = IDLE,  .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(OP_RKEY, REG, AMOD_NONE, rkey_reg, 2);

    const uint32_t rkey_mem[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_ABR, .acc = FETCH, .mod = FULL_WORD),
        STEP(.addr = ADDR_ABR, .data = DATA_KEY, .dst = DST_RAM, .acc = WRITE, .mod = FULL_WORD, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(OP_RKEY, MEM, AMOD_NONE, rkey_mem, 2);

    const uint32_t rkey_ireg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_RS,  .acc = FETCH, .mod = FULL_WORD),
        STEP(.addr = ADDR_RS1, .data = DATA_KEY, .dst = DST_RAM, .acc = WRITE, .mod = FULL_WORD, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(OP_RKEY, IREG, AMOD_NONE, rkey_ireg, 2);

    const uint32_t rkey_freg[] = {
        STEP(.addr = ADDR_PC,  .data = DATA_RAM, .dst = DST_AGU, .acc = FETCH, .mod = FULL_WORD),
        STEP(.addr = ADDR_AGU, .data = DATA_KEY, .dst = DST_RAM, .acc = WRITE, .mod = FULL_WORD, .inc_pc = 1, .rst_mc = 1)
    };
    set_seq(OP_RKEY, FREG, AMOD_NONE, rkey_freg, 2);
}

int main(void)
{
    uint32_t fetch = STEP(
        .addr = ADDR_PC,
        .data = DATA_RAM,
        .dst = DST_IR,

        .acc = FETCH,
        .mod = FULL_WORD,
        
        .inc_pc = 1
    );

    for (int ir_hi = 0; ir_hi < 4096; ir_hi++) {
        rom[ir_hi << 4] = fetch;
    }

    register_instructions();

    FILE *f = fopen("bin/control_rom.hex", "w");
    if (!f)
    {
        perror("control_rom.hex");
        return 1;
    }

    fprintf(f, "v2.0 raw\n");
    for (int i = 0; i < 65536; i++) {
        fprintf(f, "%x\n", rom[i]);
    }
    fclose(f);
    printf("Generated control_rom.hex (65536 entries).\n");
    return 0;
}