# مرجع Main + SIM — 20 أكتوبر 2026

> **Direct-only supersedes this acquisition design.** Historical topology and bench evidence only. Do not use retired wiring, module addresses, BOM or flash instructions for the Direct-only candidate. Use the [current Direct-16 guide](../../current/DIRECT-16-DS18B20.md).

**Current drawing correction — 1 December 2026:** LS1 is cancelled and excluded. Main HW-519 R4 VCC supply intent is MC1 ESP32-S3 3V3, not the 5V rail. Verify exact R4 voltage tolerance, UART direction/levels and GND topology before connecting. This is not energising approval. Main baseline is pilot.11 / Nano bench.2; physical acceptance remains open.

> Documentation review: 2026-10-28. Retained specification/policy; requirements are not proof of implementation. [Current implementation guide](<../../current/HARDWARE-AND-FIRMWARE.md>) describes the reviewed source baseline; [Project state](<../../../PROJECT_STATE.md>) controls current status. [Original pre-audit document](<../../archive/2026-10-28-pre-audit/docs/hardware/wiring-reference/README.md>) preserves the unmodified earlier text. Claims below retain their original evidence date and do not establish current deployment or acceptance.


المرجع مبني على **Main واحد + SIM-D4 واحد بأربعة حساسات**. خط الأساس الحالي: Main `0.1.0-pilot.11` وNano `0.1.0-bench.2`.

## الملفات

1. [تغذية الـMain](01-main-power.svg): الباورسبلاي داخل بوكس الـMain، خرج 24V، منظم 5V، ومنظم مستقل 4V للمودم.
2. [إشارات الـMain](02-main-signals.svg): RS485 وSD وRTC وحجز توصيلات W5500.
3. [الـSIM والحساسات](03-sim-d4.svg): نانو واحد وأربع قنوات مستقلة، مقاومة 4.7k لكل قناة.
4. [المودم](04-gsm-interface.svg): مقسم جهد للإرسال ودائرة ترانزستور للاستقبال مع عكس RX في الفيرموير.
5. [ترتيب المكونات](05-installation.svg): توزيع داخل البوكسين، وليس قالب تخريم بمقاسات.

[جدول التوصيلات الكامل والمكونات والفحوصات](../MAIN-SIM-WIRING-REFERENCE-2026-10-20.md).
كل صف في اللوحات يحدد طرف بداية ونهاية السلك. أسماء الأطراف هي المرجع، وليس اتجاه صورة البوردة. التفرعات المكتوبة بعلامة + تعني توصيلها إلى نفس النقطة الكهربائية.

## ما تغير

- إضافة تشغيل DS3231 على GPIO8/9 واسترجاع وقت UTC بعد فصل الكهرباء، بشرط تهيئة الساعة والتحقق من حالتها.
- واجهة SIM800L على UART2، TX14 وRX21؛ Main RS485 يظل UART1 على GPIO17/18. تغذية HW-519 R4 من 3.3V الخاص بالـESP32 حسب قرار المالك؛ لا توجد LS1 أو level shifter خارجية.
- إضافة `rtc` لفحص الساعة، و`gsmdiag` لفحص تسجيل الشبكة، و`gsmtest +<رقم دولي>` لإرسال رسالة اختبار فعلية واحدة.
- الرسالة التجريبية لا تعني وجود تنبيهات تلقائية: سياسة التنبيه ورقم المستلم لم يُحددا ولم يُضاف إرسال تلقائي.
- تثبيت SD على GPIO4/5/6/7 وRTC على 3.3V/GPIO8/9. تغذية W5500 ما زالت HOLD لحين التحقق من نسخة البوردة.

## استكمال الشراء والتجهيز

الإجمالي: عدد 2 LM2596 + عدد 1 XL4015. تأكد من الموجود قبل شراء الفرق فقط.
لدائرة المودم: مقاومة 1k بدقة 1% + مقاومة 5.6k بدقة 1%، وترانزستور 2N2222A واحد وثلاث مقاومات 4.7k من الموجود. أربع مقاومات 4.7k أخرى للحساسات. مكثف 1000µF/10V Low ESR ومكثف سيراميك 100nF قرب المودم. يلزم تأكيد وجود W5500 ونسخة البوردة قبل توصيل تغذيتها. يلزم أنتينا GSM خارجية ووصلة RF مطابقة للموصل الحقيقي.

استخدم قواعد التوسعة ذات المسامير وحوامل معزولة. اطلب تركيب هيدرز أو أسلاك ثابتة عند المورد للوحدات غير المجهزة؛ إدخال سلك حر في ثقب بوردة غير ملحوم لا يصلح للتجميع النهائي. الباورسبلاي داخل حجرة مفصولة بحاجز ثابت وأطراف AC مغطاة، وتوصيلات الكهرباء العمومية وتجهيز حمايتها بواسطة كهربائي مؤهل.

## ما تم التحقق منه وما لم يتم

نجحت اختبارات تقويم RTC وتحليل ردود GSM وطابور التخزين، ونجح بناء الفيرموير باستخدام ESP-IDF v5.5.5 لهدف ESP32-S3. تمت مراجعة اللوحات بصريًا. نتيجة CI موثقة في طلب التعديل المرتبط بالإصدار.

لم تُختبر القطع الفعلية عن بعد. قبل التشغيل: تأكيد أرجل E/B/C للترانزستور، جهد واتجاه HW519، حالة مقاومات نهاية الخط، جهد W5500 المناسب، نوع بطارية RTC ودائرة شحنها، وبدء تشغيل المودم وتغذيته أثناء نبضات الإرسال. لا توصل المودم بـ5V أو 24V؛ خرجه المخصص 4V. لا تجمع USB مع تغذية 5V الخارجية قبل التأكد من مسار التغذية في اللوحة.

نقطة الاستكمال: مراجعة أسماء الأطراف والقطع، ضبط المنظمات وهي مفصولة عن الأحمال، ثم اختبارات وحدة بوحدة وفق جدول المرجع. لا توجد أبعاد بوكس/تخريم معتمدة دون قياس القواعد والقطع الحقيقية.

## إعادة إنتاج الرسومات

`python docs/hardware/wiring-reference/generate.py` يعيد توليد ملفات SVG الخمسة من مصدر نصي ثابت. لا تعتمد على الصور الواقعية المولدة سابقًا كمرجع كهربائي.
