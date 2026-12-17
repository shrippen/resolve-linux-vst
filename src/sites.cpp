// Suche der Stellen in Resolve über Byte-Muster (siehe sites.h).
//
// Ein Muster ist eine Folge von Bytes in Hex, `??` für beliebige (Sprungweiten, Adressen).
// Gesucht wird mit memmem über das längste feste Stück, der Rest wird an jeder Fundstelle
// verglichen; über die ganzen 160 MB Code von Resolve dauert das einige zehn Millisekunden.
// Ein Muster muss genau einmal vorkommen, sonst gilt die Stelle als nicht gefunden.

#include "sites.h"

#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {

struct Pattern {
    uint8_t bytes[48];
    bool fixed[48];
    size_t size = 0;
    size_t runStart = 0, runSize = 0; // längstes festes Stück, für memmem

    explicit Pattern(const char *text)
    {
        for (const char *p = text; *p;) {
            if (*p == ' ') {
                ++p;
                continue;
            }
            if (size == sizeof bytes)
                abort();
            fixed[size] = p[0] != '?';
            bytes[size] = fixed[size] ? uint8_t(strtoul(std::string(p, 2).c_str(), nullptr, 16)) : 0;
            ++size;
            p += 2;
        }
        for (size_t i = 0; i < size;) {
            size_t j = i;
            while (j < size && fixed[j])
                ++j;
            if (j - i > runSize) {
                runStart = i;
                runSize = j - i;
            }
            i = j + 1;
        }
    }

    bool matches(const uint8_t *p) const
    {
        for (size_t i = 0; i < size; ++i)
            if (fixed[i] && p[i] != bytes[i])
                return false;
        return true;
    }
};

// Fundstellen von `pattern` mit Anfang in [from, to), höchstens `max`. Zählt weiter, damit der
// Aufrufer Mehrdeutigkeit erkennt.
size_t findAll(const CodeImage &code, const Pattern &pattern, uintptr_t from, uintptr_t to, uintptr_t *out,
               size_t max)
{
    const uintptr_t end = code.addr + code.size;
    from = from < code.addr ? code.addr : from;
    to = to > end - pattern.size ? end - pattern.size + 1 : to;
    if (from >= to)
        return 0;
    size_t count = 0;
    const uint8_t *p = code.data + (from - code.addr) + pattern.runStart;
    const uint8_t *last = code.data + (to - code.addr) + pattern.runStart; // exklusiv
    while (p < last) {
        auto *hit = static_cast<const uint8_t *>(
            memmem(p, size_t(last - p) + pattern.runSize - 1, pattern.bytes + pattern.runStart, pattern.runSize));
        if (!hit)
            break;
        const uint8_t *start = hit - pattern.runStart;
        if (pattern.matches(start)) {
            if (count < max)
                out[count] = code.addr + uintptr_t(start - code.data);
            ++count;
        }
        p = hit + 1;
    }
    return count;
}

const uint8_t *at(const CodeImage &code, uintptr_t addr)
{
    return code.data + (addr - code.addr);
}

int32_t rel32(const CodeImage &code, uintptr_t addr)
{
    int32_t v;
    memcpy(&v, at(code, addr), sizeof v);
    return v;
}

int8_t rel8(const CodeImage &code, uintptr_t addr)
{
    return int8_t(*at(code, addr));
}

bool fail(std::string *error, const char *what)
{
    if (error)
        *error = what;
    return false;
}

// Genau eine Fundstelle in [from, to).
bool findOne(const CodeImage &code, const char *text, uintptr_t from, uintptr_t to, uintptr_t *out)
{
    uintptr_t hit;
    if (findAll(code, Pattern(text), from, to, &hit, 1) != 1)
        return false;
    *out = hit;
    return true;
}

// Letzte Fundstelle in [from, to).
bool findLast(const CodeImage &code, const char *text, uintptr_t from, uintptr_t to, uintptr_t *out)
{
    uintptr_t hits[16];
    size_t n = findAll(code, Pattern(text), from, to, hits, 16);
    if (n == 0 || n > 16)
        return false;
    *out = hits[n - 1];
    return true;
}

} // namespace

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

