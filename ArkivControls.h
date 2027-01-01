#pragma once
#include <wx/wx.h>
#include <wx/dcbuffer.h>
#include <wx/dcmemory.h>
#include <wx/graphics.h>
#include <wx/odcombo.h>
#include <wx/settings.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

static wxBitmap CreateFlatIcon(const wxString& name, int size = 17,
    const wxColour& moonCutout = wxColour(72, 76, 84),
    const wxColour& ink = *wxWHITE) {
    wxBitmap blank(size, size, 32);
    wxImage blankImg = blank.ConvertToImage();
    blankImg.InitAlpha();
    std::memset(blankImg.GetAlpha(), 0, size * size);
    std::memset(blankImg.GetData(), 0, size * size * 3);
    wxBitmap bmp(blankImg);
    bmp.UseAlpha();

    wxMemoryDC dc(bmp);
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (gc) {
        gc->SetAntialiasMode(wxANTIALIAS_DEFAULT);
        const wxBrush inkBrush(ink);
        wxGraphicsPenInfo penInfo(ink);
        penInfo.Width(1.8f).Cap(wxCAP_ROUND).Join(wxJOIN_ROUND);
        gc->SetPen(gc->CreatePen(penInfo));
        gc->SetBrush(*wxTRANSPARENT_BRUSH);
        const double s = size;

        if (name == "extract") {
            gc->SetPen(*wxTRANSPARENT_PEN);
            gc->SetBrush(inkBrush);
            gc->DrawRectangle(s * 0.41, s * 0.14, s * 0.18, s * 0.36);
            wxGraphicsPath arrow = gc->CreatePath();
            arrow.MoveToPoint(s * 0.24, s * 0.48);
            arrow.AddLineToPoint(s * 0.76, s * 0.48);
            arrow.AddLineToPoint(s * 0.50, s * 0.74);
            arrow.CloseSubpath();
            gc->FillPath(arrow);
            gc->DrawRoundedRectangle(s * 0.16, s * 0.80, s * 0.68, s * 0.11, 1.5);
        }
        else if (name == "compress") {
            gc->SetBrush(inkBrush);
            gc->SetPen(*wxTRANSPARENT_PEN);
            gc->DrawRoundedRectangle(s * 0.12, s * 0.26, s * 0.76, s * 0.56, 2.0);
            gc->DrawRoundedRectangle(s * 0.12, s * 0.16, s * 0.36, s * 0.16, 1.5);
            gc->SetBrush(wxBrush(wxColour(22, 92, 178)));
            for (int row = 0; row < 5; ++row) {
                double y = s * (0.28 + row * 0.10);
                double x = (row % 2 == 0) ? s * 0.44 : s * 0.50;
                gc->DrawRectangle(x, y, s * 0.06, s * 0.055);
            }
        }
        else if (name == "settings") {
            const double cx = s * 0.50;
            const double cy = s * 0.50;
            gc->SetPen(*wxTRANSPARENT_PEN);
            gc->SetBrush(inkBrush);
            for (int i = 0; i < 8; ++i) {
                double a = i * 3.14159265 / 4.0;
                gc->PushState();
                gc->Translate(cx, cy);
                gc->Rotate(a);
                gc->DrawRoundedRectangle(-s * 0.085, -s * 0.43, s * 0.17, s * 0.19, 1.2);
                gc->PopState();
            }
            gc->DrawEllipse(s * 0.21, s * 0.21, s * 0.58, s * 0.58);
            gc->SetBrush(wxBrush(moonCutout));
            gc->DrawEllipse(s * 0.36, s * 0.36, s * 0.28, s * 0.28);
        }
        else if (name == "folder") {
            gc->SetPen(*wxTRANSPARENT_PEN);
            gc->SetBrush(inkBrush);
            gc->DrawRoundedRectangle(s * 0.12, s * 0.30, s * 0.76, s * 0.50, 2.0);
            gc->DrawRoundedRectangle(s * 0.12, s * 0.21, s * 0.36, s * 0.15, 1.5);
        }
        else if (name == "check") {
            gc->StrokeLine(s * 0.20, s * 0.54, s * 0.43, s * 0.75);
            gc->StrokeLine(s * 0.43, s * 0.75, s * 0.80, s * 0.27);
        }
        else if (name == "moon") {
            gc->SetBrush(inkBrush);
            gc->SetPen(*wxTRANSPARENT_PEN);
            gc->DrawEllipse(s * 0.22, s * 0.16, s * 0.64, s * 0.68);
            gc->SetBrush(wxBrush(moonCutout));
            gc->DrawEllipse(s * 0.14, s * 0.08, s * 0.54, s * 0.56);
        }
        else if (name == "sun") {
            gc->DrawEllipse(s * 0.32, s * 0.32, s * 0.36, s * 0.36);
            for (int i = 0; i < 8; ++i) {
                double a = i * 3.14159265 / 4.0;
                gc->StrokeLine(s * 0.5 + std::cos(a) * s * 0.28, s * 0.5 + std::sin(a) * s * 0.28,
                    s * 0.5 + std::cos(a) * s * 0.43, s * 0.5 + std::sin(a) * s * 0.43);
            }
        }
        else if (name == "shield") {
            wxGraphicsPath p = gc->CreatePath();
            p.MoveToPoint(s * 0.5, s * 0.14);
            p.AddLineToPoint(s * 0.82, s * 0.26);
            p.AddLineToPoint(s * 0.82, s * 0.54);
            p.AddQuadCurveToPoint(s * 0.82, s * 0.78, s * 0.5, s * 0.88);
            p.AddQuadCurveToPoint(s * 0.18, s * 0.78, s * 0.18, s * 0.54);
            p.AddLineToPoint(s * 0.18, s * 0.26);
            p.CloseSubpath();
            gc->SetBrush(inkBrush);
            gc->FillPath(p);
            wxGraphicsPenInfo sPen(moonCutout);
            sPen.Width(1.8f).Cap(wxCAP_ROUND);
            gc->SetPen(gc->CreatePen(sPen));
            gc->StrokeLine(s * 0.35, s * 0.52, s * 0.46, s * 0.63);
            gc->StrokeLine(s * 0.46, s * 0.63, s * 0.66, s * 0.39);
        }
        else if (name == "key") {
            wxGraphicsPenInfo kPen(ink);
            kPen.Width(1.8f).Cap(wxCAP_ROUND);
            gc->SetPen(gc->CreatePen(kPen));
            gc->SetBrush(*wxTRANSPARENT_BRUSH);
            gc->DrawEllipse(s * 0.14, s * 0.30, s * 0.34, s * 0.34);
            gc->StrokeLine(s * 0.48, s * 0.47, s * 0.86, s * 0.47);
            gc->StrokeLine(s * 0.70, s * 0.47, s * 0.70, s * 0.66);
            gc->StrokeLine(s * 0.84, s * 0.47, s * 0.84, s * 0.62);
        }
        else if (name == "link") {
            wxGraphicsPath p = gc->CreatePath();
            p.MoveToPoint(s * 0.24, s * 0.14);
            p.AddLineToPoint(s * 0.60, s * 0.14);
            p.AddLineToPoint(s * 0.76, s * 0.30);
            p.AddLineToPoint(s * 0.76, s * 0.86);
            p.AddLineToPoint(s * 0.24, s * 0.86);
            p.CloseSubpath();
            gc->StrokePath(p);
            gc->StrokeLine(s * 0.60, s * 0.14, s * 0.60, s * 0.30);
            gc->StrokeLine(s * 0.60, s * 0.30, s * 0.76, s * 0.30);
        }
    }
    dc.SelectObject(wxNullBitmap);
    return bmp;
}

