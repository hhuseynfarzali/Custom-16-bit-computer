#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include "isa.h"

#define MAX_LABELS 512
#define MAX_MACROS 64
#define MAX_MACRO_LINES 32

struct OperationMap {
    const char* name;
    uint8_t code;
    bool is_alu_binary;
};

struct LabelEntry {
    char name[64];
    uint16_t addr;
};

struct MacroEntry {
    char name[64];
    char lines[MAX_MACRO_LINES][256];
    int line_count;
};

static struct LabelEntry labels[MAX_LABELS];
static int label_count = 0;

static char globals[64][64];
static int global_count = 0;

static char obj_prefix[64] = "";
static char last_label[64] = "";

static struct MacroEntry macros[MAX_MACROS];
static int macro_count = 0;
static struct MacroEntry* cur_macro = NULL;

static const struct OperationMap optable[] = {
    { "NOP",     OP_NOP     , false},
    { "SETPID",  OP_SETPID  , false},
    { "MAPPT",   OP_MAPPT   , false},
    { "MOV",     OP_MOV     , false},
    { "LEA",     OP_LEA     , false},
    { "ADD",     OP_ADD     , true},
    { "ADDF",    OP_ADDF    , true},
    { "SUB",     OP_SUB     , true},
    { "SUBF",    OP_SUBF    , true},
    { "AND",     OP_AND     , true},
    { "ANDF",    OP_ANDF    , true},
    { "OR",      OP_OR      , true},
    { "ORF",     OP_ORF     , true},
    { "XOR",     OP_XOR     , true},
    { "XORF",    OP_XORF    , true},
    { "NOT",     OP_NOT     , true},
    { "NEG",     OP_NEG     , true},
    { "NEGF",    OP_NEGF    , true},
    { "MUL",     OP_MUL     , true},
    { "MULF",    OP_MULF    , true},
    { "GETMULH", OP_GETMULH , false},
    { "DIV",     OP_DIV     , true},
    { "MOD",     OP_MOD     , true},
    { "SHL",     OP_SHL     , true},
    { "SHLF",    OP_SHLF    , true},
    { "SHR",     OP_SHR     , true},
    { "SHRF",    OP_SHRF    , true},
    { "SAR",     OP_SAR     , true},
    { "SARF",    OP_SARF    , true},
    { "CMP",     OP_CMP     , true},
    { "TEST",    OP_TEST    , true},
    { "JP",      OP_JP      , false},
    { "JZ",      OP_JZ      , false},
    { "JNZ",     OP_JNZ     , false},
    { "JC",      OP_JC      , false},
    { "JS",      OP_JS      , false},
    { "JO",      OP_JO      , false},
    { "OUT",     OP_OUT     , false},
    { "SWPID",   OP_SWPID   , false},
    { "RDISK",   OP_RDISK   , false},
    { "RKEY",    OP_RKEY    , false},
};

static void add_label(const char* name, uint16_t addr) {
    for (int i = 0; i < label_count; i++) {
        if (strcmp(labels[i].name, name) == 0) return;
    }
    strcpy(labels[label_count].name, name);
    labels[label_count].addr = addr;
    label_count++;
}

static bool find_label(const char* name, uint16_t* addr) {
    for (int i = 0; i < label_count; i++) {
        if (strcmp(labels[i].name, name) == 0) {
            *addr = labels[i].addr;
            return true;
        }
    }
    return false;
}

static struct MacroEntry* find_macro(const char* name) {
    for (int i = 0; i < macro_count; i++) {
        if (strcmp(macros[i].name, name) == 0) return &macros[i];
    }
    return NULL;
}

static bool is_reg_like(uint8_t mode) {
    return (mode == REG || mode == IREG);
}

static const struct OperationMap* find_operation(const char* opname) {
    int count = sizeof(optable) / sizeof(optable[0]);
    for (int i = 0; i < count; i++) {
        if (strcmp(opname, optable[i].name) == 0) {
            return &optable[i];
        }
    }

    return NULL;
}

