#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static uint16_t mem[65536];

int main(int argc, char** argv) {
    if (argc < 3 || ((argc - 1) % 2) != 0) {
        printf("Usage: %s <paddr1> <file1.hex> [<paddr2> <file2.hex> ...]\n", argv[0]);
        return 1;
    }

    uint32_t max_addr = 0;

    for (int i = 1; i < argc; i += 2) {
        uint32_t paddr = (uint32_t)strtoul(argv[i], NULL, 0);
        const char* path = argv[i + 1]; 

        FILE* fin = fopen(path, "r");
        if (!fin) { perror(path); return 1; }

        char line[128];
        int loaded = 0;
        while (fgets(line, sizeof(line), fin)) {
            if (strncmp(line, "v2.0", 4) == 0)
                continue;

            unsigned int word = 0;
            if (sscanf(line, "%x", &word) == 1) {
                if (paddr >= 65536) {
                    fprintf(stderr, "Error: address 0x%x out of 64K range\n", paddr);
                    fclose(fin);
                    return 1;
                }
                mem[paddr++] = (uint16_t)word;
                loaded++;
            }
        }
        fclose(fin);
        if (paddr > max_addr) max_addr = paddr;
        printf("Loaded %d words from %s -> 0x%04x..0x%04x\n",
            loaded, path, paddr - loaded, paddr - 1);
    }

    FILE* flo = fopen("bin/ram_lo.hex", "w");
    FILE* fhi = fopen("bin/ram_hi.hex", "w");
    if (!flo || !fhi) {
        perror("ram_lo.hex / ram_hi.hex");
        return 1;
    }

    fprintf(flo, "v2.0 raw\n");
    fprintf(fhi, "v2.0 raw\n");
    for (uint32_t a = 0; a < max_addr; a++) {
        fprintf(flo, "%02x\n", mem[a] & 0xFF);
        fprintf(fhi, "%02x\n", (mem[a] >> 8) & 0xFF);
    }

    fclose(flo);
    fclose(fhi);
    printf("Wrote %u words -> ram_lo.hex, ram_hi.hex\n", max_addr);
    return 0;
}
