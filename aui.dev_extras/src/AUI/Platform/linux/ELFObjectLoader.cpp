/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

//
// Created by alex2772 on 10/11/25.
//

#include "ELFObjectLoader.h"
#include "AUI/Logging/ALogger.h"
#include "AUI/Util/kAUI.h"
#include "AUI/Platform/AProcess.h"
#include "AUI/IO/AFileInputStream.h"

#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <elf.h>
#include <link.h>
#include <dlfcn.h>
#include <array>
#include <span>
#include <range/v3/view/transform.hpp>
#include <range/v3/range/conversion.hpp>
#include <range/v3/algorithm.hpp>
#include <range/v3/view/enumerate.hpp>
#include <range/v3/view/drop.hpp>

#if AUI_ARCH_X86_64
/**
 * @brief The function of a TLS descriptor of a variable in the static TLS block: returns its second word, the offset
 * from the thread pointer (glibc's _dl_tlsdesc_return). Called with %rax = the descriptor, must keep other registers.
 */
extern "C" void aui_hot_code_reload_tlsdesc_return();
asm(R"(
    .pushsection .text
    .hidden aui_hot_code_reload_tlsdesc_return
    .type aui_hot_code_reload_tlsdesc_return, @function
aui_hot_code_reload_tlsdesc_return:
    movq 8(%rax), %rax
    ret
    .size aui_hot_code_reload_tlsdesc_return, .-aui_hot_code_reload_tlsdesc_return
    .popsection
)");
#endif

namespace {

static const ALogCategory LOG_TAG { "ELFObjectLoader" };

struct Section {
    Elf64_Shdr header;
    AString name;
    std::vector<char> data;
};

/**
 * @brief Which sections parseElf reads the data of.
 */
enum class SectionData {
    /**
     * @brief All of them: an object file to load.
     */
    ALL,