static void strip_comment(char* s) {
    bool in_str = false;
    for (int i = 0; s[i]; i++) {
        if (s[i] == '"' && (i == 0 || s[i-1] != '\\')) in_str = !in_str;
        if (!in_str && (s[i] == ';' || s[i] == '#' || (s[i] == '/' && s[i+1] == '/'))) {
            s[i] = '\0';
            break;
        }
    }
}

static void trim(char* s) {
    char* p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
}

static void to_upper_str(char* dst, const char* src) {
    while (*src) *dst++ = (char)toupper((unsigned char)*src++);
    *dst = '\0';
}

static bool is_jump_op(const char* op) {
    return (op[0] == 'J' || (op[0] == 'R' && op[1] == 'J'));
}

static int parse_reg(const char* s) {
    char u[16];
    to_upper_str(u, s);
    if (strcmp(u, "%AX") == 0) return REGID_AX;
    if (strcmp(u, "%BX") == 0) return REGID_BX;
    if (strcmp(u, "%BP") == 0) return REGID_BP;
    if (strcmp(u, "%CX") == 0) return REGID_CX;
    if (strcmp(u, "%DX") == 0) return REGID_DX;
    if (strcmp(u, "%SP") == 0) return REGID_SP;
    return -1;
}

static bool parse_num(const char* s, int* out) {
    if (s[0] == '\'' && s[2] == '\'' && s[3] == '\0') {
        *out = (unsigned char)s[1];
        return true;
    }
    char* end = NULL;
    long v = strtol(s, &end, 0);
    if (end != s && *end == '\0') {
        *out = (int)v;
        return true;
    }
    return false;
}

static void parse_operand(const char* raw, bool is_jump, int pass, uint8_t* mode, uint16_t* val) {
    char buf[128];
    strcpy(buf, raw);
    trim(buf);

    if (buf[0] == '\0') {
        *mode = AMOD_NONE;
        *val = 0;
        return;
    }

    /* Immediate: $num or $label */
    if (buf[0] == '$') {
        *mode = IMM;
        int n = 0;
        if (parse_num(buf + 1, &n)) {
            *val = (uint16_t)n;
        } else if (pass == 2 && !find_label(buf + 1, val)) {
            fprintf(stderr, "Error: unknown label '%s'\n", buf + 1);
            exit(1);
        }
        return;
    }

    /* Register: %ax..%sp */
    if (buf[0] == '%') {
        int r = parse_reg(buf);
        if (r < 0) { fprintf(stderr, "Error: unknown register '%s'\n", buf); exit(1); }
        *mode = REG;
        *val = (uint16_t)r;
        return;
    }

    /* Indirect / Indexed: [disp](%base[, %idx[, scale]]) */
    char* lp = strchr(buf, '(');
    char* rp = strchr(buf, ')');
    if (lp && rp && rp > lp) {
        *lp = '\0';
        *rp = '\0';
        trim(buf);

        int disp = 0;
        if (buf[0] != '\0' && !parse_num(buf, &disp)) {
            fprintf(stderr, "Error: bad displacement '%s'\n", buf);
            exit(1);
        }

        char* parts[3] = { NULL, NULL, NULL };
        int nparts = 0;
        for (char* tok = strtok(lp + 1, ","); tok && nparts < 3; tok = strtok(NULL, ",")) {
            trim(tok);
            parts[nparts++] = tok;
        }

        if (disp == 0 && nparts == 1 && parts[0][0] == '%') {
            int r = parse_reg(parts[0]);
            if (r < 0) { fprintf(stderr, "Error: bad register '%s'\n", parts[0]); exit(1); }
            *mode = IREG;
            *val = (uint16_t)r;
            return;
        }

        int base = 7, idx = 7, scale_code = 0;
        if (nparts >= 1 && parts[0][0]) base = parse_reg(parts[0]);
        if (nparts >= 2 && parts[1][0]) idx = parse_reg(parts[1]);
        if (nparts >= 3 && parts[2][0]) {
            int sc = 1;
            parse_num(parts[2], &sc);
            if (sc == 1) scale_code = 0;
            else if (sc == 2) scale_code = 1;
            else if (sc == 4) scale_code = 2;
            else if (sc == 8) scale_code = 3;
            else { fprintf(stderr, "Error: bad scale '%s'\n", parts[2]); exit(1); }
        }
        *mode = FREG;
        *val = (uint16_t)(((base & 7) << 13) | ((idx & 7) << 10) | ((scale_code & 3) << 8) | (disp & 0xFF));
        return;
    }

    /* Bare number or label: IMM for jumps, MEM otherwise */
    *mode = is_jump ? IMM : MEM;
    int n = 0;
    if (parse_num(buf, &n)) {
        *val = (uint16_t)n;
    } else if (pass == 2 && !find_label(buf, val)) {
        fprintf(stderr, "Error: unknown label '%s'\n", buf);
        exit(1);
    }
}

