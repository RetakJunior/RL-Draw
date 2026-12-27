# RL Draw mobil · 0.5.0 deneme sürümü

Mobil ekranlar `src/mobile` altında ayrı bir Qt Quick uygulamasıdır. Masaüstünün RL Graphite renklerini, simgesini, `src/media/Surface.cpp` çekirdeğini ve `cmake/native/presets.py` içindeki 48 doğal medya fırçasını kullanır.

## Telefonda 0.5.0 testi

Önceki test sürümünü kaldırmadan aynı anahtarla imzalanmış APK’yı üzerine yükleyin. Kaldırma işlemi yerel çizimlerinizi silebilir.

1. Çizim açın. **⋯ → Ayarlar** menüsünü açıp kapatın, telefonu döndürün. Geçişleri dikey ve yatay ekranda kontrol edin.
2. Birkaç saniye farklı renklerle çizin, son darbeyi geri alın. **⋯ → Çizimi kaydet** katmanları Galerim’e kaydeder. **Resmi kaydet** görünür katmanları tam tuval boyutunda, beyaz zeminli PNG olarak dışa aktarır. Android 10 ve üzerinde Fotoğraflar’da **Pictures/RL Draw** klasörüne bakın. **Dosyaya kaydet…** ile başka bir konum seçebilirsiniz. Android 8–9 ve iOS için sistem dosya seçicisi kullanılır.
3. **⋯ → Kaydet ve izle** veya **Galerim → ▶ 6×** ile tekrarı izleyin. Duraklatıp devam edin ve son kareyi PNG ile karşılaştırın. Aynı çizime yeni bir darbe ekleyip tekrar izleyin.
4. Galeride bir deneme çiziminin **⋯ → Son silinenlere taşı** seçeneğine dokunun. Sağ üstteki çöp kutusunu açın. **⋯ → Geri yükle** ile çizimi ve tekrarını geri getirin. **Kalıcı olarak sil** onaylandığında proje ve tekrarı cihazdan silinir. Daha önce dışa aktardığınız PNG korunur.
5. Büyük tuvalde 114 px yağlı boya fırçasıyla hızlı çizgiler çekin, geri alıp yineleyin. İki parmakla tuvali hareket ettirin. Çizim ve tekrarda fazladan iz kalmadığını kontrol edin.

### Tekrar ve performans sınırları

- Tekrar, çizimle birlikte uygulamanın özel alanında bir `.rlt` dosyasında tutulur. Yalnızca tuvalin değişen alanları kaydedilir. Eski projelerde kayıt bu sürümde yapılan ilk değişiklikle başlar. Önceki darbeler geri oluşturulamaz. MP4 dışa aktarımı yoktur.
- Oynatıcı kayıt zamanını 6 kat hızla ilerletir. Uzun duraklamalar en fazla 1,5 saniye olarak kaydedilir. Tekrarın uzun kenarı en fazla 768 pikseldir. Çizim sırasında ara kareler yaklaşık 100 ms aralıklarla örneklenir, darbe sonunda son değişiklikler alınır. Sıkıştırma kuyruğu dolarsa ara örnekler seyrekleşir. Asıl çizim ve PNG özgün çözünürlüğünü korur.
- Proje açma, kayıt sıkıştırma ve PNG dışa aktarma arka planda yürütülür. Fırça geçmişi dokunulan 128 × 128 piksellik blokları saklar. Hızlı hareketler yaklaşık 5 ms’lik gruplarda işlenir. Bu süre tek bir fırça temasının maliyetiyle aşılabilir. Yoğun bir darbenin tamamlanması, yeni bir işlem veya arka plana geçiş sırasında bekleme yaratabilir.

## Yüzey ve uzun çizgi testi

