<div align="center" dir="rtl">
  <img src="Assets/linux/hicolor/256x256/apps/arkiv.png" alt="شعار Arkiv" width="110" height="110" />
  <h1>برنامج Arkiv</h1>
  <p><strong>مدير أرشيفات فائق السرعة ومتعدد المنصات بلغة C++17 الأصلية مع كتابة ذرّية ودرع حماية متعدد الطبقات</strong></p>
  <p><kbd>الإصدار v1.8.0</kbd> &nbsp; <kbd>C++17</kbd> &nbsp; <kbd>Windows · Linux · macOS</kbd> &nbsp; <kbd>14 لغة · دعم عربي RTL</kbd> &nbsp; <kbd>بدون إعلانات</kbd></p>
  <p>
    <a href="https://github.com/MO-AF010/Arkiv/actions/workflows/ci.yml"><img src="https://github.com/MO-AF010/Arkiv/actions/workflows/ci.yml/badge.svg" alt="Arkiv CI" /></a>
    <a href="https://github.com/MO-AF010/Arkiv/releases/latest"><kbd>أحدث إصدار: v1.8.0</kbd></a>
    <a href="https://mo-af010.github.io/Arkiv/"><kbd>الموقع الرسمي</kbd></a>
  </p>
  <p>
    <a href="https://github.com/MO-AF010/Arkiv/releases/latest"><strong>تحميل أحدث مثبّت</strong></a> &bull;
    <a href="https://mo-af010.github.io/Arkiv/">الموقع الرسمي</a> &bull;
    <a href="#البنية-المعيارية-للكود">البنية المعيارية</a> &bull;
    <a href="#البناء-من-المصدر">البناء من المصدر</a> &bull;
    <a href="CONTRIBUTING.md">دليل المساهمة</a> &bull;
    <a href="README.md">English</a>
  </p>
</div>

<div dir="rtl">

---






## لماذا Arkiv؟

تم هندسة **Arkiv** بلغة **C++17** الأصلية ومكتبة **wxWidgets**، ويعمل بمحرك **7-Zip-zstd**. على عكس البرامج الثقيلة أو المدعومة بالإعلانات، يوفر Arkiv استهلاكاً شبه معدوم للذاكرة في الخلفية، وعمليات كتابة ذرّية محمية ضد التلف، ودفاعات مدمجة ضد هجمات الأرشيفات الحديثة.

### جدول المقارنة








| الميزة | Arkiv | WinRAR | 7-Zip |
| :--- | :---: | :---: | :---: |
| **الترخيص والإعلانات** | **مجاني 100%، بدون إعلانات** | مدفوع / نوافذ تذكير | مجاني |
| **واجهة رسومية متعددة المنصات** | **Windows, Linux, macOS** | ويندوز فقط | ويندوز / سطر أوامر |
| **اللغات والاتجاه RTL** | **14 لغة (دعم عربي RTL أصيل)** | متعدد | متعدد |





| **الكتابة الذرّية الآمنة ضد الأعطال** | **نعم (مرحلة `.arkiv.tmp`)** | لا | لا |
| **فحص السلامة التلقائي 100%** | **نعم (تلقائي بعد الكتابة)** | يدوي | يدوي |
| **الترميم الذكي للأرشيف** | **نعم (سجلات `.arkrec` + الإنقاذ)** | جزئي | لا |
| **درع الحماية أثناء الاستخراج** | **MotW + Zip-Slip + Zip-Bomb** | جزئي 


| لا |
| **ضغط Zstd فائق السرعة** | **مدمج أصلياً (`-t7z` / `-tzip` / `.zst`)** | لا | نسخ معدّلة فقط |
| **المسح الآمن وتصفير الذاكرة** | **نعم (`SecureZeroMemory`)** | جزئي | لا |



| **فاحص البصمات المتعدد** | **SHA-256 + MD5 + CRC32** | لا | جزئي |

---




## البنية المعيارية للكود




يتبع Arkiv تصميماً معيارياً يفصل المسؤوليات بوضوح ليتمكن المطورون من تطوير الواجهة أو الحماية أو تكامل النظام بأمان دون أي تعارض:

- **main.cpp** — نقطة انطلاق البرنامج، والوعي بدقة ا

لشاشة، وتوجيه معاملات التشغيل
- **Arkiv.h / Arkiv.cpp** — مساحة العمل الرئيسية ذات التبويبات (استخراج، ضغط، معاينة، بصمة، إعدادات)


- **ArkivTheme.h** — لوحات الألوان الداكنة والفاتحة، وتنسيق النوافذ، وجداول الترجمة لـ 14 لغة
- **ArkivControls.h** — أزرار `FlatButton` المخصصة، والأيقونات المتجهة، وعناصر التحكم الرسومية


- **ArkivDialogs.h** — نوافذ التنبيه المخصصة الداعمة لـ RTL ونوافذ تسمية الأرشيف المتعدد
- **ArkivQuickJob.h** — نافذة تقدم خفيفة في الخلفية لمهام قائمة سياق مستكشف الملفات


- **ArkivGuard.h** — درع الحماية الأمني (نقل وسم `MotW`، والحماية من `Zip-Slip` و`Zip-Bomb`)
- **AdaptiveEngine.h / ZstdEngine.h / EngineUpdater.h** — محركات الضغط الذكية والمحدّث الذرّي


- **ArkivShell.cpp** — مكتبة امتداد قائمة سياق مستكشف ويندوز 11 (`IExplorerCommand`)



## البناء من المصدر



```powershell
cmake --preset x64-release


cmake --build --preset x64-release
```



لبناء مثبّت ويندوز الكامل (`ArkivSetup-1.8.0.exe`):



```powershell


powershell -ExecutionPolicy Bypass -File .\Build-Installer.ps1
```



## المساهمة والأمان



- اقرأ [CONTRIBUTING.md](CONTRIBUTING.md) للاطلاع على إرشادات إرسال طلبات الدمج.


- راجع [SECURITY.md](SECURITY.md) للاطلاع على سياسة الأمان والإبلاغ عن الثغرات.
- م
رخّص بموجب [LICENSE](LICENSE) | إشعارات الطرف الثالث في [ATTRIBUTION.md](ATTRIBUTION.md).


</div>