static uint8_t encode_operation(const char* opname) {
    const struct OperationMap* operation = find_operation(opname);
    if (!operation) {
        return 0xFF;
    }
    return operation->code;
}

static int encode_operands(
    uint8_t amode1, uint8_t amode2,
    uint16_t value1, uint16_t value2,
    bool is_alu_binary,
    uint16_t out[2] 
) {
    if (amode1 == AMOD_NONE && amode2 == AMOD_NONE) {
        return 0;
    }

    if (amode2 == AMOD_NONE) {
        out[0] = value1;
        return 1;
    }

    if (is_reg_like(amode1) && is_reg_like(amode2)) {
        if (is_alu_binary) {
            out[0] = ((value1 & 0xF) << 8) | (value2 & 0xF);
        } else {
            out[0] = ((value2 & 0xF) << 8) | (value1 & 0xF);
        }
        return 1;
    }

    out[0] = value1;
    if (is_alu_binary) {
        out[1] = ((REGID_T1 & 0xF) << 8) | (value2 & 0xF);
    } else {
        out[1] = value2;
    }
    return 2;
}

static int encode_instruction(
    const char* opname,
    uint8_t amode1, uint8_t amode2,
    uint16_t value1, uint16_t value2,
    uint16_t out[3]
) {
    const struct OperationMap* operation = find_operation(opname);
    if (!operation) return -1;

    out[0] = ((operation->code & 0x3F) << 10)
            | ((amode1 & 0x7) << 7)
            | ((amode2 & 0x7) << 4);

    int instruction_words = encode_operands(
        amode1, amode2, value1, value2,
        operation->is_alu_binary, &out[1]);

    return 1 + instruction_words;
}

static int split_args(char* s, char* a1, char* a2) {
    a1[0] = a2[0] = '\0';
    trim(s);
    if (!s[0]) return 0;

    int depth = 0;
    for (int i = 0; s[i]; i++) {
        if (s[i] == '(') depth++;
        else if (s[i] == ')') depth--;
        else if (s[i] == ',' && depth == 0) {
            s[i] = '\0';
            strcpy(a1, s);
            strcpy(a2, s + i + 1);
            trim(a1);
            trim(a2);
            return 2;
        }
    }
    strcpy(a1, s);
    trim(a1);
    return 1;
}

