# Arkiv — Modern, Ultra-Fast Archive Manager for Windows (v1.4.0)

**Arkiv** is a lightweight, native C++ (wxWidgets) archive manager built for speed, data integrity, and modern Windows 11/10 workflows—powered by **7-Zip-zstd** and hardware-adaptive multi-threading.

---

## Key Features (v1.4.0)

* **Atomic Archive Operations**: Writes archives to a staging `.arkiv.tmp` file and atomically commits upon completion, preventing corrupted archives during sudden power loss or cancellation.
* **100% Post-Compression Integrity Audit**: Automatically verifies archive integrity (`7z t`) before finalizing or touching original source files.
* **Optional Recovery Record (5% Parity Protection)**: Generates `.arkrec` parity recovery records to protect critical archives against partial corruption and bad sectors.
* **Secure Wipe & Memory Hardening**: Overwrites source files with random data and zeros before deletion when Secure Delete is enabled; auto-clears generated passwords from the clipboard after 30 seconds and wipes sensitive buffers from RAM (`SecureZeroMemory`).



* **Multi-Algorithm Checksum & Hash Verifier**: Computes **SHA-256**, **MD5**, and **CRC32** in a single pass for both external files and entries inside archives, with instant hash match verification.
* **Drag-out Extraction & Add to Existing Archive**: Drag selected files or folders directly from Arkiv into Windows Explorer or the Desktop, and add new files/folders directly into existing `.7z`, `.zip`, `.tar`, or `.wim` archives.
* **Interactive Mutual Preview & Smart Size Estimation**: Resizable split-pane archive browser with instant image/code/text preview and smart pre-compression size estimation (including **7Z - Zstd Turbo**).
*



 **Atomic Engine Updater**: Built-in one-click **7-Zip-zstd** stable release checker and atomic updater with UAC elevation support and automatic rollback.
* **Windows 11 Context Menu & Multi-Language UI**: Native Windows 11 sparse shell extension (`Extract Here`, `Extract to folder`, `Compress`), Dark/Light themes, and full RTL/LTR support (Arabic, English, French, Spanish, German, Turkish, Russian, Chinese, and more).

-


--

## Supported Formats

|



 Operation | Formats |
| :--- | :--- |
| **Compress & Create** | `7Z` (Ultra, Fast, Zstd Turbo), `ZIP` (Standard, Ultra, AES-256), `WIM`, `TAR`, `GZIP`, `BZIP2`, `XZ`, `ZSTD` |
|


 **Extract & Browse** | `7Z`, `ZIP`, `RAR`, `ISO`, `TAR`, `GZ`, `XZ`, `BZ2`, `ZST`, `WIM`, `CAB`, `ARJ`, `LZH`, `VHD`, `VHDX`, `DMG`, `IMG`, `UDF`, `SQUASHFS`, and split volumes (`.001`) |

---




## المميزات الرئيسية (الإصدار 1.4.0)

*


 **العمليات الذرّية الآمنة (`Atomic Operations`)**: كتابة الأرشيف في ملف مؤقت واعتماده ذرّياً عند الاكتمال لمنع تلف الملفات عند انقطاع الكهرباء أو الإلغاء المفاجئ.
* **تدقيق السلامة التلقائي 100%**: فحص سلامة الأرشيف تلقائياً بعد الضغط قبل اعتماد الملف النهائي أو المساس بالملفات الأصلية.
*

 **تأمين للاسترجاع (`Recovery Record 5%`)**: إنشاء سجل حماية اختياري لإصلاح الأرشيفات المهمة عند تلف القطاعات.
* **الحذف الآمن وتأمين الذاكرة (`Secure Wipe`)**: الكتابة العشوائية والصفرية فوق الملفات الأصلية قبل حذفها، ومسح كلمات المرور المولّدة تلقائياً من الحافظة بعد 30 ثانية وتصفيرها من الذاكرة.
*

 **فاحص البصمات الرقمية المتعدد (`SHA-256 / MD5 / CRC32`)**: حساب البصمات الثلاث في تمريرة واحدة للملفات الخارجية والملفات داخل الأرشيف مع مطابقة فورية.
* **السحب المباشر للاستخراج والإضافة لأرشيف قائم**: سحب الملفات والمجلدات من المعاينة وإفلاتها مباشرةً في مستكشف ويندوز، وإضافة ملفات جديدة لأرشيف قائم بضغطة زر.
*

 **تحديث ذرّي لمحرك `7-Zip-zstd`**: فحص وتحديث المحرك إلى آخر إصدار مستقر بضغطة زر مع استرجاع تلقائي آمن عند الفشل.
