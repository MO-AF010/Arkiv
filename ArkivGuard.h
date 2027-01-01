#pragma once
#include <wx/wx.h>
#include <wx/file.h>
#include <wx/dir.h>
#include <wx/filename.h>
#include <vector>
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace ArkivCore {
class SecurityAndRepair {
public:
    static void PropagateZoneIdentifier(const wxString& archivePath, const wxString& destDir) {
#ifdef _WIN32
        const wxString srcZone = archivePath + ":Zone.Identifier";
        if (!wxFileExists(srcZone)) return;
        wxFile zIn;
        if (!zIn.Open(srcZone, wxFile::read)) return;
        wxString zoneContent;
        zIn.ReadAll(&zoneContent);
        zIn.Close();
        if (zoneContent.IsEmpty()) return;
        wxArrayString files;
        wxDir::GetAllFiles(destDir, &files, wxEmptyString, wxDIR_FILES | wxDIR_DIRS);
        for (const auto& f : files) {
            wxFile zOut;
            if (zOut.Open(f + ":Zone.Identifier", wxFile::write)) {
                zOut.Write(zoneContent);
                zOut.Close();
            }
        }
#else






        (void)archivePath; (void)destDir;
#endif
    }

    static bool RepairArchiveWithParity(const wxString& archivePath, wxString& outRepairedPath) {
        const wxString recPath = archivePath + ".arkrec";
        if (!wxFileExists(recPath)) return false;
        wxFile recFile;








        if (!recFile.Open(recPath, wxFile::read)) return false;
        std::array<char, 8> magic{};
        if (recFile.Read(magic.data(), 8) != 8 || std::memcmp(magic.data(), "ARKREC01", 8) != 0) return false;
        uint64_t origSize = 0;
        if (recFile.Read(&origSize, sizeof(origSize)) != sizeof(origSize) || origSize == 0) return false;





        wxFile arcFile;
        if (!arcFile.Open(archivePath, wxFile::read)) return false;
        const size_t blockSize = 65536;
        const size_t stripeCount = 20;




        const uint64_t totalBlocks = (origSize + blockSize - 1) / blockSize;
        const uint64_t numStripes = (totalBlocks + stripeCount - 1) / stripeCount;
        wxFileName fn(archivePath);
        outRepairedPath = fn.GetPathWithSep() + fn.GetName() + "_repaired." + fn.GetExt();
        wxFile out;
        if (!out.Open(outRepairedPath, wxFile::write)) return false;



        std::vector<unsigned char> parity(blockSize, 0);
        std::vector<std::vector<unsigned char>> stripeBlocks(stripeCount, std::vector<unsigned char>(blockSize, 0));
        for (uint64_t s = 0; s < numStripes; ++s) {



            if (recFile.Read(parity.data(), blockSize) != blockSize) { out.Close(); wxRemoveFile(outRepairedPath); return false; }
            size_t blocksInThisStripe = static_cast<size_t>(std::min<uint64_t>(stripeCount, totalBlocks - s * stripeCount));


            int badBlock = -1;
            for (size_t b = 0; b < blocksInThisStripe; ++b) {


                auto& blk = stripeBlocks.at(b);
                std::fill(blk.begin(), blk.end(), 0);


                uint64_t blockIdx = s * stripeCount + b;
                uint64_t expectedBytes = std::min<uint64_t>(blockSize, origSize - blockIdx * blockSize);


                arcFile.Seek(static_cast<wxFileOffset>(blockIdx * blockSize));
                size_t got = arcFile.Read(blk.data(), static_cast<size_t>(expectedBytes));


                if (got != static_cast<size_t>(expectedBytes)) {
                    if (badBlock != -1) { out.Close(); wxRemoveFile(outRepairedPath); return false; }


                    badBlock = static_cast<int>(b);
                }


            }
            if (badBlock != -1) {


                std::vector<unsigned char> recovered = parity;
                auto& badBlk = stripeBlocks.at(static_cast<size_t>(badBlock))
;
                for (size_t b = 0; b < blocksInThisStripe; ++b) {


                    if (static_cast<int>(b) == badBlock) continue;
  
                  const auto& okBlk = stripeBlocks.at(b);

                    for (size_t i = 0; i < blockSize; ++i) recovered.at(i) ^= okBlk.at(i);

                }

                badBlk = recovered;

            }

            for (size_t b = 0; b < blocksInThisStripe; ++b) {

                const auto& blk = stripeBlocks.at(b);

                uint64_t blockIdx = s * stripeCount + b;

                uint64_t writeBytes = std::min<uint64_t>(blockSize, origSize - blockIdx * blockSize);

                if (out.Write(blk.data(), static_cast<size_t>(writeBytes)) != static_cast<size_t>(writeBytes)) {
                    out.Close();
                    wxRemoveFile(outRepairedPath);
                    return false;
                }

            }

        }

        if (!out.Flush()) {
            out.Close();
            wxRemoveFile(outRepairedPath);
            return false;
        }

        if (!out.Close()) {
            wxRemoveFile(outRepairedPath);
            return false;
        }

        return true;

    }

};

}

