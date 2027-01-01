#pragma once
#include <wx/wx.h>
#include <wx/graphics.h>
#include "ArkivTheme.h"
#include "ArkivControls.h"
namespace arkiv {
struct MultiNameLoc { wxString title, prompt, ok, cancel; bool isRtl; };
inline MultiNameLoc GetMultiNameLoc(int langIdx) {
    static const wchar_t* kTitle[] = { L"\u062A\u0633\u0645\u064A\u0629 \u0645\u0644\u0641 \u0627\u0644\u0623\u0631\u0634\u064A\u0641", L"Name the Archive", L"Nommer l'archive", L"Nombrar el archivo", L"Archiv benennen", L"Ar\u015Fivi adland\u0131r", L"\u041D\u0430\u0437\u0432\u0430\u0442\u044C \u0430\u0440\u0445\u0438\u0432", L"\u547D\u540D\u538B\u7F29\u5305", L"Nomear o arquivo", L"Dai un nome all'archivio", L"\u30A2\u30FC\u30AB\u30A4\u30D6\u306B\u540D\u524D\u3092\u4ED8\u3051\u308B", L"\uC544\uCE74\uC774\uBE0C \uC774\uB984 \uC9C0\uC815", L"\u0906\u0930\u094D\u0915\u093E\u0907\u0935 \u0915\u093E \u0928\u093E\u092E \u0926\u0947\u0902", L"Beri Nama Arsip" };
    static const wchar_t* kPrompt[] = { L"\u0644\u0642\u062F \u062D\u062F\u062F\u062A \u0639\u062F\u0629 \u0639\u0646\u0627\u0635\u0631 \u0644\u0636\u063A\u0637\u0647\u0627 \u0645\u0639\u0627\u064B. \u0623\u062F\u062E\u0644 \u0627\u0633\u0645\u0627\u064B \u0644\u0645\u0644\u0641 \u0627\u0644\u0623\u0631\u0634\u064A\u0641:", L"Multiple items selected. Enter a name for the archive:", L"Plusieurs \u00E9l\u00E9ments s\u00E9lectionn\u00E9s. Entrez un nom pour l'archive :", L"Varios elementos seleccionados. Ingrese un nombre para el archivo:", L"Mehrere Elemente ausgew\u00E4hlt. Geben Sie einen Namen f\u00FCr das Archiv ein:", L"Birden fazla \u00F6\u011Fe se\u00E7ildi. Ar\u015Fiv i\u00E7in bir ad girin:", L"\u0412\u044B\u0431\u0440\u0430\u043D\u043E \u043D\u0435\u0441\u043A\u043E\u043B\u044C\u043A\u043E \u044D\u043B\u0435\u043C\u0435\u043D\u0442\u043E\u0432. \u0412\u0432\u0435\u0434\u0438\u0442\u0435 \u0438\u043C\u044F \u0430\u0440\u0445\u0438\u0432\u0430:", L"\u5DF2\u9009\u62E9\u591A\u4E2A\u9879\u76EE\u3002\u8BF7\u8F93\u5165\u538B\u7F29\u5305\u540D\u79F0\uFF1A", L"V\u00E1rios itens selecionados. Digite um nome para o arquivo:", L"Pi\u00F9 elementi selezionati. Inserisci un nome per l'archivio:", L"\u8907\u6570\u306E\u9805\u76EE\u304C\u9078\u629E\u3055\u308C\u3066\u3044\u307E\u3059\u3002\u30A2\u30FC\u30AB\u30A4\u30D6\u540D\u3092\u5165\u529B\u3057\u3066\u304F\u3060\u3055\u3044:", L"\uC5EC\uB7EC \uD56D\uBAA9\uC774 \uC120\uD0DD\uB418\uC5C8\uC2B5\uB2C8\uB2E4. \uC544\uCE74\uC774\uBE0C \uC774\uB984\uC744 \uC785\uB825\uD558\uC138\uC694:", L"\u0915\u0908 \u0906\u0907\u091F\u092E \u091A\u0941\u0928\u0947 \u0917\u090F \u0939\u0948\u0902\u0964 \u0906\u0930\u094D\u0915\u093E\u0907\u0935 \u0915\u0947 \u0932\u093F\u090F \u090F\u0915 \u0928\u093E\u092E \u0926\u0930\u094D\u091C \u0915\u0930\u0947\u0902:", L"Beberapa item dipilih. Masukkan nama untuk arsip:" };
    static const wchar_t* kOk[] = { L"\u0645\u0648\u0627\u0641\u0642", L"OK", L"OK", L"Aceptar", L"OK", L"Tamam", L"\u041E\u041A", L"\u786E\u5B9A", L"OK", L"OK", L"OK", L"\uD655\uC778", L"\u0920\u0940\u0915 \u0939\u0948", L"OK" };
    static const wchar_t* kCancel[] = { L"\u0625\u0644\u063A\u0627\u0621", L"Cancel", L"Annuler", L"Cancelar", L"Abbrechen", L"\u0130ptal", L"\u041E\u0442\u043C\u0435\u043D\u0430", L"\u53D6\u6D88", L"Cancelar", L"Annulla", L"\u30AD\u30E3\u30F3\u30BB\u30EB", L"\uCDE8\uC18C", L"\u0930\u0926\u094D\u0926 \u0915\u0930\u0947\u0902", L"Batal" };
    const int idx = (langIdx >= 0 && langIdx < 14) ? langIdx : 1;
    return { wxString(kTitle[idx]), wxString(kPrompt[idx]), wxString(kOk[idx]), wxString(kCancel[idx]), idx == 0 };
}
inline int ShowArkivMsgBox(wxWindow* parent, const ThemePalette& pal, bool isDark, bool isRtl, const wxString& message, const wxString& caption, long style, const wxIcon& icon = wxNullIcon) {
    wxDialog dlg(parent, wxID_ANY, caption, wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE);
    dlg.SetLayoutDirection(wxLayout_LeftToRight); ApplyWindowTheme(&dlg, pal.bgDark, isDark, icon);
    wxPanel* panel = new wxPanel(&dlg); panel->SetLayoutDirection(wxLayout_LeftToRight); panel->SetBackgroundColour(pal.bgDark);
    wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL); wxBoxSizer* contentRow = new wxBoxSizer(wxHORIZONTAL);
    wxColour badgeCol = pal.btnBlue; wxString badgeTxt = "i";
    if (style & wxICON_ERROR) { badgeCol = wxColour(211, 47, 47); badgeTxt = "!"; }
    else if (style & wxICON_WARNING) { badgeCol = wxColour(230, 138, 0); badgeTxt = "!"; }
    else if (style & wxICON_QUESTION) { badgeCol = wxColour(24, 118, 224); badgeTxt = "?"; }
    wxStaticText* lbl = new wxStaticText(panel, wxID_ANY, message, wxDefaultPosition, wxDefaultSize, isRtl ? wxALIGN_RIGHT : wxALIGN_LEFT);
    lbl->SetLayoutDirection(isRtl ? wxLayout_RightToLeft : wxLayout_LeftToRight);
    lbl->SetForegroundColour(pal.textWhite); wxFont msgFont = parent ? parent->GetFont() : dlg.GetFont(); msgFont.SetPointSize(10); lbl->SetFont(msgFont); lbl->Wrap(430);
    wxSizerItem* badgeSlot = nullptr;
    if (isRtl) { contentRow->Add(lbl, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14); badgeSlot = contentRow->Add(36, 36, 0, wxALIGN_TOP); }
    else { badgeSlot = contentRow->Add(36, 36, 0, wxALIGN_TOP | wxRIGHT, 14); contentRow->Add(lbl, 1, wxALIGN_CENTER_VERTICAL); }
    panel->Bind(wxEVT_PAINT, [panel, badgeSlot, badgeCol, badgeTxt, msgFont](wxPaintEvent&) {
        wxPaintDC dc(panel); wxRect r = badgeSlot->GetRect();
        if (wxGraphicsContext* gc = wxGraphicsContext::Create(dc)) {
            gc->SetAntialiasMode(wxANTIALIAS_DEFAULT); gc->SetBrush(wxBrush(badgeCol)); gc->SetPen(*wxTRANSPARENT_PEN);
            gc->DrawEllipse(r.GetX() + 2.0, r.GetY() + 2.0, 32.0, 32.0);
            wxFont bf = msgFont; bf.SetPointSize(14); bf.SetWeight(wxFONTWEIGHT_BOLD); gc->SetFont(bf, *wxWHITE);
            double tw = 0, th = 0; gc->GetTextExtent(badgeTxt, &tw, &th);
            gc->DrawText(badgeTxt, r.GetX() + (36.0 - tw) / 2.0, r.GetY() + (36.0 - th) / 2.0); delete gc;
        }
        });
    wxBoxSizer* btnRow = new wxBoxSizer(wxHORIZONTAL); const bool isYesNo = (style & wxYES_NO) != 0;
    wxFont btnFont = msgFont; btnFont.SetWeight(wxFONTWEIGHT_BOLD);
    if (isYesNo) {
        FlatButton* btnYes = new FlatButton(panel, wxID_YES, isRtl ? wxString(L"\u0646\u0639\u0645") : wxString("Yes"), wxNullBitmap, (style & wxICON_WARNING) ? wxColour(211, 47, 47) : pal.btnBlue, *wxWHITE, wxSize(115, 34));
        FlatButton* btnNo = new FlatButton(panel, wxID_NO, isRtl ? wxString(L"\u0644\u0627") : wxString("No"), wxNullBitmap, pal.btnGray, pal.textWhite, wxSize(115, 34));
        btnYes->SetFont(btnFont); btnNo->SetFont(btnFont);
        btnYes->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_YES); });
        btnNo->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_NO); });
        if (isRtl) { btnRow->Add(btnNo, 0, wxRIGHT, 10); btnRow->Add(btnYes, 0); }
        else { btnRow->Add(btnYes, 0, wxRIGHT, 10); btnRow->Add(btnNo, 0); }
    }
    else {
        FlatButton* btnOk = new FlatButton(panel, wxID_OK, isRtl ? wxString(L"\u062D\u0633\u0646\u0627\u064B") : wxString("OK"), wxNullBitmap, pal.btnBlue, *wxWHITE, wxSize(120, 34));
        btnOk->SetFont(btnFont); btnOk->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_OK); }); btnRow->Add(btnOk, 0);
    }
    mainSizer->Add(contentRow, 1, wxEXPAND | wxALL, 20); mainSizer->Add(btnRow, 0, wxALIGN_CENTER_HORIZONTAL | wxLEFT | wxRIGHT | wxBOTTOM, 18);
    panel->SetSizer(mainSizer); wxBoxSizer* ds = new wxBoxSizer(wxVERTICAL); ds->Add(panel, 1, wxEXPAND); dlg.SetSizerAndFit(ds); dlg.CentreOnParent();
    int res = dlg.ShowModal(); return isYesNo ? ((res == wxYES) ? wxYES : wxNO) : wxOK;
}
inline wxString PromptMultiArchiveName(wxWindow* parent, const ThemePalette& pal, bool isDark, int langIdx, const wxString& defaultName, const wxString& ext, const wxIcon& icon = wxNullIcon) {
    const auto loc = GetMultiNameLoc(langIdx);
    wxDialog dlg(parent, wxID_ANY, loc.title, wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE);
    dlg.SetLayoutDirection(wxLayout_LeftToRight); ApplyWindowTheme(&dlg, pal.bgDark, isDark, icon);
    wxPanel* panel = new wxPanel(&dlg); panel->SetLayoutDirection(wxLayout_LeftToRight); panel->SetBackgroundColour(pal.bgDark);
    wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
    wxStaticText* lbl = new wxStaticText(panel, wxID_ANY, loc.prompt, wxDefaultPosition, wxDefaultSize, loc.isRtl ? wxALIGN_RIGHT : wxALIGN_LEFT);
    lbl->SetForegroundColour(pal.textWhite); wxFont f = dlg.GetFont(); f.SetPointSize(10); lbl->SetFont(f); lbl->Wrap(400);
    wxTextCtrl* txt = new wxTextCtrl(panel, wxID_ANY, defaultName, wxDefaultPosition, wxSize(400, 32), wxTE_PROCESS_ENTER);
    txt->SetBackgroundColour(pal.inputDark); txt->SetForegroundColour(pal.inputText); txt->SetFont(f); txt->SelectAll();


    wxBoxSizer* btnRow = new wxBoxSizer(wxHORIZONTAL); wxFont bf = f; bf.SetWeight(wxFONTWEIGHT_BOLD);
    FlatButton* btnOk = new FlatButton(panel, wxID_OK, loc.ok, wxNullBitmap, pal.btnBlue, *wxWHITE, wxSize(110, 34));
    FlatButton* btnCancel = new FlatButton(panel, wxID_CANCEL, loc.cancel, wxNullBitmap, pal.btnGray, pal.textWhite, wxSize(110, 34));
    btnOk->SetFont(bf); btnCancel->SetFont(bf);


    btnOk->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_OK); });
    btnCancel->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_CANCEL); });


    txt->Bind(wxEVT_TEXT_ENTER, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_OK); });
    if (loc.isRtl) { btnRow->Add(btnCancel, 0, wxRIGHT, 10); btnRow->Add(btnOk, 0); } else { btnRow->Add(btnOk, 0, wxRIGHT, 10); btnRow->Add(btnCancel, 0); }


    sizer->Add(lbl, 0, wxEXPAND | wxALL, 18); sizer->Add(txt, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 18); sizer->Add(btnRow, 0, wxALIGN_CENTER_HORIZONTAL | wxLEFT | wxRIGHT | wxBOTTOM, 18);

    panel->SetSizer(sizer); wxBoxSizer* ds = new wxBoxSizer(wxVERTICAL); ds->Add(panel, 1, wxEXPAND); dlg.SetSizerAndFit(ds); dlg.CentreOnParent(); txt->SetFocus();

    if (dlg.ShowModal() != wxID_OK) return wxEmptyString;

    wxString name = txt->GetValue().Trim(true).Trim(false); if (name.IsEmpty()) name = defaultName;

    if (!ext.IsEmpty() && !name.Lower().EndsWith("." + ext.Lower())) name += "." + ext;

    return name;

}

}
