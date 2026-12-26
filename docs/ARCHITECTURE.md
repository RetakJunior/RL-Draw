# Masaüstü mimarisi

- `cmake/PrepareEngine.cmake` yerel kaynakların bir kopyasını üretir ve `patches/engine` altındaki yamaları yalnızca bu kopyaya uygular.
- `cmake/native/Desktop.cmake` upstream masaüstü hedefini `rldraw` olarak derler. Menü, araç kutusu, tuval, fırça düzenleyicisi, katmanlar, belge yönetimi ve kısayollar aynı yerleşik uygulamaya aittir. Araç ve dosya eklentileri özel dizinden yüklenir.
- `src/desktop/Desktop.cpp` var olan panelleri ilk açılışta düzenler. Sonraki açılışlarda kaydedilen kullanıcı düzeni korunur. Önceki tek tuval prototipi ve testleri derlemeye katılmaz.
- `cmake/native/stage.py` kurulum listelerinden araç tanımlarını, profilleri ve çalışma alanlarını toplar. `presets.py` fırça uçlarını, önizlemeleri ve KPP dosyalarını parametrelerden üretir. Dinamik fırça motorları uygulama tarafından yüklenir.
- XDG yapılandırma, veri ve önbellek konumlarında `rldraw` kullanılır. Dosya biçimleri ve eklenti kimlikleri uyumluluk için korunur. Lisanslar ve katkıda bulunanlar Hakkında penceresinde listelenir.

[İlk prototipin tarihsel raporu](PHASE1.md)
