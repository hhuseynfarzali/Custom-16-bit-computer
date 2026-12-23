#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define MAX_PROGS 32
#define MAX_DISK  65536

struct ProgEntry {
    char name[8];
    uint16_t start_addr;
    uint16_t word_len;
};

static struct ProgEntry progs[MAX_PROGS];
static uint16_t disk_data[MAX_DISK];

int main(int argc, char** argv) {
    if (argc < 3 || ((argc - 1) % 2) != 0) {
        printf("Usage: %s <name1> <file1.hex> [<name2> <file2.hex> ...]\n", argv[0]);
        return 1;
    }

    int nprogs = 0;
    uint32_t data_len = 0;

    for (int i = 1; i < argc; i += 2) {
        if (nprogs >= MAX_PROGS) {
            fprintf(stderr, "Error: too many programs (max %d)\n", MAX_PROGS);
            return 1;
        }

        const char* name = argv[i];
        const char* path = argv[i + 1];

        memset(progs[nprogs].name, 0, 8);
        strncpy(progs[nprogs].name, name, 7);

        FILE* fin = fopen(path, "r");
        if (!fin) { perror(path); return 1; }

        char line[128];
        uint16_t loaded = 0;
        while (fgets(line, sizeof(line), fin)) {
            if (strncmp(line, "v2.0", 4) == 0)
                continue;

            unsigned int word = 0;
            if (sscanf(line, "%x", &word) == 1) {
                if (data_len >= MAX_DISK) {
                    fprintf(stderr, "Error: disk image exceeds 64K words\n");
                    fclose(fin);
                    return 1;
                }
                disk_data[data_len++] = (uint16_t)word;
                loaded++;
            }
        }
        fclose(fin);

        progs[nprogs].word_len = loaded;
        nprogs++;
    }

    uint32_t offset = 1 + (uint32_t)nprogs * 10;
    if (offset + data_len > MAX_DISK) {
        fprintf(stderr, "Error: header + programs exceed 64K words\n");
        return 1;
    }

    for (int i = 0; i < nprogs; i++) {
        progs[i].start_addr = (uint16_t)offset;
        offset += progs[i].word_len;
        printf("Packed %-7s (%4u words) -> 0x%04x..0x%04x\n",
            progs[i].name, progs[i].word_len,
            progs[i].start_addr, progs[i].start_addr + progs[i].word_len - 1);
    }

    FILE* fout = fopen("bin/disk.hex", "w");
    if (!fout) { perror("bin/disk.hex"); return 1; }

    fprintf(fout, "v2.0 raw\n");
    fprintf(fout, "%04x\n", (uint16_t)nprogs);

    for (int i = 0; i < nprogs; i++) {
        for (int k = 0; k < 8; k++) {
            fprintf(fout, "%04x\n", (uint8_t)progs[i].name[k]);
        }
        fprintf(fout, "%04x\n", progs[i].start_addr);
        fprintf(fout, "%04x\n", progs[i].word_len);
    }

    for (uint32_t a = 0; a < data_len; a++) {
        fprintf(fout, "%04x\n", disk_data[a]);
    }

    fclose(fout);
    printf("Wrote %u total words -> disk.hex\n", (unsigned)(1 + nprogs * 10 + data_len));
    return 0;
}