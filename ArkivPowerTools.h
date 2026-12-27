#pragma once

#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/gauge.h>
#include <vector>
#include <string>
#include <map>
#include <algorithm>
#include <cstdint>
#include <functional>

#ifdef _WIN32
#include <windows.h>
#include <dwmapi.h>
#endif

namespace ArkivPower {

    struct EntryInfo {
        wxString path;
        uint64_t bytes = 0;
        bool isDir = false;
    };

    inline wxString HumanBytes(uint64_t b) {
        const double kb = 1024.0;
        const double mb = kb * 1024.0;
        const double gb = mb * 1024.0;
        if (b >= static_cast<uint64_t>(gb)) return wxString::Format("%.2f GB", b / gb);
        if (b >= static_cast<uint64_t>(mb)) return wxString::Format("%.2f MB", b / mb);
        if (b >= static_cast<uint64_t>(kb)) return wxString::Format("%.1f KB", b / kb);
        return wxString::Format("%llu B", static_cast<unsigned long long>(b));
    }

    // 1. Storage Breakdown & Top Space Consumers Dialog (Lazy-initialized)
    class StorageAnalyzerDialog : public wxDialog {
    public:
        StorageAnalyzerDialog(wxWindow* parent, const wxString& archiveName, const std::vector<EntryInfo>& entries,
            bool isDark, bool isRTL, std::function<wxString(const char*, const char*)> trFn)
            : wxDialog(parent, wxID_ANY, trFn("تحليل المساحة ومكونات الأرشيف", "Archive Storage Breakdown"),
                wxDefaultPosition, wxSize(600, 440), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {

            wxColour bgCol = isDark ? wxColour(24, 26, 31) : wxColour(246, 248, 252);
            wxColour txtCol = isDark ? wxColour(240, 243, 248) : wxColour(25, 30, 38);
            SetBackgroundColour(bgCol);
            SetLayoutDirection(isRTL ? wxLayout_RightToLeft : wxLayout_LeftToRight);

#ifdef _WIN32
            if (GetHWND()) {
                BOOL darkVal = isDark ? TRUE : FALSE;
                DwmSetWindowAttribute((HWND)GetHWND(), 20, &darkVal, sizeof(darkVal));
            }
#endif

            uint64_t totalBytes = 0;
            size_t fileCount = 0;
            std::map<wxString, uint64_t> folderTotals;
            std::vector<EntryInfo> filesOnly;

            for (const auto& e : entries) {
                if (e.isDir) continue;
                ++fileCount;
                totalBytes += e.bytes;
                filesOnly.push_back(e);

                wxString norm = e.path;
                norm.Replace("\\", "/");
                int slash = norm.Find('/');
                wxString topFolder = (slash == wxNOT_FOUND) ? trFn("(الجذر الرئيسي)", "(Root Level)") : norm.Left(slash);
                folderTotals[topFolder] += e.bytes;
            }

            std::sort(filesOnly.begin(), filesOnly.end(), [](const EntryInfo& a, const EntryInfo& b) {
                return a.bytes > b.bytes;
                });

            auto* root = new wxBoxSizer(wxVERTICAL);
            auto* summary = new wxStaticText(this, wxID_ANY,
                wxString::Format(trFn("الأرشيف: %s  |  إجمالي الملفات: %zu  |  الحجم الكلي المفكوك: %s",
                    "Archive: %s  |  Total Files: %zu  |  Total Unpacked: %s"),
                    archiveName, fileCount, HumanBytes(totalBytes)));
            summary->SetForegroundColour(txtCol);
            wxFont fBold = summary->GetFont(); fBold.SetWeight(wxFONTWEIGHT_BOLD);
            summary->SetFont(fBold);

            auto* list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_HRULES);
            list->InsertColumn(0, trFn("المسار / المجلد", "Path / Folder"), wxLIST_FORMAT_LEFT, 310);
            list->InsertColumn(1, trFn("الحجم", "Size"), wxLIST_FORMAT_RIGHT, 110);
            list->InsertColumn(2, trFn("النسبة %", "Share %"), wxLIST_FORMAT_RIGHT, 95);

            long row = 0;
            // Show top folders first
            std::vector<std::pair<wxString, uint64_t>> sortedFolders(folderTotals.begin(), folderTotals.end());
            std::sort(sortedFolders.begin(), sortedFolders.end(), [](const auto& a, const auto& b) {
                return a.second > b.second;
                });

            for (const auto& kv : sortedFolders) {
                double pct = totalBytes > 0 ? (100.0 * kv.second / totalBytes) : 0.0;
                long idx = list->InsertItem(row++, "[DIR] " + kv.first);
                list->SetItem(idx, 1, HumanBytes(kv.second));
                list->SetItem(idx, 2, wxString::Format("%.1f%%", pct));
            }

            // Show top 25 largest individual files
            const size_t topN = std::min<size_t>(filesOnly.size(), 25);
            for (size_t i = 0; i < topN; ++i) {
                double pct = totalBytes > 0 ? (100.0 * filesOnly[i].bytes / totalBytes) : 0.0;
                long idx = list->InsertItem(row++, filesOnly[i].path);
                list->SetItem(idx, 1, HumanBytes(filesOnly[i].bytes));
                list->SetItem(idx, 2, wxString::Format("%.1f%%", pct));
            }

            auto* btnClose = new wxButton(this, wxID_CANCEL, trFn("إغلاق", "Close"), wxDefaultPosition, wxSize(100, 32));
            root->Add(summary, 0, wxEXPAND | wxALL, 12);
            root->Add(list, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12);
            root->Add(btnClose, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 12);
            SetSizer(root);
            CentreOnParent();
        }
    };

