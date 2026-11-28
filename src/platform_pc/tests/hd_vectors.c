/* hd_vectors.c - checks pc_xxh64 (HD pack fingerprints) against the test
 * vectors shared with the modding platform (tests/vecteurs/hd_empreintes.tsv). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hd/hdpack_pc.h"

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "r");
    if (f == NULL) {
        printf("cannot open %s\n", argv[1]);
        return 1;
    }
    static char line[16384];
    static unsigned char bytes[8192];
    int n = 0, bad = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        char *kind = strtok(line, "\t"), *hex = strtok(NULL, "\t\n"), *want = strtok(NULL, "\t\n");
        if (kind && hex && !want) {   /* empty input: two tabs in a row */
            want = hex;
            hex = "";
        }
        if (!kind || !want) continue;
        size_t len = strlen(hex) / 2;
        for (size_t i = 0; i < len; i++) {
            unsigned v;
            sscanf(hex + 2 * i, "%2x", &v);
            bytes[i] = (unsigned char)v;
        }
        char got[17];
        snprintf(got, sizeof got, "%016llx", (unsigned long long)pc_xxh64(bytes, len, 0));
        n++;
        if (strcmp(got, want) != 0) {
            printf("%s: got %s, want %s\n", kind, got, want);
            bad++;
        }
    }
    fclose(f);
    printf("%d vectors, %d wrong\n", n, bad);
    return bad || n == 0;
}
