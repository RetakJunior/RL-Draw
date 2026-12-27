# RL Draw mobil · 0.3.0 deneme sürümü

Mobil ekranlar `src/mobile` altında ayrı bir Qt Quick uygulamasıdır. Masaüstünün RL Graphite renklerini, simgesini, `src/media/Surface.cpp` çekirdeğini ve `cmake/native/presets.py` içindeki 48 doğal medya fırçasını kullanır.

## Telefonda deneme

1. Android 8 veya daha yeni bir ARM64 cihazda test APK’sını açıp yükleyin. Ana ekranda **Yeni çizim** ile 1:1 bir tuval açın.
2. **Fırçalar → Impasto** seçin. Üstteki çift damlanın **Açık** olduğunu kontrol edin. Alttaki renk karesinden saf mavi seçip bir çizgi çizin. Aynı katmanda sarıyla üzerinden geçin. Kesişim yeşile dönmeli. Düğmeyi kapatıp yan tarafta tekrarlayın. Sarı üstte kalmalı. **Islak Yıkama** ile de boyalar kurumadan deneyin. Saydam boya alttaki rengi gösterebilir.
3. Tek parmakla çizin. İkinci parmağı ekleyip tuvali büyütün, kaydırın ve döndürün. Bu harekete başladığınız iz geri alınmalı. Telefonu yatay çevirin. Aşağı ok araçları gizler. Sağ alttaki düğme geri getirir.
4. Varsa kalemle farklı basınç ve eğimlerde çizin. Uç ekrandayken elinizi dayayın. Ek iz oluşmamalı. Avuç reddi, kalem olayları ve cihazın bildirdiği temas boyutuna bağlıdır.
5. Katman ekleyin, çizip geri alın ve yineleyin. Uygulamayı arka plana alıp geri dönün. Yeniden başlattıktan sonra **Galerim** üzerinden çizimi kontrol edin. Karıştırma seçimi korunmalı. **⋯ → PNG olarak kaydet** ile kopya alın.

Klavye ile karıştırma için **Ctrl+Shift+M**, silgi için **E**, geri alma ve yineleme için **Ctrl+Z** ve **Ctrl+Shift+Z** kullanılabilir. **Esc** geri döner. Masaüstünde RL Impasto veya RL Islak Yıkama seçip aynı kesişim testini araç çubuğundaki **Renk Karıştırma** ile tekrarlayabilirsiniz.

## Sınırlar ve kayıt

- Her darbe taze yükle başlar. Karışım açıkken aynı katmandaki pigmentin bir kısmı fırçaya geçer, sonraki temaslarda bırakılır. Kuru suluboya üzerine yeni boya saydam bir kat oluşturur. Karışım kapatılınca o darbenin örttüğü alan ıslak akıştan yalıtılır.
- Yerel galeri, katmanları ve ıslak yüzey durumunu uygulamanın özel dizininde `.rld` olarak saklar. Uygulamayı kaldırmak verileri silebilir. PNG dışa aktarma katmanları beyaz zemin üzerinde birleştirir. PNG ve JPEG içe aktarılabilir. Mobil sürüm KRA açmaz, bulut eşitlemesi yapmaz.
- Yeni belgelerde üst sınır 8.388.608 piksel ve kenar başına 8192 pikseldir. En fazla 24 katman açılır. Gerçek sınır ve geri alma geçmişi bellek bütçesine bağlıdır. 8–16 megapiksel görseller içe aktarılırken küçültülür.
- Tuval verisi RAM’de kalır. Grafik bağlamı yenilenince Qt Quick bu veriden tekrar çizer. Grafik başlatma hatası bildirilirse sonraki açılışta yazılım ile çizim seçilir. Arka plana geçişte ve darbe sonrasında yerel kayıt yapılır. Ani işlem sonlandırmasında son kayıttan sonraki değişiklikler kaybolabilir.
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
