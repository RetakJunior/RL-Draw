<p align="center"><img src="resources/org.rldraw.RLDraw.svg" width="96" alt="RL Draw logosu"></p>

# RL Draw

Linux için Krita tabanlı dijital çizim uygulaması. **RL Impasto** ile kabartılı yağlı boya izleri bırakın, **RL Islak Yıkama** ile kalemi kaldırdıktan sonra da yayılan renklerle çalışın.

![RL Draw araç kutusu, tuval ve katmanlar](docs/rl-draw.png)

## İlk çalıştırma

[Sürümlerden](https://github.com/RetakJunior/RL-Draw/releases) x86_64 AppImage dosyasını ve SHA-256 sağlama toplamını aynı klasöre indirin. Paket CachyOS üzerinde oluşturuldu. Eski dağıtımlarda daha yeni bir glibc gerekebilir.

```sh
sha256sum -c RL-Draw-v0.1.0-x86_64.AppImage.sha256
chmod +x RL-Draw-v0.1.0-x86_64.AppImage
./RL-Draw-v0.1.0-x86_64.AppImage
```

FUSE yoksa son komuta `--appimage-extract-and-run` ekleyin.

## Çizime başlayın

Katmanları korumak için KRA olarak kaydedin. PNG için dışa aktarmayı kullanın. **B** fırçayı seçer, **E** silgi modunu değiştirir, **Ctrl+T** dönüştürme aracını açar. **Tab** panelleri gizler. Sağ tık açılır paleti gösterir.

## Clip Studio Paint çizimleri

**Ana dalda mevcut.** v0.1.0 AppImage bu özelliği içermez. Python 3 ve SQLite desteği gerekir.

**Dosya → Clip Studio çizimini içe aktar…** ile bir `.clip` dosyası seçin. Çizim yerel olarak geçici bir katmanlı PSD üzerinden açılır. Orijinal dosya değişmez. Çalışmanızı KRA olarak kaydedin.

Piksel katmanları, gruplar, görünürlük ve opaklık aktarılır. Metin ve geçişler piksele dönüştürülür. Özel efektler, vektörler, 3B nesneler ve bazı karıştırma modları farklı görünebilir. Tüm projelerde kayıpsız aktarım garanti edilmez.

Dönüştürücü [dobrokot/clip_to_psd](https://github.com/dobrokot/clip_to_psd) · [MIT lisansı](third_party/clip_to_psd/LICENSE)

## Fırça aktarma

**Dosya → Fırçaları içe aktar…** ile bir veya daha fazla KPP, BUNDLE, ABR, SUT, GBR, GIH, PNG veya SVG dosyası seçin. KPP ve BUNDLE yerleşik kaynak yöneticisini kullanır. ABR ve görüntü tabanlı uçlardan piksel fırçaları oluşturulur.

Clip Studio Paint’te alt aracı SUT olarak dışa aktarın. CLIP bir çizim projesidir. SUT dönüştürücüsü gömülü PNG verisini, boyutu, opaklığı ve aralığı kullanır. Birden fazla görsel ayrı uçlara dönüşebilir. Özel karıştırma ve basınç eğrileri korunmaz.

## Doğal boya

Fırça Önayarları panelinden **RL Impasto** veya **RL Islak Yıkama** seçin. F5 ile açılan fırça düzenleyicisinde **Boya fiziği** bölümünden uç tipini, pigment yükünü, yağ veya su miktarını, kıl sertliğini ve kuruma hızını ayarlayın.

Canlı yayılma için RGB 8 bit, kilitsiz bir boya katmanında seçim olmadan çalışın. Sulu boya kalemi kaldırdıktan sonra da yayılır. KRA, katmana ait ıslaklık ve kabartı verisini saklar. PNG yalnızca görünen sonucu içerir. Pigment karışımı üç renk kanalıyla yaklaşık hesaplanır.

## Kaynaktan derleme

C++20, Qt 6 ve KDE Frameworks 6 kullanılır. [Bağımlılıklar ve derleme adımları](docs/BUILD.md) · [Mimari](docs/ARCHITECTURE.md)

```sh
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
./build/bin/rldraw
```

AppImage üretmek için x86_64 Linux üzerinde `patchelf` ve AppImage biçimindeki `appimagetool` ile `tools/build-appimage.sh` çalıştırın. Çıktılar `dist/` dizinine yazılır.

## Lisans ve katkılar

RL Draw [GNU GPL v3](LICENSE) kapsamında dağıtılır. Arayüz, çizim motoru ve eklentiler [Krita](https://krita.org/) projesine dayanır. Kaynak ağacı ve ilgili lisanslar [krita-master](krita-master/) dizinindedir.
