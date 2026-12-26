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