class FlatButton : public wxPanel {
public:
    FlatButton(wxWindow* parent, wxWindowID id, const wxString& label, const wxBitmap& icon,
        const wxColour& bg, const wxColour& textCol, const wxSize& size)
        : wxPanel(parent, id, wxDefaultPosition, size, wxBORDER_NONE), m_bg(bg), m_textCol(textCol), m_label(label), m_icon(icon) {
        SetLayoutDirection(wxLayout_LeftToRight);
        SetBackgroundColour(bg);
        SetMinSize(size);
        SetBackgroundStyle(wxBG_STYLE_PAINT);

        Bind(wxEVT_PAINT, [this](wxPaintEvent& e) { OnPaint(e); });
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) { OnMouseDown(e); });
        Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& e) { OnMouseUp(e); });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& e) { OnMouseLeave(e); });
        Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent& e) { OnMouseEnter(e); });
    }

    void SetLabel(const wxString& label) { m_label = label; Refresh(); }
    void SetBitmap(const wxBitmap& bmp) { m_icon = bmp; Refresh(); }
    bool SetForegroundColour(const wxColour& col) override {
        m_textCol = col;
        bool res = wxPanel::SetForegroundColour(col);
        Refresh();
        return res;
    }
    wxColour GetForegroundColour() const { return m_textCol; }

    bool SetBackgroundColour(const wxColour& col) override {
        m_bg = col;
        bool res = wxPanel::SetBackgroundColour(col);
        Refresh();
        return res;
    }

    wxColour GetBackgroundColour() const { return m_bg; }
    void SetTopTabStyle(bool v) { m_isTopTab = v; Refresh(); }