    /**
     * @brief Symbols, their names and relocations only: the executable, whose code is loaded already and whose debug
     * info may be hundreds of megabytes.
     */
    SYMBOLS,
};

AVector<Section> parseElf(const AString& path, SectionData which = SectionData::ALL) {
    Elf64_Ehdr elfHeader;
    AFileInputStream fis(path);
    fis >> aui::serialize_raw(elfHeader);

    if (memcmp(elfHeader.e_ident, ELFMAG, SELFMAG) != 0) {
        throw AException("Invalid ELF signature");
    }

    Elf64_Shdr stringTableHeader;
    fis.seek(elfHeader.e_shoff + elfHeader.e_shstrndx * sizeof(Elf64_Shdr), ASeekDir::BEGIN);
    fis >> aui::serialize_raw(stringTableHeader);

    auto stringTable = std::string(stringTableHeader.sh_size, '\0');
    fis.seek(stringTableHeader.sh_offset, ASeekDir::BEGIN);
    fis.read(stringTable.data(), stringTableHeader.sh_size);

    AVector<Section> sections;

    for (int i = 0; i < elfHeader.e_shnum; ++i) {
        Elf64_Shdr sectionHeader;
        fis.seek(elfHeader.e_shoff + i * sizeof(Elf64_Shdr), ASeekDir::BEGIN);
        fis >> aui::serialize_raw(sectionHeader);
        AString name = static_cast<const char*>(stringTable.data() + sectionHeader.sh_name);
        const bool wanted = which == SectionData::ALL || sectionHeader.sh_type == SHT_SYMTAB ||
                            sectionHeader.sh_type == SHT_STRTAB || sectionHeader.sh_type == SHT_DYNSYM ||
                            sectionHeader.sh_type == SHT_RELA;
        std::vector<char> data(wanted ? sectionHeader.sh_size : 0);
        if (!data.empty()) {
            fis.seek(sectionHeader.sh_offset, ASeekDir::BEGIN);
            fis.read(data.data(), data.size());
            data.resize(sectionHeader.sh_size);
        }
        sections.emplace_back(Section {
          .header = sectionHeader,
          .name = std::move(name),
          .data = std::move(data),
        });
    }
    return sections;
}

template <typename T>
std::span<const T> asSpan(std::span<const char> view) {
    AUI_ASSERTX(view.size() % sizeof(T) == 0, "Invalid view size");
    return std::span<const T>((const T*) view.data(), view.size() / sizeof(T));
}

uintptr_t alignUpper(uintptr_t input, size_t alignment = sysconf(_SC_PAGESIZE)) {
    size_t offset = (size_t) input % alignment;
    if (offset == 0) {
        return input;
    }
    return input + alignment - offset;
}

bool validateDistance(
    AStringView symname, char* addr1, char* addr2, size_t distance = std::numeric_limits<int32_t>::max()) {
    if (addr1 > addr2) {
        if (addr1 - addr2 > distance) {
            return false;
        }
    } else {
        if (addr2 - addr1 > distance) {
            return false;
        }
    }
    return true;
}

auto extractStringTable(const AVector<Section>& allSections, const Section& targetSection) {
    return std::span(allSections.at(targetSection.header.sh_link).data);
}

/**
 * @brief Size of the jump hook() writes over the beginning of a function.
 */
constexpr size_t JMP_SIZE = 5;

#if AUI_ARCH_X86 || AUI_ARCH_X86_64
/**
 * @brief Whether `size` bytes at `at` lie in one cache line: a store of up to 8 bytes there is atomic on x86, so another
 * core fetching the code sees either the old bytes or the new ones.
 */
bool fitsCacheLine(const uint8_t* at, size_t size) {
    constexpr uintptr_t CACHE_LINE = 64;
    return reinterpret_cast<uintptr_t>(at) % CACHE_LINE + size <= CACHE_LINE;
}

/**
 * @brief Puts the bytes at `at` (fitsCacheLine) with one 8-byte store that keeps the bytes around them.
 */
void storeAtomically(uint8_t* at, std::span<const uint8_t> bytes) {
    constexpr uintptr_t CACHE_LINE = 64;
    const auto address = reinterpret_cast<uintptr_t>(at);
    const auto lineEnd = (address | (CACHE_LINE - 1)) + 1;
    auto* word = reinterpret_cast<uint64_t*>(std::min(address, lineEnd - sizeof(uint64_t)));
    uint64_t value;
    std::memcpy(&value, word, sizeof(value));
    std::memcpy(reinterpret_cast<uint8_t*>(&value) + (address - reinterpret_cast<uintptr_t>(word)), bytes.data(),
                bytes.size());
    __atomic_store_n(word, value, __ATOMIC_SEQ_CST);
}

/**
 * @brief Writes the jump over code that other threads may be running: they see the old instructions or the jump, never
 * a part of it. A thread stopped inside the first JMP_SIZE bytes of the function still breaks: there is no telling where
 * other threads are without stopping them.
 */
void putJump(uint8_t* at, std::span<const uint8_t, JMP_SIZE> jump) {
    if (fitsCacheLine(at, JMP_SIZE)) {
        storeAtomically(at, jump);
        return;
    }
    if (!fitsCacheLine(at, 2)) {
        // the last byte of a cache line: no store covers even a 2-byte instruction
        std::memcpy(at, jump.data(), JMP_SIZE);
        return;
    }
    // across two cache lines: a jump to itself holds threads coming in while the rest is written
    static constexpr std::array<uint8_t, 2> JMP_TO_ITSELF = { 0xEB, 0xFE };
    storeAtomically(at, JMP_TO_ITSELF);
    std::memcpy(at + 2, jump.data() + 2, JMP_SIZE - 2);
    storeAtomically(at, jump.first<2>());
}
#endif

void hook(void* source, void* destination) {
    static const auto PAGE_SIZE = sysconf(_SC_PAGESIZE);
    auto alignedAddr = reinterpret_cast<uintptr_t>(source) & ~(PAGE_SIZE - 1);
    auto alignedSize = alignUpper(reinterpret_cast<uintptr_t>(source) - alignedAddr + 8, PAGE_SIZE);
    // other threads go on running the code of these pages (an audio thread, a thread pool): they stay executable
    if (mprotect(reinterpret_cast<void*>(alignedAddr), alignedSize, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        throw AException("mprotect failed at {}"_format(reinterpret_cast<void*>(alignedAddr)));
    }
    AUI_DEFER { mprotect(reinterpret_cast<void*>(alignedAddr), alignedSize, PROT_READ | PROT_EXEC); };

#if AUI_ARCH_X86 || AUI_ARCH_X86_64
    static constexpr uint8_t JMP_OPCODE = 0xE9;
    const int32_t offset = reinterpret_cast<uintptr_t>(destination) - reinterpret_cast<uintptr_t>(source) - JMP_SIZE;
    std::array<uint8_t, JMP_SIZE> jump { JMP_OPCODE };
    std::memcpy(jump.data() + 1, &offset, sizeof(offset));
    putJump(reinterpret_cast<uint8_t*>(source), jump);
#endif
}

template <aui::invocable<AStringView, const Elf64_Sym> F>
void extractSymbols(const AVector<Section>& sections, F&& destination) {
    const Section* symtab = nullptr;   // regular symbol table

    for (const auto& section : sections) {
        switch (section.header.sh_type) {
            case SHT_SYMTAB:
                symtab = &section;
                break;
        }
    }
    if (symtab == nullptr) {
        return;
    }
    auto stringTable = extractStringTable(sections, *symtab);
    // Read symbols
    for (const auto& sym : asSpan<Elf64_Sym>(symtab->data)) {
        auto name = AStringView(&stringTable[sym.st_name]);
        if (name.empty() && ELF64_ST_TYPE(sym.st_info) != STT_FILE) {
            // an STT_FILE without a name ends the locals of the last translation unit
            continue;
        }
        auto value = reinterpret_cast<void*>(sym.st_value);
        ALOG_TRACE(LOG_TAG) << fmt::format(
            "    Found symbol: at base+{:<16p} (size: {:<8}, bind: {:<8}, type: {:<8}, visibility: {:<8}, shndx: "
            "{:<8}) "
            "{:<40}",
            value, sym.st_size, ELF64_ST_BIND(sym.st_info), ELF64_ST_TYPE(sym.st_info),
            ELF64_ST_VISIBILITY(sym.st_other), sym.st_shndx, name);
        destination(name, sym);
    }
}

void cxa_pure_virtual() { throw AException("Pure virtual function called"); }

char* threadPointer() {
    char* result = nullptr;
#if AUI_ARCH_X86_64
    asm("mov %%fs:0, %0" : "=r"(result));
#endif
    return result;
}

/**
 * @brief __tls_get_addr for the code of loaded object files (general and local dynamic TLS models).
 * @param index {module, offset}: the loader puts the offset from the thread pointer to the second word; every
 * thread_local of a patch is the executable's (static TLS block), so the module is not needed.
 */
void* tlsGetAddr(const uint64_t* index) { return threadPointer() + intptr_t(index[1]); }

/**
 * @brief The executable as the dynamic linker loaded it.
 */
struct LoadedExecutable {
    /**
     * @brief Where it is loaded: added to the addresses of its ELF file. 0 unless it is position independent (PIE).
     */
    uintptr_t base = 0;

    /**
     * @brief Where its TLS block starts, from the thread pointer; none without thread_local variables.
     * @details
     * The executable's TLS block is static: one offset from the thread pointer for every thread.
     */
    AOptional<intptr_t> tlsBlock;
};

LoadedExecutable loadedExecutable() {
    LoadedExecutable result;
    dl_iterate_phdr(
        [](dl_phdr_info* info, size_t, void* data) {
            auto& result = *static_cast<LoadedExecutable*>(data);   // the executable comes first
            result.base = info->dlpi_addr;
            if (info->dlpi_tls_data != nullptr) {
                result.tlsBlock = static_cast<char*>(info->dlpi_tls_data) - threadPointer();
            }
            return 1;
        },
        &result);
    return result;
}

}   // namespace

ELFObjectLoader::ELFObjectLoader(const APath& baseFilePath) {
    ALOG_TRACE(LOG_TAG) << "Object: \"" << baseFilePath << "\"";

    auto sections = parseElf(baseFilePath, SectionData::SYMBOLS);

    const auto executable = loadedExecutable();
    mTlsBlock = executable.tlsBlock;
    AUI_DEFER {
        // functions of the loader itself, over whatever the executable has under these names
        mSymbols["__cxa_pure_virtual"] = reinterpret_cast<void*>(cxa_pure_virtual);
        mSymbols["__tls_get_addr"] = reinterpret_cast<void*>(tlsGetAddr);
        mGot.erase("__tls_get_addr");
    };

    ::extractSymbols(sections, [&](AStringView name, const Elf64_Sym& sym) {
        if (ELF64_ST_TYPE(sym.st_info) == STT_FILE) {
            mUnits.push_back(TranslationUnit { .file = name });
            return;
        }
        if (ELF64_ST_TYPE(sym.st_info) == STT_TLS) {
            // st_value is an offset in the executable's TLS block
            if (ELF64_ST_BIND(sym.st_info) != STB_LOCAL) {
                mTls[name] = sym.st_value;
            } else if (!mUnits.empty()) {
                mUnits.last().tls[name] = sym.st_value;
            }
            return;
        }
        if (sym.st_value == 0 || name.empty()) {
            return;
        }
        if (auto at = name.find('@'); at != AStringView::npos) {
            name = name.substr(0, at);   // a versioned symbol: memcpy@GLIBC_2.14
        }
        auto resolved = reinterpret_cast<char*>(executable.base + sym.st_value);
        if (ELF64_ST_TYPE(sym.st_info) == STT_FUNC) {
            mSizes[resolved] = sym.st_size;
        }
        auto keepLowest = [&](std::unordered_map<AString, void*>& table) {
            if (auto& v = table[name]; v == nullptr || v > resolved) {
                v = resolved;
            }
        };
        if (ELF64_ST_BIND(sym.st_info) != STB_LOCAL) {
            keepLowest(mSymbols);
            return;
        }
        keepLowest(mAnyLocal);
        if (!mUnits.empty()) {
            mUnits.last().symbols[name] = resolved;
        }
    });

    for (const auto& section : sections) {
        if (section.header.sh_type != SHT_RELA) {
            continue;
        }
        const auto& dynsym = sections.at(section.header.sh_link);
        auto stringTable = extractStringTable(sections, dynsym);

        ALOG_TRACE(LOG_TAG) << "In section: " << section.name << " :";

        for (const auto& r : asSpan<Elf64_Rela>(section.data)) {
            auto symIdx = ELF64_R_SYM(r.r_info);
            const auto& sym = asSpan<Elf64_Sym>(dynsym.data)[symIdx];
            auto name = std::string_view(&stringTable[sym.st_name]);
            if (auto type = ELF64_R_TYPE(r.r_info); type != R_X86_64_GLOB_DAT && type != R_X86_64_JUMP_SLOT) {
                continue;   // not a GOT slot: R_X86_64_RELATIVE of a PIE, R_X86_64_COPY of a variable, a pointer in data
            }
            // the GOT slot the dynamic linker fills with the address of the symbol (.rela.dyn, .rela.plt)
            auto got = reinterpret_cast<void**>(executable.base + r.r_offset);
            mGot[name] = got;
            ALOG_TRACE(LOG_TAG) << "    Found dynamic symbol name=" << name << ", got=" << (void*) got;
        }
    }
}

bool ELFObjectLoader::isCoroutineContinuation(AStringView name) {
    static constexpr std::array SUFFIXES = { ".actor", ".resume", ".destroy", ".cleanup" };
    return ranges::any_of(SUFFIXES, [&](const char* suffix) { return name.endsWith(suffix); });
}

const ELFObjectLoader::TranslationUnit*
ELFObjectLoader::findUnit(AStringView file, const AVector<AString>& localNames) const {
    const TranslationUnit* best = nullptr;
    size_t bestScore = 0;
    for (const auto& unit : mUnits) {
        if (unit.file != file) {
            continue;
        }
        // units of one file name (two Main.cpp of different folders): the one with most of the same locals
        auto score = 1 + ranges::count_if(localNames, [&](const AString& name) { return unit.symbols.contains(name); });
        if (score > bestScore) {
            best = &unit;
            bestScore = score;
        }
    }
    return best;
}

bool ELFObjectLoader::load(const APath& objectFile) {
    aui::logger().info(LOG_TAG) << "Reloading: " << objectFile;
    struct MappedSection {
        Section section;
        _<void> page;
    };

    struct LocalSymbol {
        /**
         * @brief Symbol type. See ELF64_ST_TYPE.
         */
        int type;

        /**
         * @brief Section index this symbol is located in.
         */
        size_t sectionIdx;

        /**
         * @brief Offset in bytes from the beginning of the section.
         */
        size_t offset;

        /**
         * @brief Size of the symbol in bytes.
         */
        size_t size;

        /**
         * @brief Symbol binding. See ELF64_ST_BIND.
         */
        int bind = STB_LOCAL;
    };
    AString sourceFile;

    std::unordered_map<AString, LocalSymbol> localSymbols;

    // new pages go next to the executable: 32-bit relative addressing reaches ±2 GiB
    auto pivot = alignUpper(ranges::min(
        mSymbols | ranges::view::transform([](const auto& i) { return reinterpret_cast<uintptr_t>(i.second); })));
    auto mapNear = [&](size_t size) -> _<void> {
        for (;;) {
            void* p = mmap(reinterpret_cast<void*>(pivot), size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (p == MAP_FAILED) {
                throw AException("mmap fail");
            }
            pivot = alignUpper(pivot + size + 1);
            if (p > reinterpret_cast<char*>(pivot) + sysconf(_SC_PAGESIZE)) {
                munmap(p, size);
                continue;
            }
            return aui::ptr::manage_shared(p, [size](void* ptr) { munmap(ptr, size); });
        }
    };

    // 1. Load PROGBITS sections with ALLOC into memory
    std::vector<MappedSection> sections = [&] {
        auto sections = parseElf(objectFile);
        ALOG_TRACE(LOG_TAG) << objectFile << " :";
        ::extractSymbols(sections, [&](AStringView name, const Elf64_Sym& sym) {
            if (ELF64_ST_TYPE(sym.st_info) == STT_FILE) {
                sourceFile = name;
                return;
            }
            localSymbols[name] = LocalSymbol {
                .type = ELF64_ST_TYPE(sym.st_info),
                .sectionIdx = sym.st_shndx,
                .offset = sym.st_value,
                .size = sym.st_size,
                .bind = ELF64_ST_BIND(sym.st_info),
            };
        });

        return sections | ranges::view::transform([&](Section& section) {
                   _<void> page;
                   // .tdata, .tbss: a thread_local is never new, the executable's one is used (see tlsOffset)
                   if (section.header.sh_flags & SHF_ALLOC && !(section.header.sh_flags & SHF_TLS) &&
                       (section.header.sh_type == SHT_PROGBITS || section.header.sh_type == SHT_NOBITS) &&
                       section.data.size() > 0) {
                       page = mapNear(section.data.size());
                       if (section.header.sh_type != SHT_NOBITS) { // .bss, .tbss
                           memcpy(page.get(), section.data.data(), section.data.size());
                       }
                   }
                   return MappedSection { .section = std::move(section), .page = std::move(page) };
               }) |
               ranges::to_vector;
    }();

    for (const auto&[i, mapped] : sections | ranges::view::enumerate) {
        if (mapped.page == nullptr) {
            continue;
        }
        localSymbols[mapped.section.name] = LocalSymbol {
            .type = STT_SECTION,
            .sectionIdx = size_t(i),
            .offset = size_t(0),
            .size = static_cast<size_t>(mapped.section.header.sh_size),
        };
    }

    // the translation unit of the executable this object file replaces: its locals, not the namesakes of other units
    const auto* unit = [&] {
        AVector<AString> localNames;
        for (const auto& [name, symbol] : localSymbols) {
            if (symbol.bind == STB_LOCAL && symbol.sectionIdx != SHN_UNDEF && symbol.type != STT_SECTION) {
                localNames << name;
            }
        }
        return findUnit(sourceFile, localNames);
    }();
    if (unit == nullptr) {
        aui::logger().warn(LOG_TAG) << "No translation unit \"" << sourceFile << "\" in the executable: " << objectFile
                               << "'s static functions and variables are new";
    }
    auto oldLocal = [&](AStringView name) -> char* {
        if (unit == nullptr) {
            return nullptr;
        }
        if (auto it = unit->symbols.find(name); it != unit->symbols.end()) {
            return reinterpret_cast<char*>(it->second);
        }
        return nullptr;
    };

    // thread_local variables: always the executable's ones, a patch can't add a variable to the TLS block of a running
    // program. Offsets are from the thread pointer (%fs:0), the same for every thread.
    auto tlsOffset = [&](AStringView name, const LocalSymbol* local) -> AOptional<intptr_t> {
        const auto* table = [&]() -> const std::unordered_map<AString, size_t>* {
            if (local != nullptr && local->bind == STB_LOCAL) {
                return unit ? &unit->tls : nullptr;
            }
            return &mTls;
        }();
        if (table == nullptr) {
            return std::nullopt;
        }
        auto it = table->find(name);
        if (it == table->end() || !mTlsBlock) {
            return std::nullopt;
        }
        return *mTlsBlock + intptr_t(it->second);
    };
    // tables next to the code of the object file, a word or two a relocation at most: GOT entries and TLS descriptors
    // the code refers to, and jumps to functions of shared libraries through the GOT of the executable
    struct NearTable {
        _<void> page;
        std::span<uint64_t> words;
        size_t used = 0;
    };
    auto allocIn = [&](NearTable& table, std::initializer_list<uint64_t> values) -> char* {
        if (table.page == nullptr) {
            size_t relocations = 0;
            for (const auto& mapped : sections) {
                if (mapped.section.header.sh_type == SHT_RELA) {
                    relocations += mapped.section.data.size() / sizeof(Elf64_Rela);
                }
            }
            auto bytes = alignUpper(std::max(relocations, size_t(1)) * 2 * sizeof(uint64_t));
            table.page = mapNear(bytes);
            table.words = { static_cast<uint64_t*>(table.page.get()), bytes / sizeof(uint64_t) };
        }
        AUI_ASSERT(table.used + values.size() <= table.words.size());
        auto* entry = &table.words[table.used];
        ranges::copy(values, entry);
        table.used += values.size();
        return reinterpret_cast<char*>(entry);
    };
    NearTable got;
    auto allocGot = [&](std::initializer_list<uint64_t> values) { return allocIn(got, values); };
    NearTable stubs;
    std::unordered_map<AString, char*> stubOf;
    // a function anywhere in the address space: `jmp *0(%rip)` and its address right after the instruction
    auto farJumpTo = [&](AStringView name, char* function) -> char* {
        auto& stub = stubOf["far:" + AString(name)];
        if (stub != nullptr) {
            return stub;
        }
        stub = allocIn(stubs, { 0, 0 });
        static constexpr std::array<uint8_t, 6> JMP_NEXT_QWORD = { 0xFF, 0x25, 0, 0, 0, 0 };
        ranges::copy(JMP_NEXT_QWORD, stub);
        memcpy(stub + JMP_NEXT_QWORD.size(), &function, sizeof(function));
        return stub;
    };
    // a function the executable imports: `jmp *slot(%rip)` to whatever its GOT slot holds, so neither the layout of its
    // PLT (.plt.sec) nor lazy binding matters
    auto stubTo = [&](AStringView name, void** slot) -> char* {
        auto& stub = stubOf[name];
        if (stub != nullptr) {
            return stub;
        }
        stub = allocIn(stubs, { 0 });
        static constexpr std::array<uint8_t, 2> JMP_RIP_INDIRECT = { 0xFF, 0x25 };
        static constexpr auto STUB_SIZE = JMP_RIP_INDIRECT.size() + sizeof(int32_t);
        ranges::copy(JMP_RIP_INDIRECT, stub);
        int32_t rel = reinterpret_cast<char*>(slot) - (stub + STUB_SIZE);
        memcpy(stub + JMP_RIP_INDIRECT.size(), &rel, sizeof(rel));
        return stub;
    };

    bool errored = false;
    // 2. Process relocations
    for (const auto& mapped : sections) {
        if (mapped.section.header.sh_type != SHT_RELA)
            continue;
        if (mapped.section.name.contains(".debug")) {
            continue;
        }
        // Find target section
        size_t targetIdx = mapped.section.header.sh_info;
        auto& targetSection = sections.at(targetIdx);
        if (targetSection.page == nullptr) {
            // relocations of a section that is not loaded (.tdata of a thread_local: the executable's is used)
            continue;
        }

        auto getSymbolName = [&](size_t index) -> AStringView {
            auto& symtab = sections.at(mapped.section.header.sh_link);
            const auto& sym = asSpan<Elf64_Sym>(std::span(symtab.section.data))[index];
            switch (auto type = ELF64_ST_TYPE(sym.st_info)) {
                case STT_SECTION: {
                    return sections.at(sym.st_shndx).section.name;
                }

                case STT_NOTYPE:
                case STT_OBJECT:
                case STT_TLS:
                case STT_FUNC: {
                    auto st_name = sym.st_name;
                    return &sections.at(symtab.section.header.sh_link).section.data.at(st_name);
                }
                default: {
                    aui::logger().err(LOG_TAG) << "Unsupported symbol type: " << type;
                }
            }
            return "";
        };

        // Each entry:
        auto i = asSpan<Elf64_Rela>(std::span(mapped.section.data));

        auto printSectionName = [&, printed = false]() mutable {
            if (printed) {
                return;
            }
            printed = true;
            aui::logger().info(LOG_TAG) << "In section: " << mapped.section.name << " :";
        };

        for (auto rela : i) {
            size_t offset = rela.r_offset;
            size_t symidx = ELF64_R_SYM(rela.r_info);

            // Lookup symbol name:
            auto symname = getSymbolName(symidx);
            auto writeAddr = reinterpret_cast<char*>(targetSection.page.get()) + offset;

            const auto local = [&]() -> const LocalSymbol* {
                if (auto it = localSymbols.find(symname);
                    it != localSymbols.end() && it->second.sectionIdx != SHN_UNDEF &&
                    it->second.sectionIdx < sections.size()) {
                    return &it->second;
                }
                return nullptr;
            }();
            auto loaded = [&]() -> char* {
                auto& targetSection = sections.at(local->sectionIdx);
                if (targetSection.page.get() == nullptr) {
                    printSectionName();
                    aui::logger().err(LOG_TAG) << "Target section of this symbol is not mapped: \"" << symname << "\"";
                    errored = true;
                    return nullptr;
                }
                return reinterpret_cast<char*>(targetSection.page.get()) + local->offset;
            };
            auto getAddr = [&](const auto& table, bool strict = true) -> char* {
                if (local != nullptr && local->bind == STB_LOCAL) {
                    // a static of this translation unit: new code and constants, while a variable keeps its state,
                    // i.e. stays the instance of the executable's unit (never a namesake of another unit)
                    const bool variable = local->type == STT_OBJECT &&
                                          (sections.at(local->sectionIdx).section.header.sh_flags & SHF_WRITE);
                    if (variable) {
                        if (auto old = oldLocal(symname)) {
                            return old;
                        }
                    }
                    return loaded();
                }
                if (auto it = table.find(symname); it != table.end()) {
                    return reinterpret_cast<char*>(it->second);
                }
                if (local != nullptr) {
                    return loaded();
                }
                if (auto it = mAnyLocal.find(symname); it != mAnyLocal.end()) {
                    // a hidden symbol of another unit: the linker made it local in the executable
                    return reinterpret_cast<char*>(it->second);
                }
                if (auto it = mGot.find(symname); it != mGot.end()) {
                    if (validateDistance(symname, writeAddr, reinterpret_cast<char*>(it->second))) {
                        return stubTo(symname, it->second);
                    }
                }
                if (auto* shared = dlsym(RTLD_DEFAULT, AString(symname).toStdString().c_str())) {
                    // a shared library has it, the executable does not refer to it (__gxx_personality_v0 of PIC code)
                    return static_cast<char*>(shared);
                }
                if (strict) {
                    printSectionName();
                    aui::logger().err(LOG_TAG) << "Unresolved reference to \"" << symname << "\"";
                    errored = true;
                }
                return nullptr;
            };

            auto type = ELF64_R_TYPE(rela.r_info);
            if (LOG_TAG.isEnabled(ALogger::TRACE)) {
                printSectionName();
                ALOG_TRACE(LOG_TAG)
                    << "Patching relocation: symname=\"" << symname << "\", writeAddr=" << (void*) writeAddr
                    << ", type=" << type;
            }

            switch (type) {
                case R_X86_64_PC32: {
                    // a direct reference: the symbol itself, never a GOT entry of it
                    auto symaddr = getAddr(mSymbols);
                    if (symaddr == nullptr) {
                        continue;
                    }
                    if (!validateDistance(symname, writeAddr, symaddr)) {
                        printSectionName();
                        aui::logger().err(LOG_TAG)
                            << "Relocation is too far away: symname=\"" << symname << "\", symaddr=" << (void*) symaddr
                            << ", writeAddr=" << (void*) writeAddr;
                        errored = true;
                    }
                    ALOG_TRACE(LOG_TAG) << "symaddr=" << (void*) symaddr << ", r_addend=" << rela.r_addend;
                    int32_t rel = symaddr - writeAddr + rela.r_addend;
                    memcpy(writeAddr, &rel, 4);
                    break;
                }
                case R_X86_64_PLT32: {
                    auto symaddr = getAddr(mSymbols);
                    if (symaddr == nullptr) {
                        continue;
                    }
                    if (!validateDistance(symname, writeAddr, symaddr)) {
                        symaddr = farJumpTo(symname, symaddr);   // a function of a shared library
                    }
                    if (!validateDistance(symname, writeAddr, symaddr)) {
                        printSectionName();
                        aui::logger().err(LOG_TAG)
                            << "Relocation is too far away: symname=\"" << symname << "\", symaddr=" << (void*) symaddr
                            << ", writeAddr=" << (void*) writeAddr;
                        errored = true;
                    }
                    ALOG_TRACE(LOG_TAG) << "symaddr=" << (void*) symaddr << ", r_addend=" << rela.r_addend;;
                    int32_t rel = symaddr - writeAddr + rela.r_addend;
                    memcpy(writeAddr, &rel, 4);
                    break;
                }

                case R_X86_64_64: {
                    auto symaddr = getAddr(mSymbols);
                    if (symaddr == nullptr) {
                        continue;
                    }
                    ALOG_TRACE(LOG_TAG) << "symaddr=" << (void*) symaddr;
                    uint64_t abs = (uintptr_t) symaddr + rela.r_addend;
                    memcpy(writeAddr, &abs, 8);
                    break;
                }

                case R_X86_64_GOTPCREL:
                case R_X86_64_GOTPCRELX:
                case R_X86_64_REX_GOTPCRELX: {
                    // foo@GOTPCREL(%rip): the address of a GOT entry holding the address of the symbol (mov, call *,
                    // cmp...). The executable's own entry if it has one in reach, else a new one next to the code. The
                    // "X" ones let a linker rewrite the instruction to skip the GOT; not done here: an entry is always
                    // right, and the instruction may be any of several forms.
                    if (auto it = mGot.find(symname);
                        it != mGot.end() && validateDistance(symname, writeAddr, reinterpret_cast<char*>(it->second))) {
                        int32_t rel = reinterpret_cast<char*>(it->second) - writeAddr + rela.r_addend;
                        memcpy(writeAddr, &rel, 4);
                        break;
                    }
                    auto symaddr = getAddr(mSymbols);
                    if (symaddr == nullptr) {
                        continue;
                    }
                    auto* entry = allocGot({ reinterpret_cast<uint64_t>(symaddr) });
                    ALOG_TRACE(LOG_TAG) << "symaddr=" << (void*) symaddr << ", got entry=" << (void*) entry;
                    int32_t rel = entry - writeAddr + rela.r_addend;
                    memcpy(writeAddr, &rel, 4);
                    break;
                }

                case R_X86_64_GOTPC32_TLSDESC:   // lea x@TLSDESC(%rip), %rax: the address of a TLS descriptor
                case R_X86_64_GOTTPOFF: {        // mov x@GOTTPOFF(%rip), %reg: the address of a GOT entry with the offset
                    auto offset = tlsOffset(symname, local);
                    if (!offset) {
                        printSectionName();
                        aui::logger().err(LOG_TAG) << "No thread_local \"" << symname
                                              << "\" in the executable: a patch can't add one";
                        errored = true;
                        continue;
                    }
                    // call *x@TLSCALL(%rax) calls the descriptor's function with %rax = the descriptor, it returns the
                    // offset from the thread pointer: for the executable's static TLS block it is a constant
                    auto* entry = type == R_X86_64_GOTTPOFF
                                      ? allocGot({ uint64_t(*offset) })
                                      : allocGot({ reinterpret_cast<uint64_t>(&aui_hot_code_reload_tlsdesc_return), uint64_t(*offset) });
                    int32_t rel = entry - writeAddr + rela.r_addend;
                    memcpy(writeAddr, &rel, 4);
                    break;
                }
                case R_X86_64_TLSGD: {   // lea x@tlsgd(%rip), %rdi; call __tls_get_addr: a GOT pair {module, offset}
                    auto offset = tlsOffset(symname, local);
                    if (!offset) {
                        printSectionName();
                        aui::logger().err(LOG_TAG) << "No thread_local \"" << symname
                                              << "\" in the executable: a patch can't add one";
                        errored = true;
                        continue;
                    }
                    auto* entry = allocGot({ 0, uint64_t(*offset) });   // to tlsGetAddr: the variable
                    int32_t rel = entry - writeAddr + rela.r_addend;
                    memcpy(writeAddr, &rel, 4);
                    break;
                }
                case R_X86_64_TLSLD: {   // lea x@tlsld(%rip), %rdi; call __tls_get_addr: the TLS block, then x@dtpoff
                    if (!mTlsBlock) {
                        printSectionName();
                        aui::logger().err(LOG_TAG)
                            << "The executable has no thread_local variables: \"" << symname << "\"";
                        errored = true;
                        continue;
                    }
                    auto* entry = allocGot({ 0, uint64_t(*mTlsBlock) });   // to tlsGetAddr: the block
                    int32_t rel = entry - writeAddr + rela.r_addend;
                    memcpy(writeAddr, &rel, 4);
                    break;
                }
                case R_X86_64_DTPOFF32:
                case R_X86_64_DTPOFF64: {   // the offset of a variable in the TLS block
                    auto offset = tlsOffset(symname, local);
                    if (!offset) {
                        printSectionName();
                        aui::logger().err(LOG_TAG) << "No thread_local \"" << symname
                                              << "\" in the executable: a patch can't add one";
                        errored = true;
                        continue;
                    }
                    int64_t value = *offset - *mTlsBlock + rela.r_addend;
                    if (type == R_X86_64_DTPOFF32) {
                        auto value32 = int32_t(value);
                        memcpy(writeAddr, &value32, 4);
                    } else {
                        memcpy(writeAddr, &value, 8);
                    }
                    break;
                }
                case R_X86_64_TLSDESC_CALL: {   // call *x@TLSCALL(%rax): nothing to patch, marks the call
                    break;
                }
                case R_X86_64_TPOFF32: {   // the offset from the thread pointer itself (local exec)
                    auto offset = tlsOffset(symname, local);
                    if (!offset) {
                        printSectionName();
                        aui::logger().err(LOG_TAG) << "No thread_local \"" << symname
                                              << "\" in the executable: a patch can't add one";
                        errored = true;
                        continue;
                    }
                    int32_t value = *offset + rela.r_addend;
                    memcpy(writeAddr, &value, 4);
                    break;
                }
                default: {
                    printSectionName();
                    aui::logger().err(LOG_TAG)
                        << "Unsupported relocation type: " << type << " in \"" << symname << "\"";
                    errored = true;
                }
            }
        }
    }
    if (errored) {
    printErrorAndExit:
        aui::logger().err(LOG_TAG) << "\"" << objectFile << "\": refusing patch due to errors. Target is not changed.";
        return false;
    }

    // 3. Set proper page permissions
    for (const auto& mapped : sections) {
        if (mapped.page == nullptr) {
            continue;
        }
        int prot = PROT_READ;
        if (mapped.section.header.sh_flags & SHF_WRITE) {
            prot |= PROT_WRITE;
        }
        if (mapped.section.header.sh_flags & SHF_EXECINSTR) {
            prot |= PROT_EXEC;
        }
        if (auto result = mprotect(mapped.page.get(), mapped.section.data.size(), prot); result != 0) {
            aui::logger().err(LOG_TAG) << "mprotect failed: " << (void*) mapped.page.get() << " : " << strerror(errno);
            goto printErrorAndExit;
        }
    }

    if (stubs.page != nullptr) {
        if (mprotect(stubs.page.get(), stubs.words.size_bytes(), PROT_READ | PROT_EXEC) != 0) {
            aui::logger().err(LOG_TAG) << "mprotect failed: " << stubs.page.get() << " : " << strerror(errno);
            goto printErrorAndExit;
        }
    }

    // 4. Hook old symbols with newly loaded ones
    for (const auto& [name, symbol] : localSymbols) {
        if (symbol.type != STT_FUNC) {
            continue;
        }
        auto destinationAddr = reinterpret_cast<char*>(symbol.offset);
        if (symbol.sectionIdx == SHN_UNDEF) {
            continue;
        }
        if (symbol.sectionIdx == SHN_COMMON) {
            continue;
        }
        if (symbol.sectionIdx != SHN_ABS) {
            auto& destinationSection = sections.at(symbol.sectionIdx);
            if (destinationSection.page == nullptr) {
                continue;
            }
            destinationAddr += reinterpret_cast<uintptr_t>(destinationSection.page.get());
        }
        ALOG_TRACE(LOG_TAG) << "New function: " << (void*) destinationAddr << " : " << name;

        if (isCoroutineContinuation(name)) {
            continue;
        }

        auto* sourceAddr = [&]() -> char* {
            if (symbol.bind == STB_LOCAL) {
                return oldLocal(name);
            }
            if (auto it = mSymbols.find(name); it != mSymbols.end()) {
                return reinterpret_cast<char*>(it->second);
            }
            return nullptr;
        }();
        if (sourceAddr == nullptr) {
            continue;
        }

        if (auto size = mSizes.find(sourceAddr); size != mSizes.end() && size->second < JMP_SIZE) {
            aui::logger().warn(LOG_TAG)
                << "Can't hook " << name << ": " << size->second << " bytes is too small for a jump";
            continue;
        }

        if (std::memcmp(sourceAddr, destinationAddr, symbol.size) == 0) {
            continue;
        }

        ALOG_TRACE(LOG_TAG) << "Hooking symbol: " << name << " : " << (void*) sourceAddr << " -> " << (void*) destinationAddr;
        hook(sourceAddr, destinationAddr);
    }
    mAllocatedPages.insertAll(
        sections | ranges::view::transform([](auto& section) -> decltype(auto) { return std::move(section.page); }));
    for (auto* table : { &got, &stubs }) {
        if (table->page != nullptr) {
            mAllocatedPages << std::move(table->page);
        }
    }
    aui::logger().info(LOG_TAG) << "Binary reloaded: " << objectFile;
    return true;
}