1. **Yeni çizim → Yüzey** ile sıcak pres, soğuk pres, kaba kâğıt veya keten tuval seçin. Açık bir çizimde **⋯ → Yüzey** ile değiştirin. Aynı seçim tüm katmanlara uygulanır. Mobilde değişikliği geri alabilirsiniz.
2. **Islak Yıkama** ile suyu %0’a getirip aynı basınçla dört yüzeyde iz bırakın. Sıcak preste iz daha dolu, kaba kâğıtta kesintili, ketende örgülü görünür. %90 suyla yeniden deneyin. Çukurlar daha fazla pigment tutar. Kaba kâğıt suyu daha hızlı emer.
3. **Impasto** ile 9 px ve %100 opaklıkta uzun, kesintisiz bir çizgi çizin. Boya tükenmez. Suluboyada uzun bir çizginin pigment yoğunluğu en çok %12 azalır. Bu sınır basınç, temas ve alt renkten bağımsız olarak fırçaya verilen boyayı belirler.
4. **Ayarlar → FPS göstergesi** seçeneğini açın. Birkaç saniye kesintisiz çizin. Gösterge Qt’nin çizim sırasında sunduğu kareleri yarım saniyelik aralıklarla sayar. Durduğunuzda son ölçüm kalır. Ölçüm için ek kare üretilmez.

Yüzey haritaları belge koordinatlarında üretilir. Yüzeyi değiştirmek yeni darbeleri ve hâlâ ıslak boyanın akışını etkiler. Kurumuş piksel renkleri korunur. Galeri seçimleri belgeyle kaydeder. 0.3.0 belgeleri soğuk pres ile açılır.

## Diğer telefon kontrolleri

1. Android 8 veya daha yeni bir ARM64 cihazda test APK’sını açıp yükleyin. Ana ekranda **Yeni çizim** ile 1:1 bir tuval açın.
2. **Fırçalar → Impasto** seçin. Üstteki çift damlanın **Açık** olduğunu kontrol edin. Alttaki renk karesinden saf mavi seçip bir çizgi çizin. Aynı katmanda sarıyla üzerinden geçin. Kesişim yeşile dönmeli. Düğmeyi kapatıp yan tarafta tekrarlayın. Sarı üstte kalmalı. **Islak Yıkama** ile de boyalar kurumadan deneyin. Saydam boya alttaki rengi gösterebilir.
3. Tek parmakla çizin. İkinci parmağı ekleyip tuvali büyütün, kaydırın ve döndürün. Bu harekete başladığınız iz geri alınmalı. Telefonu yatay çevirin. Aşağı ok araçları gizler. Sağ alttaki düğme geri getirir.
4. Varsa kalemle farklı basınç ve eğimlerde çizin. Uç ekrandayken elinizi dayayın. Ek iz oluşmamalı. Avuç reddi, kalem olayları ve cihazın bildirdiği temas boyutuna bağlıdır.
5. Katman ekleyin, çizip geri alın ve yineleyin. Uygulamayı arka plana alıp geri dönün. Yeniden başlattıktan sonra **Galerim** üzerinden çizimi kontrol edin. Karıştırma seçimi korunmalı. **⋯ → Resmi kaydet** ile kopya alın.

Klavye ile karıştırma için **Ctrl+Shift+M**, silgi için **E**, geri alma ve yineleme için **Ctrl+Z** ve **Ctrl+Shift+Z** kullanılabilir. **Esc** geri döner. Masaüstünde RL Impasto veya RL Islak Yıkama seçip aynı kesişim testini araç çubuğundaki **Renk Karıştırma** ile tekrarlayabilirsiniz.

## Sınırlar ve kayıt

- Fırça boyunca boya beslemesi sürer. Karışım açıkken aynı katmandaki pigmentin bir kısmı fırçaya geçer, sonraki temaslarda bırakılır. Kuru suluboya üzerine yeni boya saydam bir kat oluşturur. Karışım kapatılınca o darbenin örttüğü alan ıslak akıştan yalıtılır.
- Yerel galeri, katmanları ve ıslak yüzey durumunu uygulamanın özel dizininde `.rld` olarak saklar. Uygulamayı kaldırmak verileri silebilir. PNG dışa aktarma katmanları beyaz zemin üzerinde birleştirir. PNG ve JPEG içe aktarılabilir. Mobil sürüm KRA açmaz, bulut eşitlemesi yapmaz.
- Yeni belgelerde üst sınır 8.388.608 piksel ve kenar başına 8192 pikseldir. En fazla 24 katman açılır. Gerçek sınır ve geri alma geçmişi bellek bütçesine bağlıdır. 8–16 megapiksel görseller içe aktarılırken küçültülür.
- Tuval verisi RAM’de kalır. Grafik bağlamı yenilenince Qt Quick bu veriden tekrar çizer. Grafik başlatma hatası bildirilirse sonraki açılışta yazılım ile çizim seçilir. Darbelerden sonra kayıt sıkıştırması arka planda yapılır. Belge kapanırken ve uygulama arka plana geçerken son kayıt tamamlanır. Ani işlem sonlandırmasında son kayıttan sonraki değişiklikler kaybolabilir.
- Pigment hesabı CPU üzerindedir. Islak 32 × 32 karolar ve gerekli komşuları arka planda hesaplanır. Otomatik kalite bellek, işlemci ve yazılım çizim yolunu dikkate alır. **Ayarlar → Ekonomik** kuruma güncellemelerini seyrekleştirir. 60 FPS ve kalem gecikmesi fiziksel cihazda ölçülmelidir.

