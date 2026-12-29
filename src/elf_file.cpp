// Programmdateien lesen (siehe elf_file.h).

#include "elf_file.h"

#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>

namespace {

// Der ausführbare Teil eines geladenen Objekts.
bool codeSegment(const dl_phdr_info *info, CodeImage *image)
{
    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const ElfW(Phdr) &ph = info->dlpi_phdr[i];
        if (ph.p_type != PT_LOAD || !(ph.p_flags & PF_X)) {
            continue;
        }
        image->addr = info->dlpi_addr + ph.p_vaddr;
        image->data = reinterpret_cast<const uint8_t *>(image->addr);
        image->size = ph.p_filesz;
        return true;
    }
    return false;
}

struct LoadedQuery {
    const char *suffix;
    CodeImage *image;
};

bool endsWith(const char *text, const char *suffix)
{
    size_t n = strlen(text);
    size_t m = strlen(suffix);
    return n >= m && strcmp(text + n - m, suffix) == 0;
}

} // namespace

bool runningImage(CodeImage *image)
{
    *image = {};
    // Das erste Objekt ist das Programm selbst.
    dl_iterate_phdr(
        [](dl_phdr_info *info, size_t, void *data) -> int {
            codeSegment(info, static_cast<CodeImage *>(data));
            return 1;
        },
        image);
    return image->data != nullptr;
}

bool loadedImage(const char *suffix, CodeImage *image)
{
    *image = {};
    LoadedQuery query{suffix, image};
    dl_iterate_phdr(
        [](dl_phdr_info *info, size_t, void *data) -> int {
            auto *q = static_cast<LoadedQuery *>(data);
            return info->dlpi_name && endsWith(info->dlpi_name, q->suffix) && codeSegment(info, q->image);
        },
        &query);
    return image->data != nullptr;
}

ElfFile::ElfFile(const char *path)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return;
    struct stat st;
    if (fstat(fd, &st) == 0 && size_t(st.st_size) >= sizeof(Elf64_Ehdr)) {
        void *map = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map != MAP_FAILED) {
            auto *eh = static_cast<const Elf64_Ehdr *>(map);
            if (memcmp(eh->e_ident, ELFMAG, SELFMAG) == 0 && eh->e_ident[EI_CLASS] == ELFCLASS64) {
                base_ = static_cast<const uint8_t *>(map);
                size_ = st.st_size;
            } else {
                munmap(map, st.st_size);
            }
        }
    }
    close(fd);
}

ElfFile::~ElfFile()
{
    if (base_)
        munmap(const_cast<uint8_t *>(base_), size_);
}

bool ElfFile::isExecutable() const
{
    return base_ && reinterpret_cast<const Elf64_Ehdr *>(base_)->e_type == ET_EXEC;
}

namespace {

// Die Abschnitte einer Datei; leer, wenn die Tabelle nicht ganz in der Datei liegt.
struct Sections {
    const Elf64_Shdr *table = nullptr;
    int count = 0;

    const Elf64_Shdr *find(uint32_t type) const
    {
        for (int i = 0; i < count; ++i) {
            if (table[i].sh_type == type) {
                return &table[i];
            }
        }
        return nullptr;
    }
};

Sections readSections(const uint8_t *base, size_t size)
{
    if (!base) {
        return {};
    }
    auto *eh = reinterpret_cast<const Elf64_Ehdr *>(base);
    if (eh->e_shoff + eh->e_shnum * sizeof(Elf64_Shdr) > size) {
        return {};
    }
    return {reinterpret_cast<const Elf64_Shdr *>(base + eh->e_shoff), eh->e_shnum};
}

// Name zum Versionsindex aus .gnu.version_r (Verneed mit Vernaux-Einträgen); nullptr, wenn er fehlt.
const char *versionName(const uint8_t *base, const Elf64_Shdr &verneed, const char *strs, Elf64_Half index)
{
    auto *entry = base + verneed.sh_offset;
    for (unsigned k = 0; k < verneed.sh_info; ++k) {
        auto *need = reinterpret_cast<const Elf64_Verneed *>(entry);
        auto *aux = entry + need->vn_aux;
        for (unsigned a = 0; a < need->vn_cnt; ++a) {
            auto *version = reinterpret_cast<const Elf64_Vernaux *>(aux);
            if (version->vna_other == index) {
                return strs + version->vna_name;
            }
            aux += version->vna_next;
        }
        entry += need->vn_next;
    }
    return nullptr;
}

} // namespace

uintptr_t ElfFile::symbol(const char *name, bool dynamic) const
{
    const auto [sh, count] = readSections(base_, size_);
    const uint32_t type = dynamic ? SHT_DYNSYM : SHT_SYMTAB;
    for (int i = 0; i < count; ++i) {
        if (sh[i].sh_type != type || sh[i].sh_link >= unsigned(count))
            continue;
        auto *syms = reinterpret_cast<const Elf64_Sym *>(base_ + sh[i].sh_offset);
        auto *strs = reinterpret_cast<const char *>(base_ + sh[sh[i].sh_link].sh_offset);
        const size_t symbols = sh[i].sh_size / sizeof(Elf64_Sym);
        for (size_t j = 0; j < symbols; ++j) {
            const int t = ELF64_ST_TYPE(syms[j].st_info);
            if ((t == STT_FUNC || t == STT_OBJECT) && syms[j].st_value && strcmp(strs + syms[j].st_name, name) == 0)
                return syms[j].st_value;
        }
    }
    return 0;
}

