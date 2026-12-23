#ifndef ISA_H
#define ISA_H

// 1. Control ROM Double-word Bit Offsets

#define SHIFT_ADDR_SRC  0   
#define SHIFT_DATA_SRC  4   
#define SHIFT_DATA_DST  9   
#define SHIFT_ALU_OP    14  
#define SHIFT_RAM_MOD   18  
#define SHIFT_VAT_ACC   20  
#define BIT_PC_INC      22  
#define BIT_ALU_MSV     23  
#define BIT_FLG_SAVE    24  
#define BIT_MC_RESET    25  
#define BIT_PID_CLEAR   26  
#define SHIFT_COND      27  

// 2. Controller Unit Main Demux Field Values (0 = None / Idle)

enum AddressBusAsSource
{
    ADDR_NONE = 0,
    ADDR_AX, ADDR_BX, ADDR_BP,
    ADDR_CX, ADDR_DX, ADDR_SP,
    ADDR_T1, ADDR_T2,
    ADDR_PC, ADDR_ABR, ADDR_AGU,
    ADDR_RS1, ADDR_RS2
};

enum DataBusAsSource
{
    DATA_NONE = 0,
    DATA_AX, DATA_BX, DATA_BP,
    DATA_CX, DATA_DX, DATA_SP,
    DATA_T1, DATA_T2,
    DATA_PC, DATA_RAM, DATA_ALU1, DATA_ALU2,
    DATA_FLG, DATA_AGU,
    DATA_RS1, DATA_RS2, DATA_DISK, DATA_KEY
};

enum DataBusAsDestination
{
    DST_NONE = 0,
    DST_AX, DST_BX, DST_BP,
    DST_CX, DST_DX, DST_SP,
    DST_T1, DST_T2,
    DST_RS1, DST_RS2, DST_PC, DST_RAM, DST_ABR,
    DST_PID, DST_VAT, DST_IR, DST_RS, DST_AGU, DST_OUT
};

// 3. Multibit Control Fields

enum AluOperation
{
    ADD = 0, SUB, AND, OR, XOR, NOT,
    NEG, MUL, DIV, SHL, SHR, SAR
};

enum RamMod
{
    FULL_WORD   = 0,
    LOW_BYTE    = 1,
    HIGH_BYTE   = 2,
    MODE_NONE   = 3
};

enum VatAccessMod
{
    READ    = 0,
    WRITE   = 1,
    FETCH   = 2,
    IDLE    = 3
};

enum JumpCondition
{
    COND_NONE    = 0,
    ZF      = 1,
    nZF     = 2,
    CF      = 3,
    SF      = 4,
    OF      = 5,
};

// 4. ISA Register IDs, Addressing Modes & Opcodes

enum RegisterID
{
    REGID_AX = 0,
    REGID_BX = 1,
    REGID_BP = 2,
    REGID_CX = 3,
    REGID_DX = 4,
    REGID_SP = 5,
    REGID_T1 = 6,
    REGID_T2 = 7
};

enum AddressingMode
{
    AMOD_NONE    = 0,
    IMM     = 1,
    REG     = 2,
    MEM     = 3,
    IREG    = 4,
    FREG    = 5
};

enum OpCode
{
    OP_NOP          = 0x00,
    OP_SETPID       = 0x01,
    OP_MAPPT        = 0x02,
    OP_MOV          = 0x03,
    OP_LEA          = 0x04,

    OP_ADD          = 0x05,
    OP_ADDF         = 0x06,
    OP_SUB          = 0x07,
    OP_SUBF         = 0x08,
    OP_AND          = 0x09,
    OP_ANDF         = 0x0A,
    OP_OR           = 0x0B,
    OP_ORF          = 0x0C,
    OP_XOR          = 0x0D,
    OP_XORF         = 0x0E,
    OP_NOT          = 0x0F,
    OP_NEG          = 0x10,
    OP_NEGF         = 0x11,
    OP_MUL          = 0x12,
    OP_MULF         = 0x13,
    OP_GETMULH      = 0x14,
    OP_DIV          = 0x15,
    OP_MOD          = 0x16,
    OP_SHL          = 0x17,
    OP_SHLF         = 0x18,
    OP_SHR          = 0x19,
    OP_SHRF         = 0x1A,
    OP_SAR          = 0x1B,
    OP_SARF         = 0x1C,

    OP_CMP          = 0x1D,
    OP_TEST         = 0x1E,

    OP_JP           = 0x1F,
    OP_JZ           = 0x20,
    OP_JNZ          = 0x21,
    OP_JC           = 0x22,
    OP_JS           = 0x23,
    OP_JO           = 0x24,

    OP_OUT          = 0x25,

    OP_SWPID        = 0x26,

    OP_RDISK        = 0x27,
    OP_RKEY         = 0x28,
};

#endif