    // 2. Quick Command Palette (Ctrl + K)
    class CommandPaletteDialog : public wxDialog {
    public:
        int selectedAction = -1;

        CommandPaletteDialog(wxWindow* parent, bool isDark, bool isRTL,
            const std::vector<wxString>& commands,
            std::function<wxString(const char*, const char*)> trFn)
            : wxDialog(parent, wxID_ANY, trFn("لوحة الأوامر السريعة (Ctrl+K)", "Quick Command Palette (Ctrl+K)"),
                wxDefaultPosition, wxSize(460, 340), wxDEFAULT_DIALOG_STYLE),
            m_allCmds(commands) {

            wxColour bgCol = isDark ? wxColour(24, 26, 31) : wxColour(246, 248, 252);
            SetBackgroundColour(bgCol);
            SetLayoutDirection(isRTL ? wxLayout_RightToLeft : wxLayout_LeftToRight);

#ifdef _WIN32
            if (GetHWND()) {
                BOOL darkVal = isDark ? TRUE : FALSE;
                DwmSetWindowAttribute((HWND)GetHWND(), 20, &darkVal, sizeof(darkVal));
            }
#endif

            auto* root = new wxBoxSizer(wxVERTICAL);
            m_search = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 34), wxTE_PROCESS_ENTER);
            m_search->SetHint(trFn("اكتب للبحث عن أمر...", "Type to filter commands..."));

            m_list = new wxListBox(this, wxID_ANY, wxDefaultPosition, wxDefaultSize);
            for (const auto& c : m_allCmds) {
                m_list->Append(c);
                m_filteredIndices.push_back(static_cast<int>(m_filteredIndices.size()));
            }
            if (!m_allCmds.empty()) m_list->SetSelection(0);

            root->Add(m_search, 0, wxEXPAND | wxALL, 12);
            root->Add(m_list, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12);
            SetSizer(root);
            CentreOnParent();
            m_search->SetFocus();

            m_search->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
                wxString q = m_search->GetValue().Trim().Lower();
                m_list->Clear();
                m_filteredIndices.clear();
                for (size_t i = 0; i < m_allCmds.size(); ++i) {
                    if (q.IsEmpty() || m_allCmds[i].Lower().Contains(q)) {
                        m_list->Append(m_allCmds[i]);
                        m_filteredIndices.push_back(static_cast<int>(i));
                    }
                }
                if (m_list->GetCount() > 0) m_list->SetSelection(0);
                });

            auto acceptSelection = [this]() {
                int sel = m_list->GetSelection();
                if (sel != wxNOT_FOUND && sel >= 0 && static_cast<size_t>(sel) < m_filteredIndices.size()) {
                    selectedAction = m_filteredIndices[static_cast<size_t>(sel)];
                    EndModal(wxID_OK);
                }
                };

            m_search->Bind(wxEVT_TEXT_ENTER, [acceptSelection](wxCommandEvent&) { acceptSelection(); });
            m_list->Bind(wxEVT_LISTBOX_DCLICK, [acceptSelection](wxCommandEvent&) { acceptSelection(); });
            m_list->Bind(wxEVT_KEY_DOWN, [this, acceptSelection](wxKeyEvent& e) {
                if (e.GetKeyCode() == WXK_RETURN) acceptSelection();
                else if (e.GetKeyCode() == WXK_ESCAPE) EndModal(wxID_CANCEL);
                else e.Skip();
                });
            m_search->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
                if (e.GetKeyCode() == WXK_DOWN && m_list->GetCount() > 0) {
                    int next = std::min<int>(m_list->GetSelection() + 1, static_cast<int>(m_list->GetCount()) - 1);
                    m_list->SetSelection(next);
                }
                else if (e.GetKeyCode() == WXK_UP && m_list->GetCount() > 0) {
                    int prev = std::max<int>(m_list->GetSelection() - 1, 0);
                    m_list->SetSelection(prev);
                }
                else if (e.GetKeyCode() == WXK_ESCAPE) {
                    EndModal(wxID_CANCEL);
                }
                else e.Skip();
                });
        }

    private:
        std::vector<wxString> m_allCmds;
        std::vector<int> m_filteredIndices;
        wxTextCtrl* m_search = nullptr;
        wxListBox* m_list = nullptr;
    };

} // namespace ArkivPower