## Linux üzerinde yeniden derleme ve test

Qt 6.7.3, Qt Quick, Quick Dialogs, SVG, Concurrent, Test, C++20, Python 3, CMake ve Ninja gerekir. Komutlar depo kökünden çalıştırılır.

```sh
export QT_HOST_PATH="$HOME/Qt/6.7.3/gcc_64"
"$QT_HOST_PATH/bin/qt-cmake" -S src/mobile -B build/mobile -GNinja \
    -DCMAKE_BUILD_TYPE=Release -DRL_MOBILE_TESTS=ON
cmake --build build/mobile
ctest --test-dir build/mobile --output-on-failure
```

`rl_physics` pigment, boya yükü, karolar, kuruma ve eski yüzey kayıtlarını sınar. `rl_mobile` ekran dışı Qt penceresinde dokunma ve kalem girdilerini benzetir. `build/mobile/pigments.png` görselinde üst sıra yağlı boya, alt sıra suluboyadır. Sol sütunda karışım açıktır. Sağ sütunda kapalıdır.

Ek ölçüm için `RL_MOBILE_BENCH=1 ctest --test-dir build/mobile -R rl_mobile -V` kullanılır. Test, 2048 × 2048 belgede aynı yolu 64 hareketle çizer ve her hareketin Qt girdisinden katmana işlenmesine kadar geçen süreyi ölçer. Ertelenen fırça işlemleri ölçüme dahildir. Ekran sunumu dahil değildir. Ayrı hızlı çizgi testinde giriş işleyicisinin ne kadar sürede döndüğü ölçülür ve iki yöntemin sonuçları piksel piksel karşılaştırılır. Bu ölçüm tüm çizimin tamamlanma süresini veya FPS değerini vermez. `strokes.png` gerçek izleri, `surfaces.png` yüzey seçiciyi gösterir.

## Android APK derleme

Linux üzerinde aynı sürüm Qt Android arm64-v8a paketi, JDK 21, Android SDK Platform 35, Build Tools 35.0.0, NDK r27c ve zip gerekir.

```sh
export QT_ANDROID="$HOME/Qt/6.7.3/android_arm64_v8a"
export QT_HOST_PATH="$HOME/Qt/6.7.3/gcc_64"
export JAVA_HOME=/usr/lib/jvm/java-21-openjdk-amd64
export ANDROID_SDK_ROOT="$HOME/Android/Sdk"
export ANDROID_NDK_ROOT="$ANDROID_SDK_ROOT/ndk/27.2.12479018"
bash tools/build-mobile-apk.sh
```

Betik `build/mobile-android/RL-Draw-arm64-debug.apk` dosyasını üretir. Uygulama kimliği `org.rldraw.mobile` olur. Yerel test anahtarı `~/.android/rl-draw-debug.keystore` konumundadır. Aynı kurulumun üzerine güncelleme yapmak için aynı anahtarı koruyun. Mağaza dağıtımı için ayrı bir sürüm anahtarı kullanın.

iOS hedefi için macOS, Xcode, Qt for iOS ve Apple imzalama ayarları gerekir. Qt for iOS paketinin `qt-cmake` aracıyla `-S src/mobile -B build/ios -G Xcode` seçeneklerini kullanın. Bu hedef ve fiziksel Android/iOS cihaz davranışı Linux ortamında doğrulanmadı.

RL Draw GPL-3.0, Qt 6 açık kaynak bileşenleri kendi Qt lisansları kapsamındadır. Spektral tablolar [Spectral.js 3.0.0](https://github.com/rvanwijnen/spectral.js) projesinden gelir. [MIT lisansı](../third_party/spectral/LICENSE) uygulamanın lisanslar bölümünde de yer alır.
