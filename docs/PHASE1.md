# Faz 1 doğrulama raporu

CachyOS üzerinde Qt 6.12.1, Clang 23.1.7, CMake 4.5.2 ve Ninja 1.13.2 kullanıldı. Kaynak anlık görüntüsü Qt 6 yapılandırmasında 6.1.0-prealpha sürümünü bildiriyor. Uygulama geliştirme sürümüdür.

## Sonuçlar

- Dört CTest grubunda 12 otomatik senaryo geçti. Qt'nin offscreen platformunda atlanan canlı OpenGL senaryosu ayrıca masaüstünde çalıştırıldı.
- Gerçek framebuffer üzerinden beyaz tuval, çizim, geri alma, yineleme ve araç kısayolları doğrulandı. Son koşuda Wayland, XWayland ve iki kez %150 ölçekli Wayland geçti.
- Wayland protokolünde uygulama kimliği ve X11 ana penceresindeki WM_CLASS alanları `org.rldraw.RLDraw` olarak doğrulandı.
- Geçici XDG köklerinde `config/rldraw/engine.conf`, `data/rldraw` ve `cache/rldraw` gözlendi. Mesa ayrıca sürücüye ait ortak gölgelendirici önbelleğini oluşturdu.
- Varsayılan kaynak paketlerinin yokluğunda yanlış profil seçilebildiği için RGB8 çalışma alanına LCMS tarafından üretilen sRGB profili bağlandı. Ana renkler ve iki ara renk hem katman hem projeksiyon üzerinden doğrulandı.
- GLX, Intel HD Graphics 2500 ile donanım hızlandırması ve OpenGL 4.2 desteği bildirdi. X11 testi XWayland üzerinden yapıldı.
- QtTest masaüstü çalıştırmalarında portal, bağlantıyla zaten ilişkilendirilmiş bir uygulama kimliği bulunduğunu bildirdi. Bu uyarı test sonuçlarını etkilemedi.
- Basınç ve silgi ucu için sentetik girdi kullanıldı. Fiziksel tablet, bağımsız Xorg oturumu ve yüksek çözünürlüklü performans ölçümleri bu doğrulamanın dışında kaldı.

## Tekrarlama

```sh
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
ctest --test-dir build/engine-build -R '^rl_' --output-on-failure
QT_QPA_PLATFORM=wayland ./build/bin/rl_application liveView
QT_QPA_PLATFORM=xcb ./build/bin/rl_application liveView
QT_QPA_PLATFORM=wayland QT_SCALE_FACTOR=1.5 ./build/bin/rl_application liveView
./build/bin/rldraw
```

Canlı testler etkin bir grafik oturumu ve pencereye klavye odağı verilmesini gerektirir.
