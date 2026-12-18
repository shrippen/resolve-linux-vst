// Programmdateien lesen: ELF-Datei über mmap (ElfFile), Code und Importtabelle der geladenen
// Objekte im eigenen Prozess. Kennt keine Byte-Muster (die stehen in sites.cpp) und schreibt nichts.
#pragma once

#include <dlfcn.h>

#include <cstddef>
#include <cstdint>

// Ausführbarer Teil eines Programms: Bytes ab Adresse addr (Laufzeitadresse, ohne PIE).
struct CodeImage {
    const uint8_t *data = nullptr;
    uintptr_t addr = 0;
    size_t size = 0;
};

// Code von Resolve im eigenen Prozess (Executable ohne PIE).
bool runningImage(CodeImage *image);

// Code einer geladenen Bibliothek (PIE/.so), deren Pfad auf `suffix` endet (z. B. "/REDR3D-x64.so"):
// Laufzeitadresse = Ladebasis + p_vaddr des ausführbaren Segments. false, wenn nicht geladen.
bool loadedImage(const char *suffix, CodeImage *image);

// Adresse des GOT-Eintrags, über den das Hauptprogramm `name` ruft, aus dem Speicher (die Sprung-
// tabelle ist vom Lader schon eingerichtet); 0, wenn es keinen gibt.
uintptr_t runningImportSlot(const char *name);

// Eine ELF-Datei, gelesen über mmap.
class ElfFile {
public:
    explicit ElfFile(const char *path);
    ~ElfFile();
    ElfFile(const ElfFile &) = delete;
    ElfFile &operator=(const ElfFile &) = delete;

    bool ok() const { return base_ != nullptr; }
    bool isExecutable() const; // ET_EXEC: Adressen der Symbole sind Laufzeitadressen
    // Wert eines definierten Symbols (Funktion oder Variable); `dynamic`: .dynsym statt .symtab.
    uintptr_t symbol(const char *name, bool dynamic = false) const;
    // Importiert die Datei `name` in der Version `version` (z. B. LIBAVFORMAT_60)?
    bool imports(const char *name, const char *version) const;
    // Adresse des GOT-Eintrags, über den die PLT `name` ruft; 0, wenn es keinen gibt.
    uintptr_t importSlot(const char *name) const;
    // Steht `text` irgendwo in der Datei? Für Versionsangaben, die eine Bibliothek über sich macht.
    bool contains(const char *text) const;
    bool code(CodeImage *image) const; // erstes ausführbares PT_LOAD

private:
    const uint8_t *base_ = nullptr;
    size_t size_ = 0;
};