uintptr_t ElfFile::symbol(const char *name, bool dynamic) const
{
    if (!base_)
        return 0;
    auto *eh = reinterpret_cast<const Elf64_Ehdr *>(base_);
    if (eh->e_shoff + eh->e_shnum * sizeof(Elf64_Shdr) > size_)
        return 0;
    auto *sh = reinterpret_cast<const Elf64_Shdr *>(base_ + eh->e_shoff);
    const uint32_t type = dynamic ? SHT_DYNSYM : SHT_SYMTAB;
    for (int i = 0; i < eh->e_shnum; ++i) {
        if (sh[i].sh_type != type || sh[i].sh_link >= eh->e_shnum)
            continue;
        auto *syms = reinterpret_cast<const Elf64_Sym *>(base_ + sh[i].sh_offset);
        auto *strs = reinterpret_cast<const char *>(base_ + sh[sh[i].sh_link].sh_offset);
        const size_t count = sh[i].sh_size / sizeof(Elf64_Sym);
        for (size_t j = 0; j < count; ++j) {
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
    if (!base_)
        return false;
    auto *eh = reinterpret_cast<const Elf64_Ehdr *>(base_);
    if (eh->e_shoff + eh->e_shnum * sizeof(Elf64_Shdr) > size_)
        return false;
    auto *sh = reinterpret_cast<const Elf64_Shdr *>(base_ + eh->e_shoff);
    const Elf64_Shdr *dynsym = nullptr, *versym = nullptr, *verneed = nullptr;
    for (int i = 0; i < eh->e_shnum; ++i) {
        if (sh[i].sh_type == SHT_DYNSYM)
            dynsym = &sh[i];
        else if (sh[i].sh_type == SHT_GNU_versym)
            versym = &sh[i];
        else if (sh[i].sh_type == SHT_GNU_verneed)
            verneed = &sh[i];
    }
    if (!dynsym || !versym || !verneed || dynsym->sh_link >= eh->e_shnum)
        return false;
    auto *syms = reinterpret_cast<const Elf64_Sym *>(base_ + dynsym->sh_offset);
    auto *strs = reinterpret_cast<const char *>(base_ + sh[dynsym->sh_link].sh_offset);
    auto *versions = reinterpret_cast<const Elf64_Half *>(base_ + versym->sh_offset);
    const size_t count = dynsym->sh_size / sizeof(Elf64_Sym);
    for (size_t j = 0; j < count; ++j) {
        if (syms[j].st_shndx != SHN_UNDEF || strcmp(strs + syms[j].st_name, name) != 0)
            continue;
        // Versionsindex → Name über .gnu.version_r (Verneed mit Vernaux-Einträgen).
        const Elf64_Half index = versions[j] & 0x7fff;
        auto *vn = base_ + verneed->sh_offset;
        for (unsigned k = 0; k < verneed->sh_info; ++k) {
            auto *need = reinterpret_cast<const Elf64_Verneed *>(vn);
            auto *aux = vn + need->vn_aux;
            for (unsigned a = 0; a < need->vn_cnt; ++a) {
                auto *vna = reinterpret_cast<const Elf64_Vernaux *>(aux);
                if (vna->vna_other == index)
                    return strcmp(strs + vna->vna_name, version) == 0;
                aux += vna->vna_next;
            }
            vn += need->vn_next;
        }
        return false;
    }
    return false;
}

uintptr_t ElfFile::importSlot(const char *name) const
{
    if (!base_) {
        return 0;
    }
    auto *eh = reinterpret_cast<const Elf64_Ehdr *>(base_);
    if (eh->e_shoff + eh->e_shnum * sizeof(Elf64_Shdr) > size_) {
        return 0;
    }

    auto *sh = reinterpret_cast<const Elf64_Shdr *>(base_ + eh->e_shoff);
    for (int i = 0; i < eh->e_shnum; ++i) {
        if (sh[i].sh_type != SHT_RELA || sh[i].sh_link >= eh->e_shnum || sh[sh[i].sh_link].sh_type != SHT_DYNSYM) {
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

// Die Muster stammen aus Resolve 21.1.1 (Adressen dort in Klammern). Registerwahl und
// Offsets gehören dazu: Die Ersatzstücke in aac_mov.cpp (resolveVstSwitch, resolveVstCodec)
// verlassen sich auf r12d = FourCC, rbx = Quelle, r13 = Tabelleneintrag, rax = AVCodecContext.
bool findAacSites(const CodeImage &code, AacSites *s, std::string *error)
{
    *s = {};

    // Weiche (0x5deaec6): mov rbx, rax; test rax, rax; sete al; cmp r12d, 'alac';
    // setne cl; or cl, al; jne verwerfen. Ersetzt wird ab dem cmp.
    uintptr_t hit;
    if (!findOne(code, "48 89 c3 48 85 c0 0f 94 c0 41 81 fc 63 61 6c 61 0f 95 c1 08 c1 75 ??", code.addr,
                 code.addr + code.size, &hit))
        return fail(error, "track switch: cmp r12d, 'alac' not found or not unique");
    s->switchAt = hit + 9;
    s->switchAlac = s->switchAt + 14;
    s->switchDiscard = s->switchAlac + rel8(code, s->switchAt + 13);

    // Zweig für flac (0x5deae88): cmp r12d, 'flac'; je F, kurz vor der Weiche. Bei F holt er
    // die Quelle: …; test rax, rax; je verwerfen; mov rbx, rax; dahinter der Decoder.
    uintptr_t flac, flacTarget;
    if (findLast(code, "41 81 fc 63 61 6c 66 74 ??", s->switchAt - 0x100, s->switchAt, &flac))
        flacTarget = flac + 9 + rel8(code, flac + 8);
    else if (findLast(code, "41 81 fc 63 61 6c 66 0f 84 ?? ?? ?? ??", s->switchAt - 0x100, s->switchAt, &flac))
        flacTarget = flac + 13 + rel32(code, flac + 9);
    else
        return fail(error, "track switch: cmp r12d, 'flac' before it not found");
    uintptr_t source;
    if (!findOne(code, "48 85 c0 74 ?? 48 89 c3", flacTarget, flacTarget + 0x40, &source)
        || source + 5 + rel8(code, source + 4) != s->switchDiscard)
        return fail(error, "track switch: flac branch fetches the source differently");
    s->switchFfmpeg = source + 8;
    // Beide Zweige beginnen mit mov edi, Größe des Decoders (vor operator new).
    if (*at(code, s->switchAlac) != 0xbf || memcmp(at(code, s->switchAlac), at(code, s->switchFfmpeg), 5) != 0)
        return fail(error, "track switch: alac and flac branches differ");

    // Decoder öffnen (0x5ddfdeb): mov ecx, [r13+0x20]; cmp ecx, ALAC; je extradata;
    // cmp ecx, FLAC; jne weiter; extradata: …
    if (!findOne(code, "41 8b 4d 20 81 f9 10 50 01 00 74 0c 81 f9 0c 50 01 00 0f 85 ?? ?? ?? ??", code.addr,
                 code.addr + code.size, &hit))
        return fail(error, "decoder open: ALAC/FLAC comparison not found or not unique");
    s->codecAt = hit;
    s->codecExtradata = hit + 24;
    s->codecOther = hit + 24 + rel32(code, hit + 20);

    // Tabelle: Davor sucht dieselbe Funktion den Codec in der std::map (0x5ddfc19):
    // mov r8, [rip+Wurzel]; … lea r13, [rip+Endknoten]; … Der Endknoten (nur left = Wurzel)
    // liegt in libc++ 8 Byte hinter dem Anfang der map. Bis zum Vergleich bleibt r13 der
    // gefundene Eintrag: mov edi, [r13+0x20]; call avcodec_find_decoder.
    uintptr_t lea, root;
    if (!findLast(code, "4c 8d 2d ?? ?? ?? ??", s->codecAt - 0x400, s->codecAt, &lea))
        return fail(error, "codec table: lea r13, [rip+…] before the decoder not found");
    if (!findLast(code, "4c 8b 05 ?? ?? ?? ??", lea - 0x40, lea, &root))
        return fail(error, "codec table: mov r8, [rip+…] (map root) not found");
    const uintptr_t endNode = lea + 7 + rel32(code, lea + 3);
    if (root + 7 + rel32(code, root + 3) != endNode)
        return fail(error, "codec table: root and end node do not match");
    if (!findOne(code, "41 8b 7d 20 e8", lea, s->codecAt, &hit))
        return fail(error, "codec table: mov edi, [r13+0x20] before avcodec_find_decoder not found");
    s->codecMap = endNode - 8;
    return true;
}

// Die Muster stammen aus REDR3D-x64.so von Resolve 21.1.1 (Adresse 0x237170). Eine Funktion
// ohne Symbol: fastticolib dekodiert einen Frame. Die ersten 17 Byte (kNrawPrologLen) haben
// keinen RIP-Bezug und lassen sich in ein Trampolin kopieren; der Rest legt fest, dass es die
// Funktion mit den Stack-Argumenten 7 bis 9 ist.
bool findNrawSites(const CodeImage &code, NrawSites *s, std::string *error)
{
    *s = {};
    uintptr_t hit;
    if (!findOne(code,
                 "48 83 ec 60 66 0f ef c0 64 48 8b 04 25 28 00 00 00 48 89 44 24 50 31 c0 48 8b 44 24 68 4c 89 4c 24 "
                 "08 0f 11 44 24 10 48 c7 44 24 20 00 00 00 00",
                 code.addr, code.addr + code.size, &hit)) {
        return fail(error, "fastticolib decode function: prologue not found or not unique");
    }
    s->decode = hit;
    return true;
}

// Aus Resolve 21.2.2 (0x7915922, 0x7915cf2, 0x7915d73): call; test eax,eax; je; Fehler merken
// (ebp oder r12d); call; test al,al. Der Sprung ist kurz oder lang.
constexpr const char *kAsksAgain[] = {
    "e8 ?? ?? ?? ?? 85 c0 74 ?? 89 c5 e8 ?? ?? ?? ?? 84 c0",
    "e8 ?? ?? ?? ?? 85 c0 74 ?? 41 89 c4 e8 ?? ?? ?? ?? 84 c0",
    "e8 ?? ?? ?? ?? 85 c0 0f 84 ?? ?? ?? ?? 89 c5 e8 ?? ?? ?? ?? 84 c0",
    "e8 ?? ?? ?? ?? 85 c0 0f 84 ?? ?? ?? ?? 41 89 c4 e8 ?? ?? ?? ?? 84 c0",
};

// Der GOT-Eintrag, über den der Befehl `call` an `addr` springt: call → PLT: jmp [rip+…].
// 0, wenn das Ziel keine solche Zeile der PLT ist.
static uintptr_t slotOfCall(const CodeImage &code, uintptr_t addr)
{
    constexpr size_t kCallSize = 5, kJumpSize = 6;
    const uintptr_t stub = addr + kCallSize + uintptr_t(intptr_t(rel32(code, addr + 1)));
    if (stub < code.addr || stub + kJumpSize > code.addr + code.size) {
        return 0;
    }
    if (*at(code, stub) != 0xff || *at(code, stub + 1) != 0x25) {
        return 0;
    }
    return stub + kJumpSize + uintptr_t(intptr_t(rel32(code, stub + 2)));
}

bool findVramSites(const CodeImage &code, const uintptr_t (&slots)[kVramCalls], VramSites *s, std::string *error)
{
    constexpr size_t kMaxHits = 64, kCallSize = 5;
    *s = {};
    for (const char *text : kAsksAgain) {
        uintptr_t hits[kMaxHits];
        const size_t count = std::min(findAll(code, Pattern(text), code.addr, code.addr + code.size, hits, kMaxHits), kMaxHits);
        for (size_t i = 0; i < count; ++i) {
            const uintptr_t slot = slotOfCall(code, hits[i]);
            for (size_t k = 0; slot && k < kVramCalls; ++k) {
                if (slots[k] != slot) {
                    continue;
                }
                if (s->after[k]) {
                    return fail(error, "call not unique");
                }
                s->after[k] = hits[i] + kCallSize;
            }
        }
    }

    for (size_t k = 0; k < kVramCalls; ++k) {
        if (!s->after[k]) {
            return fail(error, kVramFunctions[k]);
        }
    }
    return true;
}

bool findVramSites(const ElfFile &elf, VramSites *s, std::string *error)
{
    CodeImage code;
    if (!elf.isExecutable() || !elf.code(&code)) {
        return fail(error, "PIE or no code segment"); // nur ohne PIE gelten die Adressen der Datei zur Laufzeit
    }

    uintptr_t slots[kVramCalls];
    for (size_t k = 0; k < kVramCalls; ++k) {
        slots[k] = elf.importSlot(kVramFunctions[k]);
    }
    return findVramSites(code, slots, s, error);
}

size_t findConstant(const CodeImage &code, uint32_t value, uintptr_t *out, size_t max)
{
    char text[16];
    snprintf(text, sizeof text, "%02x %02x %02x %02x", value & 0xff, (value >> 8) & 0xff, (value >> 16) & 0xff,
             value >> 24);
    return findAll(code, Pattern(text), code.addr, code.addr + code.size, out, max);
}
