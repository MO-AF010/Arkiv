// ArkivFormats.h - single source of truth for the archive types Arkiv recognises.
// Shared by Arkiv.exe (browse filter, drag & drop, registry verbs) and ArkivShell.dll
// (Windows 11 context menu) so both always agree on what counts as an archive.
#pragma once

#include <cwchar>
#include <cwctype>
#include <string>

namespace arkiv {

    // Lower-case extensions (with dot) that the bundled 7-Zip engine can extract.
    inline constexpr const wchar_t* kArchiveExtensions[] = {
        L".zip", L".7z",  L".rar", L".iso", L".tar", L".gz",  L".xz",  L".bz2",
        L".tgz", L".tbz", L".tbz2", L".txz", L".cab", L".arj", L".wim", L".lzh",
        L".lha", L".z",   L".cpio", L".rpm", L".deb", L".zst", L".lzma", L".vhd",
        L".vhdx", L".dmg", L".img", L".udf", L".squashfs", L".001"
    };

    inline bool IsArchiveExtension(const wchar_t* ext) {
        if (!ext || !*ext) return false;
        std::wstring e(ext);
        for (auto& c : e) c = static_cast<wchar_t>(std::towlower(c));
        for (const wchar_t* known : kArchiveExtensions)
            if (e == known) return true;
        return false;
    }

    // Returns the extension (including the dot) of a path, or nullptr.
    inline const wchar_t* ExtensionOf(const std::wstring& path) {
        const size_t slash = path.find_last_of(L"\\/");
        const size_t dot = path.find_last_of(L'.');
        if (dot == std::wstring::npos || (slash != std::wstring::npos && dot < slash)) return nullptr;
        return path.c_str() + dot;
    }

    inline bool IsArchivePath(const std::wstring& path) {
        return IsArchiveExtension(ExtensionOf(path));
    }

    // "backup.tar.gz" -> "backup", "photos.7z.001" -> "photos", "movie.part1.rar" -> "movie"
    inline std::wstring ArchiveBaseName(const std::wstring& path) {
        const size_t slash = path.find_last_of(L"\\/");
        std::wstring name = (slash == std::wstring::npos) ? path : path.substr(slash + 1);
        const size_t dot = name.find_last_of(L'.');
        if (dot != std::wstring::npos && dot > 0) {
            std::wstring ext = name.substr(dot);
            for (auto& c : ext) c = static_cast<wchar_t>(std::towlower(c));
            name.erase(dot);

            const size_t dot2 = name.find_last_of(L'.');
            if (dot2 != std::wstring::npos && dot2 > 0) {
                std::wstring inner = name.substr(dot2);
                for (auto& c : inner) c = static_cast<wchar_t>(std::towlower(c));

                bool isMultiPartRar = false;
                if (ext == L".rar" && inner.rfind(L".part", 0) == 0 && inner.size() > 5) {
                    isMultiPartRar = true;
                    for (size_t i = 5; i < inner.size(); ++i) {
                        if (!std::iswdigit(inner[i])) {
                            isMultiPartRar = false;
                            break;
                        }
                    }
                }

                if (inner == L".tar" ||
                    (ext == L".001" && (inner == L".7z" || inner == L".zip" || inner == L".rar" || inner == L".tar")) ||
                    isMultiPartRar) {
                    name.erase(dot2);
                }
            }
        }
        return name;
    }

} // namespace arkiv

