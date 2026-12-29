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

## Hub ve Linux Mint

Hub, ana dalın masaüstü kaynaklarında bulunur. v0.5.0 indirmesi önceki sürümdür. Kaynaktan derlerken yeni belge penceresi ve grafik modu için motor yamalarını da uygulayan tam derlemeyi kullanın. Qt 6 ve KDE Frameworks 6 geliştirme paketleri kurulu bir ortamda yukarıdaki Linux önayarını kullanın. Arch kurulum betiği Mint üzerinde çalıştırılmaz.

`RL-Draw-Hub-x86_64.AppImage` deneme paketi, SHA-256 değeri doğrulanan v0.5.0 paketindeki Qt, KF6, motor kitaplıkları ve eklentileri kullanır. Masaüstü uygulaması yeniden derlendi. Güncel belge penceresi, komut satırı seçenekleri, `KisMainWindow::slotFileNew` ve `KisConfig::useOpenGL` doğrudan yürütülebilir dosyaya bağlandı. Paket, tam kaynak derlemesinden farklı olabilir.

İndirilen dosyanın bulunduğu dizinde FUSE gerektirmeden çalıştırmak için şu komutları kullanın.

```sh
chmod +x RL-Draw-Hub-x86_64.AppImage
./RL-Draw-Hub-x86_64.AppImage --appimage-extract-and-run
```

Yeni AppImage, Linux Mint üzerinde varsayılan olarak yazılımsal tuvali seçer. Bu, bazı ekran kartlarında daha yavaş olabilir. Önce uygulamanın tüm pencerelerini kapatın. Kaynaktan derlediğiniz uygulamayı yazılımsal modda başlatmak için proje kökünde şu komutu çalıştırın.

```sh
RLDRAW_SOFTWARE=1 ./build/bin/rldraw
```

Normal grafik ayarlarını denemek için aynı komutta değeri 0 yapın. Bu değişken AppImage ile de kullanılabilir. Ana yapılandırmayı değiştirmeden ayrı bir yapılandırma ve günlükle denemek için aşağıdaki iki komuttan birini seçin.

```sh
bash tools/run-mint.sh
bash tools/run-mint.sh "$HOME/Downloads/RL-Draw-v0.5.0-x86_64.AppImage"
```

İkinci komutun yolu mevcut çalıştırılabilir dosyanıza göre değişebilir. Eski pakette yalnızca açılışı sınar. Betik günlük yolunu terminalde gösterir. Kurtarma ayarlarını ve önbelleği XDG durum dizininin rldraw/recovery altına yazar. Galeri ve fırça verileri aynı kalır. Test oturumunda kaydettiğiniz galeri kopyaları ve içe aktardığınız fırçalar normal oturumda da görünür.

Masaüstü testinde artık ilk açılışta boş Hub, kare şablondan belge oluşturma, Hub'a geçip aynı belgeye geri dönme ve dosya ile açılış da denetlenir. Ekran dışı testin ardından fiziksel masaüstünde 1366 × 768 boyutunda pencereyi, sürükleyip bırakmayı, favorilerin yeniden başlatma sonrasında korunmasını ve son sekmeyi kapattığınızda Hub'a dönüşü kontrol edin.