private:
    wxColour m_bg;
    wxColour m_textCol;
    wxString m_label;
    wxBitmap m_icon;
    bool m_hover = false;
    bool m_pressed = false;
    bool m_isTopTab = false;

    void OnPaint(wxPaintEvent&) {
        wxAutoBufferedPaintDC dc(this);
        wxSize sz = GetClientSize();
        const bool isActive = (m_bg.Red() > 30 || m_bg.Green() > 95);

        if (m_isTopTab) {
            std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
            if (gc) {
                gc->SetAntialiasMode(wxANTIALIAS_DEFAULT);

                // مطابقة خلفية الشريط العلوي تماماً بناءً على إحداثيات الزر داخل m_topBar
                double parentW = GetParent() ? (double)GetParent()->GetClientSize().GetWidth() : 800.0;
                double offsetX = (double)GetPosition().x;
                wxGraphicsGradientStops barStops(wxColour(24, 78, 196), wxColour(37, 99, 235));
                wxGraphicsBrush barBg = gc->CreateLinearGradientBrush(-offsetX, 0.0, parentW - offsetX, 0.0, barStops);
                gc->SetBrush(barBg);
                gc->SetPen(*wxTRANSPARENT_PEN);
                gc->DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());

                const double rad = 10.0;

                if (isActive) {
                    // خلفية زجاجية ناعمة للتبويب النشط مع إطار واحد رفيع وعالي التباين
                    gc->SetBrush(wxBrush(wxColour(255, 255, 255, 44)));
                    gc->SetPen(wxPen(wxColour(191, 219, 254, 150), 1.0));
                    gc->DrawRoundedRectangle(1.0, 1.0, sz.GetWidth() - 2.0, sz.GetHeight() - 2.0, rad);

                    // مؤشر أبيض متوهج في أسفل التبويب النشط (50% من العرض في المنتصف)
                    const double pillW = sz.GetWidth() * 0.46;
                    const double pillX = (sz.GetWidth() - pillW) / 2.0;
                    gc->SetBrush(wxBrush(wxColour(255, 255, 255, 240)));
                    gc->SetPen(*wxTRANSPARENT_PEN);
                    gc->DrawRoundedRectangle(pillX, sz.GetHeight() - 4.0, pillW, 2.8, 1.4);
                }
                else if (m_hover) {
                    // تأثير تمرير الفأرة (Hover) خفيف بدون حدود ثقيلة
                    gc->SetBrush(wxBrush(wxColour(255, 255, 255, m_pressed ? 32 : 20)));
                    gc->SetPen(*wxTRANSPARENT_PEN);
                    gc->DrawRoundedRectangle(1.0, 1.0, sz.GetWidth() - 2.0, sz.GetHeight() - 2.0, rad);
                }
            }
        }
        else {
            wxColour parentBg = GetParent() ? GetParent()->GetBackgroundColour() : m_bg;
            dc.SetBackground(wxBrush(parentBg));
            dc.Clear();

            const bool isLightParent = parentBg.GetLuminance() > 0.5;
            const bool isLightBtn = m_bg.GetLuminance() > 0.5;
            const wxColour baseBorder = isLightParent ? wxColour(0, 0, 0, 45) : wxColour(255, 255, 255, 28);

            std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
            if (gc) {
                gc->SetAntialiasMode(wxANTIALIAS_DEFAULT);
                gc->SetBrush(wxBrush(m_bg));
                gc->SetPen(wxPen(baseBorder, 1));
                gc->DrawRoundedRectangle(0.5, 0.5, sz.GetWidth() - 1.0, sz.GetHeight() - 1.0, 8.0);

                if (m_hover && !m_pressed) {
                    wxColour hoverFill = isLightBtn ? wxColour(0, 0, 0, 14) : wxColour(255, 255, 255, 22);
                    wxColour hoverBorder = isLightParent ? wxColour(0, 0, 0, 70) : wxColour(255, 255, 255, 45);
                    gc->SetBrush(wxBrush(hoverFill));
                    gc->SetPen(wxPen(hoverBorder, 1));
                    gc->DrawRoundedRectangle(0.5, 0.5, sz.GetWidth() - 1.0, sz.GetHeight() - 1.0, 8.0);
                }
                if (m_pressed) {
                    gc->SetBrush(wxBrush(wxColour(0, 0, 0, 35)));
                    gc->SetPen(wxPen(wxColour(0, 0, 0, 65), 1));
                    gc->DrawRoundedRectangle(0.5, 0.5, sz.GetWidth() - 1.0, sz.GetHeight() - 1.0, 8.0);
                }
            }
        }

        int iconW = m_icon.IsOk() ? m_icon.GetWidth() : 0;
        int spacing = (iconW > 0 && !m_label.IsEmpty()) ? 8 : 0;

        dc.SetFont(GetFont());
        wxSize textSz = dc.GetTextExtent(m_label);

        int totalW = iconW + spacing + textSz.GetWidth();
        int startX = (sz.GetWidth() - totalW) / 2;
        int startY = (sz.GetHeight() - std::max(iconW, textSz.GetHeight())) / 2;

        if (m_icon.IsOk()) {
            dc.DrawBitmap(m_icon, startX, startY + (std::max(iconW, textSz.GetHeight()) - iconW) / 2, true);
        }

        // تباين عالٍ للنص في الشريط العلوي (أبيض ناصع للنشط، وأبيض واضح 88% لغير النشط)
        if (m_isTopTab) {
            dc.SetTextForeground(isActive ? *wxWHITE : wxColour(235, 244, 255));
        }
        else {
            dc.SetTextForeground(m_textCol);
        }
        dc.DrawText(m_label, startX + iconW + spacing, startY + (std::max(iconW, textSz.GetHeight()) - textSz.GetHeight()) / 2);
    }


    void OnMouseDown(wxMouseEvent&) { m_pressed = true; Refresh(); }
    void OnMouseUp(wxMouseEvent& e) {
        m_pressed = false;
        Refresh();
        if (GetClientRect().Contains(e.GetPosition())) {
            wxCommandEvent evt(wxEVT_BUTTON, GetId());
            evt.SetEventObject(this);
            ProcessWindowEvent(evt);
        }
    }

    void OnMouseLeave(wxMouseEvent&) { m_hover = false; m_pressed = false; Refresh(); }
    void OnMouseEnter(wxMouseEvent&) { m_hover = true; Refresh(); }
};

