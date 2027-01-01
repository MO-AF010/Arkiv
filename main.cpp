#include <wx/wx.h>
#include <wx/config.h>
#ifdef _WIN32
#include <dwmapi.h>
#endif
#include "Arkiv.h"
#include "ArkivQuickJob.h"
#include "EngineUpdater.h"
class ArkivApp : public wxApp {
public:
    virtual bool OnInit() override {
#ifdef _WIN32
        {
            const wxArrayString args = argv.GetArguments();
            if (args.GetCount() >= 3 && args.Item(1) == "--apply-engine-update") {
                wxString err;
                const wxString expectedExeHash = args.GetCount() >= 4 ? args.Item(3) : wxString();
                const wxString expectedDllHash = args.GetCount() >= 5 ? args.Item(4) : wxString();
                const bool ok = ArkivCore::EngineUpdater::ApplyVerifiedEngineFiles(
                    args.Item(2), err, expectedExeHash, expectedDllHash);
                ExitProcess(ok ? 0u : 1u);
            }
        }
        if (HMODULE hU = GetModuleHandleW(L"user32.dll")) { typedef BOOL(WINAPI* Fn)(DPI_AWARENESS_CONTEXT); if (auto fn = (Fn)GetProcAddress(hU, "SetProcessDpiAwarenessContext")) fn((DPI_AWARENESS_CONTEXT)-4); }
#endif
        wxInitAllImageHandlers();
#ifdef _WIN32
        wxConfig cfg("Arkiv");
        if (cfg.ReadBool("DarkTheme", true)) { if (HMODULE hUx = LoadLibraryW(L"uxtheme.dll")) { typedef int(WINAPI* M)(int); if (auto m = (M)GetProcAddress(hUx, MAKEINTRESOURCEA(135))) m(2); typedef void(WINAPI* F)(); if (auto f = (F)GetProcAddress(hUx, MAKEINTRESOURCEA(136))) f(); } }
#endif
        if (argc >= 3) {
            const wxString flag = argv.GetArguments().Item(1);
            ArkivQuickJobFrame::Kind kind = ArkivQuickJobFrame::Kind::ExtractHere;
            bool direct = true;
            if (flag == "--extract-here") kind = ArkivQuickJobFrame::Kind::ExtractHere;
            else if (flag == "--extract") kind = ArkivQuickJobFrame::Kind::ExtractTo;
            else if (flag == "--quick-7z" || flag == "--quick-compress") kind = ArkivQuickJobFrame::Kind::QuickCompress7z;
            else if (flag == "--quick-zip") kind = ArkivQuickJobFrame::Kind::QuickCompressZip;
            else direct = false;
            if (direct) { wxArrayString p; for (size_t i = 2; i < argv.GetArguments().GetCount(); ++i) if (!argv.GetArguments().Item(i).IsEmpty()) p.Add(argv.GetArguments().Item(i)); auto* f = new ArkivQuickJobFrame(kind, p); f->Show(); return true; }



        }
        wxFrame* frame = CreateArkivMainFrame();
#ifdef _WIN32
        HWND hw = (HWND)frame->GetHWND(); BOOL cl = TRUE; DwmSetWindowAttribute(hw, 13, &cl, sizeof(cl)); frame->Show(); frame->Update(); cl = FALSE; DwmSetWindowAttribute(hw, 13, &cl, sizeof(cl));




#else
        frame->Show();
#endif
        return true;




    }
};
wxIMPLEMENT_APP(ArkivApp);
