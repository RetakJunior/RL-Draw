# Linux derlemesi

Yerel kaynak ağacı `krita-master/` içinde olmalıdır. Alternatif konum için ilk yapılandırmada `-DRL_ENGINE_SOURCE=/tam/yol` ekleyin. Arch tabanlı sistemlerde bağımlılıklar için `bash tools/install-deps-arch.sh` kullanılabilir. Bu komut sistem paketlerini kurar.

```sh
cmake --preset linux -DRL_JOBS=4
cmake --build --preset linux
ctest --preset linux
./build/bin/rldraw
```

İlk derlemede masaüstü kitaplıkları ve eklentiler de derlenir. RAM yetersiz kalırsa `RL_JOBS` değerini azaltın. Clang önceliklidir. Qt 6, KF6, CMake, Ninja, Python 3, rsync ve patch gerekir. GSL dönüştürme tutamaçları için, gettext Türkçe çeviriler için, librsvg PNG uygulama simgeleri için kullanılır.

Derleme dizininde çalıştırın. `bin/rldraw`, `engine-build/bin`, `lib/rldraw/plugins` ve `share` birlikte kullanılır. Sistem geneline kurulum yapılmaz.

CTest, geçici kullanıcı dizinlerinde Qt offscreen ile uygulamayı açar. Panel görünürlüğünü, araç geçişlerini, gerçek tuvalde çizimi, KRA ve PNG yazmayı ve geri almayı sınar. Kalem basıncı ve ekran kartı sürücüsü bu testin kapsamı dışındadır.

## v0.5.0 Linux x86_64 paketi

Yayımlanan AppImage, SHA-256 değeri doğrulanan [v0.2.0 Linux paketindeki](https://github.com/RetakJunior/RL-Draw/releases/tag/v0.2.0) Qt, KF6, Krita kitaplıklarını ve değişmeyen eklentileri yeniden kullanır. Masaüstü yürütülebilir dosyası, kaynak dosyaları, önayarlar ve RL doğal medya eklentisi güncellendi. Eski kitaplıktaki Hakkında metninin sürüm numarası da güncellendi. Tam kaynak derlemesi için yukarıdaki CMake adımlarını kullanın. Bu iki yöntem aynı ikili dosyayı üretmeyebilir.

Önceki paketteki kimi kitaplıklar glibc 2.44 gerektiriyor. Yayımlanan pakette eski sistemler için yalnızca uygulama sürecinde kullanılan Debian amd64 libc6 2.44-7 yükleyicisi ve kitaplıkları bulunur. [Kaynak paketi ve Debian yamaları](https://snapshot.debian.org/package/glibc/2.44-7/) ile lisans metni (AppImage içinde usr/glibc/COPYING) mevcuttur. Yerel paketleme sırasında bu isteğe bağlı yolu kullanmak için doğrulanmış Debian libc6 paketini `dpkg-deb -x` ile bir klasöre açıp `RL_GLIBC_ROOT` değişkenini o klasöre ayarlayın. Sistem sürücülerini normal dağıtımınızdan kurun.

Debian 13 üzerinde paket `--appimage-extract-and-run` ile ekran dışı Qt ortamında sınandı. Masaüstü testleri fırçaları, KRA ve PNG kaydını, galeriden silme ve geri yüklemeyi, tekrarın son karesini ve ıslak boya içeren KRA dosyasını yeniden açmayı kapsıyor. Ekran kartı ve kalem donanımına özgü gecikmeler bu testin dışında.