class CenteredComboBox : public wxOwnerDrawnComboBox {
public:
    using wxOwnerDrawnComboBox::wxOwnerDrawnComboBox;

protected:
    void OnDrawItem(wxDC& dc, const wxRect& rect, int item, int flags) const override {
        if (item == wxNOT_FOUND) return;

        const bool isControl = (flags & wxODCB_PAINTING_CONTROL) != 0;
        const bool isSelected = !isControl && ((flags & wxODCB_PAINTING_SELECTED) != 0);

        wxColour bg = isSelected
            ? wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT)
            : GetBackgroundColour();

        wxColour fg = isSelected
            ? wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHTTEXT)
            : GetForegroundColour();

        dc.SetBrush(wxBrush(bg));
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(rect);

        dc.SetFont(GetFont());
        dc.SetTextForeground(fg);
        dc.DrawLabel(GetString(item), rect, wxALIGN_CENTER);
    }



    void OnDrawBackground(wxDC& dc, const wxRect& rect, int item, int flags) const override {
        (void)item;
        const bool isControl = (flags & wxODCB_PAINTING_CONTROL) != 0;
        const bool isSelected = !isControl && ((flags & wxODCB_PAINTING_SELECTED) != 0);

        wxColour bg = isSelected
            ? wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT)
            : GetBackgroundColour();

        dc.SetBrush(wxBrush(bg));
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(rect);
    }

    wxCoord OnMeasureItem(size_t) const override {
        return 30;
    }
};


