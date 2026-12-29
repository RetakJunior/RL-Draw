<p align="center"><img src="resources/org.rldraw.RLDraw.svg" width="88" alt="RL Draw logosu"></p>
<h1 align="center">RL Draw</h1>
<p align="center">Linux ve Android için açık kaynaklı dijital çizim uygulaması</p>
<p align="center">
  <a href="https://github.com/RetakJunior/RL-Draw/releases/download/v0.5.0/RL-Draw-v0.5.0-x86_64.AppImage"><strong>AppImage indir · v0.5.0</strong></a> ·
  <a href="https://github.com/RetakJunior/RL-Draw/releases/download/v0.5.0/RL-Draw-0.5.0-arm64.apk"><strong>Android APK indir</strong></a> ·
  <a href="https://github.com/RetakJunior/RL-Draw/releases/tag/v0.5.0">Sürüm notları</a> ·
  <a href="docs/BUILD.md">Derleme</a> ·
  <a href="docs/MOBILE.md">Mobil uygulama</a> ·
  <a href="LICENSE">GPL v3</a>
</p>

![RL Draw motoruyla çizilmiş altı örnek fırça izi](docs/brushes.png)

*Üst sırada soldan sağa %0, %33 ve %67 suyla çizilen izler. Alt sırada %100 su, yuvarlak ve düz yağlı boya uçları.*

## İlk çalıştırma

