#pragma once

#include <wx/wx.h>
#include <wx/dcbuffer.h>
#include <atomic>
#include <functional>
#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace ArkivUI {

    class ModernProgressBar : public wxPanel {
    public:
        ModernProgressBar(wxWindow* parent, bool isDark, bool isRTL)
            : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxSize(-1, 14), wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE),
            m_isDark(isDark), m_isRTL(isRTL) {
            SetLayoutDirection(wxLayout_LeftToRight);
            SetBackgroundStyle(wxBG_STYLE_PAINT);
            Bind(wxEVT_ERASE_BACKGROUND, [](wxEraseEvent&) {});
            Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
                wxAutoBufferedPaintDC dc(this);
                wxSize sz = GetClientSize();
                wxColour parentBg = GetParent() ? GetParent()->GetBackgroundColour() : (m_isDark ? wxColour(26, 29, 36) : wxColour(245, 247, 250));
                dc.SetBrush(wxBrush(parentBg));
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.DrawRectangle(0, 0, sz.x, sz.y);

                wxColour trackCol = m_isDark ? wxColour(42, 47, 58) : wxColour(218, 224, 234);
                wxColour fillCol = wxColour(44, 108, 224);

                dc.SetBrush(wxBrush(trackCol));
                dc.DrawRoundedRectangle(0, 0, sz.x, sz.y, 7);

                if (m_value > 0) {
                    int fillW = std::max(14, (sz.x * std::min(100, m_value)) / 100);
                    int xPos = m_isRTL ? (sz.x - fillW) : 0;
                    dc.SetBrush(wxBrush(fillCol));
                    dc.DrawRoundedRectangle(xPos, 0, fillW, sz.y, 7);
                }
                });
        }

        void SetValue(int val) {
            int clamped = std::clamp(val, 0, 100);
            if (m_value != clamped) {
                m_value = clamped;
                Refresh(false);
            }
        }

        bool AcceptsFocus() const override { return false; }
        bool AcceptsFocusFromKeyboard() const override { return false; }

    private:
        bool m_isDark;
        bool m_isRTL;
        int m_value = 0;
    };

    class DialogFlatButton : public wxPanel {
    public:
        DialogFlatButton(wxWindow* parent, wxWindowID id, const wxString& label, const wxColour& bg, const wxColour& fg, const wxSize& sz)
            : wxPanel(parent, id, wxDefaultPosition, sz, wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE), m_label(label), m_bg(bg), m_fg(fg) {
            SetLayoutDirection(wxLayout_LeftToRight);
            SetMinSize(sz);
            SetBackgroundStyle(wxBG_STYLE_PAINT);
            SetCursor(wxCursor(wxCURSOR_HAND));
            Bind(wxEVT_ERASE_BACKGROUND, [](wxEraseEvent&) {});

            Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent&) { m_hover = true; Refresh(false); });
            Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { m_hover = false; m_pressed = false; Refresh(false); });
            Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent&) { m_pressed = true; Refresh(false); });
            Bind(wxEVT_LEFT_UP, [this](wxMouseEvent&) {
                if (m_pressed) {
                    m_pressed = false;
                    Refresh(false);
                    wxCommandEvent evt(wxEVT_BUTTON, GetId());
                    evt.SetEventObject(this);
                    ProcessWindowEvent(evt);
                }
                });
            Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
                wxAutoBufferedPaintDC dc(this);
                wxSize s = GetClientSize();
                wxColour parentBg = GetParent() ? GetParent()->GetBackgroundColour() : wxColour(26, 29, 36);
                dc.SetBrush(wxBrush(parentBg));
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.DrawRectangle(0, 0, s.x, s.y);

                wxColour fill = m_bg;
                if (m_pressed) fill = fill.ChangeLightness(85);
                else if (m_hover) fill = fill.ChangeLightness(112);

                dc.SetBrush(wxBrush(fill));
                dc.DrawRoundedRectangle(0, 0, s.x, s.y, 8);

                wxFont f = GetFont();
                f.SetPointSize(10);
                f.SetWeight(wxFONTWEIGHT_BOLD);
                dc.SetFont(f);
                dc.SetTextForeground(m_fg);
                wxSize ts = dc.GetTextExtent(m_label);
                dc.DrawText(m_label, (s.x - ts.x) / 2, (s.y - ts.y) / 2);
                });
        }

        void SetButtonLabel(const wxString& lbl) {
            m_label = lbl;
            Refresh(false);
        }

        void SetButtonColors(const wxColour& bg, const wxColour& fg) {
            m_bg = bg;
            m_fg = fg;
            Refresh(false);
        }

        bool AcceptsFocus() const override { return false; }
        bool AcceptsFocusFromKeyboard() const override { return false; }

    private:
        wxString m_label;
        wxColour m_bg;
        wxColour m_fg;
        bool m_hover = false;
        bool m_pressed = false;
    };

    class LiveOperationDialog : public wxDialog {
    public:
        std::function<void(bool paused)> onPauseToggle;
        std::function<void(bool paused)> onTogglePause;
        std::function<void()> onSaveAndExit;
        std::function<void()> onCancel;
        std::function<void()> onCancelOp;

        LiveOperationDialog(wxWindow* parent, const wxString& title, bool isDark, bool isRTL,
            std::function<wxString(const char*, const char*)> trFn, bool allowSaveExit = true)
            : wxDialog(parent, wxID_ANY, title, wxDefaultPosition, wxSize(470, 315), wxCAPTION | wxCLOSE_BOX),
            m_isDark(isDark), m_tr(std::move(trFn)) {

            wxColour bgCol = isDark ? wxColour(26, 29, 36) : wxColour(245, 247, 250);
            wxColour txtCol = isDark ? wxColour(242, 245, 250) : wxColour(25, 30, 38);
            wxColour subCol = isDark ? wxColour(160, 168, 182) : wxColour(95, 105, 120);
            m_grayBtnBg = isDark ? wxColour(52, 58, 70) : wxColour(222, 227, 236);
            m_grayBtnFg = txtCol;
            m_blueBtnBg = wxColour(44, 108, 224);
            m_dangerBtnBg = wxColour(185, 50, 50);

            SetBackgroundColour(bgCol);
            SetLayoutDirection(isRTL ? wxLayout_RightToLeft : wxLayout_LeftToRight);

#ifdef _WIN32
            if (GetHWND()) {
                BOOL darkVal = isDark ? TRUE : FALSE;
                DwmSetWindowAttribute((HWND)GetHWND(), 20, &darkVal, sizeof(darkVal));
                DWORD cornerPref = 2;
                DwmSetWindowAttribute((HWND)GetHWND(), 33, &cornerPref, sizeof(cornerPref));
            }
#endif

            auto* root = new wxBoxSizer(wxVERTICAL);

            m_lblItem = new wxStaticText(this, wxID_ANY, m_tr("جاري التجهيز...", "Preparing..."),
                wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE);
            m_lblItem->SetForegroundColour(txtCol);
            wxFont fBold = m_lblItem->GetFont();
            fBold.SetPointSize(11);
            fBold.SetWeight(wxFONTWEIGHT_BOLD);
            m_lblItem->SetFont(fBold);

            m_lblItemPct = new wxStaticText(this, wxID_ANY, m_tr("الملف الحالي: 0%", "Current item: 0%"));
            m_lblItemPct->SetForegroundColour(subCol);
            m_barItem = new ModernProgressBar(this, isDark, isRTL);

            m_lblTotalPct = new wxStaticText(this, wxID_ANY, m_tr("التقدم الإجمالي: 0%  |  السرعة: --  |  المتبقي: --", "Overall: 0%  |  Speed: --  |  ETA: --"));
            m_lblTotalPct->SetForegroundColour(subCol);
            m_barTotal = new ModernProgressBar(this, isDark, isRTL);

            auto* chkRow = new wxBoxSizer(wxHORIZONTAL);
            m_chkShutdown = new wxCheckBox(this, wxID_ANY, "", wxDefaultPosition, wxSize(20, 20));
            auto* lblShutdown = new wxStaticText(this, wxID_ANY,
                m_tr("إيقاف تشغيل الجهاز تلقائياً عند الانتهاء", "Shut down PC automatically when finished"));
            lblShutdown->SetForegroundColour(txtCol);
            lblShutdown->SetCursor(wxCursor(wxCURSOR_HAND));
            lblShutdown->Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent&) {
                if (m_chkShutdown) m_chkShutdown->SetValue(!m_chkShutdown->GetValue());
                });
            chkRow->Add(m_chkShutdown, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
            chkRow->Add(lblShutdown, 0, wxALIGN_CENTER_VERTICAL);

            auto* btnRow = new wxBoxSizer(wxHORIZONTAL);
            m_btnPause = new DialogFlatButton(this, wxID_ANY, m_tr("إيقاف مؤقت", "Pause"), m_grayBtnBg, m_grayBtnFg, wxSize(118, 36));
            m_btnSaveExit = new DialogFlatButton(this, wxID_ANY, m_tr("حفظ والخروج", "Save & Exit"), m_grayBtnBg, m_grayBtnFg, wxSize(124, 36));
            m_btnCancel = new DialogFlatButton(this, wxID_ANY, m_tr("إلغاء", "Cancel"), m_dangerBtnBg, *wxWHITE, wxSize(102, 36));

            if (!allowSaveExit) m_btnSaveExit->Hide();

            btnRow->Add(m_btnPause, 0, wxRIGHT, 8);
            if (allowSaveExit) btnRow->Add(m_btnSaveExit, 0, wxRIGHT, 8);
            btnRow->AddStretchSpacer(1);
            btnRow->Add(m_btnCancel, 0);

            root->Add(m_lblItem, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 18);
            root->Add(m_lblItemPct, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 12);
            root->Add(m_barItem, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);
            root->Add(m_lblTotalPct, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 14);
            root->Add(m_barTotal, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);
            root->Add(chkRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 16);
            root->Add(btnRow, 0, wxEXPAND | wxALL, 18);

            SetSizerAndFit(root);
            if (GetClientSize().GetWidth() < 470) {
                SetClientSize(470, GetClientSize().GetHeight());
            }
            CentreOnParent();

            m_btnPause->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
                m_paused = !m_paused;
                if (m_paused) {
                    m_btnPause->SetButtonLabel(m_tr("استئناف", "Resume"));
                    m_btnPause->SetButtonColors(m_blueBtnBg, *wxWHITE);
                }
                else {
                    m_btnPause->SetButtonLabel(m_tr("إيقاف مؤقت", "Pause"));
                    m_btnPause->SetButtonColors(m_grayBtnBg, m_grayBtnFg);
                }
                if (onPauseToggle) onPauseToggle(m_paused);
                if (onTogglePause) onTogglePause(m_paused);
                });

            m_btnSaveExit->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
                m_btnSaveExit->Disable();
                m_lblItem->SetLabel(m_tr("جاري حفظ نقطة التوقف بأمان...", "Saving checkpoint safely..."));
                if (onSaveAndExit) onSaveAndExit();
                });

            m_btnCancel->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
                if (onCancel) onCancel();
                if (onCancelOp) onCancelOp();
                });

            Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) {
                if (onCancel) onCancel();
                if (onCancelOp) onCancelOp();
                });
        }

        void UpdateProgress(const wxString& currentItem, int itemPct, int totalPct, const wxString& speedAndEta) {
            if (!currentItem.IsEmpty()) m_lblItem->SetLabel(currentItem);
            int clampedItem = std::clamp(itemPct, 0, 100);
            int clampedTotal = std::clamp(totalPct, 0, 100);
            m_barItem->SetValue(clampedItem);
            m_barTotal->SetValue(clampedTotal);
            m_lblItemPct->SetLabel(wxString::Format(m_tr("الملف الحالي: %d%%", "Current item: %d%%"), clampedItem));
            m_lblTotalPct->SetLabel(wxString::Format(m_tr("التقدم الإجمالي: %d%%  |  %s", "Overall: %d%%  |  %s"), clampedTotal, speedAndEta));
        }

        bool IsShutdownChecked() const {
            return m_chkShutdown && m_chkShutdown->GetValue();
        }

        bool ShouldShutdownAfter() const {
            return IsShutdownChecked();
        }

        void EnableSaveAndExit(bool enable) {
            if (m_btnSaveExit) m_btnSaveExit->Show(enable);
            Layout();
        }

    private:
        bool m_isDark = true;
        std::function<wxString(const char*, const char*)> m_tr;
        wxColour m_grayBtnBg;
        wxColour m_grayBtnFg;
        wxColour m_blueBtnBg;
        wxColour m_dangerBtnBg;
        wxStaticText* m_lblItem = nullptr;
        wxStaticText* m_lblItemPct = nullptr;
        ModernProgressBar* m_barItem = nullptr;
        wxStaticText* m_lblTotalPct = nullptr;
        ModernProgressBar* m_barTotal = nullptr;
        wxCheckBox* m_chkShutdown = nullptr;
        DialogFlatButton* m_btnPause = nullptr;
        DialogFlatButton* m_btnSaveExit = nullptr;
        DialogFlatButton* m_btnCancel = nullptr;
        bool m_paused = false;
    };

} // namespace ArkivUI