static void process_line(char* line, int pass, uint16_t* pc, uint16_t* vpc, FILE* out_file) {
    strip_comment(line);
    trim(line);
    if (!line[0]) return;

    if (cur_macro) {
        char u[32] = {0};
        for (int i = 0; line[i] && !isspace((unsigned char)line[i]) && i < 31; i++)
            u[i] = (char)toupper((unsigned char)line[i]);
        if (strcmp(u, ".ENDM") == 0) {
            cur_macro = NULL;
            return;
        }
        if (cur_macro->line_count < MAX_MACRO_LINES) {
            strcpy(cur_macro->lines[cur_macro->line_count++], line);
        }
        return;
    }

    bool close_obj = false;
    if (obj_prefix[0]) {
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '}') {
            close_obj = true;
            line[--len] = '\0';
            trim(line);
            len = strlen(line);
        }
        if (len > 0 && line[len - 1] == ',') {
            line[--len] = '\0';
            trim(line);
        }
        if (!line[0]) {
            if (close_obj) obj_prefix[0] = '\0';
            return;
        }
    }

    /* Label: */
    char* colon = strchr(line, ':');
    if (colon) {
        bool is_label = true;
        for (char* p = line; p < colon; p++) {
            if (isspace((unsigned char)*p) || *p == '\'') { is_label = false; break; }
        }
        if (is_label) {
            *colon = '\0';
            trim(line);
            if (obj_prefix[0]) {
                char full[128];
                snprintf(full, sizeof(full), "%s.%s", obj_prefix, line);
                if (pass == 1) add_label(full, *vpc);
            } else {
                strcpy(last_label, line);
                if (pass == 1) add_label(line, *vpc);
            }
            line = colon + 1;
            trim(line);
            if (!line[0]) {
                if (close_obj) obj_prefix[0] = '\0';
                return;
            }
        }
    }

    /* Split opname and rest */
    char raw_op[32] = {0}, opname[32] = {0};
    int k = 0;
    while (line[k] && !isspace((unsigned char)line[k]) && k < 31) {
        raw_op[k] = line[k];
        k++;
    }
    to_upper_str(opname, raw_op);
    char* rest = line + k;
    trim(rest);

    /* Super-macros */
    if (strcmp(opname, "HLT") == 0) {
        char buf[64];
        sprintf(buf, "JP 0x%04x", *vpc);
        process_line(buf, pass, pc, vpc, out_file);
        return;
    }
    if (strcmp(opname, "PUSH") == 0) {
        char l1[64], l2[128];
        sprintf(l1, "SUB $1, %%sp");
        sprintf(l2, "MOV %s, (%%sp)", rest);
        process_line(l1, pass, pc, vpc, out_file);
        process_line(l2, pass, pc, vpc, out_file);
        return;
    }
    if (strcmp(opname, "POP") == 0) {
        char l1[128], l2[64];
        sprintf(l1, "MOV (%%sp), %s", rest);
        sprintf(l2, "ADD $1, %%sp");
        process_line(l1, pass, pc, vpc, out_file);
        process_line(l2, pass, pc, vpc, out_file);
        return;
    }
    if (strcmp(opname, ".STR") == 0) {
        char* q1 = strchr(rest, '"');
        char* q2 = q1 ? strrchr(q1 + 1, '"') : NULL;
        if (!q1 || !q2 || q2 == q1) {
            fprintf(stderr, "Error: bad .str '%s'\n", rest);
            exit(1);
        }
        for (char* p = q1 + 1; p < q2; p++) {
            uint16_t ch = (unsigned char)*p;
            if (*p == '\\' && (p + 1) < q2) {
                p++;
                if (*p == 'n') ch = '\n';
                else if (*p == 't') ch = '\t';
                else if (*p == '0') ch = '\0';
                else ch = (unsigned char)*p;
            }
            if (pass == 2) fprintf(out_file, "%04x\n", ch);
            (*pc)++;
            (*vpc)++;
        }
        if (pass == 2) fprintf(out_file, "0000\n");
        (*pc)++;
        (*vpc)++;
        if (close_obj) obj_prefix[0] = '\0';
        return;
    }
    if (strcmp(opname, ".WORD") == 0) {
        int val = 0;
        uint16_t w = 0;
        if (parse_num(rest, &val)) {
            w = (uint16_t)val;
        } else if (pass == 2 && !find_label(rest, &w)) {
            fprintf(stderr, "Error: bad .word '%s'\n", rest);
            exit(1);
        }
        if (pass == 2) fprintf(out_file, "%04x\n", w);
        (*pc)++;
        (*vpc)++;
        if (close_obj) obj_prefix[0] = '\0';
        return;
    }
    if (strcmp(opname, ".SPACE") == 0) {
        int count = 0;
        if (!parse_num(rest, &count) || count < 0) {
            fprintf(stderr, "Error: bad .space '%s'\n", rest);
            exit(1);
        }
        for (int i = 0; i < count; i++) {
            if (pass == 2) fprintf(out_file, "0000\n");
            (*pc)++;
            (*vpc)++;
        }
        return;
    }
    if (strcmp(opname, ".OBJ") == 0) {
        if (!last_label[0]) {
            fprintf(stderr, "Error: .obj requires a label\n");
            exit(1);
        }
        strcpy(obj_prefix, last_label);
        return;
    }
    if (strcmp(opname, ".MACRO") == 0) {
        if (!rest[0] || macro_count >= MAX_MACROS) {
            fprintf(stderr, "Error: bad .macro '%s'\n", rest);
            exit(1);
        }
        cur_macro = &macros[macro_count++];
        to_upper_str(cur_macro->name, rest);
        cur_macro->line_count = 0;
        return;
    }
    if (strcmp(opname, ".ORG") == 0) {
        int target = 0;
        uint16_t sym = 0;
        if (!parse_num(rest, &target)) {
            if (find_label(rest, &sym)) target = sym;
            else { fprintf(stderr, "Error: bad .org '%s'\n", rest); exit(1); }
        }
        if (target < *pc) { fprintf(stderr, "Error: .org backwards '%s'\n", rest); exit(1); }
        while (*pc < (uint16_t)target) {
            if (pass == 2) fprintf(out_file, "0000\n");
            (*pc)++;
            (*vpc)++;
        }
        return;
    }
    if (strcmp(opname, ".VORG") == 0) {
        int target = 0;
        if (!parse_num(rest, &target)) {
            fprintf(stderr, "Error: bad .vorg '%s'\n", rest);
            exit(1);
        }
        *vpc = (uint16_t)target;
        return;
    }
    if (strcmp(opname, ".EQU") == 0) {
        char name[64] = {0}, val_str[64] = {0};
        int val = 0;
        uint16_t sym = 0;
        if (sscanf(rest, "%63s %63s", name, val_str) != 2) {
            fprintf(stderr, "Error: bad .equ '%s'\n", rest);
            exit(1);
        }
        if (parse_num(val_str, &val)) {
            if (pass == 1) add_label(name, (uint16_t)val);
        } else if (pass == 1 && find_label(val_str, &sym)) {
            add_label(name, sym);
        } else if (pass == 1) {
            fprintf(stderr, "Error: bad .equ value '%s'\n", val_str);
            exit(1);
        }
        return;
    }
    if (strcmp(opname, "CALL") == 0) {
        /* SUB $1,%sp (3w) + MOV $ret,(%sp) (3w) + JP target (2w) = 8 words */
        char l1[64], l2[64], l3[128];
        sprintf(l1, "SUB $1, %%sp");
        sprintf(l2, "MOV $0x%04x, (%%sp)", (uint16_t)(*vpc + 8));
        sprintf(l3, "JP %s", rest);
        process_line(l1, pass, pc, vpc, out_file);
        process_line(l2, pass, pc, vpc, out_file);
        process_line(l3, pass, pc, vpc, out_file);
        return;
    }
    if (strcmp(opname, "RET") == 0) {
        char l1[64], l2[64];
        sprintf(l1, "POP %%dx");
        sprintf(l2, "JP %%dx");
        process_line(l1, pass, pc, vpc, out_file);
        process_line(l2, pass, pc, vpc, out_file);
        return;
    }
    if (strcmp(opname, "SYSCALL") == 0) {
        /* MOV $ret,%dx (3w) + SWPID $1,$target (3w) = 6 words */
        char l1[64], l2[128];
        sprintf(l1, "MOV $0x%04x, %%dx", (uint16_t)(*vpc + 6));
        sprintf(l2, "SWPID $1, %s", rest);
        process_line(l1, pass, pc, vpc, out_file);
        process_line(l2, pass, pc, vpc, out_file);
        return;
    }
    if (strcmp(opname, ".GLOBAL") == 0) {
        if (pass == 1 && global_count < 64) {
            strcpy(globals[global_count++], rest);
        }
        return;
    }
    if (strcmp(opname, ".IMPORT") == 0) {
        FILE* finc = fopen(rest, "r");
        if (!finc) { perror(rest); exit(1); }
        char inc_line[256];
        while (fgets(inc_line, sizeof(inc_line), finc)) {
            process_line(inc_line, pass, pc, vpc, out_file);
        }
        fclose(finc);
        return;
    }

    struct MacroEntry* m = find_macro(opname);
    if (m) {
        for (int i = 0; i < m->line_count; i++) {
            char buf[256];
            strcpy(buf, m->lines[i]);
            process_line(buf, pass, pc, vpc, out_file);
        }
        return;
    }

    /* Normal instruction */
    char a1[128], a2[128];
    int nargs = split_args(rest, a1, a2);
    uint8_t m1 = AMOD_NONE, m2 = AMOD_NONE;
    uint16_t v1 = 0, v2 = 0;
    bool jmp = is_jump_op(opname);

    if (nargs >= 1) parse_operand(a1, jmp, pass, &m1, &v1);
    if (nargs >= 2) parse_operand(a2, false, pass, &m2, &v2);

    if (strcmp(opname, "LEA") == 0 && m1 == IREG) {
        m1 = FREG;
        v1 = (uint16_t)(((v1 & 7) << 13) | (7 << 10));
    }

    uint16_t words[3];
    int nwords = encode_instruction(opname, m1, m2, v1, v2, words);
    if (nwords < 0) {
        fprintf(stderr, "Error: unknown opcode '%s'\n", opname);
        exit(1);
    }

    if (pass == 2) {
        for (int i = 0; i < nwords; i++) {
            fprintf(out_file, "%04x\n", words[i]);
        }
    }
    *pc += (uint16_t)nwords;
    *vpc += (uint16_t)nwords;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        printf("Usage: %s <input.casm> [output.hex]\n", argv[0]);
        return 1;
    }

    const char* in_path = argv[1];
    const char* out_path = (argc >= 3) ? argv[2] : "out.hex";

    FILE* fin = fopen(in_path, "r");
    if (!fin) { perror(in_path); return 1; }

    char line[256];
    uint16_t pc = 0, vpc = 0;

    /* Pass 1: record label -> word address */
    while (fgets(line, sizeof(line), fin)) {
        process_line(line, 1, &pc, &vpc, NULL);
    }

    obj_prefix[0] = '\0';
    last_label[0] = '\0';
    macro_count = 0;
    cur_macro = NULL;

    /* Pass 2: encode and write single unified .hex */
    rewind(fin);
    FILE* fout = fopen(out_path, "w");
    if (!fout) { perror(out_path); fclose(fin); return 1; }

    fprintf(fout, "v2.0 raw\n");
    pc = 0;
    vpc = 0;
    while (fgets(line, sizeof(line), fin)) {
        process_line(line, 2, &pc, &vpc, fout);
    }

    fclose(fin);
    fclose(fout);

    if (global_count > 0) {
        /* Extract basename without path or extension: "dir/kernel.casm" -> "kernel" */
        const char* base = strrchr(in_path, '/');
        const char* b2   = strrchr(in_path, '\\');
        if (b2 && (!base || b2 > base)) base = b2;
        base = base ? base + 1 : in_path;

        char mod_name[64];
        strncpy(mod_name, base, 63);
        mod_name[63] = '\0';
        char* dot = strrchr(mod_name, '.');
        if (dot) *dot = '\0';

        FILE* fsym = fopen("symbols.casm", "w");
        if (fsym) {
            for (int i = 0; i < global_count; i++) {
                uint16_t addr = 0;
                if (find_label(globals[i], &addr)) {
                    fprintf(fsym, ".equ %s.%s 0x%04x\n", mod_name, globals[i], addr);
                }
            }
            fclose(fsym);
            printf("Exported %d symbol(s) -> symbols.casm\n", global_count);
        }
    }

    printf("Assembled %u words -> %s\n", pc, out_path);
    return 0;
}