bool ElfFile::contains(const char *text) const
{
    return ok() && memmem(base_, size_, text, strlen(text)) != nullptr;
}

bool ElfFile::imports(const char *name, const char *version) const
{
    const Sections sections = readSections(base_, size_);
    const Elf64_Shdr *dynsym = sections.find(SHT_DYNSYM);
    const Elf64_Shdr *versym = sections.find(SHT_GNU_versym);
    const Elf64_Shdr *verneed = sections.find(SHT_GNU_verneed);
    if (!dynsym || !versym || !verneed || dynsym->sh_link >= unsigned(sections.count)) {
        return false;
    }

    auto *syms = reinterpret_cast<const Elf64_Sym *>(base_ + dynsym->sh_offset);
    auto *strs = reinterpret_cast<const char *>(base_ + sections.table[dynsym->sh_link].sh_offset);
    auto *versions = reinterpret_cast<const Elf64_Half *>(base_ + versym->sh_offset);
    for (size_t j = 0; j < dynsym->sh_size / sizeof(Elf64_Sym); ++j) {
        if (syms[j].st_shndx != SHN_UNDEF || strcmp(strs + syms[j].st_name, name) != 0) {
            continue;
        }
        const char *found = versionName(base_, *verneed, strs, versions[j] & 0x7fff);
        return found && strcmp(found, version) == 0;
    }
    return false;
}

uintptr_t ElfFile::importSlot(const char *name) const
{
    const auto [sh, count] = readSections(base_, size_);
    for (int i = 0; i < count; ++i) {
        if (sh[i].sh_type != SHT_RELA || sh[i].sh_link >= unsigned(count) || sh[sh[i].sh_link].sh_type != SHT_DYNSYM) {
            continue;
        }
        const Elf64_Shdr &dynsym = sh[sh[i].sh_link];
        auto *syms = reinterpret_cast<const Elf64_Sym *>(base_ + dynsym.sh_offset);
        auto *strs = reinterpret_cast<const char *>(base_ + sh[dynsym.sh_link].sh_offset);
        auto *relas = reinterpret_cast<const Elf64_Rela *>(base_ + sh[i].sh_offset);
        for (size_t j = 0; j < sh[i].sh_size / sizeof(Elf64_Rela); ++j) {
            const bool jump = ELF64_R_TYPE(relas[j].r_info) == R_X86_64_JUMP_SLOT;
            if (jump && strcmp(strs + syms[ELF64_R_SYM(relas[j].r_info)].st_name, name) == 0) {
                return relas[j].r_offset;
            }
        }
    }
    return 0;
}

bool ElfFile::code(CodeImage *image) const
{
    *image = {};
    if (!base_)
        return false;
    auto *eh = reinterpret_cast<const Elf64_Ehdr *>(base_);
    auto *ph = reinterpret_cast<const Elf64_Phdr *>(base_ + eh->e_phoff);
    for (int i = 0; i < eh->e_phnum; ++i)
        if (ph[i].p_type == PT_LOAD && (ph[i].p_flags & PF_X) && ph[i].p_offset + ph[i].p_filesz <= size_) {
            image->data = base_ + ph[i].p_offset;
            image->addr = ph[i].p_vaddr;
            image->size = ph[i].p_filesz;
            return true;
        }
    return false;
}

namespace {

// Sprungtabelle des Hauptprogramms (.rela.plt), vom Lader schon eingerichtet.
struct Imports {
    const ElfW(Rela) *begin = nullptr;
    size_t count = 0;
    const ElfW(Sym) *symbols = nullptr;
    const char *names = nullptr;
    uintptr_t base = 0;
};

Imports mainImports()
{
    Imports out;
    size_t bytes = 0;
    const link_map *program = _r_debug.r_map; // das erste ist das Hauptprogramm
    if (!program) {
        return out;
    }
    out.base = program->l_addr;
    for (const ElfW(Dyn) *d = program->l_ld; d && d->d_tag != DT_NULL; ++d) {
        switch (d->d_tag) {
        case DT_JMPREL:
            out.begin = reinterpret_cast<const ElfW(Rela) *>(d->d_un.d_ptr);
            break;
        case DT_PLTRELSZ:
            bytes = d->d_un.d_val;
            break;
        case DT_SYMTAB:
            out.symbols = reinterpret_cast<const ElfW(Sym) *>(d->d_un.d_ptr);
            break;
        case DT_STRTAB:
            out.names = reinterpret_cast<const char *>(d->d_un.d_ptr);
            break;
        }
    }
    out.count = out.begin && out.symbols && out.names ? bytes / sizeof(ElfW(Rela)) : 0;
    return out;
}

} // namespace

uintptr_t runningImportSlot(const char *name)
{
    const Imports imports = mainImports();
    for (size_t i = 0; i < imports.count; ++i) {
        const ElfW(Rela) &entry = imports.begin[i];
        if (ELF64_R_TYPE(entry.r_info) == R_X86_64_JUMP_SLOT
            && strcmp(imports.names + imports.symbols[ELF64_R_SYM(entry.r_info)].st_name, name) == 0) {
            return imports.base + entry.r_offset;
        }
    }
    return 0;
}
