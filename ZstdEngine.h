#pragma once

#include <zstd.h>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/string.h>
#include <vector>
#include <functional>
#include <algorithm>
#include "AdaptiveEngine.h"

namespace ArkivCore {

    class ZstdEngine {
    public:
        static bool CompressFile(
            const wxString& srcPath,
            const wxString& dstPath,
            bool ecoMode,
            std::function<void(int)> onPercent,
            wxString& outError)
        {
            wxFile inFile(srcPath, wxFile::read);
            if (!inFile.IsOpened()) {
                outError = "Failed to open source file for Zstandard compression.";
                return false;
            }
            wxFile outFile(dstPath, wxFile::write);
            if (!outFile.IsOpened()) {
                outError = "Failed to create destination .zst file.";
                return false;
            }

            const auto profile = AdaptiveEngine::Detect(ecoMode, "zst");
            const int level = ecoMode ? 3 : 6;

            ZSTD_CCtx* cctx = ZSTD_createCCtx();
            if (!cctx) {
                outError = "Failed to allocate Zstandard context.";
                return false;
            }

            ZSTD_CCtx_setParameter(cctx, ZSTD_c_compressionLevel, level);
            ZSTD_CCtx_setParameter(cctx, ZSTD_c_checksumFlag, 1);
            ZSTD_CCtx_setParameter(cctx, ZSTD_c_nbWorkers, static_cast<int>(profile.recommendedThreads));

            const size_t inBufSize = ZSTD_CStreamInSize();
            const size_t outBufSize = ZSTD_CStreamOutSize();
            std::vector<char> inBuf(inBufSize);
            std::vector<char> outBuf(outBufSize);

            const wxFileOffset totalSize = inFile.Length();
            wxFileOffset processed = 0;
            int lastPct = -1;

            while (true) {
                ssize_t bytesRead = inFile.Read(inBuf.data(), inBufSize);
                if (bytesRead < 0) {
                    ZSTD_freeCCtx(cctx);
                    outError = "Error reading source file.";
                    return false;
                }
                const bool lastChunk = (bytesRead == 0);
                const ZSTD_EndDirective mode = lastChunk ? ZSTD_e_end : ZSTD_e_continue;

                ZSTD_inBuffer input = { inBuf.data(), static_cast<size_t>(bytesRead), 0 };
                bool finished = false;
                do {
                    ZSTD_outBuffer output = { outBuf.data(), outBufSize, 0 };
                    size_t remaining = ZSTD_compressStream2(cctx, &output, &input, mode);
                    if (ZSTD_isError(remaining)) {
                        outError = wxString::FromUTF8(ZSTD_getErrorName(remaining));
                        ZSTD_freeCCtx(cctx);
                        return false;
                    }
                    if (output.pos > 0) {
                        if (outFile.Write(outBuf.data(), output.pos) != output.pos) {
                            ZSTD_freeCCtx(cctx);
                            outError = "Disk write error while writing .zst stream.";
                            return false;
                        }
                    }
                    finished = lastChunk ? (remaining == 0) : (input.pos == input.size);
                } while (!finished);

                processed += bytesRead;
                if (totalSize > 0 && onPercent) {
                    int pct = static_cast<int>(std::min<wxFileOffset>(100, (processed * 100) / totalSize));
                    if (pct != lastPct) {
                        onPercent(pct);
                        lastPct = pct;
                    }
                }
                if (lastChunk) break;
            }

            ZSTD_freeCCtx(cctx);
            if (onPercent) onPercent(100);
            return true;
        }

        static bool DecompressFile(
            const wxString& srcZstPath,
            const wxString& dstOutPath,
            std::function<void(int)> onPercent,
            wxString& outError)
        {
            wxFile inFile(srcZstPath, wxFile::read);
            if (!inFile.IsOpened()) {
                outError = "Failed to open .zst archive.";
                return false;
            }
            wxFile outFile(dstOutPath, wxFile::write);
            if (!outFile.IsOpened()) {
                outError = "Failed to create output file.";
                return false;
            }

            ZSTD_DCtx* dctx = ZSTD_createDCtx();
            if (!dctx) {
                outError = "Failed to allocate Zstandard decompression context.";
                return false;
            }

            const size_t inBufSize = ZSTD_DStreamInSize();
            const size_t outBufSize = ZSTD_DStreamOutSize();
            std::vector<char> inBuf(inBufSize);
            std::vector<char> outBuf(outBufSize);

            const wxFileOffset totalSize = inFile.Length();
            wxFileOffset processed = 0;
            int lastPct = -1;

            while (true) {
                ssize_t bytesRead = inFile.Read(inBuf.data(), inBufSize);
                if (bytesRead < 0) {
                    ZSTD_freeDCtx(dctx);
                    outError = "Error reading .zst file.";
                    return false;
                }
                if (bytesRead == 0) break;

                ZSTD_inBuffer input = { inBuf.data(), static_cast<size_t>(bytesRead), 0 };
                while (input.pos < input.size) {
                    ZSTD_outBuffer output = { outBuf.data(), outBufSize, 0 };
                    size_t ret = ZSTD_decompressStream(dctx, &output, &input);
                    if (ZSTD_isError(ret)) {
                        outError = wxString::FromUTF8(ZSTD_getErrorName(ret));
                        ZSTD_freeDCtx(dctx);
                        return false;
                    }
                    if (output.pos > 0) {
                        if (outFile.Write(outBuf.data(), output.pos) != output.pos) {
                            ZSTD_freeDCtx(dctx);
                            outError = "Disk write error during .zst decompression.";
                            return false;
                        }
                    }
                }

                processed += bytesRead;
                if (totalSize > 0 && onPercent) {
                    int pct = static_cast<int>(std::min<wxFileOffset>(100, (processed * 100) / totalSize));
                    if (pct != lastPct) {
                        onPercent(pct);
                        lastPct = pct;
                    }
                }
            }

            ZSTD_freeDCtx(dctx);
            if (onPercent) onPercent(100);
            return true;
        }
    };

} // namespace ArkivCore
