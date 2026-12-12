/*
 * elf_symbols.c: the executable's own symbol table (elf_symbols.h).
 *
 * ELF64 only (GBATEK has nothing to say here; the format is the System V
 * gABI's). The table is read with pread from /proc/self/exe; the load bias
 * of the position-independent executable is the difference between where
 * AgbMain is and the value its symbol has.
 */
#include <elf.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "elf_symbols.h"

extern void AgbMain(void);

struct symbol {
    uintptr_t address;
    size_t size;
    const char *name; /* in strings */
    const char *file; /* the STT_FILE before a local symbol, or NULL */
};

static struct {
    struct symbol *symbols; /* sorted by address */
    size_t count;
    char *strings;
} table;

static int read_at(int fd, void *out, size_t size, off_t offset)
{
    size_t done = 0;

    while (done < size) {
#ifdef __SWITCH__ /* newlib on libnx has no pread */
        ssize_t n = lseek(fd, offset + (off_t)done, SEEK_SET) < 0 ? -1 : read(fd, (char *)out + done, size - done);
#else
        ssize_t n = pread(fd, (char *)out + done, size - done, offset + (off_t)done);
#endif
        if (n <= 0)
            return -1;
        done += (size_t)n;
    }
    return 0;
}

static int by_address(const void *a, const void *b)
{
    const struct symbol *x = a, *y = b;

    if (x->address != y->address)
        return x->address < y->address ? -1 : 1;
    return strcmp(x->name, y->name);
}

static int load_from(int fd)
{
    Elf64_Ehdr header;
    Elf64_Shdr *sections = NULL;
    Elf64_Sym *raw = NULL;
    const Elf64_Shdr *symtab = NULL, *strtab;
    const char *file = NULL;
    int result = -1;

    if (read_at(fd, &header, sizeof header, 0) != 0 || memcmp(header.e_ident, ELFMAG, SELFMAG) != 0
        || header.e_ident[EI_CLASS] != ELFCLASS64 || header.e_shentsize != sizeof(Elf64_Shdr))
        return -1;
    sections = calloc(header.e_shnum, sizeof *sections);
    if (sections == NULL
        || read_at(fd, sections, (size_t)header.e_shnum * sizeof *sections, (off_t)header.e_shoff) != 0)
        goto out;
    for (unsigned i = 0; i < header.e_shnum; i++) {
        if (sections[i].sh_type == SHT_SYMTAB)
            symtab = &sections[i];
    }
    if (symtab == NULL || symtab->sh_link >= header.e_shnum)
        goto out;
    strtab = &sections[symtab->sh_link];
    size_t raw_count = symtab->sh_size / sizeof *raw;
    raw = malloc(symtab->sh_size);
    table.strings = malloc(strtab->sh_size + 1);
    table.symbols = calloc(raw_count, sizeof *table.symbols);
    if (raw == NULL || table.strings == NULL || table.symbols == NULL
        || read_at(fd, raw, symtab->sh_size, (off_t)symtab->sh_offset) != 0
        || read_at(fd, table.strings, strtab->sh_size, (off_t)strtab->sh_offset) != 0)
        goto out;
    table.strings[strtab->sh_size] = '\0';

    for (size_t i = 0; i < raw_count; i++) {
        unsigned type = ELF64_ST_TYPE(raw[i].st_info);
        unsigned bind = ELF64_ST_BIND(raw[i].st_info);
        if (raw[i].st_name >= strtab->sh_size)
            continue;
        if (type == STT_FILE) {
            file = table.strings + raw[i].st_name;
            continue;
        }
        if ((type != STT_FUNC && type != STT_OBJECT) || raw[i].st_shndx == SHN_UNDEF)
            continue;
        table.symbols[table.count++] = (struct symbol){
            .address = (uintptr_t)raw[i].st_value,
            .size = (size_t)raw[i].st_size,
            .name = table.strings + raw[i].st_name,
            .file = bind == STB_LOCAL ? file : NULL,
        };
    }

    /* The load bias, from a symbol whose runtime address C knows. */
    uintptr_t agb_main = 0;
    for (size_t i = 0; i < table.count; i++) {
        if (table.symbols[i].file == NULL && strcmp(table.symbols[i].name, "AgbMain") == 0)
            agb_main = table.symbols[i].address;
    }
    if (agb_main == 0)
        goto out;
    uintptr_t bias = (uintptr_t)&AgbMain - agb_main;
    for (size_t i = 0; i < table.count; i++)
        table.symbols[i].address += bias;
    qsort(table.symbols, table.count, sizeof *table.symbols, by_address);
    result = 0;
out:
    free(sections);
    free(raw);
    return result;
}

int elf_symbols_load(void)
{
    int fd = open("/proc/self/exe", O_RDONLY);
    int result;

    if (table.symbols != NULL)
        return 0;
    result = fd < 0 ? -1 : load_from(fd);
    if (fd >= 0)
        (void)close(fd);
    if (result != 0) {
        free(table.symbols);
        free(table.strings);
        table.symbols = NULL;
        table.strings = NULL;
        table.count = 0;
        (void)fprintf(stderr, "elf_symbols: no symbol table in /proc/self/exe (a stripped build?)\n");
    }
    return result;
}

/* "file.c:name": the file part is matched against the STT_FILE name, which
 * is the base name of what the compiler read: "file.c", or "file.c.o.i"
 * for pret's sources (tools/pretcc compiles the preprocessed text). */
static int same_file(const char *recorded, const char *wanted, size_t length)
{
    return recorded != NULL && strncmp(recorded, wanted, length) == 0
        && (recorded[length] == '\0' || recorded[length] == '.');
}

const void *elf_symbols_find(const char *name)
{
    const char *colon = strchr(name, ':');
    const void *found = NULL;
    unsigned matches = 0;

    for (size_t i = 0; i < table.count; i++) {
        const struct symbol *s = &table.symbols[i];
        if (colon != NULL) {
            if (strcmp(s->name, colon + 1) != 0 || !same_file(s->file, name, (size_t)(colon - name)))
                continue;
        } else if (strcmp(s->name, name) != 0) {
            continue;
        }
        if (found != (const void *)s->address)
            matches++;
        found = (const void *)s->address;
    }
    return matches == 1 ? found : NULL;
}

const char *elf_symbols_name(const void *address)
{
    uintptr_t a = (uintptr_t)address;
    size_t low = 0, high = table.count;

    while (low < high) {
        size_t mid = low + (high - low) / 2;
        if (table.symbols[mid].address <= a)
            low = mid + 1;
        else
            high = mid;
    }
    if (low == 0)
        return NULL;
    const struct symbol *s = &table.symbols[low - 1];
    if (a != s->address && a - s->address >= (s->size != 0 ? s->size : 1))
        return NULL;
    return s->name;
}