Linux x86_64 için [AppImage](https://github.com/RetakJunior/RL-Draw/releases/download/v0.5.0/RL-Draw-v0.5.0-x86_64.AppImage) ve [SHA-256 dosyasını](https://github.com/RetakJunior/RL-Draw/releases/download/v0.5.0/RL-Draw-v0.5.0-x86_64.AppImage.sha256) aynı klasöre indirin. O klasörde bir terminal açın.

```sh
sha256sum -c RL-Draw-v0.5.0-x86_64.AppImage.sha256
chmod +x RL-Draw-v0.5.0-x86_64.AppImage
./RL-Draw-v0.5.0-x86_64.AppImage
```

FUSE yoksa son komuta `--appimage-extract-and-run` ekleyin. v0.5.0 paketi, v0.2.0 masaüstü çalışma ortamını ve güncellenmiş RL Draw bileşenlerini içerir. [Linux paket notları](docs/BUILD.md)

Android 8 ve üzeri ARM64 cihazlar için [test APK’sını](https://github.com/RetakJunior/RL-Draw/releases/download/v0.5.0/RL-Draw-0.5.0-arm64.apk) kurun. Önceki test sürümlerinin üzerine güncelleme yapabilirsiniz. Uygulamayı silmek yerel kayıtları silebilir.

## Masaüstü Hub · ana dal

Dosya belirtmeden açtığınızda **Ana sayfa** gelir. **Şablonlar** üzerinden dokuz boyuttan birini seçin veya **Yeni çizim** ile özel boyut girin. Mevcut belgeyi açmak için dosyayı Hub’a bırakabilir ya da son çalışmalar kartına çift tıklayabilirsiniz.

- Yıldızla favori ekleyin. Sağ tık menüsü dosyanın klasörünü açar veya kaydı geçmişten kaldırır.
- **Ctrl+Alt+Home** açık belgeleri koruyarak Hub’a döner. **Tuvale dön** kaldığınız sekmeyi gösterir.
- Hub’ın açık ve koyu tema tercihi editör temasından bağımsızdır.
- Fırça kütüphanesi önayarları listeler. **Galerim** ile kayıtlı kopyalara ve 6× tekrara ulaşın.

Hub için kaynak kodu derleyin. Yukarıdaki v0.5.0 ikili dosyaları Hub’ı içermez. [Linux Mint açılış sorunları ve derleme](docs/BUILD.md#hub-ve-linux-mint)

## Linux’ta Galerim

- **Galerim → Galeriye kopya kaydet** açık belgenin katmanlı KRA kopyasını ve bu oturumdaki tuval tekrarını saklar. Dosya menüsündeki normal kaydetme komutları korunur. Galeri kopyaları birbirinin üzerine yazılmaz.
- **Kaydet ve izle · 6×** ile çizimi izleyin. **Galeriyi aç** içinden seçili kopyayı yeniden izleyebilir, ayrı belge olarak açabilir veya **Son silinenler** bölümüne taşıyabilirsiniz. Kalıcı silme onay gerektirir.
- **Resmi kaydet · PNG** ile resmi dışa aktarın. Tekrar yalnızca tuval değişikliklerini içerir. Uzun duraklamalar 1,5 saniyeye kadar kaydedilir. Tekrarın uzun kenarı en fazla 768 pikseldir. KRA ve PNG özgün boyuttadır.
- **FPS göstergesi** tuvalin yeniden boyanma sıklığını gösterir. **Kuruma sıklığı** ile ıslak yüzey güncellemelerini seyrekleştirebilirsiniz. Fırçanın pigment hesabı ve tuval çözünürlüğü değişmez.

Android arayüzünde **Galerim → ⋯** çizim seçeneklerini açar. Android projeleri yerel RLD biçimindedir. Cihazlar arasında otomatik eşitleme yoktur.

> **v0.1.0'dan güncelleyenler** — İlk açılışta bazı RL fırçaları ve daha önce içe aktarılan bazı önayarlar yerinde güncellenir. Kaynak SUT ve ABR dosyaları değişmez.

## İlk fırça darbeniz

**Fırça Önayarları** panelinde sekiz kategoriden birini seçin. Her kategoride iki veya üç fırça bulunur. **Tümü** ile diğer fırçalara, içe aktardığınız uçlara ve etiketlerinize ulaşabilirsiniz.

| Denemek istediğiniz teknik | Fırça | Ayar |
| --- | --- | --- |
| Kuru, mat izler | Sulu Boya → Granül | Suyu %0–20 arasına indirin. |
| Islak zeminde renk karışımı | Sulu Boya → Islak Yıkama | Suyu %45–70 arasına getirin. Kurumadan ikinci rengi ekleyin. |
| Kâğıtta süzülen boya | Sulu Boya → Islak Yıkama | Suyu %90 üzerine çıkarın ve kalemi kaldırın. |
| Kabartılı yağlı boya | Yağlı Boya → Impasto | F5 ile kalınlığı artırın. Islak boyayı Spatula ile taşıyın. |

![RL Draw'da sulu boya fırçaları ve üst çubuktaki su ayarı](docs/rl-draw.png)

Canlı yayılma için kilitsiz bir RGB 8 bit boya katmanında, seçim olmadan çalışın. **KRA** katmanları, ıslaklığı ve kabartıyı saklar. PNG yalnızca görünen sonucu içerir.

**Renk Karıştırma** düğmesi veya **Ctrl+Shift+M** ile RL doğal medya fırçalarında karışımı açıp kapatabilirsiniz. Seçim sonraki darbeden itibaren geçerlidir ve hatırlanır. Karışım açıkken fırça aynı katmandaki boyayı taşır. Motor, sRGB renklerinden 38 bantta yansıtma tahmin eder ve Kubelka–Munk modelini uygular. Temel spektrumlar ve renk eşleme tabloları [Spectral.js 3.0.0](third_party/spectral/LICENSE) projesinden alınmıştır (MIT).

**Fırça Önayarları → Yüzey** ile sıcak pres, soğuk pres, kaba kâğıt veya keten tuval seçin. Yüzeyin yüksekliği kuru fırçanın temasını, emiciliği ise su ve pigment hareketini etkiler. KRA belgesi seçimi saklar. Boya tükenmez. Suluboya uzun çizgilerde hafifçe açılır.

**B** fırçayı seçer, **E** silgi modunu değiştirir, **F5** fırça ayarlarını açar. **Tab** panelleri gizler. Serbest çizimde dengeleyici 36 örnekle başlar. Gecikmeyi azaltmak için **Araç Seçenekleri** panelinde örnek sayısını düşürün.

## Clip Studio Paint çizimleri

**Dosya → Clip Studio çizimini içe aktar…** ile bir `.clip` dosyası seçin. Çizim bilgisayarınızda geçici bir katmanlı PSD üzerinden açılır. Orijinali değişmez. Bu özellik SQLite destekli Python 3 gerektirir.

Piksel katmanları, gruplar, görünürlük ve opaklık aktarılır. Metin ve geçişler piksele dönüştürülür. Özel efektler, vektörler, 3B nesneler ve bazı karıştırma modları farklı görünebilir. KRA olarak kaydetmeden önce katmanları kontrol edin.

Dönüştürücü [dobrokot/clip_to_psd](https://github.com/dobrokot/clip_to_psd) · [MIT lisansı](third_party/clip_to_psd/LICENSE)

## Fırça aktarma

**Dosya → Fırçaları içe aktar…** ile KPP, BUNDLE, ABR, SUT, GBR, GIH, PNG veya SVG dosyalarını seçin. Clip Studio Paint fırçalarını SUT olarak dışa aktarın. SUT dönüştürücüsü gömülü PNG verisini, boyutu, opaklığı ve aralığı kullanır. Özel karıştırma ve basınç eğrileri korunmaz.

## Kaynaktan derleme

C++20, Qt 6 ve KDE Frameworks 6 kullanılır. [Bağımlılıklar ve derleme adımları](docs/BUILD.md) · [Mimari](docs/ARCHITECTURE.md)

```sh
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
./build/bin/rldraw
```

AppImage üretmek için x86_64 Linux üzerinde `patchelf` ve AppImage biçimindeki `appimagetool` ile `tools/build-appimage.sh v0.5.0` çalıştırın. Çıktılar `dist/` dizinine yazılır.

## Lisans ve katkılar

RL Draw [GNU GPL v3](LICENSE) kapsamında dağıtılır. Arayüz, çizim motoru ve eklentiler [Krita](https://krita.org/) projesine dayanır. Kaynak ağacı ve ilgili lisanslar [krita-master](krita-master/) dizinindedir.
